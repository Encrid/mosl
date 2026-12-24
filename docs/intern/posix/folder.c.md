# src/posix/folder.c

This file gives the folder calls for Linux and macOS.

`os_folder_set` calls `chdir`, so it keeps the limit of `PATH_MAX`.

## The make

`os_folder_make` gives the path to `os_open_parent` of `src/posix/parent.c` with `make`.
The walk then makes each folder before the last name with `mkdirat`, before it opens it, also past `PATH_MAX`.
The last folder is made by its whole path with `mkdirat` and `AT_FDCWD` when the path fits in `PATH_MAX`.

A make through a folder handle can land out of sight of the path, for a name of UTF-8 on an overlay file system.
A path past `PATH_MAX` keeps the handle of the walk.
A folder that is there already is not an error: `EEXIST` gives 0 when the name opens for search. A folder opens, and a file does not.

## Functions

| Function | Result |
| --- | --- |
| `os_folder_set` | Changes the working folder through `chdir`. A null `folder` gives -1. |
| `is_folder_there(folder, at, name)` | Tells if a folder is at `folder`: with `fstatat` for a path shorter than `PATH_MAX`, else with an open of `name` from `at` for search. It closes that open at once. |
| `os_folder_make` | Gives the result of the last `mkdirat`, or 0 for a folder that is there. |
