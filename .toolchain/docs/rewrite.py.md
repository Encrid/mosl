# .toolchain/tools/rewrite.py

`rewrite.py` makes a changed copy of the code, for `test --branches`, for `test --leaks` and for the cases of `test` that state `fail`.
It holds the parts that these runs share.
`.toolchain/docs/branches.py.md`, `.toolchain/docs/leaks.py.md` and `.toolchain/docs/fail.py.md` tell what each run writes into the copy.

## The steps

1. `sources` finds each artifact that the build makes for this target.
   A configuration with the key `dumped` holds a narrower configuration: `sources` then finds only its artifacts: `.toolchain/docs/test.py.md`, *A changed run*.
2. It takes each file `.c` of `src` that such an artifact compiles, with its command `dump`: *The syntax tree*.
   A file gets 1 job for each different command, with no regard to the output of the command. Thus a variant with a different `defines` gets a tree of its own.
   It takes no file of an artifact whose kind has no step `each`, since such a kind compiles nothing. Its `flags` can be text that is no flag of the compiler.

   The command of an artifact with `inputs` holds `--embed-dir=<work>.inputs`, the folder of its stand-ins. Each artifact has a different folder.
   Thus 2 artifacts with `inputs` that compile 1 file give 2 jobs, and the key of both holds no `--embed-dir`.

   It also keeps the parts of all the artifacts that compile the file. A file of a project with no parts has no part.
   With `dumped`, the parts still come from each artifact of the whole configuration. Thus a file that the narrower configuration dumps keeps the parts of each artifact that compiles it.
3. `each` gives the jobs to `dumps`, which makes 1 tree for each key: *The kept trees*.
   It makes `{jobs}` trees at the same time: `.toolchain/docs/toolchain.toml.md`, *The jobs*.
   It gives each tree to the run, and gives the parts of the file with its result.
4. `united` joins the results of `found` for 1 file: the functions that each tree uses, and their declarations.
5. `copy_area` copies `src` and `include` into `<build>/<run>/tree.new`, and writes the area: *The area*. The run then writes its changes into the copies.
6. `settled` moves into `<build>/<run>/tree` only each copy that changed: *The tree*.

`test.py` then builds the copies, and runs the cases: `.toolchain/docs/test.py.md`.

## The tree

A run writes all its copies again each time, into `<build>/<run>/tree.new`.
`settled` then keeps each file of `<build>/<run>/tree` that has the same bytes, and replaces only the files that changed.
The cache of zig sees a new file of the same bytes as a change, and builds its artifact again.
Thus a file that did not change keeps its stamp, and a run after `test --build` builds nothing: `.toolchain/docs/test.py.md`, *main*.

`settled` keeps each folder of `tree.new`, also an empty one, so a flag `-I` of an empty folder still names a folder.
It removes the files and the empty folders that the run no longer writes, and removes `tree.new`.
It compares the names exactly. Thus on Windows, a file whose name changes only in case gets its new name.

A run that stops halfway leaves `tree.new`, and the next run writes it again from the start. Thus `settled` always moves a whole set of copies.
2 runs on one build folder at the same time share `tree.new`: run them one after the other, as the lanes do.

## The test sources

A test source is a file `.c` of `tests` that an artifact of the kind `program`, `library` or `archive` compiles.
The run of the leaks asks for the test sources: `.toolchain/docs/leaks.py.md`, *What it counts*.
The run of the branches asks for the test sources of each kind (`EVERY`), and copies none.
It takes only those that read a header with no probe: `.toolchain/docs/branches.py.md`, *A file with no probe*.
`copy_area` then copies the whole folder of each test source, so that a copy still finds a header beside it.
A source of a different kind, for example a module of a kind of the project, gets no copy and no count.

## The rename

A run can give a function that a file uses a new name, after the last `#include` of the file. For `free` and the count of `leaks.py`, the block is:

```c
[[maybe_unused]] static typeof(*free) c23b_l_free;
#pragma push_macro("free")
#undef free
#define free c23b_l_free
```

Each later use of the name calls the function of the new name, also a use of the name as a pointer.
No header sees the new name, because the headers come before the block.
If the last `#include` is in an `#if` that holds only lines of the preprocessor, the block comes after the `#endif` of that `#if`.
A `#line` after the block keeps the numbers of the lines.
At the end of the file, `#pragma pop_macro` gives each name its first meaning again. Then the run writes the function of each new name.

`found` finds the functions that a file uses, and their declarations. A function that the file defines does not count, unless it is in `callbacks`.
A use is a reference to a function. A variable with the name of a function, for example a local `free`, is not a use.

