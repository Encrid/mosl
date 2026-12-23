# .toolchain/tools/shared.py

`shared.py` holds what more than one tool uses.
The tools import it. It does not run alone.
When a tool imports it, `shared.py` sets the output and the errors of the tool to UTF-8.
Thus a tool writes each character on each system, also into a file or a pipe.
A tool that reads the output of a tool reads it as UTF-8.

## Constants

| Name | Value |
| --- | --- |
| `HERE` | The folder of `project.py`, which holds `.toolchain`, zig and the caches of zig. It is the default root. |
| `NAME` | The pattern of a variable: a name in braces, with an optional separator after a colon. |
| `KEYS` | The keys of a step, a case, a false variant, a helper, a step of a script, the claims, a source and a part. It also gives the keys of a kind of `[leaks.kinds]`. |
| `TAG` | The pattern of the tag of a release: `v<major>.<minor>.<patch>`, after an optional part in snake_case and `-`. |
| `SIDES` | The folder of `docs` that holds the documents of a folder: `extern` for `include`, `intern` for `src`, and `tools` for `tools`. |
| `UNSET` | The reason of each variable that the tools give with no value on this host: *Variables*. |

## Functions

| Function | Result |
| --- | --- |
| `die(why)` | Stops the tool with the message `<tool>: <why>`, where `<tool>` is the file name of the tool. |
| `known(table, what, where)` | Gives `table`. It stops if `table` has a key that `KEYS[what]` does not have. |
| `merged(into, more, name, whence, above)` | Adds the keys of `more`, the file `name`, to `into`, as the section *The configuration* tells. `whence` gives the file of each key. |
| `config(root, every)` | Gives the configuration of the project in `root`. It keeps only the targets of `[project] targets`, unless `every` is set. |
| `picked(whole)` | Gives the targets of `[project] targets`, or stops with a fault of `.toolchain/docs/project.toml.md`, *[project]*. |
| `held(path, folder)` | Tells if a path is the folder of a part, or is in it. |
| `part_of(config, path)` | Gives the part whose folder holds the path, or `None`. With nested folders, the longest folder wins. |
| `tables(config, values, name)` | Gives the table `[<name>]` of the configuration, then the table `[<name>]` of each file of its key `with`. It replaces the variables in each path, and stops if a file is not there. |
| `located(text, values)` | Gives the path of `text` in the root, after it replaces the variables. |
| `expand(text, values)` | Gives `text` with the value of each variable in place of the variable. |
| `expanded(items, values)` | Gives the items of a list with the value of each variable. |
| `files(root, patterns)` | Gives the files of `root` that match the patterns. Each file comes one time, in the order of the patterns. |
| `status(code)` | Gives an exit status as a decimal number and as a hexadecimal number. |
| `run(argv, root, env)` | Runs a command in `root`, and writes its output. It gives the command the environment `env`, or the environment of the tool. It stops the tool if the command fails. |
| `this_target(targets)` | Gives the target whose `runs_on` is this machine, or nothing. |
| `macos_sdk()` | Gives the path of the SDK of macOS and no reason, or no path and the reason, as the section *Variables* tells. |
| `sha256(data)` | Gives the SHA-256 digest of the bytes, in hexadecimal. |
| `variables(config, args, target, zig)` | Gives the variables of a build, as the section *Variables* tells. |
| `jobs_of(config, most)` | Gives the jobs of a run, as `.toolchain/docs/toolchain.toml.md` tells in its section on the jobs. |
| `free_memory()` | Gives the bytes of memory that the machine can still give, as *The free memory* tells. |
| `floor_of(config)` | Gives `[test] memory_floor`, or 2 GiB. It stops if the value is not a count of bytes: `[test] memory_floor is a count of bytes, 0 or more`. |
| `Room(floor)` | Lets a job start only when the free memory is at least the floor, or when no other job of the room runs. |
| `arguments(*valued, **flags)` | Reads the options of the command line. Each item of `valued` adds an option that has a value. An item can be a pair of the option and the type of its value, for example `('--copies', int)`. A third item is the action of `argparse`: with `('-k', str, 'append')`, the option can come more than 1 time, and its value is a list. Each item of `flags` adds an option that has no value. |
| `header(mark)` | Gives a pattern for the lines of `.toolchain/header.txt`, each one after `mark`, as the section *The legal notice* tells. |
| `project_name(config)` | Gives `[project] name`, as the section *The name of the project* tells. |
| `document(path)` | Gives the document of a file, as the section *The documents* tells. |
| `repository(root)` | Tells if the root is the top folder of a git repository. |
| `base(root, branch)` | Gives the base of `HEAD` against a branch, as the section *The files of the project* tells. |
| `ours(root, tests)` | Gives the files of the project, as the section *The files of the project* tells. |
| `report(faults, count, items)` | Writes the faults of a check, and ends the check, as the section *The report of a check* tells. |

