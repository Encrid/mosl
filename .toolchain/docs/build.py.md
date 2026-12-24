# .toolchain/tools/build.py

`build.py` builds the artifacts of the project into the scratch folder, and lists them in `package.txt`.
It then composes the deliverable into the folder `dist`.
With `--pack`, it also puts the deliverable into a zip file. With `--join`, it joins the zips of the targets of a part.
`test.py` uses its functions `build`, `prepared`, `ready`, `made` and `kept`. `rewrite.py` uses `artifacts` and `planned`.

## Functions

| Function | Result |
| --- | --- |
| `tools(config, values)` | Finds each program of `[tools]`, and sets its variable. |
| `leb(n)` | Gives a number as an unsigned LEB128, the format of the numbers of WebAssembly. |
| `rooted(values)` | Gives the values with the paths of `{sources}`, `{include}`, `{output}`, `{objects}`, `{link}` and `{archives}` from the root. |
| `run_in(step, values)` | Runs the command of a step in its folder `cwd`, with `rooted` values, as *Steps* tells. |
| `do(step, values, unstamped)` | Does one step of a kind. |
| `put(path, source)` | Writes a copy of `source` only if it is not there or is different. Then it gives the copy the mode of `source`, as *The deliverable* tells. |
| `moved(path, tree)` | Gives the path in `tree` for a path of `src` or of `include`, and for each other path that `tree` holds. Else it gives the path. With no tree, it gives the path. |
| `output_of(config, values, artifact)` | Gives the variables of one artifact with its expanded `name`, and the path of its output file. |
| `planned(config, values, artifact, tree)` | Gives the kind and the variables of one artifact, as steps 1 to 4 of *Artifacts* tell. |
| `built(config, values, artifact, tree)` | Builds one artifact with the runner `mpbt`. It gives the name of the artifact and its files. |
| `wrote(name, output)` | Stops if the steps of an artifact did not write its output. |
| `compiled(kind, mine)` | Runs the step `each` of the kind once for each source, and sets `{objects}`: *Each source*. |
| `specified(config, values, artifact, tree)` | Writes the spec of one artifact for the runner `zig`, and gives its path and its values. |
| `arg(kind, value, prefix)` | Gives one argument of a step of the graph: `.toolchain/docs/graph.zig.md`. |
| `changed_in(root, tree, memo)` | Gives each file of the tree with other bytes than the project, or with no file in the project: *The key of a compile*. |
| `reach(root, source, flags, memo)` | Gives each file that a source includes with these flags, or `None` when the scan cannot tell, also when `unscannable` of `scan.py` is true. |
| `shaped(mine, number, memo)` | Gives the path, the `-I` folders and the `-D` flags of the compile of one source: *The key of a compile*. |
| `object_names(sources)` | Gives the name of the object of each source: its file name, and its number too when 2 sources have 1 name. |
| `marked(item, source, name)` | Gives the argument of the graph for one item of the step `each`: the source, `{object}`, `{deps}`, or a text. |
| `reached_modules(start)` | Gives the path of a Python file and of each module next to it that it imports, and that they import in turn. An import inside a function counts too. It looks only for `<name>.py` next to the file: *The runner zig*. |
| `own_modules()` | Gives `reached_modules` of `build.py`. |
| `filled(text, values)` | Tells if each variable of a text, and of its values in turn, has a value that is not unset. It is false for a list in a text with no separator, and for a variable that holds itself. |
| `filled_items(items, values)` | Replaces the variables of each filled item, as `expanded` does, and drops each other item. |
| `named_files(steps, mine, root, out, given)` | Gives each file that a filled argument of a step names, from the folder of `cwd`. It drops the first filled item of the program, so an unset variable in the program drops no argument. The other items of a list variable in the program stay. A step with `cwd` gets `rooted` values. It gives a file of `given` with no other test, and skips the files in `{out}`. |
| `artifact_step(plan, index, makers, values, memo)` | Gives the steps of the graph for one artifact, and the files that it links and that are not there: *The runner zig*. |
| `graphed(config, values, chosen, tree)` | Builds the artifacts of `chosen` with the runner `zig`: *The runner zig*. It gives the name and the files of each artifact. |
| `one(spec)` | Does the steps of one artifact from its spec, as `build.py --one` asks. |
| `runner(config)` | Gives `[build] runner`, or `zig`. It stops on a different value. |
| `packaged(config, values, made)` | Writes `package.txt`. |
| `leaked(values, kit)` | Stops if a file of the deliverable `kit` holds the folder of the project or of the build, as *The zip* tells. |
| `packed(config, values, kit)` | Writes the zip of the deliverable `kit`, after `leaked`. Then it writes the path of the zip and the names in it. |
| `artifacts(config)` | Gives each module of `[[modules]]` over the defaults of `[module]`, then each artifact of `[[artifact]]`, and after each one its variants. In a project with parts, it gives them in the order of `ranked`. |
| `ranked(config)` | Gives the rank of each part in the order of the build, as *Parts* tells. |
| `path_defines(config)` | Gives the `*_PATH` macros of the test libraries, for the variable `paths`. |
| `archives(config, values)` | Gives the path of each shipped archive, from the output folder. |
| `prove(config, values)` | Proves the package, as *The package proof* tells. It does nothing if `[package]` has no `proof`. |
| `composed(config, values, leave)` | Composes the deliverable, as *The deliverable* tells. It gives the files of the deliverable. `leave` is the value of `--leave`, or `None`. |
| `part_table(config, part)` | Gives the table `[parts.<part>]`, as *Parts* tells. It stops if the part or a part of its `uses` is not there, or if the table is not complete. |
| `owned(config)` | Stops if an artifact or a table of `[compose]` does not state its part as *Parts* tells. |
| `needed(config, parts)` | Gives `parts`, and each part that they use, directly or through a different part. |
| `kept(config, parts)` | Gives the configuration with only the artifacts and the tables of `[compose]` of `parts`. |
| `viewed(config, part)` | Gives the configuration of one part as the configuration of a project, as *Parts* tells. |
| `views(config, parts)` | Gives the configuration of each part of `parts`, or of each part of the project with no `parts`. A project with no part gives its own configuration. |
| `joined(args)` | Runs the command `join`, as *The join* tells. |
| `prepared(args, here)` | Gives the configuration and the variables, as steps 1 to 8 of *build* tell. It sets the variable `paths` with `path_defines`. |
| `ready(args, here)` | Does the steps 1 to 10 of *build*, and gives the configuration and the variables. |
| `made(config, values, tree, tests)` | Builds each artifact and writes `package.txt`: step 11 of *build*. It gives the name and the files of each artifact. With `tests` false, it skips an artifact with `test = true`. |
| `build(args, here, tests)` | Does all the steps of a build. With `here`, it stops if the target does not run here. With `tests` false, it builds no test artifact. |
| `main()` | Runs the commands `build`, `pack` and `join`. It builds only the shippable artifacts, composes the deliverable, and after a `pack` makes the zip and proves the package. |

