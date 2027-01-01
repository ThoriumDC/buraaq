/* Chip-independent half of the HAL: memory access, pin names, the runtime
 * hooks, std.led, and software I2C/SPI on top of the pin functions.
 *
 * Weak functions are defaults. A chip file overrides them with hardware
 * versions by defining the same symbol. */
#include "bqh_internal.h"

#define STR2(x) #x
#define STR(x) STR2(x)

uint32_t bqh_hz = BQH_CLOCK_HZ;

const char *bqh_chip_name(void) { return STR(BQH_NAME); }
uint32_t bqh_clock_hz(void) { return bqh_hz; }
int32_t bqh_led_pin(void) { return BQH_LED_PIN; }

void bqh_irq_off(void) { bqh_cpu_irq_off(); }
void bqh_irq_on(void) { bqh_cpu_irq_on(); }

WEAK void bqh_idle(void) {
#if defined(__arm__) || defined(__riscv)
    __asm__ volatile("wfi");
#endif
}

WEAK void bqh_reset(void) {
#if defined(__arm__)
    __asm__ volatile("dsb");
    R32(0xE000ED0C) = 0x05FA0004;
    __asm__ volatile("dsb");
#endif
    for (;;) {
    }
}

void bqh_poke8(uint32_t addr, uint32_t v) { R8(addr) = (uint8_t)v; }
void bqh_poke16(uint32_t addr, uint32_t v) { R16(addr) = (uint16_t)v; }
void bqh_poke32(uint32_t addr, uint32_t v) { R32(addr) = v; }
uint32_t bqh_peek8(uint32_t addr) { return R8(addr); }
uint32_t bqh_peek16(uint32_t addr) { return R16(addr); }
uint32_t bqh_peek32(uint32_t addr) { return R32(addr); }
void bqh_set_bits32(uint32_t addr, uint32_t mask) { R32(addr) |= mask; }
void bqh_clear_bits32(uint32_t addr, uint32_t mask) { R32(addr) &= ~mask; }

/* ---- pin names ---------------------------------------------------------- */

WEAK int32_t bqh_name_port(int32_t port, int32_t bit) {
    (void)port;
    (void)bit;
    return -1;
}

WEAK int32_t bqh_name_gpio(int32_t n) {
    (void)n;
    return -1;
}

WEAK int32_t bqh_name_board(char kind, int32_t n) {
    (void)kind;
    (void)n;
    return -1;
}

static char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }

/* Decimal number that must run to the end of the string or to `stop`. */
static int32_t number(const char **p, char stop) {
    const char *s = *p;
    int32_t n = 0;
    if (*s < '0' || *s > '9') {
        return -1;
    }
    while (*s >= '0' && *s <= '9') {
        n = n * 10 + (*s++ - '0');
        if (n > 255) {
            return -1;
        }
    }
    if (*s != stop) {
        return -1;
    }
    *p = s;
    return n;
}

int32_t bqh_pin_named(const char *name) {
    if (!name) {
        return -1;
    }
    const char *s = name;
    char a = upper(s[0]);
    char b = a ? upper(s[1]) : 0;
    if (a == 'L' && b == 'E' && upper(s[2]) == 'D' && !s[3]) {
        return bqh_led_pin();
    }
    if (a == 'G' && b == 'P') {
        s += 2;
        if (upper(s[0]) == 'I' && upper(s[1]) == 'O') {
            s += 2;
        }
        int32_t n = number(&s, 0);
        return n < 0 ? -1 : bqh_name_gpio(n);
    }
    if (a == 'I' && b == 'O') {
        s += 2;
        int32_t n = number(&s, 0);
        return n < 0 ? -1 : bqh_name_gpio(n);
    }
    if (a == 'P' && b >= '0' && b <= '9') {
        s += 1;
        int32_t port = number(&s, '.');
        if (port < 0) {
            return -1;
        }
        s += 1;
        int32_t bit = number(&s, 0);
        return bit < 0 || bit > 31 ? -1 : bqh_name_gpio(port * 32 + bit);
    }
    if (a == 'P' && b >= 'A' && b <= 'L') {
        s += 2;
        int32_t bit = number(&s, 0);
        return bit < 0 ? -1 : bqh_name_port(b - 'A', bit);
    }
    if (a == 'D' || a == 'A') {
        s += 1;
        int32_t n = number(&s, 0);
        return n < 0 ? -1 : bqh_name_board(a, n);
    }
    return -1;
}

