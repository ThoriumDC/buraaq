/* Host emulator for the chip HAL. Pins, UART, ADC, PWM, I2C registers and
 * SPI live in process memory. This is not a cycle-accurate model and it does
 * not program a board. */
#include "bqh.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef BQH_NAME
#define BQH_NAME host
#endif
#ifndef BQH_CLOCK_HZ
#define BQH_CLOCK_HZ 16000000
#endif
#ifndef BQH_LED_PIN
#define BQH_LED_PIN 25
#endif

#define PIN_MAX 256
#define REG_MAX 128

static int32_t pin_mode_v[PIN_MAX];
static int32_t pin_level[PIN_MAX];
static int32_t adc_value[PIN_MAX];
static int32_t pwm_level[PIN_MAX];
static int32_t i2c_reg[REG_MAX];
static int serial_open;
static struct timespec started;
static int started_ok;

static int pin_ok(int32_t pin) { return pin >= 0 && pin < PIN_MAX; }

static void mark_start(void) {
    if (!started_ok) {
        clock_gettime(CLOCK_MONOTONIC, &started);
        started_ok = 1;
    }
}

void bqh_init(void) {
    mark_start();
    memset(pin_mode_v, 0, sizeof pin_mode_v);
    memset(pin_level, 0, sizeof pin_level);
    memset(pwm_level, 0, sizeof pwm_level);
    for (int i = 0; i < PIN_MAX; i++) adc_value[i] = 0;
    for (int i = 0; i < REG_MAX; i++) i2c_reg[i] = 0;
}

int32_t bqh_led_pin(void) { return BQH_LED_PIN; }
uint32_t bqh_clock_hz(void) { return BQH_CLOCK_HZ; }

const char *bqh_chip_name(void) {
#ifdef BQH_NAME_STR
    return BQH_NAME_STR;
#else
    return "host";
#endif
}

int32_t bqh_pin_mode(int32_t pin, int32_t mode) {
    if (!pin_ok(pin)) return -1;
    pin_mode_v[pin] = mode;
    return 0;
}

int32_t bqh_pin_write(int32_t pin, int32_t level) {
    if (!pin_ok(pin)) return -1;
    pin_level[pin] = level ? 1 : 0;
    return 0;
}

int32_t bqh_pin_read(int32_t pin) {
    if (!pin_ok(pin)) return -1;
    return pin_level[pin];
}

int32_t bqh_pin_toggle(int32_t pin) {
    int32_t level = bqh_pin_read(pin);
    if (level < 0) return -1;
    return bqh_pin_write(pin, !level);
}

int32_t bqh_pin_named(const char *name) {
    if (!name || !name[0]) return -1;
    if (name[0] == 'G' && name[1] == 'P') return atoi(name + 2);
    if (name[0] == 'P' && name[1] >= 'A' && name[1] <= 'L') {
        return (name[1] - 'A') * 16 + atoi(name + 2);
    }
    return atoi(name);
}