## build

`build` does these steps:

1. It reads the configuration.
2. It takes `--target`, or the target of this machine.
3. It stops if no target runs here and `--target` is not given: `no target runs on <system> <machine>: name one`.
4. It stops if the configuration does not have the target: `no target <target>; the targets: <targets>`.
5. With `here`, it stops if the target is not the target of this machine.
6. It sets the caches of zig to `[build] cache` of `HERE`.
7. It stops if the pinned zig is not there: `zig <version> is neither fetched nor on the path`.
8. It makes the variables, and checks the parts. With `--part`, it keeps the parts of `needed`. `prepared` does the steps 1 to 8.
9. It checks that each source is fetched.
10. It finds the tools, and takes the dependencies.
11. It builds each artifact with the runner of `[build] runner`, and writes `package.txt`.

The command `build` and the command `pack` build only the shippable artifacts. Step 11 then skips an artifact with `test = true`, which only `test` builds.

The caches of zig are the variables `ZIG_GLOBAL_CACHE_DIR` and `ZIG_LOCAL_CACHE_DIR` of the environment.
The commands of the steps and of the cases get them too.
Each variable is a whole path, so a zig that runs in another folder, as a step with `cwd` does, writes no cache there.
It is made from the text of the path with `os.path.abspath`, and not from the disk.
On Windows, `Path.resolve` can give a different text while another process makes or removes the folder.

`tools` stops if a program is not there: `the tool <name> is not at <path>`.

## main

