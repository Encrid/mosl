# .toolchain/tools/watch.py

`watch.py` holds the time limits of a run: `test.py` gives one to each command. `test.py` and `rewrite.py` give one to the start of each thread.
1 thread, the watcher, holds all of them. It starts with the first limit, before the first command of the run.

`Thread.start` of Python waits with no limit until the new thread tells that it runs. On a machine with no free memory, a thread can end with `MemoryError` before it tells so.
Then `Thread.start` waits for ever. A run with 1 timer thread for each command met this: the thread that did not start was the time limit itself.
Thus no command starts a timer thread.

Each start of a thread of `test.py` and `rewrite.py` has a limit of `START`, 60 seconds. `[test] thread_start` sets another limit.

## Functions

| Function | Result |
| --- | --- |
| `Limit(seconds, stop, program)` | A limit: the watcher calls `stop` after `seconds`. With `program`, `stop` ends a command. |
| `Limit.cancel()` | Takes the limit back, so the watcher does not call its `stop`. |
| `Watcher.add(limit)` | Gives the limit to the watcher, and starts the watcher with the first limit. |
| `Watcher.run(begun)` | The watcher: it calls the `stop` of each limit that `late` gives, then takes that limit back. Thus `over` still ends each command whose `stop` was not called. An error ends the run with `over`. |
| `Watcher.late()` | Gives the first limit that is past. If none is past, it waits for the next limit or for a change of the limits, and gives nothing. |
| `Watcher.over(why)` | Ends each command that has a limit, writes `<program>: <why>` to the standard error, and ends the run with the status 1. |
| `limited(seconds, stop)` | Adds the limit of a command, and gives it. |
| `starting(what)` | A context for the start of a thread. If its code takes more than `START` seconds, the run ends. |

## The end of the run

`over` ends the process with `os._exit`, since the thread that waits in `Thread.start` cannot end. The system then frees each lock of a file that the run holds.
Each of these faults ends the run:

| The fault | The text |
| --- | --- |
| The watcher does not start. | `the thread of the time limits did not start in 60 seconds` |
| The watcher meets an error, also an error of a `stop`. | `the thread of the time limits stopped: <error>` |
| A different thread does not start. | `the thread of <what> did not start in 60 seconds` |
