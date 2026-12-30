# held

**Who is holding this file?** Drop a file on the window and it lists the processes that have it
open — the same Restart Manager API Windows uses when it says *"close these programs to continue"*.

```
held.exe                 the window
held.exe --cli <path>    the same answer, printed
held.exe --selftest      the portable core tests
```

## Build

```
cl /nologo /W4 /O2 /utf-8 /Fe:held.exe held.c core.c selftest.c ^
   user32.lib gdi32.lib comdlg32.lib shell32.lib rstrtmgr.lib /link /SUBSYSTEM:WINDOWS
```

The portable core builds anywhere:

```
cc -std=c99 -O2 -o test_core test_core.c core.c selftest.c && ./test_core
```

## What's in it

| file | what |
| ---- | ---- |
| `held.c` | the Win32 window, the drag-and-drop, the Restart Manager scan, the CLI modes |
| `core.c` / `core.h` | the text formatting — plain C, no Windows headers |
| `selftest.c` | the core tests, shared by `--selftest` and the portable `test_core` |

## Why it should not crash

- every API result is checked (`RmStartSession`, `RmRegisterResources`, `RmGetList`, `OpenProcess`…)
- every buffer has an explicit size and is `n`-terminated; `WideCharToMultiByte` is bounded
- the scan runs on a worker thread and posts the result back — the window never blocks on it
- the scan itself sits inside `__try/__except` (MSVC), so a failure inside the API cannot take the app down
- no pointer outlives its scope: the worker hands its heap block to the window, which frees it
- `--selftest` runs the formatter tests without touching the API

## License

MIT