With `--join`, `main` only joins the zips: *The join*.
Else `main` builds, then writes the path of each artifact.
Then for each configuration of `views`, it composes the deliverable with `composed`, and gives it the value of `--leave`.
With `--pack`, it then writes the zip with `packed`, and proves the package with `prove`.
Thus a project with parts gets a deliverable, a zip and a proof for each part.

## The runners

`[build] runner` names the runner of the build: `.toolchain/docs/project.toml.md`, *[build]*.
The 2 runners make the same files.

| Runner | Work |
| --- | --- |
| `mpbt` | `built` makes each artifact in its turn, and does each of its steps each time. |
| `zig` | `graphed` writes a graph of steps for `zig build`. zig runs only the steps whose inputs changed, and runs the steps that do not wait for each other at the same time. |

`runner` stops on a different value: `[build] runner: <value> is not a runner: mpbt zig`.

## The runner zig

`graphed` writes the graph `{out}/obj/graph.json`, and runs `zig build` with `-j<jobs>`, `.toolchain/graph.zig`, `-Dgraph=<graph>` and `--prefix {out}`.
`-j<jobs>` limits the steps that run at the same time: `.toolchain/docs/toolchain.toml.md`, *The jobs*.

`.toolchain/docs/graph.zig.md` tells the form of the graph.
`graph.zig` is the same file for each project, so zig builds it only once for each version of zig on a machine.
For each artifact, `specified` writes `{work}.json`: the values of the artifact, and its steps with their variables replaced.
It writes the spec only when its text changes, because zig runs a step again when an input has a new time of change.
The spec holds each value but `jobs`, since `jobs` follows the free memory of each run and changes no output.
The graph has these steps:

1. For each source of a kind with `each`, the command of `each`. Its input is the source, and its output is `{object}`.
   `{deps}` names the headers of the source, and zig takes them as inputs too.
2. For each artifact, `python build.py --one <spec>`. Its inputs are the spec, the objects, and the files of `{sources}`, `{link}`, `{archives}` and `{runtime}`.
   Its output is `{output}`. Each folder of `{inputs}` is an input too, after the prefix of the item.
   The files of `{sources}` and of `{runtime}` are inputs of the kind `input`, and no arguments.
   Windows refuses a command of more than 32767 characters.
3. For each artifact, a step that copies its output to its path in `{out}`.

A file of `link` or of `archives` that a different artifact of the build makes is the output of the step of that artifact. Thus the step waits for it.
zig hashes the content of each input. A step whose command and inputs did not change does not run again: zig gives its output from its cache.

In each step of 2, `build.py` is an input of the kind `file`. Each other module of `own_modules` is an input of the kind `input`.
`build.py` imports `scan.py`, and not `rewrite.py` or `locks.py`. Thus a change of the tree cache builds no artifact again.

Each file of `named_files` for the steps that `one` does is an input of the kind `input` too. So is each module of `reached_modules` of each such file that ends in `.py`, but no module in `{out}`.
Thus a step of 2 runs again, also with a kept local cache of zig, when one of these files changes.

The case of `tests/shared/cases/build/step_inputs.toml` proves it with `tests/build/step_inputs.py`, over generated folders of tools and kinds. Each false row cuts one part of `build.py`.

A file that a script opens by a path that no argument and no import names is not an input. The program of a step is not an input either.
`reached_modules` does not follow a package, `import a.b`, `from . import <name>` or `python -m`. It does not read the imports of a file that does not parse.
It parses the bytes of each file, so a byte order mark or a coding line does not stop it.

A step must write only in `{out}`. A file that it writes in a different folder, and that an argument or an import names, is an input of the next build. Then the step can run again on each build.

## The key of a compile

zig finds a step in its cache by the text of its command, the path of each input file, and the name of each output.
The content of an input only tells if a step of the same key is still good. So 2 compiles of 1 file share 1 object only with the same command.
`shaped` gives each compile the command that the clean build of the file has, when the file reads nothing that differs:

- A `-D` of `defines` goes only to a source that names its macro in the files that it includes, or can make it with `##`.
  `reach` finds these files with `reached` of `scan.py`, and `macro_used` of `scan.py` reads the names.
  `reach` gets the `-D` flags of `defines` too, so a `-D` of the macro of an `#include` keeps the whole command.
  `.toolchain/docs/scan.py.md`, *The scan*, tells both.
  Thus a variant compiles again only the files that read its `-D`, and a module of 1 shared file compiles that file 1 time.
