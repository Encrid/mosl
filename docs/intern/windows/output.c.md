# src/windows/output.c

On Windows, this file gives `os_output_write` for a console and for each other handle.
Each function keeps the contract of `docs/extern/os.h.md`, *The output*.

## The write

`GetStdHandle` gives the handle of the standard output. With no handle, the call gives -1.
`GetConsoleMode` tells if the handle is a console:

- A console gets the bytes in UTF-16. `MultiByteToWideChar` turns the `len` bytes, and `WriteConsoleW` writes the characters until each one is out. When it passes, it writes at least 1 character.
- Each other handle gets the bytes with no change, through `os_write_all` of `src/windows/write_all.c`.

No bytes give 0 with no call. A size of 0 for other bytes, or a second call that fails, gives -1.
A character of UTF-8 that one call cuts in 2 becomes 2 characters of replacement in a console. So a caller writes whole characters in each call.

## Functions

| Function | Result |
| --- | --- |
| `write_console(console, bytes, len)` | Turns the bytes from UTF-8 into UTF-16, and writes them with `WriteConsoleW` until each one is out. Gives 0, or -1 if the memory, the turn or a write fails. |
| `os_output_write(bytes, len)` | Writes the bytes into the console or into the handle, as *The write* tells. Gives 0, or -1. |
