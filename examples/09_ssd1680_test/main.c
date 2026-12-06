#include "common.h"
#include "analog.h"
#include "clock.h"

/*
 * SSD1680-class test for MOFANG MF-12132-M001F 2.13" BWR EPD.
 *
 * Pin map VERIFIED by continuity test on this board:
 *   BUSY = PA0   RES = PA1   D/C = PD3   CS = PD2   SCLK = PD7   SDI = PB7
 *   BS = 0 (tied to GND via resistor) -> 4-wire SPI
 *
 * This is NOT UC8151. SSD1680 uses a different command set:
 *   SWRESET=0x12, DATEMODE=0x11, RAM_X=0x44, RAM_Y=0x45,
 *   RAM_X_CNT=0x4E, RAM_Y_CNT=0x4F, WRITE_BW=0x24, WRITE_RED=0x26,
 *   UPDATE_CTRL=0x22, ACTIVATE=0x20, SLEEP=0x10, BORDER=0x3C/0x3F
 *
 * LED report (BUSY polarity shown live):
 *   GREEN x2 fast   = boot
 *   GREEN solid     = init done, waiting for BUSY idle before refresh
 *   GREEN blinking  = refresh in progress, LED mirrors BUSY level:
 *                      LED ON  = PA0 LOW
 *                      LED OFF = PA0 HIGH
 *   GREEN slow blink forever = firmware finished
 */

#define EPD_PWR   GPIO_PB1
#define EPD_CS    GPIO_PD2
#define EPD_DC    GPIO_PD3
#define EPD_RST   GPIO_PA1
#define EPD_CLK   GPIO_PD7
#define EPD_MOSI  GPIO_PB7
#define EPD_BUSY  GPIO_PA0

#define LED_RED   GPIO_PB4
#define LED_GRN   GPIO_PB5

static void delay_us(u32 us) {
    volatile u32 n = us * 3;
    while (n--) { __asm__ volatile("tnop"); }
}
static void delay_ms(u32 ms) {
    while (ms--) { delay_us(1000); }
}

static void pin_as_output(GPIO_PinTypeDef pin, int init_val) {
    u8 bit = pin & 0xff;
    BM_SET(reg_gpio_func(pin), bit);
    gpio_write(pin, init_val);
    gpio_set_output_en(pin, 1);
}
static void pin_as_input(GPIO_PinTypeDef pin) {
    u8 bit = pin & 0xff;
    BM_SET(reg_gpio_func(pin), bit);
    gpio_set_output_en(pin, 0);
    if ((pin >> 8) == 0) {
        BM_SET(reg_gpio_ie(pin), bit);
    } else if ((pin >> 8) == 1) {
        analog_write(areg_gpio_pb_ie, analog_read(areg_gpio_pb_ie) | bit);
    } else if ((pin >> 8) == 2) {
        analog_write(areg_gpio_pc_ie, analog_read(areg_gpio_pc_ie) | bit);
    } else {
        BM_SET(reg_gpio_ie(pin), bit);
    }
}

static void spi_write_byte(u8 b) {
    for (int i = 0; i < 8; i++) {
        gpio_write(EPD_CLK, 0);
        gpio_write(EPD_MOSI, (b & 0x80) ? 1 : 0);
        delay_us(4);
        gpio_write(EPD_CLK, 1);
        delay_us(4);
        b <<= 1;
    }
    gpio_write(EPD_CLK, 0);
}
static void epd_cmd(u8 cmd) {
    gpio_write(EPD_DC, 0);
    gpio_write(EPD_CS, 0);
    delay_us(4);
    spi_write_byte(cmd);
    delay_us(4);
    gpio_write(EPD_CS, 1);
}
static void epd_data(u8 d) {
    gpio_write(EPD_DC, 1);
    gpio_write(EPD_CS, 0);
    delay_us(4);
    spi_write_byte(d);
    delay_us(4);
    gpio_write(EPD_CS, 1);
}
static void led_blink(GPIO_PinTypeDef led, int count, u32 on_ms, u32 off_ms) {
    for (int i = 0; i < count; i++) {
        gpio_write(led, 0);
        delay_ms(on_ms);
        gpio_write(led, 1);
        delay_ms(off_ms);
    }
}

