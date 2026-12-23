# src/posix/move.c

This file moves an entry, on Linux and macOS.
`os_path_move` keeps the contract of `docs/extern/os.h.md`, *The files*.

`os_open_parent` of `src/posix/parent.c` opens the folder of each path, as for `os_path_entry`: `docs/intern/posix/entry.c.md`.

## The move

With a flag that is not known, the move opens no folder: `docs/intern/common/os_common.h.md`, *Constants*.
`renameat` moves the name of the folder of `from` to the name of the folder of `to`. It replaces a file at `to`.
Between 2 volumes, `renameat` fails with `EXDEV`, and the move gives -1.

## The 2 links of one file

POSIX `rename` does nothing and gives 0 when its 2 names are hard links of one file. The contract states that `from` then names nothing.
Thus, before `renameat`, `are_links` tells if the 2 names have one `st_dev` and `st_ino`, and are not one entry.
After a `renameat` that gives 0, the move removes `from` with `unlinkat`.
A failed `unlinkat` gives -1. `ENOENT` gives 0, because `from` then names nothing.

`is_one_entry` tells that 2 names are one entry when their folders have one `st_dev` and `st_ino`, and the last names differ only in case.
A file system of macOS can ignore case. If `is_one_entry` cannot read a folder, it tells one entry, so the move removes nothing.

The define `MOSL_CUT_MOVE_LINK` drops the `unlinkat`. Only the test build `rules_cut` sets it. A build with no `MOSL_TEST_BUILD` stops at its `#error`.

With `OS_MOVE_DURABLE`, `os_sync_folder` of `src/posix/folder_sync.c` syncs the folder of `to` after `renameat`.
If `is_same_folder` tells that the text before the last name of `from` is different, it also syncs the folder of `from`.
Two texts can name one folder, for example `a/x` and `./a/y`. Then the call syncs that folder 2 times, and the result stays the same.
A failed sync gives -1, and the entry has its new name.

## Functions

| Function | Result |
| --- | --- |
| `is_same_folder(a, b)` | Tells if the texts of `a` and `b` before their last names are the same. |
| `stat_folder(at, path, st)` | Fills `*st` for the folder of `path`. It uses `fstat` of `at`, or `stat` of the text before the last name for `AT_FDCWD`. Gives 0, or -1. |
| `is_one_entry(from_at, from, to_at, to)` | Tells if the 2 names are one entry, as *The move* tells. |
| `are_links(from_at, from, to_at, to)` | Tells if the 2 names are 2 hard links of one file that is not a folder, and not one entry. |
| `os_path_move(from, to, flags)` | Moves the entry as *The move* tells. Gives 0, or -1. |
