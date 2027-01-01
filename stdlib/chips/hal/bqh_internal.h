/* Shared by the HAL sources only; nothing here is API. */
#ifndef BQH_INTERNAL_H
#define BQH_INTERNAL_H

#include "bqh.h"

#define R8(a) (*(volatile uint8_t *)(uintptr_t)(a))
#define R16(a) (*(volatile uint16_t *)(uintptr_t)(a))
#define R32(a) (*(volatile uint32_t *)(uintptr_t)(a))

#define WEAK __attribute__((weak))
#define BIT(n) ((uint32_t)1 << (n))

/* A clock or peripheral that never reports ready must not hang the boot, so
 * every hardware wait is bounded. Yields 1 if `cond` came true. */
#define WAIT_FOR(cond)                                        \
    ({                                                        \
        uint32_t spins_ = 200000;                             \
        while (!(cond) && --spins_) {                         \
        }                                                     \
        spins_ != 0;                                          \
    })

/* Actual core clock in Hz: differs from BQH_CLOCK_HZ if the PLL did not lock. */
extern uint32_t bqh_hz;

/* Map a name such as "PA5" (port 0, bit 5) or "GP25" to a pin number. */
int32_t bqh_name_port(int32_t port, int32_t bit);
int32_t bqh_name_gpio(int32_t n);
int32_t bqh_name_board(char kind, int32_t n);

/* systick.c, Cortex-M chips only. */
void bqh_systick_start(uint32_t hz);

static inline void bqh_cpu_irq_off(void) {
#if defined(__arm__)
    __asm__ volatile("cpsid i" ::: "memory");
#elif defined(__riscv)
    __asm__ volatile("csrc mstatus, 8" ::: "memory");
#elif defined(__AVR__)
    __asm__ volatile("cli" ::: "memory");
#endif
}

static inline void bqh_cpu_irq_on(void) {
#if defined(__arm__)
    __asm__ volatile("cpsie i" ::: "memory");
#elif defined(__riscv)
    __asm__ volatile("csrs mstatus, 8" ::: "memory");
#elif defined(__AVR__)
    __asm__ volatile("sei" ::: "memory");
#endif
}

#endif
