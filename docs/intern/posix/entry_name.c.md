# src/posix/entry_name.c

This file gives the path of the entry that `os_path_remove` removes and `os_path_move` moves, on Linux and macOS.

## The copy

`os_copy_entry` copies the path with no `/` at its end.
With a `/` at the end of a link, `fstatat` and `openat` follow the link, also with `AT_SYMLINK_NOFOLLOW` and `O_NOFOLLOW`. A remove would then empty the target, and a move on macOS would move it.

The last names `.` and `..`, a path with no name, such as `/`, and a null path give `nullptr`.
`unlinkat` refuses to remove such a folder, but only after the walk removed its entries.

## Functions

| Function | Result |
| --- | --- |
| `os_copy_entry(path)` | Gives the copy of `path` as *The copy* tells, which the caller frees, or `nullptr`. |