## The pointer variables

A library that loads its calls at run time declares each call as a global variable of a pointer to a function. volk for Vulkan is an example.
`found` also takes such a variable as a function, when `names` lists it and its type is a pointer to a function.
`pointed` reads the result and the parameters from the type `R (*)(P1, P2)`.
`split_top` cuts the parameters at the commas that no parentheses hold.

`typeof(*name)` is the type of the function for a function and for a pointer to it. So the rename and the result of `signed` are the same for both.
A file that assigns a value to a listed variable does not build, because the new name is a function. A call site only calls the variable.

`signed` gives the start of the function of a new name. It writes the type of each parameter as the declaration spells it, with no nullability mark such as `_Nullable`.
It also removes the calling conventions `cdecl`, `stdcall`, `fastcall` and `thiscall`, which change nothing on x86_64 and on aarch64.
Thus a `typedef` keeps its name, also a `typedef` whose type holds a calling convention, such as `LPTHREAD_START_ROUTINE`.
It stops on a function with `...`: `<name> takes a list of arguments of no fixed length`.

The result is the type of a call through a pointer to the function type, with an empty value of each parameter type.
For example, the result of `malloc` is `typeof(((typeof(*malloc) *)nullptr)((size_t){}))`. Thus a builtin that gives `size_t`, such as `fread`, builds too.

A call through a pointer reads no attribute of the declaration. Thus no attribute checks the empty values, for example the alignment of `aligned_alloc`.
The function of a new name calls its function as `(name)(a0, a1)`. Thus a macro with arguments of the same name does not apply, for example the C23 `memchr` of glibc.

## The writer

`writer` gives the text that ends each file `.c` of the count of `leaks.py`.
The probes of `branches.py` need no writer: `.toolchain/docs/branches.py.md`, *The hits*.

A `[[gnu::destructor]]` writes one line for the file, at the exit of the program and at the close of a library.
It copies the counts, and gives them to `c23_counts_keep` of `.toolchain/runtime/counts.h`, which writes the line: `.toolchain/docs/counts.h.md`.
The writer includes `counts.h` by its full path, `RUNTIME`, so the build of the copy needs no flag.
If `C23_LEAKS` is not set, it writes nothing. A wasm module gets no writer: `.toolchain/docs/leaks.py.md`, *The count in a file*.

On macOS, a `[[gnu::constructor]]` of each file opens its own library again, with `RTLD_NOLOAD` and `RTLD_NODELETE`.
Thus a closed library stays mapped, and it does not matter which code opens and closes it, for example a released library.
Then its destructor runs at the exit of the program, with the code of the library still in place.
The constructor finds its library with `dladdr`. It declares `dladdr` and `dlopen` with names of its own, so it includes no header.

## The area

`copy_area` writes `c23b_area.c` into the folder of the copies. The kind `wasm_module` adds it to each module of a run, with the key `probed`: `.toolchain/docs/presets.md`, *wasm_module*.
It defines `c23b_outcomes`, the area that a host reads, and `c23b_plan`, the plan of `fail` that a host writes: `.toolchain/docs/outcomes.h.md`, *The area*.
The area holds the addresses of the sections `c23b` and `c23l`, which the linker gives as `__start_c23b`, `__stop_c23b`, `__start_c23l` and `__stop_c23l`.
These 4 names are `[[gnu::weak]]`. Thus a module with no chunk in a section gets the address 0 for that section, and links.

## The syntax tree

A kind can state its own command `dump`: `.toolchain/docs/toolchain.toml.md`, *[kinds.\<kind\>]*. A kind with no `dump` uses `[rewrite] dump`.

`dump` runs `zig cc` with `-fsyntax-only`, and with the other flags of the artifact.
zig then writes an error ending with `FileNotFound`, because no object is made. `dumped` ignores only such an error.
If clang writes a different error, `dumped` stops: `the tree of <path> cannot be read:`, and the errors.
If the output is not JSON, it stops: `the tree of <path> is not JSON: zig ended with <status> and wrote <count> bytes, kept in <path>. Its last lines:`, and the last 5 lines of the errors of zig.
The file of the output then stays in the folder, with the suffix `.bad`.

`dumped` gives the output of the command to a file of its own in the folder of `<work>`. It reads the tree from that file, and removes it. Thus no pipe holds a tree.