## The configuration

`config` reads `.toolchain/toolchain.toml` of `HERE`, then `.toolchain/project.toml` of the root, if the root has it.
Then it reads each `.toml` file of `.toolchain/config` and of its folders, in the order of their paths.
`merged` adds each key of a later file to the configuration:

1. If the key names a table in the two files, `merged` merges the two tables in the same way.
2. Else, if the key names a list of tables in the two files, `merged` puts the two lists together.
3. Else, if an earlier file has the key, the tool stops.
4. Else, the key and its value go into the configuration.

In a list of tables, the tables of the earlier file come first.
The message names the later file, the full key and the earlier file, for example `project.toml states variables.language, and toolchain.toml states it too`.
The name of a file is its path from `.toolchain`, for example `config/sources.toml` or `config/media/video.toml`.

## Variables

`variables` gives the values in this order. A later value replaces an earlier value with the same name.

1. The variables that the tools give: `root`, `build`, `home`, `dist`, `out`, `target`, `python`, `zig`, `toolchain` and `macos_sdk`.
2. The keys of the target.
3. The keys of `[variables]`. The tool stops if a key has a name of step 1 or of step 2.
4. With `--debug`, the keys of `[debug]`.
5. The values of `--set`. The tool stops if `[variables]` does not have the name.

`build` is `--out`, or `[build] folder` in the root.
`dist` is `<build>/<target>`, or `<build>/<target>-debug` with `--debug`. It holds the deliverable that the build composes.
`out` is `<dist>/scratch`. It holds each built artifact, and the scratch of the tests.

`toolchain` is the folder `.toolchain` of the tools that run, and not of the root. Thus a project of the tests, whose root holds no toolchain, still reaches the files of the toolchain.
The messages are `[variables] names a built-in variable or a key of a target: <names>` and `--set <name>=<value>: [variables] has no <name>`.

`macos_sdk` is the output of `xcrun --show-sdk-path` on a macOS host. It has no value in each other case, and `UNSET` keeps the reason:

| Case | Reason |
| --- | --- |
| The host is not a Mac | `this host is not a Mac` |
| `xcrun` does not start | `xcrun did not start` |
| `xcrun` fails, or gives no path | `xcrun gave no path` |

Thus a build of a macOS target on another host works, until a text uses `{macos_sdk}`.

## Expansion

`expand` replaces each variable of a text with its value. If the value contains variables, `expand` replaces them too.
A list value in a text needs a separator: `{<name>:<separator>}`. `expand` joins the items with the separator.
`expanded` replaces a list variable that is a full item of a list with all its items.
`expand` stops the tool if a variable has no value, or if a list value in a text has no separator.

A variable that `UNSET` names stops the tool with its reason: `{macos_sdk} needs a macOS host with xcrun: <reason>`.

## The options

`arguments` reads the options `--root`, `--target`, `--part`, `--group`, `--tag`, `--debug`, `--out` and `--set`.
A tool adds its own options:

