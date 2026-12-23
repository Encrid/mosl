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
Thus, before `renameat`, `are_links` tells if the 2 names are 2 entries of one file. After a `renameat` that gives 0, the move removes `from` with `unlinkat`.
A failed `unlinkat` gives -1, and `to` still names the file. If `from` is gone before `unlinkat`, the move also gives -1, and the end state is the state of the contract.

`are_links` tells 2 links when the 2 names have one `st_dev` and `st_ino`. The file must not be a folder, and its `st_nlink` must be 2 or more.
Also, the 2 folders must differ by `st_dev` or `st_ino`. Else `is_listed` must find both last names, byte for byte, as 2 entries of the folder.

APFS, ext4 with casefold, vfat, exfat and CIFS can take 2 cases of a text as one name. On APFS, NFC and NFD are one name also on a volume that keeps case.
Then 2 texts can name one entry. `readdir` gives each entry once, with its stored name.
Thus `is_listed` finds both texts only for 2 entries, and the move never removes the last name of the file.

`are_links` gives -1 when a check fails: `fstatat` of `from`, `stat_folder`, `openat`, `fdopendir` or `readdir`. `fstatat` of `to` gives 0 for `ENOENT`, because no file is at `to`, and -1 for each other failure.
On -1, the move calls no `renameat`, gives -1 and changes nothing.
When `openat` fails, `is_listed` gives its -1 to `fdopendir`, which then fails too. So `is_listed` tests only the stream. A case cannot make the variadic `openat` fail.

The check and the moves are not one step. Between `are_links` and `unlinkat`, another process can change the entries. For example, it can move a third file to `from`. Then `unlinkat` removes that entry.
POSIX has no call that renames between 2 links of one file and removes the source in one step.

The define `MOSL_CUT_MOVE_LINK` sets the least `st_nlink` to the largest `nlink_t`, so `are_links` never tells links. The define `MOSL_CUT_LISTED` makes `is_listed` find both names always.
Only the test builds `rules_cut_link` and `rules_cut_listed` set them. Each other build stops at their `#error`.

## The durable move

With `OS_MOVE_DURABLE`, `os_sync_folder` of `src/posix/folder_sync.c` syncs the folder of `to` after `renameat`.
If `is_same_folder` tells that the text before the last name of `from` is different, it also syncs the folder of `from`.
Two texts can name one folder, for example `a/x` and `./a/y`. Then the call syncs that folder 2 times, and the result stays the same.
A failed sync gives -1, and the entry has its new name.

## Functions

| Function | Result |
| --- | --- |
| `is_same_folder(a, b)` | Tells if the texts of `a` and `b` before their last names are the same. |
| `stat_folder(at, name, folder, st)` | Writes into `folder` the text before the last name of `name`, and `.`. Fills `*st` for that folder with `fstatat`. Gives 0, or -1. |
| `is_listed(at, folder, from, to)` | Gives 1 if `folder` lists the 2 names `from` and `to` as 2 entries, byte for byte, 0 if not, and -1 on failure. |
| `are_links(from_at, from, to_at, to)` | Gives 1 for 2 hard links of one file, 0 if not, and -1 on failure, as *The 2 links of one file* tells. |
| `os_path_move(from, to, flags)` | Moves the entry as *The move* tells. Gives 0, or -1. |
