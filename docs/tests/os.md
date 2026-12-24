# The tests of the os layer

This document gives the limits of some cases of `tests/shared/cases/os.toml`.

## The exports of a shared library

This section is about 2 cases on the visibility of the layer.
The first is "a shared library that links os.a exports its own entry and no function of the layer".
The second is "the table of that library names each function of the header".
They check the claim on visibility in `docs/extern/os.h.md`, *The layer*.

1. `tests/exports/exports.c` is a shared library that links `os.a`. It exports `exports_count`.
2. It holds a table with the address of each function of `include/os.h`. So the linker takes each part of the archive.
3. `tests/exports_check.py` reads the exports of the library. On Linux these are the dynamic symbols, and on macOS the external symbols.
4. On Windows, it reads the export directory. It skips the names that start with `_`, which the linker makes.
5. The first case claims that the only export is `exports_count`, with no `os_` name. Its false variant states another export.
6. The second case claims that the table names each function of the header. So a new function of the layer needs a new entry.
7. The false variant of the second case reads a file with no table.

The library itself is compiled without `-fvisibility=hidden`, so the first case checks the archive and not the library.
