# Chip HAL

`hal/bqh.h` is the C API every pack implements.

`hal/host.c` is the host emulator used by `buraaq build --chip NAME`.

`hal/common.c` is the portable half for a real chip build. It expects the chip file to supply pin, clock and serial functions, and it uses memory-mapped registers. Do not link `common.c` into a host emulator build.
