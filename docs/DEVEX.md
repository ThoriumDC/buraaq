# Buraaq Developer Experience

One executable — **`buraaq`** — handles the entire workflow. No CMake, no separate package manager, no linker flag archaeology.

## Quick start

```bash
buraaq new myapp
cd myapp
buraaq run
buraaq test
```

## Project layout (convention over configuration)

```
myapp/
  buraaq.pkg          # package manifest (only config file needed)
  buraaq.lock         # reproducible dependency lock
  src/
    main.bq           # entry module (default name: main)
  tests/
    smoke.bq          # built-in test blocks
  benches/
  target/
    debug/            # build outputs
    release/
    doc/              # generated HTML docs
    .buraaq/cache/    # registry + offline cache
```

No `Buraaq.toml` unless you outgrow defaults — **`buraaq.pkg`** is the single manifest.

## Commands

The installed compiler (`dist/buraaq`) is self-hosted:

| Command | Description |
|---------|-------------|
| `buraaq` / `repl` / `shell` | Interactive shell (clang per line) |
| `buraaq -e SNIPPET` | Compile and run a one-liner |
| `buraaq script FILE.bq` | Compile and run a file |
| `buraaq new NAME [--cli]` | Scaffold a CLI project |
| `buraaq run [FILE.bq]` | Build + execute |
| `buraaq build [FILE.bq [OUT]]` | Compile to a native binary |
| `buraaq test [FILE.bq]` | Run selftest or a file |
| `buraaq doctor` | Clang, runtime, scripting line |
| `buraaq --version` | `buraaq 1.0.0 self-hosted` |
| `buraaq -C DIR <cmd>` | Run the command in that directory |
| `buraaq fmt FILE.bq` | Format a file |
| `buraaq lsp` / `lsp-server` | Language server on stdio |
| `buraaq pack` / `launch` / `ship` / `dock` | Hashed `.bur`; live dock on `:7422` |
| `buraaq fetch` / `add` / `index` | In-tree `packages/index.json` or `BURAAQ_REGISTRY` |
| `buraaq chips` / `--chip NAME` | Host emulator for a named pack. `flash` does not program a board |

Legacy single-file mode still works: `buraaq build app.bq`.

## Testing

```buraaq
test "addition works" {
    expect 2 + 3 == 5
}
```

Place tests in `tests/` or inline in `src/`. The runner evaluates `expect` for constant expressions (v1); function calls coming in v0.8.

## Benchmarks

```buraaq
bench "hash map insertion" {
    # body — timed execution in v0.8
}
```

## Dependencies

```toml
# buraaq.pkg
[dependencies]
postgres = "^0.1"
vendor = { path = "../lib" }
gitlib = { git = "https://github.com/org/lib.bq.git", rev = "abc123" }
```

`buraaq add NAME` reads in-tree `packages/index.json` first, then `BURAAQ_REGISTRY` (default URL is not a live host). Cache is `.buraaq/cache/`. Hosted `packages.buraaq.dev` is next.

## Build system

Automatic:

- Source discovery under `src/`
- Module graph from `use` statements
- Incremental rebuild via content hashes (`target/.buraaq/build.json`)
- Native runtime linking (no manual `-lpthread`)
- Target triple detection

## Formatting

One official style — no `.editorconfig` wars:

- 4-space indent
- LF endings
- Trim trailing whitespace

```bash
buraaq fmt src/main.bq
```

## Documentation

```bash
buraaq doc
open target/doc/index.html
```

Searchable HTML generated from `pub` items in each module.

## vs C/C++ toolchain fragmentation

| Task | C/C++ typical | Buraaq |
|------|---------------|--------|
| New project | CMake + vcpkg/conan | `buraaq new` |
| Dependencies | Multiple tools | `buraaq add` |
| Build | cmake + ninja + flags | `buraaq build` |
| Test | gtest + cmake | `buraaq test` |
| Format | clang-format debates | `buraaq fmt` |
| Docs | Doxygen + setup | `buraaq doc` |

## See also

- [MODULE_SYSTEM.md](./MODULE_SYSTEM.md)
- [COMPILER_ARCHITECTURE.md](./COMPILER_ARCHITECTURE.md)
