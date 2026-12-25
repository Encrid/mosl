# src/windows/lock.c

On Windows, `os_lock` locks the first byte of a file, and `os_unlock` unlocks it.
Each function keeps the contract of `docs/extern/os.h.md`, *The locks*.

## The lock

The steps are those of `docs/intern/posix/lock.c.md`, *The lock*, with the calls of the C library of Windows:

| Step | Call |
| --- | --- |
| Open | `_wopen` with `_O_CREAT`, and `_O_NOINHERIT` in the place of `O_CLOEXEC`. `os_get_whole` of `src/windows/folder_open.c` makes the path whole. Thus the call takes a name of UTF-8, and a path past 260 characters. |
| Lock | `_locking` with `_LK_NBLCK` on 1 byte. Only `ERROR_LOCK_VIOLATION` in `_doserrno` gives 1, in the place of `EWOULDBLOCK`. `EACCES` also comes for other refusals, so the step does not read `errno`. |
| Close | `_close`. |
| Unlock | `_locking` with `_LK_UNLCK` on the same byte. |

A lock belongs to the handle of the file. Thus a second `_open` in the same process cannot lock the byte while the first holds it.
The lock is not advisory: a read or a write of the byte through a different handle fails while the lock holds.
No call reads or writes the file, so its position stays at the first byte for the unlock.

The define `MOSL_CUT_LOCK` gives `_wopen` the path with no change, so the call takes no path past 260 characters. `docs/tests/rules.md`, *The cuts*, tells which build sets it.

## Functions

| Function | Result |
| --- | --- |
| `WIDEN(path)` | `os_get_whole`, or `os_widen` in the build of the cut. |
| `open_file(path)` | Opens or makes the file as the step of `_wopen` tells. Gives the file, or -1. |
| `os_lock(path, lock)` | Locks the byte as *The lock* tells. Gives 0, 1 or -1. |
| `os_unlock(lock)` | Unlocks the byte, closes the file and frees the handle. A null `lock` does nothing. |
