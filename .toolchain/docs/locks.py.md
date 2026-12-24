# .toolchain/tools/locks.py

`locks.py` holds the locks of the uses of the machine: `.toolchain/docs/test.py.md`, *The uses*.

A lock is the file `<use>.lock` in the folder of the locks. The variable `MC23T_LOCKS` names that folder. With no such variable, it is the folder of `machine()`: `mc23t-locks` in the temporary folder that the system states.
A run can have a temporary folder of its own. The folder of the locks does not read `TMP` or `TMPDIR`, and 2 worktrees share the locks.

On Linux and macOS, that folder is the same for each user. `locks.py` makes it writable by each user, and each file of a lock readable and writable by each user. Thus the runs of each user of the machine share the locks.
On Windows, the temporary folder is of 1 user. Thus only the runs of that user share the locks, unless `MC23T_LOCKS` names a folder of each user.

The lock of a thing of 1 build folder is in that build folder. For example, the lock of a kept tree is in `<build>/trees/locks`: `.toolchain/docs/rewrite.py.md`, *The dump phase*.
Thus 2 worktrees of 1 repository never wait for the things of each other.
The uses, and the dump slots `dumps.<n>`, are of the whole machine: `machine()`. The slots cap the `zig cc` dump processes of the machine, which share its processors and its memory.

`opened` changes the modes only in the folder of the locks and in the folder of the machine. A lock in a build folder keeps the modes of that folder, as its user made it.

A lock is a lock of the system: `msvcrt.locking` on Windows, and `fcntl.flock` on the other systems. Thus a run that ends, also by a crash, gives back each lock that it holds.
Only an answer of the system that another run holds the lock makes a run wait. Each other error of the system stops the run.

```sh
python .toolchain/tools/locks.py <folder> <seconds> <use> ...
```

The command takes the locks of the uses in the folder, and writes `held <uses>`. It gives them back when its input ends, or after the seconds. A case uses it to hold a use while another run waits.

## Functions

| Function | Result |
| --- | --- |
| `folder()` | Gives the folder of the locks. |
| `took(handle)` | Takes the lock of an open file, and gives true. It gives false at once if another run holds it. It raises each other error of the system. |
| `gave(handle)` | Gives back the lock of an open file, and closes it. |
| `stated_temp()` | Gives the temporary folder that the system states, and not the one of this run. On Windows, it is `TEMP` of the user in the registry, or `TEMP` of the system in the registry if the user has none. On the other systems, it is `/tmp`. |
| `machine()` | Gives the folder of the dump slots: `mc23t-locks` in `stated_temp()`. `MC23T_MACHINE` names a different folder, so that a test keeps out of the slots of the machine. |
| `opened(name, place)` | Makes the folder and the file of a use if they are not there, and opens the file. It asks to make the file only if it is not there. Linux can refuse that flag for a file of a different user in `/tmp`. It gives the modes for each user only in `folder()` and `machine()`. The file is in `place`, or in the folder of the locks when `place` is empty. |
| `run_lock(name)` | Gives the lock of a use for the threads of this run. |
| `uses_locked(names, group, place)` | Takes the lock of each use, in the order of the names, and gives them back at the end. The locks are in `place`, or in the folder of the locks when `place` is empty. For each use, it first takes the lock of `run_lock`, so that only 1 thread of a run waits for the file of the use. While it waits for the file, it writes the line of a wait: `.toolchain/docs/test.py.md`, *The uses*. |
| `add_wait(seconds)` | Adds the seconds of a wait to `WAITED`, the time that this run waited for other runs. |
| `free_one(name, count)` | Takes the first free use of `<name>.0` to `<name>.<count - 1>` in the folder of `machine`, and gives its locks, or nothing when each one is held. |
| `one_of(name, count, group)` | Takes 1 of `count` uses `<name>.<n>`, and gives it back at the end. While each one is held, it writes `<group>: waits for a use <name>, which other runs hold`, and waits. The uses are in the folder of `machine`, and not in the folder of the locks. Thus at most `count` runs or threads do the work at the same time. This includes the runs of other repositories and clones. |
| `main()` | Reads the folder, the seconds and the uses, and holds them until its input ends or the seconds pass. |
