# src/windows/file_info.c

This file gives `os_get_file_info` on Windows.
Each function keeps the contract of `docs/extern/os.h.md`, *The files*.

## The information

`os_get_whole` gives the whole path, also past 260 characters: `docs/intern/windows/folder_open.c.md`, *The path*.
`os_get_whole_info` of `src/windows/entry.c` then opens the entry with no access, follows a link, and reads its `BY_HANDLE_FILE_INFORMATION`.
Its 0 gives 1, because nothing is at the path. Its -1, or a failed `os_get_whole`, gives -1. In each case, the call keeps `*info`.

`fill_info` joins `nFileSizeHigh` and `nFileSizeLow`. A folder gets the size 0.
`ftLastWriteTime` counts 100 nanoseconds from 1601-01-01 UTC, and is never negative.
The seconds of the count less `SECONDS_TO_1970`, 11,644,473,600, give `write_seconds`. The rest of the count, in nanoseconds, gives `write_nanos`.
`FILE_ATTRIBUTE_READONLY` gives `OS_INFO_READ_ONLY`.

## Functions

| Function | Result |
| --- | --- |
| `fill_info(data, info)` | Copies the size, the time and the attributes of `data` into `info`. |
| `os_get_file_info(path, info)` | Reads the entry with `os_get_whole_info`. Gives 0, 1 or -1. |
