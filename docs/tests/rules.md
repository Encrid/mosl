# The rules of the os layer

This document gives the rules that `tests/rules` checks, and the tables of `tests/shared/cases/rules.toml` that run them.
`docs/contributing/tests.md`, *The method*, tells how a rule test works.

## A seed

A seed is a number. The program makes the inputs of a seed with SplitMix64, from the seed alone.
Thus a seed gives the same inputs on each run and on each system.
The table `rules` gets its seeds in a file from `test`. The table `rules: digests` reads the seeds 1 to 16 of `tests/rules/digest.txt`.

Each seed runs in a folder of its own, `<folder>/<rule>_<seed>`. A rule with a digest runs the seed again in `<folder>/<rule>_<seed>_again`.
The digest is FNV-1a over the result of each check, and over the lengths, bits and kinds that the rule makes. It holds no time, no address and no id of a thread.

## The rules

Each rule checks the statements of `docs/extern/os.h.md` that the table names.

| Rule | The statements | The inputs of a seed | The cut |
| --- | --- | --- | --- |
| `names` | `docs/extern/os.h.md`, *The files*, and the rows of `os_folder_read_file`, `os_get_file_info`, `os_folder_entry_size` and `os_path_remove`. | A name of 1 to 400 letters, digits, `-`, `_`, and inner spaces and dots, with 255 and 256 at the edge. Each seed that 4 divides gets a name of 256 to 259 bytes. Or a name of 1 to 60 characters of 1 to 4 bytes of UTF-8. Then 0 to 599 bytes of any value. | A long name is cut to 255 bytes before the write, as a layer that cuts a name in place of a refusal. |
| `flags` | `docs/extern/os.h.md`, *enum os_move_flag*, and the row of `os_folder_base`. | A word of 32 bits with 1 bit or more that is not a flag, for `os_file_write` and for `os_path_move`. A kind that is 0, or above `OS_FOLDER_LOCAL`. | The call gets only its known bits, as a layer with no check of the bits. The kind is `OS_FOLDER_USER`. |
| `sizes` | `docs/extern/os.h.md`, *The sockets*, and the rows of `os_reserve`, `os_thread_start` and `os_link_make`. | A length of 0, a length above `OS_DATAGRAM_MOST`, or a length near `SIZE_MAX`, on a buffer of 8 bytes. A reservation and a stack near `SIZE_MAX`. | The send gets `OS_DATAGRAM_MOST` bytes from a buffer of that size, as a layer with no check of the length. |
| `clock` | The rows of `os_get_now` and `os_event_wait`. | 1 to 4 threads, each with 1000 to 20999 reads. 1 to 4 waits of 0 to 3 ms. | A read in 1000 steps back by 1000 ns, as a clock that is not monotonic. |
| `order` | `docs/extern/os.h.md`, *The locks*, and the rows of `os_get_thread_id`, `os_mutex_lock`, `os_event_set` and `os_event_wait`. | 1 to 3 files, and 8 to 31 steps of a lock or an unlock. 2 to 6 threads, each with 50 to 449 turns. A wait of 1 ns to 3 ms. | The result 1 of `os_lock` becomes 0, as a lock with no check of a held file. |
| `scale` | The need Scalable of `docs/contributing/needs.md`. | A folder with the file `t` alone, and a folder with `t` and 1 to 64 more files. | Each lookup first visits each entry of the folder, as a lookup that searches the folder. |

## The scale

The rule `scale` counts the calls of each function of the sweep of the case, for each lookup of `t`.
The lookups are `os_folder_entry_size`, `os_folder_read_file`, `os_get_file_info` and `os_path_entry`.
It counts a function with `sweep_refuse`: it refuses the call 1, then 2, until no call is refused. The count of the calls is then the number of the last refused call.
The rule holds when each count is the same in the 2 folders.

A lookup in the folder of `t` alone must make 1 counted call or more. A count that reaches 32 calls gives -1. The counts differ by system, so `scale` has no digest.

## The limits

- The rule `clock` and the waits of `order` measure time. A wait that the system ends late still holds the rule, so a machine under load gives no fault.
- The rule `order` finds a mutex that does not keep a turn only if 2 threads run at the same time. The cut of `order` is on the lock of a file. It breaks a seed that takes a held lock again, and almost each seed does.
