# src/windows/library.c

This file gives `include/os.h` its shared libraries on Windows: it opens, looks into, pins and closes a library.
Each function keeps the contract of `docs/extern/os.h.md`, *Functions*.

## The path

`get_form` turns a path of UTF-8 into the wide form of Windows with `os_widen`. A path that is not UTF-8 fails.
A name with no `/` and no `\` is a bare name, and `get_form` keeps it as it is.
For a path, it makes the path full, since Windows looks beside a library only for a full path:

- A full path of less than `MAX_PATH` characters stays plain, as `GetFullPathNameW` gives it. The name that `GetModuleFileNameW` gives the library is then plain too.
- A longer path gets the form `\\?\` of `os_get_whole`: `docs/intern/windows/folder_open.c.md`, *The path*.

The define `MOSL_CUT_LIMIT` refuses a path of `MAX_PATH` characters or more. `docs/tests/rules.md`, *The cuts*, tells which build sets it.

## Opening

`os_lib_open` gives a bare name to `LoadLibraryW` and the search of Windows.
For a path, it opens the full path with `LoadLibraryExW` and `LOAD_WITH_ALTERED_SEARCH_PATH`.
That flag asks Windows to look beside the library for what the library needs.

## Pinning

`os_lib_pin` makes the same path, and calls `GetModuleHandleExW` with `GET_MODULE_HANDLE_EX_FLAG_PIN`.
Windows then keeps the library until the end of the process, no matter how many times `FreeLibrary` closes it.
If no library of that path is open, `GetModuleHandleExW` fails, and `os_lib_pin` gives -1.

## Limits

A path can have about 32,767 characters, the limit of the form `\\?\`.

## Functions

| Function | Result |
| --- | --- |
| `get_form(path, bare)` | Gives the wide form of a path, as *The path* tells, and tells if the name is bare. Gives `nullptr` on failure. The caller frees it. |
| `os_lib_open` | Opens a bare name with `LoadLibraryW`, and a path with `LoadLibraryExW`. Gives `nullptr` on failure. |
| `os_lib_get_symbol` | Gives the result of `GetProcAddress` for `name` in the library: the address, or `nullptr`. |
| `os_lib_close` | Closes the library with `FreeLibrary`. |
| `os_lib_pin` | Keeps the open library of `path` until the end of the process with `GetModuleHandleExW`. Gives 0, or -1. |