- `system_read` of `scan.py` keeps each `-D` that a header of zig can read, for example `NDEBUG`, `UNICODE` or `NOMINMAX`.
  The scan does not read such headers: `.toolchain/docs/scan.py.md`, *The headers of zig*.
  Thus the `-D` of a common macro, for example `DEBUG`, goes to each source when these headers name it too.
- In a tree, a source compiles from the project, with its folders, when each file that it includes has the same bytes there.
  `changed_in` finds each file of the tree with other bytes, or with no file in the project.
  Thus the tree of `fail`, `branches` or `leaks` compiles again only the changed files, and the files that include them.
  Such a source names its file by its path in the project, as in `__FILE__`.
- These keep the whole command: an `#include` that the scan cannot read, a missing forced header, `-include-pch`, and `inputs`.

`object_names` names each object after its source, so the object of a file has the same name in each artifact.
The rule case of `tests/shared/cases/build/shape.toml` checks that each command of `shaped` preprocesses to the text of the whole command.

`build.py --one` runs `one`. It does the steps of the kind in order with `do`, as the runner `mpbt` does, with `{output}` at the file that zig gives.
After `zig build`, `graphed` copies the files of `beside`.
A step that fails stops `zig build`. Then `run` writes the command `zig build`, its status and its output, which names the command that failed.
The first `zig build` of a version of zig on a machine takes longer, because zig builds its build runner into its global cache.

## Artifacts

`built` does these steps for an artifact. `planned` does the steps 1 to 4:

1. If the artifact gives a `target`, it uses the keys of that target and its name as `{target}`.
2. It replaces the variables of the name, and finds the sources. In `sources`, an item that is only a list variable gives the patterns of that list.
3. It stops if no file matches the sources: `no file matches the sources of <name>`.
4. It sets `{output}`, then `{work}`, `{sources}`, `{defines}`, `{include}`, `{link}`, `{archives}` and `{manifest}`, then `{flags}`, which can use them.
   `{flags}` holds the `flags` of the kind, then the `flags` of the artifact.
   For the build of a changed copy, `tree` names its folder. Then it sets `{tree}`, and `{flags}` also holds the `probed` of the kind.
   With `inputs`, it also sets `{inputs}`: a folder after `--embed-dir=` for each file of the key.
   A file that is not there stops the build before it: `<file> is not there, and <name> reads it`.
5. It makes the folder of the output, and the folder `obj`.
6. With `each`, `compiled` runs the step `each` for each source: *Each source*.
7. If a file of `link` or of `archives` is not there, it does the `unlinked` steps of the kind.
8. Else, it does the `steps` of the kind, and copies the `beside` files into the folder of the output.

The runner `zig` does the steps 6 to 8 in the graph: *The runner zig*.
There, a file of `link` that a different artifact of the build makes counts as there.
With `inputs`, each input is an input of the step: `zig build` makes it before, and runs the step again when it changes.

With a tree, step 4 changes each path that is in `src` or in `include`, for the sources and the folders of `include`.
It gives the copy of the path in the tree.
`test --branches` builds so, from the copy with the probes: `.toolchain/docs/branches.py.md`.

An artifact with a `target` stays in the output folder of the build.
Thus a build for one target can make a file for a different target, for example a library for each system.

The `steps` of a kind must write `{output}`. Else the build stops: `the steps of <name> wrote no <output>`.
The `unlinked` steps write no `{output}`.

A kind with no `unlinked` steps stops `built` if a file of `link` is not there.
The message is `<file> is not there, and <name> is linked with it`.
An artifact that is not linked gives no file. `built` writes `compiled, not linked: <name>: <file> is not there` for it.

## Modules

`[[modules]]` of `project.toml` declares the test modules of the folder `built`.
Each module is an artifact over the defaults of `[module]`. A row states only what differs: a `name`, and `sources` or `defines` when they are not the defaults.
A row can carry `variants`, like an artifact.

`path_defines` makes the variable `paths`: a `*_PATH` macro for each library with `path = true`, and `BUILT_DIR` and `BUILT_SUFFIX`.
The library can be in any `folder`, or in none.
The macro is the name of the artifact in upper case, with `-` as `_`, and `_PATH` at the end.
Its value is the output path of the artifact. An artifact's `defines` splices `{paths}` to get every macro.

