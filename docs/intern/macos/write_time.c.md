# src/macos/write_time.c

On macOS, this file copies the write time out of a stat for `src/posix/file_info.c`.

## The time

`system_defines` of `.toolchain/config/targets.toml` defines `_DARWIN_C_SOURCE` for macOS. With it, the headers of macOS give the time of the last write as `st_mtimespec`, a `struct timespec`, and no `st_mtim`.

## Functions

| Function | Result |
| --- | --- |
| `os_read_write_time(st, info)` | Copies the seconds and the nanoseconds of `st_mtimespec` into `write_seconds` and `write_nanos` of `info`. |
