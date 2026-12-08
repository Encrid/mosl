# src/linux/write_time.c

On Linux, this file reads the write time of a stat for `src/posix/file_info.c`.

## The time

`system_defines` of `.toolchain/config/targets.toml` defines `_GNU_SOURCE` for Linux. With it, glibc gives the time of the last write as `st_mtim`, a `struct timespec`.

## Functions

| Function | Result |
| --- | --- |
| `os_read_write_time(st, info)` | Copies the seconds and the nanoseconds of `st_mtim` into `write_seconds` and `write_nanos` of `info`. |