WEAK int32_t bqh_pin_toggle(int32_t pin) {
    int32_t level = bqh_pin_read(pin);
    return level < 0 ? -1 : bqh_pin_write(pin, !level);
}

/* ---- std.led ------------------------------------------------------------ */

#ifdef BQH_LED_ACTIVE_LOW
#define LED_ON 0
#else
#define LED_ON 1
#endif

static uint8_t led_ready;
static uint8_t led_lit;

static void led_set(uint8_t lit) {
    if (!led_ready) {
        led_ready = 1;
        bqh_pin_mode(BQH_LED_PIN, BQH_OUTPUT);
#ifdef BQH_LED_SINK_PIN
        bqh_pin_mode(BQH_LED_SINK_PIN, BQH_OUTPUT);
        bqh_pin_write(BQH_LED_SINK_PIN, 0);
#endif
    }
    led_lit = lit;
    bqh_pin_write(BQH_LED_PIN, lit ? LED_ON : !LED_ON);
}

void buraaq_led_on(void) { led_set(1); }
void buraaq_led_off(void) { led_set(0); }
void buraaq_led_toggle(void) { led_set(!led_lit); }
void buraaq_led_wait_ms(int32_t ms) { bqh_wait_ms(ms); }

/* ---- runtime hooks ------------------------------------------------------ */

void bq_sys_write(const char *s, uint32_t n) {
    while (n--) {
#ifdef BQH_SERIAL_CRLF
        if (*s == '\n') {
            bqh_serial_write('\r');
        }
#endif
        bqh_serial_write((uint8_t)*s++);
    }
}

extern char __heap_start[];
extern char __heap_end[];

static uintptr_t heap_next;

/* The heap is the RAM between .bss and the reserved stack. Nothing is ever
 * returned to it, and start-up code does not clear it, so clear on the way out. */
void *bq_sys_alloc(uint32_t n) {
    if (!heap_next) {
        heap_next = (uintptr_t)__heap_start;
    }
    uintptr_t at = (heap_next + 7) & ~(uintptr_t)7;
    uintptr_t end = (uintptr_t)__heap_end;
    if (at > end || n > end - at) {
        return NULL;
    }
    heap_next = at + (uintptr_t)n;
    uint8_t *p = (uint8_t *)at;
    for (uintptr_t i = 0; i < (uintptr_t)n; i++) {
        p[i] = 0;
    }
    return p;
}

#ifdef BQ_SEMIHOST
static void semihost_exit(int32_t code) {
#if defined(__arm__) || defined(__riscv)
    /* SYS_EXIT_EXTENDED with ADP_Stopped_ApplicationExit. */
    uint32_t block[2] = {0x20026, (uint32_t)code};
#if defined(__arm__)
    register uint32_t r0 __asm__("r0") = 0x20;
    register uint32_t *r1 __asm__("r1") = block;
    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
#else
    register uint32_t a0 __asm__("a0") = 0x20;
    register uint32_t *a1 __asm__("a1") = block;
    __asm__ volatile(".balign 16\n"
                     ".option push\n.option norvc\n"
                     "slli x0, x0, 0x1f\nebreak\nsrai x0, x0, 7\n"
                     ".option pop"
                     : "+r"(a0)
                     : "r"(a1)
                     : "memory");
#endif
#else
    (void)code;
#endif
}
#endif

_Noreturn void bq_sys_halt(int32_t code) {
#ifdef BQ_SEMIHOST
    semihost_exit(code);
#else
    (void)code;
#endif
    for (;;) {
        bqh_idle();
    }
}

/* ---- defaults for peripherals a chip does not have ---------------------- */

WEAK int32_t bqh_adc_begin(int32_t pin) {
    (void)pin;
    return -1;
}
WEAK int32_t bqh_adc_read(int32_t pin) {
    (void)pin;
    return -1;
}
WEAK int32_t bqh_adc_max(void) { return -1; }
WEAK int32_t bqh_pwm_begin(int32_t pin, int32_t hz) {
    (void)pin;
    (void)hz;
    return -1;
}
WEAK int32_t bqh_pwm_write(int32_t pin, int32_t permille) {
    (void)pin;
    (void)permille;
    return -1;
}
WEAK int32_t bqh_watchdog_start(int32_t ms) {
    (void)ms;
    return -1;
}
WEAK void bqh_watchdog_feed(void) {}