The tree holds each header that the file includes, for example `windows.h`. Thus the tree of 1 file can be much larger than the file.
`parsed` reads that text in parts of 16 MiB, and reads 1 node of the top of the tree at a time. It keeps only these nodes:

- each node of the top that is in `src`, `include` or `tests`, whole;
- each declaration of a function, a variable or a `typedef` in a different file, with only its type and the types of its parameters.

`found` reads these declarations. Thus the memory of a tree holds mostly the code of the project, and not the headers of the system.
The dump writes the file of a location only when it changes. Thus `file_of_location` gives each location its file while `parsed` reads the text, in the order of the text.

A node can continue into the next part. `parsed` then reads the next part, and reads the node again from its start, with the file of the location before the node.
A tree that ends before the `]` of the top is not JSON.
If the machine has no memory for a tree, it stops: `the tree of <path> needs more memory than this machine has free`.

The dump sets `_FORTIFY_SOURCE` to 0. Then a call that the system would fortify, such as `snprintf`, does not read as a macro.
Without that macro, the headers of macOS declare a function such as `sprintf` as deprecated, which the compile of the file does not see.
Thus the dump has `-Wno-deprecated-declarations`: the dump reads the tree, and only the compile judges a deprecated function.

The run builds the files of `inputs` after the dump, so they do not exist yet.
zig gives an `#embed` of a file that does not exist no bytes and no error, and an empty array is an error of `-pedantic-errors`.
Thus `stood_in` writes a file of 1 zero byte for each file of `inputs`, into `<work>.inputs`.
The dump has `--embed-dir=<work>.inputs` in `{inputs}`. The syntax tree needs no byte of an input.
The build of the copies embeds the files that the run builds.

## The kept trees

The leaks run of Bridge has about 5800 jobs, as a test source gets a job for each variant of each artifact.
Most variants differ only by a `-D` that the file never reads. So `dumps` makes 1 tree for each key, and not 1 for each job.

`tree_key` gives the key of a job, a SHA-256 of these parts:

- the path of the source, and each flag of `dump` before `-o`, as `split` of `scan.py` writes it, but no `--embed-dir`;
- of the `-D` and `-U` flags, each macro that a file of the job names or can make with `##`, and each of `system_read`;
- of `-fPIC`, `-fpic`, `-fPIE` and `-fpie`, only the flag whose macro a file of the job names, such as `__PIC__`. `-fPIE` also defines `__PIC__`;
- no `-fvisibility=`, `-falign-functions` or `-falign-loops`, `CODE_ONLY`: they change the code that the compiler makes, and never a tree;
- no `-I` folder, unless a file of the job names `__has_include`, `__has_include_next`, `include_next` or `__has_embed`, `PROBES`;
- the path and the SHA-256 of each file that the source or a forced header includes or embeds;
- each name that the scan looks for, with the paths of the files that it finds, in order, also when it finds none;
- the files of each forced header, in the order of the folders, because the order decides which file clang reads;
- the SHA-256 of `rewrite.py` and of `scan.py`, `OWN`: a change of the code that reads a tree makes each tree again.

`.toolchain/docs/scan.py.md` tells the flags, the scan, and the macros of the headers of zig.
A common macro of a project that these headers also name, for example `DEBUG`, thus stays in each key.

The key holds the found paths of each name of the scan. So a new file that a name finds changes the key.
Thus a file that appears in a folder of `-I`, for an `#include` or for `__has_include`, makes the tree again.

When 1 name finds 2 files, the order of the folders selects the file. The key holds these files in that order, so a new order of the folders gives a new key.
A `-I` folder changes a tree only by the files that it gives. Thus the library, the archive and a test program that compile 1 source share 1 tree.
An embedded file of a stand-in has the path of its artifact, so each artifact that embeds it has a key of its own.

The scan reads an `#include` of a macro with a literal value, such as `#define VOLK_SOURCE "volk.c"`, as an `#include` of that file.
When `scanned` of `scan.py` gives `None`, or `unscannable` is true, the key is in `UNSCANNED`.
It is the whole command with no output and the SHA-256 of the source, after that mark.
Examples are a macro of no literal value, a `-D` of the macro, and `-include-pch`: `.toolchain/docs/scan.py.md`, *The include of a macro*.
Such a key holds no digest of the included files, so `kept_tree` makes its tree again in each run.
A missing source, or a missing forced header, stops the run with `the dump of <source> needs <file>, and it is not there`.

