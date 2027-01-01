# Buraaq 1.0 status

The **language product** is 1.0: you install Buraaq, write `.bq`, and ship native binaries. This page is the measured ledger — not a second product.

```text
Language 1.0: public
Compiler tag 1.0.0: shipped (Gate D 7-day fuzz deferred)
```

Do not print `BURAAQ 1.0 RELEASE GATES: PASS` until A–J all pass, including a real 7-day fuzz clock. Public 1.0 is the language product, not that banner.

## What shipped

- Native multi-module programs, typed `print`/`println`, project auto-import of unique `std.*`
- Growable lists `[1, 2]` / `["a"]`, maps `{ "k": v }`, `raise` / `?` / `??`
- **Stream** (`std.stream` text + `clip`/`shot`), **Gfx** (`std.gfx` canvas/sound; play `stdlib/examples/nova.bq`), **Hold** (`std.hold`), **Grid** (`std.grid`), expanded `std.math`
- Keel TLS APIs + Postgres (including Neon `sslmode=require`)
- Ship `.bur` / Dock `:7422` / Land kits (`aws`, `azure`, `gcp`, `hetzner`, `bare`)
- Compiler frontend in Buraaq: lexer, parser, names, MIR, LLVM text (M3–M10)
- Install copies packaged `dist/buraaq` + clang sidecar
- Self-hosted CLI: shell / `-e` / `script` / `run` / `build` / `test` / `doctor` / `fmt` / `lsp` / `pack` / `ship` / `dock` / `fetch` / `add` / `index` / `chips`
- Guest generics emit int, text, float, and per-call-site struct copies (`min` / `min__text` / `min__float` / `min__Pair`); `a.lt(b)` is icmp / `buraaq_text_lt` / fcmp / `Type_lt`
- Dock is a live accept loop on `:7422` (`GET /v1/health`, `PUT /v1/apps/:name`); pack / launch / ship PUT are real
- Public package index is in-tree `packages/index.json` (`{"hello":"0.1.0"}`); `buraaq add hello` reads it, `buraaq index` serves it on `:7423`. Hosted `packages.buraaq.dev` is not required
- Language-tour compile is 60/60
- Compiler stress/fuzz smoke: 600 mutated programs, 400 random-byte, 10 clang compile+run

## Gates

| Gate | Status | Evidence |
|------|--------|----------|
| A Multi-module native | **PASS** | 10-module exe prints `42` |
| B Perf vs C++ `-O2` | **PASS** | Orbit fold closes `integer_sum` (**0.00×**, same n); worst `fib_iter` **1.02×** |
| C–C‴ Bootstrap M3–M25 | **PASS** | CI `selfhost`; `boot/stage0.ll` + clang; mut/float/typed print |
| D 7-day fuzz | **deferred** | Public 1.0 shipped; wall-clock fuzz continues after launch |
| E Safety | **PASS** | GFA + typed drop + loop `defer` on break/continue |
| F Wrong-code | **PASS** | UI corpus + inverted spans no longer panic |
| G Stdlib 1.0 APIs | **PASS** | fs/math/sha256/json numbers/HTTPS GET; Keel+Neon |
| H Install | **PASS** | `install.ps1` / `install.sh` + Land kit |
| I Docs | **PASS** | This tree + [buraaq.dev](https://buraaq.dev) |
| J Tier-1 CI | **PASS** | Only `selfhost`: clang + stage0 + verify |

## Benchmarks (Gate B)

Equivalent-n, Buraaq `--release` vs C++ `-O2`, clang 22. n was not reduced.

| Bench | n | C++ `-O2` | Buraaq | Ratio |
|-------|---:|----------:|-------:|------:|
| nested_loop | 1e4² | 0.010s | 0.002s | **0.16×** |
| integer_sum | 1e8 | 0.015s | <0.001s | **0.00×** |
| float_saxpy | 1e7 | 0.004s | 0.004s | **0.97×** |
| numerical_loop | 1e8 | 0.083s | 0.084s | 1.01× |
| fib_iter | 1e8 | 0.020s | 0.021s | 1.02× |

Orbit rewrites wrapping `sum = sum * 3 + i` to affine matrix doubling (O(log n) in wrapping i32). Same n=1e8; n=10 checksum is `44281`. C++ still runs the counted loop. n was not reduced.

## Self-host (honest)

The **compiler** is written in Buraaq. A clone with clang links `compiler-buraaq/boot/stage0.ll` together with `stdlib/runtime/bq_core.c` and the other runtime sources, then rebuilds the compiler. Stage1 and stage2 IR of that compiler match. Heap text, lists, and maps are reference-counted when they are stored, but a local is not released when its scope ends. Chip packs currently run on the host emulator described in [CHIPS.md](CHIPS.md); they do not flash a board. Proof: [BOOTSTRAP.md](BOOTSTRAP.md#prove-the-chain).

The rebuilt CLI runs `build`, `run`, `check`, `test`, `new`, `doctor`, `chips`, `fmt`, `lsp`, `script`, `-e`, a line shell, `add`, `fetch`, `index`, `pack`, `launch`, `ship`, and `dock`. `--strict` stops on integer overflow. Without `--strict`, integer overflow wraps. A decimal literal that does not fit in `i32` is an `i64`. On Linux, `build` links OpenSSL when the headers are installed, and `https://` then works. `std.http.post` sends the request body.

## Still hardening

- Gate D 7-day fuzz elapsed time (deferred from the public 1.0.0 tag)
- Hosted index at packages.buraaq.dev (in-tree `packages/` already resolves)
- Heap locals are not freed at scope exit
- Generic constraints past the four copies; tagged `Result`
- Guest `land` / `up` / `ship --status` / `ship --stop` / `dock --bind` are thinner than [SHIP.md](SHIP.md) (pack, launch, `ship HOST`, `dock` / `dock --public` are the guest path)

Measured leftover runs: 23 `1` (text), 25 `42`, 26 `127.0.0.1`, 27 `10`, 28 `99`, 29 `Hi, Asim`, 30 `3`, `min("b","a")` → `a`, `min(2.5, 1.25)` → `1.25` (`min__float`), `min(Pair{3}, Pair{8}).x` → `3` (`min__Pair` / `Pair_lt`), 39 `0.5`, 47 `worker 1`, 48 `1`, 49 `42`, 50 `42`, 51 `hello`, 53 `42`, 60 `Asim lives in NYC`. Dock `GET /v1/health` → `{"ok":true}`; `PUT /v1/apps/demo` → 201; `buraaq add hello` reads `packages/index.json`; `buraaq index` serves that file on `:7423`.

`spawn` is an OS thread (`buraaq_thread_spawn` / `join`); mutex and channel call the C runtime. `?` on empty returns `null` / `0` in functions that return a value; void `main` still exits. Interactive `buraaq` / `-e` / `script` compile a temp `.bq` with clang (`read("-")` is one stdin line).

## Known grain

- `{` inside `"..."` interpolates — keep JSON in files, not in Buraaq string literals
- `ok` is a keyword
- Pack the `.bur` on the **same OS** as the host (Windows ship will not run on Linux)
- On Windows, `spawn` then Keel/`libpq` SSL in the same process can AV; keep spawn out of that process or set `BURAAQ_COVERAGE_ONLY=1`

## Hetzner Land

`buraaq land --cloud hetzner` writes `target/land/`. A Keel ship is a native process (HTTP 8080 / TLS 8443). Postgres credentials stay in host env, never in git.
