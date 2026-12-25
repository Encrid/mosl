# The rules of the os layer

This document gives the rules that `tests/rules` checks, and the cases of `tests/shared/cases/rules.toml` that run them.
`docs/contributing/tests.md`, *The method*, tells how a rule test works.

## A seed

A seed is a number. The program makes the inputs of a seed with SplitMix64, from the seed alone.
The start of the stream is the first output of SplitMix64 for the seed. Thus 2 adjacent seeds give streams that are apart: the rule `streams`.
Thus a seed gives the same inputs on each run and on each system.

Each rule is a case with a process of its own, and gets its seeds in a file from `test`. A table would run its true rows again for each world of `--break`, and again in the reverse order.
The case of the digests reads the seeds 1 to 16 of `tests/rules/digest.txt`.

Each seed runs in a folder of its own, `<folder>/<rule>_<seed>`. A rule with a digest runs the seed again in `<folder>/<rule>_<seed>_again`.
After each seed on Linux and macOS, the process must have no child, and the same open files and held signals as before it. `--leaks` counts the memory.

The digest is FNV-1a over the result of each check, and over the lengths, bits and kinds that the rule makes. It holds no time, no address and no id of a thread.

The line `inputs: ` gives a second digest for each seed. It is a hash of each check, of each answer of the tested code, and of the inputs that `rules_took` tells.
It holds no seed, no path and no time. A generator that draws a constant gives the same digest for each seed, so the claim `inputs = true` then fails.

## The rules

A rule is 1 case, and it has 1 part or more. The program takes the name of a rule or of a part. The last line of a run tells if the rule holds.
The list `false` of the case names the faults of the rule. `--break` runs the rule 1 time for each fault, and each run must break it.

| Rule | The parts |
| --- | --- |
| `paths` | `names`, `flags`, `files`, `tree` |
| `replace` | `replace` |
| `scale` | `scale` |
| `changes` | `watch`, `edges` |
| `locks` | `lock`, `holders` |
| `signals` | `signals` |
| `processes` | `process`, `children`, `starts` |
| `output` | `output` |
| `sockets` | `datagrams`, `connections`, `rooms` |
| `time` | `clock`, `order` |
| `ranges` | `memory`, `sizes` |
| `threads` | `stacks`, `wrap` |
| `libraries` | `libraries` |
| `variables` | `environment`, `search`, `system` |
| `forms` | `forms`, on Windows only |
| `refusals` | `refusals` |
| `streams` | `streams` |

Each part checks the statements of `docs/extern/os.h.md` that the table names.

