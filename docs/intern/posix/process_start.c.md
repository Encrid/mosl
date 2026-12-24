# src/posix/process_start.c

This file starts a process on Linux and macOS.
Each function keeps the contract of `docs/extern/os.h.md`, *The processes*.

## The start

1. `os_make_process` of `src/posix/process_pipes.c` gives a process with no descriptor.
2. `os_find_program` gives the path of the program, and `os_build_env` the environment: `src/posix/process_env.c`.
3. `open_pipes` opens the pipes of `os_launch_t`: input, output, errors if `errors_apart`, a gate and a report. Then the wake pipe.
4. `pthread_sigmask` blocks each signal, so no handler of the caller runs in the child.
5. `fork` makes the child, which runs `os_run_child` of `src/posix/process_child.c`.
6. The parent closes the ends of the child, except the end of the gate.
7. `os_watch_exit` starts the watch of the end of the process. If it fails, `kill` ends the child.
8. Else the parent writes 1 byte into the gate, so the child goes on to `execve`. Then the parent closes both ends of the gate.
9. `read` of the report gives no byte if `execve` passed. A byte tells that it failed.
10. The parent gives back its mask. Until then, no handler of the caller cuts the read of the report or the wait for the child.

After a failure, `waitid` takes the child, and the start gives `nullptr`.

A start can fail before step 3, for example when the program is not there. `os_drop_process` then closes no descriptor, because of step 1.
A zero in their place would be the standard input of the caller.

Else `keep_ends` keeps the ends of the parent, and gives them `O_NONBLOCK`, so a read and a write can wait for the wake pipe too.
It also gives the input to `os_quiet_pipe`, so a broken write gives no signal on macOS.
`fcntl` and `dup2` on an open descriptor fail only for a bad descriptor, so the file does not ask their result.

## The gate

The child waits on the gate for 1 byte, or for its end. Thus the watch of the end exists before the child can end.
On macOS, a watch of a process that ended already fails. The gate makes that case impossible.

The byte opens the gate also when another child holds a copy of its write end.
2 threads can start processes at one time. Then the child of each `fork` gets the open pipes of the other start, until its `execve`.
If each child waited for the end of the gate, each one would hold the gate of the other, and both would wait forever.

The parent keeps the read end of the gate until after the write. Thus the write gives no `SIGPIPE` when the child ended already.

## Limits

On macOS, `pipe` and `fcntl` set `FD_CLOEXEC` in 2 calls. A `fork` of another thread between them gives its child a copy of the end.
Then that child keeps the pipe open, and a read of the output can wait for the end of that child too.

The thread that starts a process takes its signals after the `execve` of the child, so a slow `execve` holds them back.

## The cut

The define `MOSL_CUT_SIGNALS` blocks no signal in step 4. Then a handler with no `SA_RESTART` can cut the read of the report, and a failed `execve` looks like a start.
Only the test build `rules_cut_start` sets it: `docs/tests/rules.md`, *The cuts*.

## Functions

| Function | Result |
| --- | --- |
| `open_pipes(p, start, pipes)` | Opens the pipes of *The start*. Gives 0, or -1. |
| `keep_ends(p, start, pipes)` | Keeps the ends of the parent in the process, as *The start* tells. |
| `finish_start(p, start, pipes)` | Does steps 7 to 9 of *The start*. Gives 0 if `execve` passed, else -1. |
| `start_child(p, start, launch)` | Does steps 4 to 6 of *The start*, then `finish_start`, then step 10. Gives 0, or -1. |
| `os_process_start(start)` | Starts the process as *The start* tells. Gives the process, or `nullptr`. |
