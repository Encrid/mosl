# src/posix/entry.c

This file tells what is at a path and makes a link, on Linux and macOS. `src/posix/move.c` moves an entry.
Each function keeps the contract of `docs/extern/os.h.md`, *The files*.

Each function gives its path to `os_open_parent` of `src/posix/parent.c` with no `make`. It gives the folder of the last name, and that name.
Then `fstatat`, `linkat` or `symlinkat` works on the entry. Thus a path past `PATH_MAX` works as a short one.

## The entry

`fstatat` with no flag follows a link. `ENOENT` and `ENOTDIR` give 0, because nothing is at the path.
A folder gives 3. Another entry gives 2 if one of its 3 execute bits is set, else 1.

## Functions

| Function | Result |
| --- | --- |
| `os_path_entry(path)` | Tells what is at `path`, as *The entry* tells. |
| `os_file_link(from, to)` | Makes the hard link with `linkat`, from the parents of the 2 paths. With no flag, a link at `from` gets a second name itself. Gives 0, or -1. |
| `os_link_make(path, target)` | Makes the link with `symlinkat`. The system starts a relative `target` in the folder of the link. Gives 0, or -1. |