/* ---- I2C controller in software ----------------------------------------- */

/* Open-drain pins BQH_I2C_SDA / BQH_I2C_SCL as bus 0. Supports clock
 * stretching. The bus needs pull-up resistors: begin() reports -1 when a line
 * stays low, which is what missing pull-ups or a shorted bus look like. */
#if defined(BQH_I2C_SDA) && defined(BQH_I2C_SCL)

#define STRETCH_US 2000

static uint16_t i2c_half_us;

static void i2c_delay(void) { bqh_wait_us(i2c_half_us); }

static void sda(int32_t level) { bqh_pin_write(BQH_I2C_SDA, level); }

static void scl_low(void) { bqh_pin_write(BQH_I2C_SCL, 0); }

static int32_t scl_high(void) {
    bqh_pin_write(BQH_I2C_SCL, 1);
    for (int32_t left = STRETCH_US; bqh_pin_read(BQH_I2C_SCL) != 1; left--) {
        if (!left) {
            return 0;
        }
        bqh_wait_us(1);
    }
    return 1;
}

static int32_t i2c_start(void) {
    sda(1);
    i2c_delay();
    if (!scl_high()) {
        return 0;
    }
    i2c_delay();
    sda(0);
    i2c_delay();
    scl_low();
    return 1;
}

static void i2c_stop(void) {
    sda(0);
    i2c_delay();
    scl_high();
    i2c_delay();
    sda(1);
    i2c_delay();
}

/* Clock one bit: drive `level` (1 releases the line) and return what was read. */
static int32_t i2c_bit(int32_t level) {
    sda(level);
    i2c_delay();
    int32_t ok = scl_high();
    i2c_delay();
    int32_t seen = ok ? bqh_pin_read(BQH_I2C_SDA) : 1;
    scl_low();
    return seen;
}

static int32_t i2c_send(uint8_t byte) {
    for (int32_t i = 0; i < 8; i++) {
        i2c_bit(byte >> 7);
        byte = (uint8_t)(byte << 1);
    }
    return i2c_bit(1) == 0;
}

static uint8_t i2c_recv_last(void) {
    uint8_t byte = 0;
    for (int32_t i = 0; i < 8; i++) {
        byte = (uint8_t)((byte << 1) | i2c_bit(1));
    }
    i2c_bit(1);
    return byte;
}

WEAK int32_t bqh_i2c_begin(int32_t bus, int32_t hz) {
    if (bus != 0 || hz <= 0) {
        return -1;
    }
    int32_t half = 500000 / hz;
    i2c_half_us = (uint16_t)(half < 1 ? 1 : half > 1000 ? 1000 : half);
    bqh_pin_mode(BQH_I2C_SDA, BQH_OPEN_DRAIN);
    bqh_pin_mode(BQH_I2C_SCL, BQH_OPEN_DRAIN);
    sda(1);
    /* A device interrupted mid-byte may hold SDA low: clock it free. */
    for (int32_t i = 0; i < 9; i++) {
        if (!scl_high()) {
            break;
        }
        i2c_delay();
        if (bqh_pin_read(BQH_I2C_SDA) == 1) {
            break;
        }
        scl_low();
        i2c_delay();
    }
    int32_t idle = bqh_pin_read(BQH_I2C_SDA) == 1 && bqh_pin_read(BQH_I2C_SCL) == 1;
    i2c_stop();
    if (!idle) {
        i2c_half_us = 0;
        return -1;
    }
    return 0;
}

static int32_t i2c_open(int32_t bus, int32_t addr) {
    if (bus != 0 || !i2c_half_us || addr < 0 || addr > 127) {
        return 0;
    }
    return i2c_start();
}

WEAK int32_t bqh_i2c_probe(int32_t bus, int32_t addr) {
    if (!i2c_open(bus, addr)) {
        return 0;
    }
    int32_t ack = i2c_send((uint8_t)(addr << 1));
    i2c_stop();
    return ack;
}

