# src/windows/memory.c

This file gives `include/os.h` its address space on Windows: a range reserved, committed and given back.
Each function keeps the contract of `docs/extern/os.h.md`, *Functions*.

## The range

`os_reserve` reserves the range with `VirtualAlloc`, `MEM_RESERVE` and `PAGE_NOACCESS`.
A commit calls `VirtualAlloc` again on the start of the range, with `MEM_COMMIT` and `PAGE_READWRITE`.
Windows gives committed pages that hold zeros.

`VirtualAlloc` refuses a commit of 0 bytes. Thus a commit of 0 bytes calls nothing and gives success, as `mprotect` of 0 bytes does on POSIX.
The define `MOSL_CUT_COMMIT_ZERO` calls `VirtualAlloc` for 0 bytes again. Only the test build `rules_cut_zero` sets it, and its `#error` stops each other build.

`os_release` frees all of a reservation by its base alone, with `VirtualFree` and `MEM_RELEASE`, so it does not use `reserve`.

The sources of `VirtualAlloc`:

- Microsoft, `VirtualAlloc`: "the allocated pages include all pages containing one or more bytes in the range". https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualalloc
- Microsoft, `VirtualAlloc`: "Memory allocated by this function is automatically initialized to zero." https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualalloc

## Functions

| Function | Result |
| --- | --- |
| `os_reserve` | Reserves the range, then commits its first `commit` bytes, also 0. Gives `nullptr` on failure, with nothing left reserved. |
| `os_commit` | Commits the first `bytes` of the range with `VirtualAlloc` and `MEM_COMMIT`. 0 bytes call nothing. Gives 0 on success. |
| `os_release` | Frees the reservation. |
