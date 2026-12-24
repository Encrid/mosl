# src/windows/move.c

On Windows, `os_path_move` moves an entry.
It keeps the contract of `docs/extern/os.h.md`, *The files*.

It takes the whole paths of `os_get_whole`, also past 260 characters: `docs/intern/windows/folder_open.c.md`, *The path*.

## The move

`os_get_named` gives both whole paths, and a path that it refuses gives -1: `docs/intern/windows/entry_name.c.md`. An unknown flag gives -1 before that: `docs/intern/common/os_common.h.md`, *Constants*.

`rename_posix` moves the entry first. It opens `from` with `DELETE` access, `OS_SHARE_ALL`, `FILE_FLAG_BACKUP_SEMANTICS` for a folder, and `FILE_FLAG_OPEN_REPARSE_POINT`, so a link moves itself and not its target.
`SetFileInformationByHandle` with `FileRenameInfoEx` then gives it the whole path `to`, with `FILE_RENAME_FLAG_REPLACE_IF_EXISTS` and `FILE_RENAME_FLAG_POSIX_SEMANTICS`. Thus it replaces a file at `to` that another handle holds open with the share of the delete.

The rename comes first because of the readers. While threads read `to`, 10,316 of 16,289 moves of `MoveFileExW` alone failed with `ERROR_ACCESS_DENIED`, and no rename of more than 260,000 did.
If `rename_posix` fails, `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING` moves the entry, and replaces a file at `to`. Thus a file system with no rename of POSIX still moves.

With no `MOVEFILE_COPY_ALLOWED`, a move between 2 volumes fails, and the rename of `FileRenameInfoEx` stays on 1 volume too.
With `OS_MOVE_DURABLE`, the flags of `MoveFileExW` also hold `MOVEFILE_WRITE_THROUGH`. The rename of `rename_posix` has no such flag. `docs/extern/os.h.md`, *The files*, tells what this flag gives, and the limit of its guarantee.

A rename with `FILE_RENAME_FLAG_POSIX_SEMANTICS` between 2 hard links of one file removes `from`, so the move needs no step of its own for 2 links.
NTFS ignores case. Thus `from` and `to` can be 2 spellings of one entry, and the rename then gives the entry the spelling of `to`.

## Functions

| Function | Result |
| --- | --- |
| `rename_posix(from, to)` | Renames the whole path `from` to the whole path `to` with `FileRenameInfoEx`, as *The move* tells. Gives true on success. |
| `os_path_move(from, to, flags)` | Moves the entry as *The move* tells. Gives 0, or -1. |