/* 128x296 controller RAM; visible panel 122x250.
 * BW: top third black (0x00 = black on SSD1680), rest white (0xFF).
 * RED: bottom third red (0xFF = red). */
static void write_ram(void) {
    epd_cmd(0x24);
    for (int y = 0; y < 296; y++) {
        u8 bw = (y < 80) ? 0x00 : 0xFF;
        for (int x = 0; x < 16; x++) { epd_data(bw); }
    }
    epd_cmd(0x26);
    for (int y = 0; y < 296; y++) {
        u8 rd = (y >= 200) ? 0xFF : 0x00;
        for (int x = 0; x < 16; x++) { epd_data(rd); }
    }
}

_attribute_ram_code_ int main(void) {
    reg_irq_en = 0;
    REG_ADDR32(0x60) = 0xff000000;
    REG_ADDR16(0x64) = 0xffff;
    REG_ADDR8(0x622) = 0; /* watchdog off */

    pin_as_output(LED_RED, 1);
    pin_as_output(LED_GRN, 1);
    led_blink(LED_GRN, 2, 150, 150);
    delay_ms(400);

    pin_as_output(EPD_PWR,  0);
    pin_as_output(EPD_CS,   1);
    pin_as_output(EPD_DC,   1);
    pin_as_output(EPD_RST,  1);
    pin_as_output(EPD_CLK,  0);
    pin_as_output(EPD_MOSI, 0);

    /* Panel power. NOTE: on this board VCI/VDDIO may be powered directly by
     * 3V3; driving PB1 high is harmless either way. */
    gpio_write(EPD_PWR, 1);
    delay_ms(50);

    gpio_write(EPD_RST, 0);
    delay_ms(30);
    gpio_write(EPD_RST, 1);
    delay_ms(30);

    /* ---- Standard SSD1680 init ---- */
    epd_cmd(0x12);            /* SW RESET */
    delay_ms(150);

    epd_cmd(0x21);            /* Display Update Control 1: booster ON */
    epd_data(0x00); epd_data(0x80);

    epd_cmd(0x11);            /* Data Entry Mode: X inc, Y inc */
    epd_data(0x03);

    epd_cmd(0x44);            /* RAM X address 0..15 */
    epd_data(0x00); epd_data(0x0F);

    epd_cmd(0x45);            /* RAM Y address 0..295 */
    epd_data(0x00); epd_data(0x00);
    epd_data(0x27); epd_data(0x01);

    epd_cmd(0x3C);            /* Border waveform */
    epd_data(0x05);

    epd_cmd(0x4E);            /* RAM X counter */
    epd_data(0x00);
    epd_cmd(0x4F);            /* RAM Y counter */
    epd_data(0x00); epd_data(0x00);

    write_ram();

    /* GREEN solid = about to activate refresh */
    gpio_write(LED_GRN, 0);
    delay_ms(200);

    epd_cmd(0x22);            /* Display Update Control 2: full update, enable clock+analog */
    epd_data(0xC7);
    epd_cmd(0x20);            /* Activate Display Update */

    /* Mirror BUSY on the green LED for 8 seconds, every 100 ms.
     * LED ON (low) = PA0 LOW, LED OFF (high) = PA0 HIGH. */
    pin_as_input(EPD_BUSY);
    for (int i = 0; i < 80; i++) {
        gpio_write(LED_GRN, gpio_read(EPD_BUSY) ? 1 : 0);
        delay_ms(100);
    }

    epd_cmd(0x10);            /* Deep sleep */
    epd_data(0x01);
    gpio_write(EPD_PWR, 0);
    gpio_write(LED_GRN, 1);

    while (1) { led_blink(LED_GRN, 1, 500, 1000); }
}