## Each source

With the runner `mpbt`, `compiled` runs the step `each` of the kind once for each source, in the order of `{sources}`.
`{object}` is `{work}/<number>.o`, and `{deps}` is the same path with `.d` in place of `.o`. `<number>` is the place of the source, from 0.
Each of these paths is from the root when `{out}` is in the root. Thus an archive names its members with no folder of the machine.
`{objects}` then gives the objects in the same order.

## Steps

`do` does the actions of a step in this order: `run`, `section`, `contains`, `copy`, `rename`.
A step with a key that `KEYS['step']` does not have stops the tool.
`copy` and `rename` take their paths from the root.

With `cwd`, `run` runs in that folder, with the whole paths of `.toolchain/docs/project.toml.md`, *[kinds.\<kind\>]*.
`graphed` gives `zig build` the caches of zig, which are whole paths, so each step gets them.
`do` stops if the folder is not there: `<folder> is not there, and a step of <name> runs in it`.

A `section` step adds a custom section of WebAssembly to the end of the output.
The section is the byte 0, the size of the content, then the content.
The content is the size of the name, the name, then the text.
Each size is an unsigned LEB128:

```pseudo
FUNCTION leb(n : INTEGER) RETURNS STRING
   DECLARE out : STRING
   DECLARE low : INTEGER
   out <- ""
   REPEAT
      low <- n MOD 128
      n <- n DIV 128
      IF n > 0 THEN
         low <- low + 128
      ENDIF
      out <- out & CHR(low)
   UNTIL n = 0
   RETURN out
ENDFUNCTION
```

A `contains` step stops the tool if the output does not hold the text: `<output> does not hold <text>`.

## package.txt

`packaged` writes `<out>/package.txt`:

```text
package <project>
target <target>
<digest>  <file>
```

`<project>` is the name that `shared.project_name` gives.
It writes a line `<digest>  <file>` for each file that the build made, one time for each file, but not for an artifact with `test = true`.
The path of the file is from the output folder of the target.

## The deliverable

The build makes each artifact in the scratch folder `out`. A built binary is not a deliverable.
`composed` gathers the deliverable into the folder `dist`, beside `scratch`. It copies into `dist`:

1. the output of each shipped artifact, and its `beside` files, at the top of `dist`,
2. each header of `headers` of each table of `[compose]`, in the folder `into`, at its path from the folder `from`,
3. each asset of `assets` of each table of `[compose]`, at the top of `dist`.

It also copies `license`, and `license` of each folder of `third_party`, at their paths from the root.
The deliverable of a part holds only the licences of the folders of its `third_party`.
The deliverable of a part also holds its readme, `docs/usage/<folder>.md`, as `readme.md` at its top.
`composed` stops if such a folder has no licence: `third_party/<folder>/license is not there, and the deliverable needs it`.
`composed` writes the path of each file of the deliverable.
`.toolchain/docs/project.toml.md`, *[compose]*, tells the keys `from`, `headers`, `into` and `assets`.

With `--leave <name>`, `composed` does not copy the file `<name>` into `dist`, and does not write its path.
`<name>` is a path that `composed` writes, for example `license`.
`composed` stops if the deliverable holds no such file: `--leave <name>: the deliverable holds no <name>`.
Thus the false variant of a case can make a zip that lacks one file.

A program can call `composed` after `prepared` alone, with no step of `ready`.
Thus `from` and `into` can use the variables of `prepared`, but not the variable of a source, of a dependency or of a tool.

Each file that `composed` copies into `dist` keeps the mode of its source, with `put`. So a program of the deliverable keeps its execute bits.
`put` also lets the owner write the copy, so a later build can replace it.
On Windows, a file has no execute bit: the name `<name>.exe` makes a program.

## The zip

`packed` writes one file, `<build>/<project>-<target>.zip`, in the output folder and not in the folder of the target.
`<project>` is the name of the project, or the name of the part in the configuration of a part.
It puts each file of the deliverable `kit` into the zip, at its path from `dist`, with the mode of the file.
So the zip is the deliverable that `composed` made, and `fetch` gives a program of the zip its execute bits: `.toolchain/docs/fetch.py.md`, *Archives*.
`packed` writes the path of the zip, then the name of each file in the zip.