void bqh_wait_ms(int32_t ms) {
    if (ms <= 0) return;
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

void bqh_wait_us(int32_t us) {
    if (us <= 0) return;
    struct timespec ts;
    ts.tv_sec = us / 1000000;
    ts.tv_nsec = (long)(us % 1000000) * 1000L;
    nanosleep(&ts, NULL);
}

uint32_t bqh_millis(void) {
    struct timespec now;
    mark_start();
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((now.tv_sec - started.tv_sec) * 1000u +
                      (now.tv_nsec - started.tv_nsec) / 1000000u);
}

uint32_t bqh_micros(void) {
    struct timespec now;
    mark_start();
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((now.tv_sec - started.tv_sec) * 1000000u +
                      (now.tv_nsec - started.tv_nsec) / 1000u);
}

int32_t bqh_serial_begin(int32_t baud) {
    if (baud <= 0) return -1;
    serial_open = 1;
    return 0;
}

void bqh_serial_write(int32_t byte) {
    if (!serial_open) return;
    fputc(byte & 255, stdout);
}

int32_t bqh_serial_read(void) { return -1; }
int32_t bqh_serial_ready(void) { return 0; }

int32_t bqh_adc_begin(int32_t pin) { return pin_ok(pin) ? 0 : -1; }
int32_t bqh_adc_read(int32_t pin) { return pin_ok(pin) ? adc_value[pin] : -1; }
int32_t bqh_adc_max(void) { return 4095; }

int32_t bqh_pwm_begin(int32_t pin, int32_t hz) {
    if (!pin_ok(pin) || hz <= 0) return -1;
    return 0;
}

int32_t bqh_pwm_write(int32_t pin, int32_t permille) {
    if (!pin_ok(pin) || permille < 0 || permille > 1000) return -1;
    pwm_level[pin] = permille;
    pin_level[pin] = permille > 0 ? 1 : 0;
    return 0;
}

int32_t bqh_i2c_begin(int32_t bus, int32_t hz) {
    if (bus != 0 || hz <= 0) return -1;
    return 0;
}

int32_t bqh_i2c_probe(int32_t bus, int32_t addr) {
    if (bus != 0 || addr < 0 || addr > 127) return 0;
    return 1;
}

int32_t bqh_i2c_write_reg(int32_t bus, int32_t addr, int32_t reg, int32_t value) {
    (void)addr;
    if (bus != 0 || reg < 0 || reg >= REG_MAX) return -1;
    i2c_reg[reg] = value & 255;
    return 0;
}

int32_t bqh_i2c_read_reg(int32_t bus, int32_t addr, int32_t reg) {
    (void)addr;
    if (bus != 0 || reg < 0 || reg >= REG_MAX) return -1;
    return i2c_reg[reg];
}

int32_t bqh_spi_begin(int32_t bus, int32_t hz, int32_t mode) {
    if (bus != 0 || hz <= 0 || mode < 0 || mode > 3) return -1;
    return 0;
}

int32_t bqh_spi_transfer(int32_t bus, int32_t byte) {
    if (bus != 0) return -1;
    return byte & 255;
}

int32_t bqh_watchdog_start(int32_t ms) { return ms > 0 ? 0 : -1; }
void bqh_watchdog_feed(void) {}
void bqh_reset(void) { exit(0); }
void bqh_irq_off(void) {}
void bqh_irq_on(void) {}
void bqh_idle(void) {}

/* Host peeks stay inside a fake register file so a bad address cannot fault. */
static uint32_t fake_mem[256];

static uint32_t *slot(uint32_t addr) { return &fake_mem[(addr >> 2) & 255u]; }

void bqh_poke8(uint32_t addr, uint32_t v) { *slot(addr) = (*slot(addr) & ~0xffu) | (v & 0xffu); }
void bqh_poke16(uint32_t addr, uint32_t v) { *slot(addr) = (*slot(addr) & ~0xffffu) | (v & 0xffffu); }
void bqh_poke32(uint32_t addr, uint32_t v) { *slot(addr) = v; }
uint32_t bqh_peek8(uint32_t addr) { return *slot(addr) & 0xffu; }
uint32_t bqh_peek16(uint32_t addr) { return *slot(addr) & 0xffffu; }
uint32_t bqh_peek32(uint32_t addr) { return *slot(addr); }
void bqh_set_bits32(uint32_t addr, uint32_t mask) { *slot(addr) |= mask; }
void bqh_clear_bits32(uint32_t addr, uint32_t mask) { *slot(addr) &= ~mask; }

void bq_sys_write(const char *s, uint32_t n) {
    if (s && n) fwrite(s, 1, n, stdout);
}

void *bq_sys_alloc(uint32_t n) {
    void *p = calloc(1, n ? n : 1);
    if (!p) exit(101);
    return p;
}

void bq_sys_halt(int32_t code) { exit(code); }
