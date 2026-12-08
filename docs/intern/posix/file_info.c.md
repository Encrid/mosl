# src/posix/file_info.c

This file gives `os_get_file_info` on Linux and macOS.
Each function keeps the contract of `docs/extern/os.h.md`, *The files*.

## The information

The call opens the parent folder of the path with `os_open_parent`, as `docs/intern/posix/entry.c.md` tells.
`fstatat` with no flag then reads the entry, and follows a link.
`ENOENT` and `ENOTDIR` give 1, because nothing is at the path. Each other failure gives -1. In each case, the call keeps `*info`.

For a folder, `fill_info` sets the size to 0. Else it copies `st_size`.
`os_read_write_time` of `src/linux/write_time.c` or of `src/macos/write_time.c` copies the write time, because the 2 systems name its field differently.
A mode with no `S_IWUSR` gives `OS_INFO_READ_ONLY`.

## Functions

| Function | Result |
| --- | --- |
| `fill_info(st, info)` | Fills `info` from the stat `st`. |
| `os_get_file_info(path, info)` | Reads the entry with `fstatat`. Gives 0, 1 or -1. |