`kept_tree` keeps the tree of each key, after `parsed`, in `<build>/trees/<key>.json`. A later run with the same key reads it, and dumps nothing.
A file of the scan that changes, or a new file that a name of the scan finds, changes the key.
Thus `kept_tree` reads a kept tree only when the source, each file of the scan and each counted flag are the same.
`clean` removes the folder with the rest of `<build>`.

A read of a kept tree sets the time of its file to now.
At the end of the phase, `pruned` removes each kept tree that no run read for 14 days, `UNREAD_DAYS`, unless this run needs it.
It writes `the trees: removed <count> trees that no run read for 14 days`.
Thus the folder holds the trees of the recent runs only, also when the sources change often.

`read_tree` takes a file that is no JSON, for example after a loss of power, as not there. `stored_at` writes each kept file to a file of its own, then renames it. Thus 2 jobs of 1 key never read a part of a tree.

`kept_use` also keeps the result that a run takes from a tree, in `<build>/trees/<key>.<mark>.json`.
The mark is a digest of the names and the callbacks that the run looks for, and of `shared.py`. A run with the same key and mark reads the small result, and not the tree.
A tree with the headers of Windows can have 20 MB. A result that cannot be read or written is no error: the run takes it from the tree.
`branches.py` gives no mark, so `kept_use` keeps no result for it.

## The dump phase

A dump is work of the whole machine. So `kept_tree` takes 1 of the uses `dumps.0` to `dumps.<jobs - 1>` while it dumps: `one_of` of `.toolchain/docs/locks.py.md`.
Thus at most `<jobs>` dumps run at the same time on the machine, also those of other repositories and worktrees.
When each use is held, a run writes `the trees: waits for a use dumps, which other runs hold`, and waits.

`kept_tree` also takes the use `trees.<the last 2 characters of the key>` for each key that it dumps.
The lock of that use is in `<build>/trees/locks`, next to the trees that it guards.
A run that needs a key that another run of the same build folder dumps then waits for that key only, and reads its tree. It dumps it again only for a key of `UNSCANNED`.
A run of another worktree, or of another build folder, has its own trees. So it never waits for the key of this run.

At its end, the phase writes `the trees: waited <seconds> s for other runs`.
When it starts, the phase writes `the trees: <jobs> jobs need <trees> trees, <kept> of them kept from a run before, <jobs> at a time`.
`<kept>` counts trees, not results. It counts no key of `UNSCANNED`, since `kept_tree` dumps such a key again.
Then a thread of `Told` writes `the trees: <done> of <trees> made` each 30 seconds, `WHEN`, until the phase ends. Thus a long phase is never silent, also while 1 dump takes all the time.

## Limits

- A case that crashes, or that stops before its end, writes no line.
- A type that a declaration spells with a different attribute, for example `vectorcall` or `noreturn`, stops the build of the copy. So does a type name that the end of the file does not know, for example a `typedef` in a block.
- A file that 2 jobs read gets the functions that each tree uses. If a variant does not declare a function that a different variant uses, the build of the copy stops.
- Every file of the count writes with a `[[gnu::destructor]]`. A destructor of a library that `dlclose` unmaps on macOS would run at the exit of the program with its code gone. So on macOS each file keeps its own library mapped, and the destructor runs in place.

## Functions

