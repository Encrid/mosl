# src/windows/entry_name.c

This file tells if Windows keeps each name of a path, so that a call acts on the entry that the path names.

## The names

`GetFullPathNameW` changes some names before a call sees them:

- The last name loses the dots and the spaces that end it. Thus `a.` becomes `a`, and `x\...` becomes `x\`, which is the folder `x` itself.
- A folder of the path loses a single dot that ends it. Thus `x.\a` becomes `x\a`. It keeps 2 or more dots there, and a space.
- A path of only a drive, such as `C:`, becomes the current folder of that drive.

`os_is_kept` gives false for each such path, and for a null path or a path with no name.
A separator at the end does not count, because `os_mark_whole` drops it: `docs/intern/windows/whole_form.c.md`.
The last names `.` and `..` give false too, because the entry that they name can not go.

`os_path_remove`, `os_path_move` and `os_file_write` ask it, because each of them can take the bytes of an entry away.
The check reads the text only, so it needs no entry and asks no system.

## Functions

| Function | Result |
| --- | --- |
| `is_separator(c)` | Tells if `c` is `/` or `\`. |
| `os_is_kept(path)` | Gives true if a call acts on the entry that `path` names, as *The names* tells. |
