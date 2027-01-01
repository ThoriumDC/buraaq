# Chip packs

Buraaq can compile a program against a named microcontroller pack. The packs cover these families:

- RP2040, RP2350
- STM32F030, STM32F103, STM32F401, STM32F411, STM32F407, STM32G071, STM32L476, STM32H743
- nRF51822, nRF52832, nRF52840
- SAMD21G18, SAMD51J19
- ESP32-C3, ESP32-C6
- GD32VF103, CH32V003, FE310
- ATmega328P, ATmega2560, ATmega32U4

Xtensa parts (ESP32, ESP32-S2, ESP32-S3) are outside this set.

## What runs today

`buraaq chips` prints the names above.

`buraaq build FILE.bq --chip rp2040` compiles the program and links the host emulator in `stdlib/chips/hal/host.c`. The emulator keeps pin levels, PWM, I2C registers and SPI bytes in memory, and it sends serial bytes to stdout. Use it to check a program on this machine.

That host run is not a board image. `buraaq flash` does not program a device. A real image still needs the vendor compiler and flasher for that chip (`arm-none-eabi-gcc`, `riscv` toolchains, or `avr-gcc`). Those cross builds are listed here so the pack names stay stable; they are not produced by the host emulator.

The shared C API is `stdlib/chips/hal/bqh.h`. `stdlib/chips/hal/common.c` is the portable half for a real chip build: pin names, bounded waits, and software I2C/SPI. Chip-specific register code is still the part that turns a pack from "builds on the host emulator" into "runs on the board".

## Program surface

```bq
use std.chip.{start, led, mode, write}

fn main() {
    start()
    pin = led()
    mode(pin, 1)
    write(pin, 1)
}
```

`examples/chips/blink.bq` is the host check for that path.

## Status by family

| Family | Host emulator | Board image |
| --- | --- | --- |
| RP2040, RP2350 | yes | needs the Arm toolchain and a flash tool |
| STM32 | yes | needs `arm-none-eabi-gcc` and a flash tool |
| nRF52, nRF51 | yes | needs the Arm toolchain and a flash tool |
| SAMD21, SAMD51 | yes | needs the Arm toolchain and a flash tool |
| ESP32-C3, ESP32-C6 | yes | needs the RISC-V toolchain and a flash tool |
| GD32VF103, CH32V003, FE310 | yes | needs the RISC-V toolchain and a flash tool |
| ATmega | yes | needs `avr-gcc` and a flash tool |
