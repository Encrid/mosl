# src/posix/move.c

This file moves an entry, on Linux and macOS.
`os_path_move` keeps the contract of `docs/extern/os.h.md`, *The files*.

`os_copy_entry` gives each path with no `/` at its end, so a link moves itself: `docs/intern/posix/entry_name.c.md`. A path that it refuses gives -1.
`os_open_parent` of `src/posix/parent.c` opens the folder of each path, as for `os_path_entry`: `docs/intern/posix/entry.c.md`.

## The move

With a flag that is not known, the move opens no folder: `docs/intern/common/os_common.h.md`, *Constants*.
`renameat` moves the name of the folder of `from` to the name of the folder of `to`. It replaces a file at `to`.
When the 2 names are 2 links of one file, `unlinkat` removes `from` after it: `docs/intern/posix/move_links.c.md`.
Between 2 volumes, `renameat` fails with `EXDEV`, and the move gives -1.

## The durable move

With `OS_MOVE_DURABLE`, `os_sync_folder` of `src/posix/folder_sync.c` syncs the folder of `to` after `renameat`.
If `is_same_folder` tells that the text before the last name of `from` is different, it also syncs the folder of `from`.
Two texts can name one folder, for example `a/x` and `./a/y`. Then the call syncs that folder 2 times, and the result stays the same.
A failed sync gives -1, and the entry has its new name.

## Functions

| Function | Result |
| --- | --- |
| `is_same_folder(a, b)` | Tells if the texts of `a` and `b` before their last names are the same. |
| `move_entry(from, to, durable)` | Moves the entry of 2 paths with no `/` at their ends, as *The move* tells. Gives 0, or -1. |
| `os_path_move(from, to, flags)` | Moves the entry as *The move* tells. Gives 0, or -1. |
