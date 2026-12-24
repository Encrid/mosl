# src/common/deadline.c

This file turns the time of a wait into the time at which the wait ends.
`os_process_read` and `os_process_wait` of each system call it, because they wait more than one time.

## The time

The sum of the clock and of `nanos` can pass `UINT64_MAX`. Then the wait has no end that the clock can reach, so the deadline is `OS_FOREVER`.
Without this step, the sum starts again at 0, and a wait of nearly `OS_FOREVER` ends at once.

The define `MOSL_CUT_DEADLINE` gives the deadline 0 for such a sum, as the sum with no check did. `docs/tests/rules.md`, *The cuts*, tells which build sets it.

## Functions

| Function | Result |
| --- | --- |
| `os_get_deadline(nanos)` | Gives `os_get_now()` and `nanos` as one time, or `OS_FOREVER`. |
