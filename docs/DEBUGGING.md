# Debugging Buraaq programs

## Today

`buraaq build` produces a native executable via clang. Debug builds use `-O0`.

- **Windows:** use LLDB or Visual Studio on the executable `buraaq build` wrote.
- **Linux:** GDB / LLDB on the linked ELF.
- The rebuilt CLI has no `buraaq debug` command.

Source locations in **compiler diagnostics** (not the native debugger) are the supported 1.0-quality path: multi-span errors, LSP hover, go-to-definition.

## Pretty-printers

The files below can be loaded by hand after a normal `buraaq build`. The rebuilt CLI does not pass `-g` for you:

- `stdlib/debug/lldb_buraaq.py` — `text` (`i8*`), `Option` / `Result` tag+payload
- `stdlib/debug/gdb_buraaq.py` — same summaries for GDB

```text
lldb out.exe
(lldb) command script import stdlib/debug/lldb_buraaq.py
```

## Runtime errors

Unhandled failures should print a message. Stack symbolization is **not** complete; treat traces as best-effort.