- `arguments('--commits')` adds the option `--commits <value>`. Its value is in `args.commits`, or `None` if the option is not given.
- `arguments(pack='--pack')` adds the option `--pack`, with no value. `args.pack` tells if the option is given.

The default of `--root` is `HERE`. `arguments` makes the root an absolute path.
`--part` can be given more than one time. `args.part` is the list of its values, or `None`. `--group` and `args.group` act the same way.

`--tag <tag>` takes the tag of a release, and matches it with `TAG`.
A tag `<part>-v<major>.<minor>.<patch>` adds `<part>` to `args.part`. A tag `v<major>.<minor>.<patch>` adds no part.
`arguments` stops on a different tag: `the tag <tag> is not v<major>.<minor>.<patch> or <part>-v<major>.<minor>.<patch>`.

## The legal notice

`header` reads `.toolchain/header.txt` of `HERE`, and gives a pattern for each line of it:

1. It writes `mark`, a space and the line. For an empty line, it writes `mark` only.
2. `<year>` matches a year as `.toolchain/docs/header.txt.md` gives it.
3. `<holder>` matches any text. A line with `<holder>` matches one time or more.

`text.py` gives the mark `#`. `style.py` gives the mark `**`, and adds `/*` before the notice and `*/` after it.

## The name of the project

`project_name` gives the value of `name` in `[project]` of `.toolchain/project.toml`.
If the value is empty or not there, it stops the tool with the message that `.toolchain/docs/project.toml.md`, *[project]*, quotes.

## The documents

`document` gives the path of the document of a file, from the first folder of the path:

- The document of `include/<path>` is `docs/extern/<path>.md`.
- The document of `src/<path>` is `docs/intern/<path>.md`.
- The document of `tools/<path>` is `docs/tools/<path>.md`.
- A file `.gitkeep`, and a file of a different folder, have no document. Then `document` gives `None`.

The check of the layout and the check of the cover use `document`.

## The files of the project

If `repository` tells that the root is the top folder of a git repository, `ours` asks git for its files.
These are the files that git tracks, and the files that git does not ignore.
Else, `ours` walks the folders of the root, as `.gitignore` tells: it skips `build` at the root, and each `__pycache__`.
`ours` gives only the files that exist, as paths from the root.
It leaves out the files of `tests`, and of `.toolchain/tests` in the repository `mc23t`. Thus no check reads the tests of the project or of the toolchain.

With `tests=True`, `ours` keeps the files of `tests`, and leaves out only `.toolchain/tests`. The check of the retired words uses it.

`repository` asks `git -C <root> rev-parse --show-toplevel` for the top folder of the repository of the root.
Thus a project in a folder of a different repository, for example a case in `build`, is not a repository.
The check of the commits also uses `repository`.

`base(root, branch)` gives the last commit that `HEAD` shares with `origin/<branch>`, or with `<branch>` if git gives no such commit.
It gives `None` if git gives neither. The check of the commits and the scope use it.

## The report of a check

Each check tool ends with `report`. `faults` is the list of the faults, one line for each fault.
`count` is the number of the things that the check read, and `items` is their name. Its default is `files`.

1. `report` writes each fault on its own line.
2. If there is a fault, it writes `faults: <number>`, and the check ends with the status 1.
3. Else, it writes `no fault in <count> <items>`, and the check ends with the status 0.

A check gives its faults in the order of the paths and of the lines, unless its document gives another order.

For example, the check of the commits gives `items='commits'`, and writes `no fault in 12 commits`.

## The free memory

On Windows, `free_memory` gives the least of the free physical memory and of the free commit of `GlobalMemoryStatusEx`.
On Linux, it gives `MemAvailable` of `/proc/meminfo`. On macOS, it gives the free, inactive, speculative and purgeable pages of `vm_stat`.
It gives nothing on another system.

When the variable `C23_FREE_MEMORY` holds a count of bytes, `free_memory` gives that count, so a case can set the free memory.
If the variable holds something else, the tool stops: `C23_FREE_MEMORY is <value>, and it must be a count of bytes`.
