# src/windows/folder_open.c

On Windows, this file opens a folder of `include/os.h` by its whole path, and closes it.
Each function keeps the contract of `docs/extern/os.h.md`, *The folders*.

## The path

`os_get_whole` turns the path of UTF-8 into wide characters with `os_widen` of `src/windows/wide.c`.
Then `GetFullPathNameW` makes it whole: it puts the current folder before a relative path. It takes a long path also with no opt-in of Windows.
It writes the whole path at `OS_PLACE` in the buffer, and `os_mark_whole` gives it its form.

The first call of `GetFullPathNameW` gives the size, and the second one writes the path. Another thread can change the current folder between them.
If the path then does not fit its buffer, `os_get_whole` gives `nullptr`.

The second length can be less than the first one. For `a/../b`, Windows counts each part in the first call, and leaves 2 parts out in the second one.
The define `MOSL_CUT_WHOLE` takes each result of the second call. `docs/tests/rules.md`, *The cuts*, tells which build sets it.

`docs/intern/windows/whole_form.c.md` tells that form.
The buffer of the path has room for 256 more characters. `src/windows/folder_read.c` writes a backslash and a name of 255 characters there.
`src/windows/folder_watch.c` also makes the path of a watch with `os_get_whole`.

## The search

`os_folder_open` puts `\*` after the whole path for `FindFirstFileExW` with `FindExInfoBasic`, and then removes it.
The first entry of the search waits in `data` until the first call of `os_folder_read_entry`.

## Functions

| Function | Result |
| --- | --- |
| `os_get_whole(path)` | Gives the whole path of `path` in the form of *The path*, or `nullptr`. The caller frees it. |
| `is_fitting(got, size)` | Tells if the second call wrote the whole path into the buffer. |
| `os_folder_open(path)` | Makes the folder with `calloc`, and starts the search of *The search*. Gives `nullptr` if the path or the search fails. |
| `os_folder_close(f)` | Ends the search with `FindClose`, and frees the path, the bytes and the folder. A null `f` does nothing. |
