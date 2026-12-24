# src/windows/entry_name.c

This file finds the entry for a call that can remove or replace one.
It gives none if the system would take a different entry.

`os_path_remove`, `os_path_move` and `os_file_write` take their paths from it.
`docs/extern/os.h.md`, *The files*, lists the paths that it refuses.

## The names

`GetFullPathNameW` changes some names before a call sees them. It takes dots and spaces away, and gives a device its own path. It starts `C:a` at the current folder of the drive.
Its rules differ between the versions of Windows. So this file holds no list of them, and compares the names of the path with the names of the whole path.

`is_same_entry` walks both from their ends:

- A name of the path must be the same text as the name of the whole path, byte for byte.
- A name `.` counts as no name, and each `..` skips the name before it, as the system does.
- The last name must not be `.` or `..`, and there must be one. The entry that they name can not go.
- A separator at the end does not count, because `os_mark_whole` drops it: `docs/intern/windows/whole_form.c.md`.

2 more checks read the whole path:

- A whole path that is only a root is refused. It is a volume, a share, or a device such as `\\.\NUL`.
- After the root, a `:` starts the name of a stream, so there must be none.

## Functions

| Function | Result |
| --- | --- |
| `is_separator(c)` | Tells if `c` is `/` or `\`. |
| `find_name(path, end)` | Gives the start of the last name of the first `*end` characters, and moves `*end` to the end of that name. |
| `count_dots(name, len)` | Gives 1 for the name `.`, 2 for `..`, and 0 for each other name. |
| `is_same_entry(path, whole)` | Tells if the whole path has the names of the path, as *The names* tells. |
| `os_get_named(path)` | Gives the whole path of the entry that `path` names, which the caller frees, or `nullptr`. |