| Part | The statements | The inputs of a seed | The cut |
| --- | --- | --- | --- |
| `names` | `docs/extern/os.h.md`, *The files*, and the rows of `os_folder_read_file`, `os_get_file_info`, `os_folder_entry_size` and `os_path_remove`. | A name of 1 to 400 letters, digits, `-`, `_`, and inner spaces and dots, with 255 and 256 at the edge. Each seed that 4 divides gets a name of 256 to 259 bytes. Or a name of 1 to 60 characters of 1 to 4 bytes of UTF-8. Then 0 to 599 bytes of any value. | A long name is cut to 255 bytes before the write, as a layer that cuts a name in place of a refusal. |
| `flags` | `docs/extern/os.h.md`, *enum os_move_flag*, and the row of `os_folder_base`. | A word of 32 bits with 1 bit or more that is not a flag, for `os_file_write` and for `os_path_move`. In 1 draw of 4, it is the lowest bit that is not a flag, alone. In 1 more draw of 4, it is bit 31 alone. A kind of 0, `OS_FOLDER_LOCAL` + 1 or `UINT32_MAX`, each in 1 draw of 8, else a kind above `OS_FOLDER_LOCAL`. | The call gets only its known bits, as a layer with no check of the bits. The kind is `OS_FOLDER_USER`. |
| `sizes` | `docs/extern/os.h.md`, *The sockets*, and the rows of `os_reserve`, `os_thread_start` and `os_link_make`. | A length of 0, of `OS_DATAGRAM_MOST` + 1, or above it, each on a buffer of that length. A reservation near `SIZE_MAX`. A stack of `SIZE_MAX` - 4095, - 16383 or - 65535, each in 1 draw of 4, else near `SIZE_MAX`. | The send gets `OS_DATAGRAM_MOST` bytes, as a layer with no check of the length. |
| `clock` | The rows of `os_get_now` and `os_event_wait`. | 1 to 4 threads, each with 1000 to 20999 reads. 1 to 4 waits of 0 to 3 ms. On Linux and macOS, the wall clock is up to 1 hour apart, and waits in a row must leave the processor free. A set before a wait of 0, and a set during a wait. The first wait of a child, and an event in the memory of one that had a set. | A read in 1000 steps back by 1000 ns, as a clock that is not monotonic. |
| `order` | `docs/extern/os.h.md`, *The locks*, and the rows of `os_get_thread_id`, `os_mutex_lock`, `os_event_set` and `os_event_wait`. | 1 to 3 files, and 8 to 31 steps of a lock or an unlock. 2 to 6 threads, each with 50 to 449 turns. No turn is made in the first 1 ms, while the main thread holds the mutex. A wait of 1 ns to 3 ms. | The result 1 of `os_lock` becomes 0, as a lock with no check of a held file. |
| `scale` | The need Scalable of `docs/contributing/needs.md`. | A folder with the file `t` alone, and a folder with `t` and 1 to 64 more files. | Each lookup first visits each entry of the folder, as a lookup that searches the folder. |
| `streams` | *A seed*: the inputs of 2 seeds are apart. | The first 4 draws of the seed and of the next seed. No draw of 1 seed is a first draw of the other. | The old start, `seed` * the golden ratio + 1, so the draws of a seed are the draws of the seed before it, 1 later. |
| `wrap` | The row of `os_thread_start`: on POSIX, a stack that wraps gives `nullptr` before any allocation. | A stack that passes `SIZE_MAX` if a page of 4 KiB rounds it up: `SIZE_MAX` - 4094 in 1 draw of 2, else above it. A refusal of the first `malloc` of the layer, with `sweep_refuse`. | The build `rules_cut`, with `MOSL_CUT_WRAP`: the start allocates before it checks the size, as the old rounding did. |
| `environment` | `docs/extern/os.h.md`, the rows of `os_env_get`. | 64 steps on 4 variables of the seed. In 2 steps of 3, a set to a value of 2 to 80 characters from the space to `~`, else a removal. The first step sets a value with a backslash before a quote. After each step, `os_env_get` gives a new copy of the value of the model, or `nullptr`. | The first set at step 32 or later is not made, as a layer that gives a value that is not current. |
| `datagrams` | `docs/extern/os.h.md`, *The sockets*, and the rows of `os_udp_send`, `os_udp_receive` and `os_socket_wait`. | 6 datagrams of 1 to `OS_DATAGRAM_MOST` bytes of any value over loopback UDP at port 0, `OS_DATAGRAM_MOST` in 1 draw of 4. The address of a socket must have the bytes that opened it. | 1 bit of the bytes that the check expects is changed, so the receive does not match. |
| `connections` | `docs/extern/os.h.md`, *The sockets*, and the rows of `os_tcp_listen`, `os_tcp_accept`, `os_tcp_connect`, `os_tcp_wait_connect`, `os_tcp_read` and `os_tcp_write`. | A stream of 1 to 262144 bytes of any value over loopback TCP at port 0. The rule writes and reads it in chunks of 1 to 16384 bytes, and the first chunk has 1 byte. Then a read of none gives 0, and a read after the close of the client gives -1. | 1 bit of the bytes that the check expects is changed, so the read does not match. |
| `process` | `docs/extern/os.h.md`, *The processes*, and the rows of `os_process_start`, `os_process_write`, `os_process_read` and `os_process_wait`. | Once a seed: a child of the rules program, from `os_get_program_path`, with 3 to 6 arguments of 0 to 12 printable bytes. The first 2 arguments have 3 to 12 bytes, and the third is empty. In 1 draw of 3, a byte is a space, a quote, a tab or a backslash. A child with an exit code of 0 to 125. A child with 0 to 1024 bytes of any value on its input. The arguments, the status and the bytes come back as they went. | The child does not get the last argument. The exit code is 1 more. The write gives 1 byte less. |
| `memory` | The rows of `os_reserve` and `os_commit`. The committed bytes are readable, writable and zero. A later commit keeps the bytes before it. | A reservation of 1 to 64 pages of 4 KiB. A first commit of 0 bytes, or of 1 page to all of it. A second commit from the first commit to all of it. The system tells if each page is open before the rule touches it, so a page that is not committed fails the claim. No page is open after the release. | 1 committed byte is set to 1 before the check of zero bytes. |
| `files` | The calls of files of [os.h](../extern/os.h.md#the-files): `os_file_write`, `os_folder_read_file`, `os_get_file_info`, `os_path_move`, `os_path_remove`, `os_file_link`, `os_folder_make`, `os_path_entry` and `os_folder_read_entry` agree with a model of 4 names. After a move between 2 links of one file, `from` names nothing. A refused call loses no file. A move onto another text of one entry keeps the file. A remove of a deep name keeps the entries beside it. | 40 steps, each a call of 7 on 1 or 2 of 4 names, with 0 to 299 bytes. After each step, the entry of each name and the count of entries. Then 2 links move onto 4 texts: one text, a case of ASCII, a case of Unicode, NFC to NFD. Also a link onto another file, and a folder onto itself. Each call of a move between 2 links is refused at each count, with `to` beside `from` and in another folder. A deep path, longer than the system allows, gets 4 names that start with a byte below a slash. | A move keeps its source in the model, as a move that copies. On POSIX, `rules_cut_link` drops the `unlinkat` of a move between 2 hard links of one file. `rules_cut_listed` takes 2 texts of one entry as 2 links. `rules_cut_parent` takes a deep name that starts with a byte from a space to a slash as no name. |
| `lock` | The rows of `os_lock` and `os_unlock`. A free file gives 0, a held file gives 1. A refused call or a file that does not open gives -1 and no handle. A later lock works. | 3 files and 32 steps. A step is a lock, an unlock, or a lock with a refusal by `sweep_refuse`, of `malloc` or of the lock call of the system. The first step refuses. A file in a folder that is not there. | A step that must refuse refuses nothing, so the lock gives 0. |
| `refusals` | The values of a failure in the tables of `docs/extern/os.h.md`. A refused call of the system makes the function that needs it give its value of a failure. Then the same function works again. | 1 in 4 of the operations of `tests/rules/refusals_*.c`. For each operation, each call of its list is refused at 1, then 2, until no call is refused. A text of 1 to 15 bytes, and the flags of a write. On Linux and macOS, a durable move must flush the folder of each name, and gives -1 for a folder that it cannot open. Each second share of the seeds works in a folder past the path limit of the system. | `cut1` takes a refused result as a whole one. `cut2` keeps the refusal for the later run. |
| `watch` | The rows of `os_watch_start` and `os_watch_take`. | A folder of 4 levels and a depth of 1 to 3. 12 or 100 steps, each a new file, a change, a remove or a rename at a drawn level. Then the folder is removed or moved, or the folder beside it is moved. Last, a watch of an empty folder sees its remove. | `cut1` watches 1 level more. `cut2` does not make 1 change of 1 seed in 8. `cut3` ends the other folder. `cut4` starts a watch that must be refused on a good folder. |
| `children` | `docs/extern/os.h.md`, *The processes*. | A child of the rules program writes 6 parts of 1 to 200 bytes on its output and its errors, apart or not. It gets 0 to 999 bytes of any value, or 1 MiB, and tells their hash. A signal ends the first wait of the write, and a refused wait gives -1. The output ends 1 ms before the errors. It tells 4 variables, and the name of 1 is the start of a name of `unset`. Then a child that waits is closed, killed or freed. | `cut1` changes `errors_apart`. `cut2` unsets another name. `cut3` ends the child by its input. `cut4` starts a good program. `cut5` closes no input. `cut6` starts the child with signals. |
| `tree` | The rows of the files, the links and the folders of `docs/extern/os.h.md`, on a tree with links. | Steps of writes, folders, links, moves, removes, modes and times on 39 places of 3 levels. On Linux and macOS, 4 masks of the modes, and on Linux also an access list for new files in 1 seed of 4. On Windows, 1 of 2 links with a whole target leaves out the drive. The path gets a dot or more separators before its last name. Then the special paths of *The special paths of the tree*. On Linux and macOS, a folder above a deep tree grants only the search, except for a make. | On Windows, the builds `rules_cut_steps` and `rules_cut_second`. On Linux and macOS, 1 move that the model makes and the calls do not. |
| `search` | The row of `os_path_find`. | 24 searches of 2 names in 3 folders, by a generated `PATH` and `PATHEXT`, with empty items, items of no folder and a dot. | `PATH` is removed before the search. |
| `system` | The rows of `os_folder_base`, `os_get_processor_count` and `os_get_free_port`. | 16 states of the variables of the base folder: not there, empty, relative or whole. On Windows, the path that the registry keeps for the user. 4 sets of processors, each also with a refused call. 2 free ports, each with a listener. | The kind 0 in place of a good kind. |
| `output` | The row of `os_output_write`. | A text of up to 256 KiB to a pipe. On Linux and macOS, a signal ends its first write. Then 1 of 5 states: a console, a closed output, no output, a closed output with caught signals, or with a signal that waits. | The child writes the text of another number. On Linux and macOS also the build `rules_cut`. |
| `forms` | The form of a whole path of `docs/intern/windows/whole_form.c.md`. It runs only on Windows. | 64 paths of a drive, a network, a prefix or a device, with up to 3 names. A twin makes the form from the parts, and never reads the text. | 1 bit of the form of the twin. |
| `libraries` | The rows of `os_lib_open`, `os_lib_get_symbol`, `os_lib_close` and `os_lib_pin`. | 40 opens, closes and pins of 5 copies of a library, 2 of them below a path of more than 260 characters. In each seed that 16 divides, also 2 pins of 70 copies. A library that needs another one, before and after the other one is beside it, below a short and a long path. A bare name of a library of the system, for an open and a pin. Names that no library has. | Each pin must be refused. On Windows also the build `rules_cut_second`. |
| `stacks` | The rows of `os_thread_start` and `os_thread_stack_left`, and the ends of a commit. | A thread of a generated stack and the first thread use the stack down to 4096 bytes. A thread with a stack of 1 to 4096 bytes runs. On Windows, a larger guarantee lowers the count by as much. A child touches a byte of the last 64 KiB of a commit, and a byte past it. | The byte past the commit is in it. |
| `replace` | The row of `os_path_move`: a reader of the old file ends its read. | 40 versions of a file of up to 256 KiB, each with 1 byte value, move onto a file that 3 threads read. Each thread counts the moves before and after its read, so it knows which versions are right. | 1 byte in the middle of each version differs, as a read that mixes 2 versions. |
| `holders` | `docs/extern/os.h.md`, *The locks*, between processes. | Locks, unlocks and ends of 3 processes on 2 files with names of UTF-8. A process that the ended one started still runs, and the file of the lock can be removed. The path of each odd seed is longer than the system takes. | The build `rules_cut_steps`. |
| `rooms` | `docs/extern/os.h.md`, *The sockets*. | A datagram that fits its room or not. A wait with no datagram, which ends early in 1 draw of 2: Windows ends it, or a signal does. A datagram to a port with no socket, then a datagram back. A full connection, 3 writes on a connection that the other side ended, and a port with no listener. | On Linux and macOS, the build `rules_cut_steps`. On Windows, the build `rules_cut_second`. |
| `edges` | The rows of `os_watch_start` and `os_watch_take`. | 2 to 48 folders from before the watch, of which 1 goes. A folder of 1 to 3 levels that comes, gets a new name, a folder at the last level, and goes. No name comes past the depth or in the folder that went, but a folder whose name only starts the same stays watched. Files that come and go, and nobody takes the changes: 500 of them, then 2 times as many, at most 6 times. On Linux, the first count fills the queue. Each try also makes a folder, and a file in it must come later. | The take after the changes that do not fit must give 0. |
| `starts` | `docs/extern/os.h.md`, *The processes*. | Starts by a name, by a path, with no program or no folder, from threads at one time, or with no stream of the caller. A kill ends a read, a write and a wait with no bound or with a time past a multiple of 2^32 ms. On Windows, a wait on a process or on an event asks the system for its time in whole ms. Reads and waits of 0 to 4 ms, and a write to a full input. On Linux and macOS, a caught signal comes each 1 ms. A new process gets no open file of the layer, and none of the generated signals that the caller blocks or ignores. | The builds `rules_cut_steps` and `rules_cut_second`. On Linux and macOS also the build `rules_cut_start`. |
| `signals` | The rows of `os_signal_catch`, `os_signal_is_caught` and `os_process_signal`. | An interrupt, a termination or a hang-up to a child that works, hangs, or has a full output, or an output that a side closed. In 1 draw of 2, a second signal. For each seed with a rest below 4 by 16, first an interrupt that the start ignores. Then a second child ends at the flag. On Linux and macOS, a third child has a full output that gets room after 10 ms or 150 ms, while other signals come. In 1 draw of 3, `CreateThread` or `poll` fails in the child. | No second signal comes, and the child must end with 1. |

## The special paths of the tree

After its steps, the rule `tree` checks paths that the steps do not draw:

- The root of the drive or `/`.
- 2 folders below the current folder, and a durable move of a file from one to the other, by relative paths. A deep tree is no current folder.
- A null path for each call that takes one. The calls that change nothing come first, and the remove comes last. Thus a layer with a fault breaks the rule before it removes an entry.
- 6 entries with 0 to 2 separators at the end of their paths: a file, a folder, and 4 links to a folder. Each moves, comes back and goes. The targets are a name, a whole path, and a path from the root with no drive, by each separator. The target of a link must stay.
- 20 names, which *The drawn names* tells.
- A link to a folder that goes, a name of 300 bytes, and a path of separators past each limit.

### The drawn names

The first 2 names of a seed are `.` and `..`, and the others have 1 to 3 parts. The parts are letters, dots, a space, a colon, a stream, a device, a name near a device, and a byte that is not UTF-8.
A name starts at the current folder, at a folder of it, at the root, or on Windows at the drive. Some paths go through `.`, `..` or a folder with a dot at its end.

Each name gets a write, 2 moves and a remove. A call acts on the entry that has the name byte for byte, or it fails and changes no entry.
A list of the 3 folders and the sizes of the entries tell it. The rule holds no list of the names that Windows refuses.
A name with only plain parts must work.

The current folder is a folder of the tree for these names, so a fault of the layer removes no entry of another folder.

## The reach

Each rule writes the seeds that reach each kind of its inputs, as `docs/contributing/tests.md`, *Rules*, tells.

| Part | The kinds | The forced inputs |
| --- | --- | --- |
| `names` | A name of 255 bytes, a name past 255 bytes, a name of UTF-8. | A seed with a rest of 2 by 4 gets a name of 255 bytes. |
| `flags` | The lowest bit that is no flag, bit 31, other bits. The kind 0, the kind after `OS_FOLDER_LOCAL`, the kind `UINT32_MAX`, other kinds. | The rest of the seed by 4 below 2 forces the edge of the bits. The rest by 8 below 3 forces the edge of the kind. |
| `sizes` | A datagram of 0, of 1 past the most, and far past the most. Each edge of the stack, and other stacks. | The rest of the seed by 4 selects the edge of the stack. |
| `wrap` | The first size that wraps, and a size above it. | None. |
| `environment` | A backslash before a quote, a value with a space, a removal. | The first step sets a value with a backslash before a quote. |
| `memory` | A commit of each page, a second commit of no page, a second commit of more pages, a first commit of 0 bytes. | A seed that 4 divides commits each page. A rest of 1 by 4 makes a second commit of no page. A rest of 2 by 4 commits 0 bytes first, and a rest of 2 by 8 then commits 0 bytes again. On Windows, the test build `rules_cut_zero` calls `VirtualAlloc` for 0 bytes. |
| `files` | A write after the remove of a linked name, a read of a file, a move onto a file. A move between 2 names of one file. A remove of nothing, a hard link, a folder, the info of nothing. A move onto its own text, onto a case of ASCII, onto a case or a form of Unicode. A move between 2 links in 2 folders, of a link onto another file, and of a folder onto itself. A remove of a deep name that starts with a byte below a slash. | The first 7 steps of each seed. A write, a link and a move between the 2 names. Then a write, a link, a write after the remove of the linked name, and a move onto a file. Then each seed moves a link onto 4 texts. It also moves 2 links in 2 folders, a link onto another file and a folder onto itself, then writes and removes 4 deep names. |
| `lock` | An unlock, a held file, a refused `malloc`, a refused lock call, a free file. | The first step refuses. |
| `refusals` | A refused write, read, link, move or make, lookup, socket, thread or event, watch, process and signal. A folder past the path limit. | 8 seeds in a row try each operation, and 16 seeds in a row try each one in the 2 kinds of folders. |
| `watch` | A new, changed, removed and renamed file, a change past the depth, a burst, and each of the 4 ends. | The first 3 steps are a file at the last level of the depth, a file below it, and a file at the top. The rest of the seed by 4 selects the burst, and the rest by 16 selects the end. |
| `children` | Errors apart, errors in the output, an input past the pipe, a close, a kill, a free, a refused start. | A seed that 4 divides sends 1 MiB. The rest by 12 selects the end of the child that waits. A rest of 1 by 4 makes the refused starts. |
| `datagrams` | A datagram of the most bytes, a shorter datagram. | None. |
| `connections` | A 1-byte chunk, a stream of `STREAM_MOST` bytes. | The first chunk of each stream has 1 byte. A seed that 4 divides sends a stream of `STREAM_MOST` bytes. |
| `process` | A backslash before a quote, a quoted argument that ends in a backslash, an empty argument, a space or a tab. | The first argument of each child holds a backslash before a quote. The second holds a space and ends in a backslash, so Windows quotes it and doubles that backslash. The third is empty. |
| `tree` | A tree past the path limit, a refused write, a write that changes the execute bits. A make on a folder, on a file, on a link that hangs, and on a link to a folder with no right. A remove of a link, of a folder and of nothing. A move of a folder and onto an entry, a link with a target, one that hangs. A read-only file or folder, and a time before or after 1970. | A seed with a rest of 3 by 4 has a tree past the path limit. |
| `search` | A program of a folder, of the current folder and after other items. A search that finds nothing. A path of a program, and of no program. | None. |
| `system` | Each of the 4 states of `XDG_DATA_HOME` and of `HOME`. | None. |
| `output` | Each state of the output. | The rest of the seed by 5 selects the state after the pipe. |
| `forms` | Each kind of a path, and the root of a drive. | None. |
| `libraries` | A pin of an open library and of a closed one, the first time and again. | None. |
| `holders` | A free file, a held file, a write to a locked file, the end of a holder, and the 2 kinds of a path. | Each odd seed has the long path. |
| `rooms` | A datagram that fits its room, a longer one, a full connection, a port with no listener, a wait with an early end. | A seed that 16 divides connects to a port with no listener, since Windows takes 2 s for it. |
| `starts` | A read and a wait with an early end. | The rest of the seed by 4 selects the part: the names, the threads, the kills, or the times and the streams. In the last part, Windows ends each second read and wait early. |
| `edges` | A take with no change, and changes that do not fit. | 1 seed in 4 makes the changes that do not fit. |
| `signals` | Each signal, each state of the child, a second signal, an ignored interrupt, a child that ends at the flag, and a refused thread. | The rest of the seed by 4 selects the state. |

The rule `process` has 3 cuts. `cut1` drops the last argument. `cut2` adds 1 to the exit code. `cut3` writes 1 byte less of the input.

## The cuts

A cut puts back a fault that a rule found in `src`. The rule must then break, so the cut is the proof of the fault.
Only a test build sets a cut: a build of the layer that sets one with no `MOSL_TEST_BUILD` stops at an `#error`.

The test build `rules_cut_steps` sets these cuts:

| Cut | Rule | The fault |
| --- | --- | --- |
| `MOSL_CUT_DEADLINE` | `starts` | A time that wraps the clock ends a read and a wait at once. |
| `MOSL_CUT_LOCK` | `holders` | `os_lock` takes no path past the limit of the system on Windows. On Linux and macOS, it asks for a shared lock. |
| `MOSL_CUT_AGAIN` | `rooms` | On Linux and macOS, a signal ends a wait on a socket with -1. |
| `MOSL_CUT_HANGS` | `tree` | On Windows, a make of a folder on a link to nothing gives 0. |
| `MOSL_CUT_LINE` | `signals` | On Windows, the flag comes with no line. On Linux and macOS, a program that ends at the flag ends before its line. |

A run stops at the first broken seed. So 2 cuts in 1 build that break the same rule can hide each other.
The test build `rules_cut_second` thus sets the cuts whose rule breaks also with a cut of `rules_cut_steps`, and 1 more:

| Cut | Rule | The fault |
| --- | --- | --- |
| `MOSL_CUT_EARLY` | `rooms`, `starts` | On Windows, a wait that the system ends early ends the call. |
| `MOSL_CUT_DENIED` | `tree` | On Windows, a make of a folder on a link gives -1 when the user cannot open the target. |
| `MOSL_CUT_LIMIT` | `libraries` | On Windows, no library opens past 260 characters. |
| `MOSL_CUT_GIVEN` | `starts` | On Linux, a socket is open to a child process until a second call closes it. On macOS, it stays open to it. |

The test build `rules_cut` sets `MOSL_CUT_WRAP` for `wrap`, and `MOSL_CUT_WRITE` for `output`. With `MOSL_CUT_WRITE`, a signal ends a write on Linux and macOS with -1.

The test build `rules_cut_start` sets `MOSL_CUT_SIGNALS`. On Linux and macOS, a caught signal then cuts the start, and a start that fails gives a process.

## The scale

The rule `scale` counts the calls of each function of the sweep of the case, for each lookup of `t`.
The lookups are `os_folder_entry_size`, `os_folder_read_file`, `os_get_file_info` and `os_path_entry`.
It counts a function with `sweep_refuse`: it refuses the call 1, then 2, until no call is refused. The count of the calls is then the number of the last refused call.
The rule holds when each count is the same in the 2 folders.

A lookup in the folder of `t` alone must make 1 counted call or more. A count that reaches 32 calls gives -1. The counts differ by system, so `scale` has no digest.

## The limits

- On Windows, `files` accepts a refused move onto a name whose file lost a link. Both names must then still have a file, and the move must work after a remove of `to`.
  Each run writes how many of these moves were refused. More than 2 and a quarter of them break the rule, so a real fault does not hide there.
- `starts` counts the files that a new process gets. On Linux, it also does so while the system refuses each later change of the flags of a file. macOS makes a socket and sets its flag in 2 calls, so no rule can hold that no process starts between them.
- `tree` needs a file system that keeps the modes of a file, since a read-only file of Linux and macOS is a mode.
- The rule `clock` and the waits of `order` measure time. A wait that the system ends late still holds the rule, so a machine under load gives no fault.
- The cut of `wrap` is a build for Linux and macOS only. Windows does not round the stack, and it allocates before `CreateThread` refuses the stack, so `wrap` claims no allocation there. Each call of pthread in the start comes after its `malloc`, so no allocation also means no call of pthread.
- `refusals` names the calls of each system. A function can do its work without some calls, for example a move without `SetFileInformationByHandle`. The list marks such a call `may`, and the function must then do all of its work. The field `on` names the systems where the function must make the call. On such a system, a call that the rule never refuses breaks the rule. The field `most` limits the refused calls of 1 name, and `also` names a call that the rule refuses together with it.
- `order` waits with no bound after it sets the event, so a set that the event keeps lets the wait end. A lost set stops the run at the bound of the case.
- The rule `order` finds a mutex that does not keep a turn only if 2 threads run at the same time. The cut of `order` is on the lock of a file. It breaks a seed that takes a held lock again, and almost each seed does.
