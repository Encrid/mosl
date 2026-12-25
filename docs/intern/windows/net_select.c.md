# src/windows/net_select.c

This file waits for one socket with `select`.

## The wait

`os_net_select` puts the handle into the set to read or to write, and into the set of the errors.
It writes the sets as their fields, `fd_count` and `fd_array`. Thus it calls no function of the library through a macro.
A connection that fails sets the handle in the set of the errors, so the wait ends then too.

When `select` ends early, the check of `SO_ERROR` is the one of POSIX: `docs/intern/posix/net_address.c.md`, *The wait*.
The time is in seconds and microseconds, and the time that is left rounds up to a microsecond. `OS_FOREVER` gives no time, and a wait with no end.
`os_net_select` calls `select` again until the deadline passed: `docs/intern/windows/event.c.md`, *The end of a wait*.

## Functions

| Function | Result |
| --- | --- |
| `get_time(time, deadline)` | Writes the time that is left into `*time`, and gives `time`, or `nullptr` for `OS_FOREVER`. |
| `get_failure(s)` | Gives -1 if `SO_ERROR` holds an error or cannot be read, else 0. |
| `select_once(s, write, deadline)` | Calls `select` 1 time. Gives 0, 1 or -1. |
| `os_net_select(s, write, nanos)` | Gives 0 for a ready socket, 1 at the end of the time, or -1. |