WEAK int32_t bqh_i2c_write_reg(int32_t bus, int32_t addr, int32_t reg, int32_t value) {
    if (!i2c_open(bus, addr)) {
        return -1;
    }
    int32_t ok = i2c_send((uint8_t)(addr << 1)) && i2c_send((uint8_t)reg) &&
                 i2c_send((uint8_t)value);
    i2c_stop();
    return ok ? 0 : -1;
}

WEAK int32_t bqh_i2c_read_reg(int32_t bus, int32_t addr, int32_t reg) {
    if (!i2c_open(bus, addr)) {
        return -1;
    }
    int32_t value = -1;
    if (i2c_send((uint8_t)(addr << 1)) && i2c_send((uint8_t)reg) && i2c_start() &&
        i2c_send((uint8_t)((addr << 1) | 1))) {
        value = i2c_recv_last();
    }
    i2c_stop();
    return value;
}

#else

WEAK int32_t bqh_i2c_begin(int32_t bus, int32_t hz) {
    (void)bus;
    (void)hz;
    return -1;
}
WEAK int32_t bqh_i2c_probe(int32_t bus, int32_t addr) {
    (void)bus;
    (void)addr;
    return 0;
}
WEAK int32_t bqh_i2c_write_reg(int32_t bus, int32_t addr, int32_t reg, int32_t value) {
    (void)bus;
    (void)addr;
    (void)reg;
    (void)value;
    return -1;
}
WEAK int32_t bqh_i2c_read_reg(int32_t bus, int32_t addr, int32_t reg) {
    (void)bus;
    (void)addr;
    (void)reg;
    return -1;
}

#endif

/* ---- SPI controller in software ----------------------------------------- */

/* Used by chips without a hardware driver here. 8-bit, MSB first, chip select
 * is an ordinary pin owned by the caller. */
#if defined(BQH_SPI_SCK) && defined(BQH_SPI_MOSI) && defined(BQH_SPI_MISO)

static int8_t spi_mode = -1;
static uint16_t spi_half_us;

WEAK int32_t bqh_spi_begin(int32_t bus, int32_t hz, int32_t mode) {
    if (bus != 0 || hz <= 0 || mode < 0 || mode > 3) {
        return -1;
    }
    spi_half_us = (uint16_t)(hz >= 500000 ? 0 : 500000 / hz > 1000 ? 1000 : 500000 / hz);
    bqh_pin_mode(BQH_SPI_SCK, BQH_OUTPUT);
    bqh_pin_write(BQH_SPI_SCK, mode >> 1);
    bqh_pin_mode(BQH_SPI_MOSI, BQH_OUTPUT);
    bqh_pin_mode(BQH_SPI_MISO, BQH_INPUT);
    spi_mode = (int8_t)mode;
    return 0;
}

static void spi_delay(void) {
    if (spi_half_us) {
        bqh_wait_us(spi_half_us);
    }
}

WEAK int32_t bqh_spi_transfer(int32_t bus, int32_t byte) {
    if (bus != 0 || spi_mode < 0) {
        return -1;
    }
    int32_t idle = spi_mode >> 1;
    int32_t late = spi_mode & 1;
    uint8_t out = (uint8_t)byte;
    uint8_t in = 0;
    for (int32_t i = 0; i < 8; i++) {
        if (late) {
            bqh_pin_write(BQH_SPI_SCK, !idle);
        }
        bqh_pin_write(BQH_SPI_MOSI, out >> 7);
        out = (uint8_t)(out << 1);
        spi_delay();
        bqh_pin_write(BQH_SPI_SCK, late ? idle : !idle);
        in = (uint8_t)((in << 1) | (bqh_pin_read(BQH_SPI_MISO) & 1));
        spi_delay();
        if (!late) {
            bqh_pin_write(BQH_SPI_SCK, idle);
        }
    }
    return in;
}

#else

WEAK int32_t bqh_spi_begin(int32_t bus, int32_t hz, int32_t mode) {
    (void)bus;
    (void)hz;
    (void)mode;
    return -1;
}
WEAK int32_t bqh_spi_transfer(int32_t bus, int32_t byte) {
    (void)bus;
    (void)byte;
    return -1;
}

#endif