| Function | Result |
| --- | --- |
| `tree(values, run)` | Gives the folder of the copies of a run, `<build>/<run>/tree`. |
| `new_tree(values, run)` | Gives the folder where a run writes its copies, `<build>/<run>/tree.new`. |
| `settled(values, run)` | Moves each copy of `new_tree` that changed into `tree`, and makes each folder of `new_tree` in `tree`. It removes the other files and empty folders of `tree`, and removes `new_tree`: *The tree*. |
| `file_of_location(item, state)` | Gives a location of the syntax tree the file that it is in, as `_file`. The dump writes a file only when it changes, so `state` holds the last file. |
| `is_ours(node, root)` | Tells if a node of the top of the tree is in `src`, in `include` or in `tests`, also through the expansion of a macro. |
| `top_node(node, root)` | Gives the node of the top of the tree that `parsed` keeps: *The syntax tree*. It gives `None` for a node that no run reads. |
| `parsed(path, root)` | Reads the syntax tree in the file `path`, 1 node of the top at a time, and keeps the nodes of `top_node`. |
| `is_macro(loc)` | Tells if a location comes from a macro. |
| `project_path(loc, root, tops)` | Gives the path of a location in `src` or in `include`, or `None`. With `tops` at `None`, it gives the path of a location in any folder of the project. |
| `dumped(command, root)` | Runs the command `dump`, and gives the syntax tree, with the file of each location. |
| `stood_in(artifact, mine)` | Writes a file of 1 zero byte for each file of `inputs`, and gives the flag `--embed-dir` of their folder, or no flag. |
| `compiled_rows(config, values)` | Gives each artifact of this target whose kind has a step `each`, with its kind and its values. |
| `sources(config, values, tests)` | Gives a job for each file `.c` of `src` that an artifact of this target compiles, and for each different command `dump` of the file. With the key `dumped`, only its artifacts give jobs: *The steps*. A job holds its command and the set of the parts of the file. With `tests`, it gives the test sources too: *The test sources*. |
| `key_counted(flag, files, memo, zig)` | Tells if a flag of a dump goes into the key of a job: *The kept trees*. `zig` is the first word of the dump. |
| `tree_key(root, command, memo)` | Gives the key of the tree of a job: *The kept trees*. |
| `Told(total)` | Counts the trees made. Its thread writes the count each 30 seconds: *The dump phase*. |
| `read_tree(path, key)` | Gives the kept tree of a key, and sets the time of its file to now. It gives `None` for a key of `UNSCANNED` or with no file. |
| `pruned(folder, keys)` | Removes each kept tree that is not of `keys` and that no run read for `UNREAD_DAYS`, and gives the count: *The kept trees*. |
| `kept_tree(root, folder, key, command)` | Reads the kept tree of a key, or dumps it and keeps it in `folder`. The dump holds the use of the key in `<folder>/locks`, and 1 use `dumps.<n>`. |
| `dumping(jobs, told, kept, width)` | Sets the count of the uses `dumps.<n>` to the jobs, and writes the first and the last line of the phase. It runs the thread of `told`: *The dump phase*. |
| `stored_at(path, value)` | Writes a value as JSON, by a rename. An error leaves no part of a file. |
| `mark_of(names, callbacks)` | Gives the mark of a run that looks for these names and callbacks. |
| `kept_use(root, folder, key, job, use, mark)` | Reads the kept result of a key and a mark, or gives `use` the kept tree and keeps its result: *The kept trees*. |
| `dumps(root, jobs, width, folder, use, mark)` | Gives the key of each job, and the result of `use` for the tree of each key, `width` keys at the same time. The count of the kept trees takes no key of `UNSCANNED`. Then it runs `pruned`. |
| `each(config, values, use, tests, picked, mark)` | Gives the result of `use(root, path, tree)` and the sorted parts of the file, for each job of `sources`, from `dumps`. With `picked`, only the jobs whose source and command pass this function get a tree. |
| `united(files)` | Gives 1 result of `found` for each file of `files`: the functions that each of its trees uses, their declarations and their ends. |
| `copy_area(root, where, more)` | Empties `where`, copies `src` and `include` into it, and writes `c23b_area.c`: *The area*. It also copies the folder of each path of `more` that is not in them. |
| `plain(kind)` | Gives a type of the syntax tree with each `typedef` replaced, if the dump gives it. The checks of `leaks.py` read it, for example to find a pointer. |
| `spelled(text)` | Gives a type as the declaration spells it, with no nullability mark and no calling convention that *The rename* names. |
| `declaration(node, typedefs)` | Gives the type of the result and the types of the parameters of the declaration of a function. A result whose type is a name of `typedefs` gets the type of that `typedef`. A result that is a pointer to a function, as `signal` of macOS gives it, is not `void`. It also gives the types of the parameters as the declaration spells them, for `signed`. |
| `split_top(text)` | Gives the parameters of a list, cut at the commas outside parentheses, with no `void`. |
| `pointed(node)` | Gives the declaration of a variable of a pointer to a function, as `declaration` gives it, or `None` for a different type. |
| `found(root, path, tree, names, callbacks)` | Gives the functions and the pointer variables of `names` that a file uses, as *The rename* tells, and the declaration of each of them. It also gives the end of the definition of each function of `callbacks` that the file defines and uses. |
| `directive(line)` | Gives the name of the directive of a line, an empty text for a blank line, or `None` for a line of code. |
| `included(text)` | Gives the byte after the last `#include` of a file, or after the `#endif` of the `#if` that holds it. |
| `signed(name, declaration, prefix)` | Gives the start of the function with the new name, and the call of the function `name` in it. The new name is `prefix`, then `name`. |
| `placing(text, at)` | Gives the line and the column of a byte. |
| `writer(values)` | Gives the text of the writer of a file, as *The writer* tells. `values` gives the path of the file, the size of its line, the number of its counts and the array of the counts. |