Before it writes the zip, `packed` reads each file of the deliverable.
It stops if a file holds the folder of the project or the folder of the build, with `/` or with `\`: `<file> holds <path>, a path of the machine that built it`.
Thus a package does not depend on the machine that built it, for example a library that names another library by its path.

## The package proof

`[package] proof` names a source that uses only the package.
After a `pack`, `prove` reads it, so a project proves that its package is enough to build against.
In the configuration of a part, `[package]` is `[parts.<part>.package]`. Thus each part has its own proof.

`prove` extracts the zip into `<out>/proof`, so nothing of the source tree is there.
It builds the proof source as a program, with the headers of the package and each shipped archive, in `<out>/proof/host`.
It puts the folder `include` and each sub-folder of `include` on the include path. So the proof finds a header in any folder of the package.
It runs the program if the target runs here, and `shared.run` stops the tool if the program does not end with 0.
It then writes `package proof: <project> ran`, or `package proof: <project> built` when the target does not run here.

`archives` gives the shipped archives that the proof links.
`[package] link` names more files that the proof links, after the shipped archives.
Such a file is not in the package, for example an archive of a different project that `[[source]]` fetches.
`prove` expands each name with the variables of the build, before it gives the proof its own `out`.

`[package] include` names more folders for the include path of the proof, after the folders of the package.
Such a folder holds headers that the headers of the package include, for example the headers of a different project.
`prove` expands each folder in the same way.

## Parts

`.toolchain/docs/project.toml.md`, *[parts]*, tells the parts of a project.
`prepared` checks them at step 8 of *build*:

1. `part_table` checks each table of `[parts]`.
2. `owned` checks the part of each artifact and of each table of `[compose]`.
3. With `--part`, `needed` gives the named parts and each part that they use.
4. `kept` gives the configuration with only the artifacts and the tables of `[compose]` of these parts.

`.toolchain/docs/project.toml.md`, *[parts]*, gives the messages of steps 1 and 2.

`part_table` stops if a part, or a part of its `uses`, is not in `[parts]`: `no part <part>; the parts: <parts>`. `needed` uses it for each part.
`kept` keeps each module and each variant by its own `part`. Thus each later step, also `test`, reads only these artifacts.
`prepared` sets the variable `paths` before step 4, so the macros of a build do not change with `--part`.

`artifacts` gives the artifacts in the order of `ranked`, so `made` builds each part after the parts of its `uses`.
`ranked` gives this order with `TopologicalSorter` of the module `graphlib` of Python. Inside a part, the order is the order of the configuration.
Thus a part can link a library of a part that it uses, also when the file of the part sorts first in `.toolchain/config`.
`kept` and the changed runs of `test` read `artifacts`, so they keep this order.
`ranked` stops on a cycle of `uses`, with the message that `.toolchain/docs/project.toml.md`, *[parts]*, gives.

`viewed` gives the configuration of one part as the configuration of a project:

- the artifacts and the tables of `[compose]` of the part, with `kept`,
- the name of the part as `[project] name`,
- `[parts.<part>.package]` as `[package]`,
- the `third_party` of the part,
- the path of the readme of the part.

`views` gives the configuration of each part of `--part`. With no `--part`, it gives the configuration of each part of `[parts]`.
`composed`, `packed` and `prove` use a configuration of `views` as the configuration of a project. Thus they treat a part as a project.

## The join

The release of a part puts the zips of all the targets into one zip: `.toolchain/docs/workflows.py.md`, *The release*.
`joined` does these steps for each part of `--part`:

1. It reads the configuration, and makes the variables for the target of this machine, with no zig.
2. It stops if the zip of a target is not there: `<zip> is not there: pack <part> for <target> first`.
3. It writes `<build>/<name>.zip`. Each file of `<build>/<name>-<target>.zip` goes into the folder `<target>`, with its mode.
4. It writes the path of `<build>/<name>.zip`.

The targets are the targets of the project, from `[project] targets`. With no `--part`, `joined` joins nothing and writes nothing.

## Limits

No case runs these branches.

- A machine on which no target runs. Each machine of the cases runs a target.
- A machine with no pinned zig. Each case uses the zig of the project that runs it.
- A proof built for a target that does not run here. Each case that packs a proof packs for the target of its machine.
