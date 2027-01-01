/* Buraaq chip HAL: public C API shared by every chip.
 *
 * Every chip links every symbol below. Calls a chip cannot do return -1.
 * Functions that start or configure something return 0 on success.
 *
 * Set by the build from the chip descriptor:
 *   BQH_NAME       chip name as a bare token
 *   BQH_CLOCK_HZ   core clock bqh_init() aims for
 *   BQH_LED_PIN, BQH_UART_TX, BQH_UART_RX   pin numbers
 */
#ifndef BQH_H
#define BQH_H

#include <stddef.h>
#include <stdint.h>

enum {
    BQH_INPUT = 0,
    BQH_OUTPUT = 1,
    BQH_INPUT_PULLUP = 2,
    BQH_INPUT_PULLDOWN = 3,
    BQH_OPEN_DRAIN = 4,
    BQH_ANALOG = 5
};

void bqh_init(void);
int32_t bqh_led_pin(void);
uint32_t bqh_clock_hz(void);
const char *bqh_chip_name(void);

int32_t bqh_pin_mode(int32_t pin, int32_t mode);
int32_t bqh_pin_write(int32_t pin, int32_t level);
int32_t bqh_pin_read(int32_t pin);
int32_t bqh_pin_toggle(int32_t pin);
int32_t bqh_pin_named(const char *name);

void bqh_wait_ms(int32_t ms);
void bqh_wait_us(int32_t us);
uint32_t bqh_millis(void);
uint32_t bqh_micros(void);

int32_t bqh_serial_begin(int32_t baud);
void bqh_serial_write(int32_t byte);
int32_t bqh_serial_read(void);
int32_t bqh_serial_ready(void);

int32_t bqh_adc_begin(int32_t pin);
int32_t bqh_adc_read(int32_t pin);
int32_t bqh_adc_max(void);

int32_t bqh_pwm_begin(int32_t pin, int32_t hz);
int32_t bqh_pwm_write(int32_t pin, int32_t permille);

int32_t bqh_i2c_begin(int32_t bus, int32_t hz);
int32_t bqh_i2c_probe(int32_t bus, int32_t addr);
int32_t bqh_i2c_write_reg(int32_t bus, int32_t addr, int32_t reg, int32_t value);
int32_t bqh_i2c_read_reg(int32_t bus, int32_t addr, int32_t reg);

int32_t bqh_spi_begin(int32_t bus, int32_t hz, int32_t mode);
int32_t bqh_spi_transfer(int32_t bus, int32_t byte);

int32_t bqh_watchdog_start(int32_t ms);
void bqh_watchdog_feed(void);
void bqh_reset(void);
void bqh_irq_off(void);
void bqh_irq_on(void);
void bqh_idle(void);

void bqh_poke8(uint32_t addr, uint32_t v);
void bqh_poke16(uint32_t addr, uint32_t v);
void bqh_poke32(uint32_t addr, uint32_t v);
uint32_t bqh_peek8(uint32_t addr);
uint32_t bqh_peek16(uint32_t addr);
uint32_t bqh_peek32(uint32_t addr);
void bqh_set_bits32(uint32_t addr, uint32_t mask);
void bqh_clear_bits32(uint32_t addr, uint32_t mask);

/* Hooks for the portable runtime. */
void bq_sys_write(const char *s, uint32_t n);
void *bq_sys_alloc(uint32_t n);
_Noreturn void bq_sys_halt(int32_t code);

#endif
