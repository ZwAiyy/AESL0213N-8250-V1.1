#include "common.h"
#include "analog.h"
#include "clock.h"

/*
 * Standard UC8151 (IL0373-family) test for MOFANG MF-12132-M001F 2.13" BWR EPD.
 *
 * The known-good HINK panel uses a vendor-specific init (4D=55 / A9=25 / F3=0A,
 * epd_type 0x6c). The MOFANG panel is a standard UC8151-core module: 122x250,
 * 24P FPC, waveform stored in OTP, I2C temp sensor. It needs the STANDARD
 * UC8151 command set, so the HINK init sequence does nothing to it.
 *
 * This firmware:
 *   - Uses standard UC8151 commands (PSR/PWR/BTST/PON/DTM1/DTM2/DRF/POF)
 *   - Uses the panel's OTP waveform (no MCU LUT upload)
 *   - Fixed delays, NEVER reads BUSY (so a wrong BUSY pin can't hang it)
 *   - Writes 3-color bars: top black, middle white, bottom red
 *
 * Pin map is the same as the working ZK_TESR21S board. If the MOFANG board
 * has a different pinout, this won't light up either -> use gpio_scan.bin.
 */

#define EPD_PWR   GPIO_PB1
#define EPD_CS    GPIO_PD2
#define EPD_DC    GPIO_PD3
#define EPD_RST   GPIO_PA1
#define EPD_CLK   GPIO_PD7
#define EPD_MOSI  GPIO_PB7
#define LED_RED   GPIO_PB4
#define LED_GRN   GPIO_PB5

/* UC8151 commands */
#define UC_PSR   0x00
#define UC_PWR   0x01
#define UC_POF   0x02
#define UC_PON   0x04
#define UC_BTST  0x06
#define UC_DSLP  0x07
#define UC_DTM1  0x10
#define UC_DSP   0x11
#define UC_DRF   0x12
#define UC_DTM2  0x13
#define UC_TSE   0x41
#define UC_TCON  0x60
#define UC_CDI   0x50
#define UC_PLL   0x30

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

_attribute_ram_code_ int main(void) {
    reg_irq_en = 0;
    REG_ADDR32(0x60) = 0xff000000;
    REG_ADDR16(0x64) = 0xffff;
    REG_ADDR8(0x622) = 0; /* Disable watchdog */

    pin_as_output(LED_RED, 1);
    pin_as_output(LED_GRN, 1);

    /* Boot indicator: GREEN x2 */
    led_blink(LED_GRN, 2, 150, 150);
    delay_ms(400);

    pin_as_output(EPD_PWR,  0);
    pin_as_output(EPD_CS,   1);
    pin_as_output(EPD_DC,   1);
    pin_as_output(EPD_RST,  1);
    pin_as_output(EPD_CLK,  0);
    pin_as_output(EPD_MOSI, 0);

    /* EPD power on (active-high supply switch) */
    gpio_write(EPD_PWR, 1);
    delay_ms(50);

    /* Hardware reset */
    gpio_write(EPD_RST, 0);
    delay_ms(20);
    gpio_write(EPD_RST, 1);
    delay_ms(20);

    /* ---- Standard UC8151 init, OTP waveform ---- */
    /* PSR: RES_128x296 | LUT_OTP | FORMAT_BWR | SHIFT_RIGHT | BOOSTER_ON | RESET_NONE | SCAN_UP */
    epd_cmd(UC_PSR);  epd_data(0x80 | 0x00 | 0x00 | 0x04 | 0x02 | 0x01 | 0x08); /* 0x8F */
    /* PWR: VDS_INT|VDG_INT, VCOM_VD|VGHL_16V, +10V VDH, -10V VDL, VDHR */
    epd_cmd(UC_PWR);
    epd_data(0x03); epd_data(0x00); epd_data(0x26); epd_data(0x26); epd_data(0x03);
    /* BTST: START_10MS|STRENGTH_3|OFF_6_58US  x3 */
    epd_cmd(UC_BTST); epd_data(0x17); epd_data(0x17); epd_data(0x17);
    epd_cmd(UC_TSE);  epd_data(0x00);  /* internal temp sensor */
    epd_cmd(UC_TCON); epd_data(0x22);
    epd_cmd(UC_CDI);  epd_data(0xCC);
    epd_cmd(UC_PLL);  epd_data(0x3A);  /* 100 Hz */

    /* Power on + booster settle (fixed delay, no BUSY read) */
    epd_cmd(UC_PON);
    delay_ms(100);

    /* DTM1 (0x10): B/W RAM. Controller RAM 128x296; panel 122x250.
     * Write 16 bytes/row x 296 rows. Top third black (0x00), rest white (0xFF).
     */
    epd_cmd(UC_DTM1);
    for (int y = 0; y < 296; y++) {
        u8 bw = (y < 90) ? 0x00 : 0xFF;
        for (int x = 0; x < 16; x++) { epd_data(bw); }
    }

    /* DTM2 (0x13): RED RAM. Bottom third red. */
    epd_cmd(UC_DTM2);
    for (int y = 0; y < 296; y++) {
        u8 red = (y >= 200) ? 0xFF : 0x00;
        for (int x = 0; x < 16; x++) { epd_data(red); }
    }

    /* Refresh (DRF = 0x12), fixed delay */
    gpio_write(LED_GRN, 0);
    epd_cmd(UC_DRF);
    delay_ms(4000);

    /* Power off */
    epd_cmd(UC_POF);
    delay_ms(400);
    epd_cmd(UC_DSLP); epd_data(0xA5);
    gpio_write(EPD_PWR, 0);
    gpio_write(LED_GRN, 1);

    /* Done: GREEN slow blink forever = firmware completed */
    while (1) { led_blink(LED_GRN, 1, 500, 1000); }
}
