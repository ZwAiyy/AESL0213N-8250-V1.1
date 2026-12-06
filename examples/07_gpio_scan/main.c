#include "common.h"
#include "analog.h"
#include "clock.h"

/*
 * GPIO scanner for unknown TLSR8250 price-tag boards.
 *
 * Purpose: map FPC / test-point wires to MCU GPIO pins WITHOUT probing the
 * fine-pitch QFN. It cycles through candidate GPIOs, driving each HIGH for
 * ~1.6 s while the RED led blinks once at the START of each step.
 *
 * How to use (with a multimeter in continuity/voltage mode):
 *   - Put one probe on the FPC pin you want to identify, other probe on GND.
 *   - Power the board. Count RED blinks. When your meter goes HIGH (~1.6 s),
 *     note the blink count N, then look up N in the table below.
 *
 *   Blink N -> scan_pins[N-1] (PB4/PB5 are LEDs and PA7 is SWS, all skipped):
 *     1=PA0   2=PA1   3=PA2   4=PA3   5=PA4   6=PA5   7=PA6
 *     8=PB0   9=PB1  10=PB2  11=PB3  12=PB6  13=PB7
 *    14=PC0  15=PC1  16=PC2  17=PC3  18=PC4  19=PC5  20=PC6  21=PC7
 *    22=PD0  23=PD1  24=PD2  25=PD3  26=PD4  27=PD5  28=PD6  29=PD7
 *
 *   PA7 is SWS programming pin - NEVER driven here, to keep flashing working.
 *
 * Each step: RED blink once, then target pin HIGH for 1.6 s, then LOW.
 * GREEN stays ON while scanning. After all pins, GREEN slow-blinks and repeat.
 */

#define LED_RED   GPIO_PB4
#define LED_GRN   GPIO_PB5
#define SWS_PIN   GPIO_PA7   /* never touch */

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

static void led_blink(GPIO_PinTypeDef led, int count, u32 on_ms, u32 off_ms) {
    for (int i = 0; i < count; i++) {
        gpio_write(led, 0);
        delay_ms(on_ms);
        gpio_write(led, 1);
        delay_ms(off_ms);
    }
}

/* Candidate pins in scan order. index+1 == RED blink count reported to user. */
static const GPIO_PinTypeDef scan_pins[] = {
    GPIO_PA0, GPIO_PA1, GPIO_PA2, GPIO_PA3, GPIO_PA4, GPIO_PA5, GPIO_PA6, /* 1-7 */
    GPIO_PB0, GPIO_PB1, GPIO_PB2, GPIO_PB3,             /* 8-11 (PB4/PB5 are LEDs) */
    GPIO_PB6, GPIO_PB7,                                  /* 12-13 */
    GPIO_PC0, GPIO_PC1, GPIO_PC2, GPIO_PC3, GPIO_PC4,   /* 14-18 */
    GPIO_PC5, GPIO_PC6, GPIO_PC7,                        /* 19-21 */
    GPIO_PD0, GPIO_PD1, GPIO_PD2, GPIO_PD3, GPIO_PD4,   /* 22-26 */
    GPIO_PD5, GPIO_PD6, GPIO_PD7,                        /* 27-29 */
};
#define SCAN_COUNT (sizeof(scan_pins) / sizeof(scan_pins[0]))

_attribute_ram_code_ int main(void) {
    reg_irq_en = 0;
    REG_ADDR32(0x60) = 0xff000000;
    REG_ADDR16(0x64) = 0xffff;
    REG_ADDR8(0x622) = 0; /* Disable watchdog */

    pin_as_output(LED_RED, 1);
    pin_as_output(LED_GRN, 1);

    /* Boot: GREEN x2 means scanner is live */
    led_blink(LED_GRN, 2, 150, 150);
    delay_ms(500);

    while (1) {
        /* GREEN on = scanning in progress */
        gpio_write(LED_GRN, 0);

        for (int i = 0; i < SCAN_COUNT; i++) {
            GPIO_PinTypeDef pin = scan_pins[i];
            if (pin == SWS_PIN) continue;

            /* Start-of-step marker: RED blink once */
            led_blink(LED_RED, 1, 120, 120);

            /* Drive pin HIGH for 1.6 s */
            pin_as_output(pin, 1);
            delay_ms(1600);
            pin_as_output(pin, 0);
            pin_as_input(pin);
            delay_ms(120);
        }

        /* End of round: GREEN slow blink x3, then repeat */
        gpio_write(LED_GRN, 1);
        led_blink(LED_GRN, 3, 400, 400);
        delay_ms(800);
    }
}
