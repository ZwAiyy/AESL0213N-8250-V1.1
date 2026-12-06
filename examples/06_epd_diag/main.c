#include "common.h"
#include "analog.h"
#include "clock.h"

/*
 * EPD diagnostic firmware - no BUSY polling, fixed delays.
 *
 * Goal: distinguish "panel/pin mismatch" from "BUSY polarity/hang".
 * It force-drives 3-color bars using the SAME pins as the working tag,
 * but NEVER reads the BUSY pin, so a wrong BUSY pin/polarity cannot hang it.
 *
 * Pin map (from the known-good ZK_TESR21S_V2.1 board):
 *   EPD_PWR  = PB1 (active HIGH)
 *   EPD_CS   = PD2
 *   EPD_DC   = PD3
 *   EPD_RST  = PA1
 *   EPD_CLK  = PD7
 *   EPD_MOSI = PB7
 *   EPD_BUSY = PA0  (only probed/reported via LED, never waited on)
 *   LED_RED  = PB4 (active LOW)
 *   LED_GRN  = PB5 (active LOW)
 *
 * LED sequence:
 *   1) Boot:        RED x1, GREEN x1
 *   2) BUSY probe:  long RED, then RED x1 = PA0 LOW, RED x2 = PA0 HIGH
 *   3) Refresh:     GREEN held ON (fixed-delay, no BUSY wait)
 *   4) Done:        GREEN slow blink forever (means firmware ran to the end)
 *
 * If the panel shows bars -> pins/panel OK, InkCard firmware's BUSY/init is the issue.
 * If no bars but green blinks -> panel or pin map differs; try EPD pin defines below.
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
    while (n--) {
        __asm__ volatile("tnop");
    }
}

static void delay_ms(u32 ms) {
    while (ms--) {
        delay_us(1000);
    }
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
        delay_us(5);
        gpio_write(EPD_CLK, 1);
        delay_us(5);
        b <<= 1;
    }
    gpio_write(EPD_CLK, 0);
}

static void epd_cmd(u8 cmd) {
    gpio_write(EPD_DC, 0);
    gpio_write(EPD_CS, 0);
    delay_us(5);
    spi_write_byte(cmd);
    delay_us(5);
    gpio_write(EPD_CS, 1);
}

static void epd_data(u8 d) {
    gpio_write(EPD_DC, 1);
    gpio_write(EPD_CS, 0);
    delay_us(5);
    spi_write_byte(d);
    delay_us(5);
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

    /* Boot indicator */
    led_blink(LED_RED, 1, 150, 100);
    led_blink(LED_GRN, 1, 150, 100);

    /* Probe PA0 (BUSY) level: long RED, then 1 blink = LOW, 2 blinks = HIGH */
    pin_as_input(EPD_BUSY);
    delay_ms(10);
    int busy_level = gpio_read(EPD_BUSY) ? 1 : 0;
    led_blink(LED_RED, 1, 600, 300);
    led_blink(LED_RED, busy_level ? 2 : 1, 150, 200);
    delay_ms(500);

    /* Init EPD pins */
    pin_as_output(EPD_PWR,  0);
    pin_as_output(EPD_CS,   1);
    pin_as_output(EPD_DC,   1);
    pin_as_output(EPD_RST,  1);
    pin_as_output(EPD_CLK,  0);
    pin_as_output(EPD_MOSI, 0);

    /* Power ON */
    gpio_write(EPD_PWR, 1);
    delay_ms(50);

    /* Hardware Reset */
    gpio_write(EPD_RST, 0);
    delay_ms(20);
    gpio_write(EPD_RST, 1);
    delay_ms(20);

    /* HINK-E0213A170 (epd_type 0x6c) init */
    epd_cmd(0x4D); epd_data(0x55);
    epd_cmd(0xA9); epd_data(0x25);
    epd_cmd(0xF3); epd_data(0x0A);

    /* DTM1 (0x10): B/W RAM - top black, rest white */
    epd_cmd(0x10);
    for (int y = 0; y < 250; y++) {
        u8 bw = (y < 83) ? 0x00 : 0xFF;
        for (int x = 0; x < 16; x++) {
            epd_data(bw);
        }
    }

    /* DTM2 (0x13): RED RAM - bottom red */
    epd_cmd(0x13);
    for (int y = 0; y < 250; y++) {
        u8 red = (y >= 166) ? 0xFF : 0x00;
        for (int x = 0; x < 16; x++) {
            epd_data(red);
        }
    }

    /* Refresh with FIXED delays - no BUSY read at all.
     * Tri-color panels need ~15 s; a short delay would cut the booster and
     * leave the panel blank, so wait the full worst case before power-off. */
    gpio_write(LED_GRN, 0); /* GREEN on during refresh */
    epd_cmd(0x04);
    delay_ms(500);          /* booster settle */
    epd_cmd(0x12);
    delay_ms(20000);        /* display refresh (tri-color worst case) */
    epd_cmd(0x02);
    delay_ms(500);          /* power off */
    epd_cmd(0x07);
    epd_data(0xA5);
    delay_ms(50);
    gpio_write(EPD_PWR, 0);
    gpio_write(LED_GRN, 1);

    /* Done: green slow blink = firmware completed regardless of panel */
    while (1) {
        led_blink(LED_GRN, 1, 500, 1000);
    }
}
