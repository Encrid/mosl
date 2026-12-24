# .toolchain/tools/branches.py

`branches.py` measures the branches of the code that the cases run, for `test --branches`.
Each branch of the code must run in a case: `docs/contributing/tests.md`, *The branches*.

## What it measures

In each function of `src` and of `include`, in the files `.c` and `.h`, it finds:

- each condition that no case makes true, and each condition that no case makes false;
- each `case` and `default` of a `switch` that no case reaches;
- each function that no case calls.

A condition is the test of an `if`, a `while`, a `do`, a `for` or a `?:`, or an operand of `&&` or `||`.
A test that holds `&&` or `||` counts by its parts: `a && b` holds the two conditions `a` and `b`.
The parentheses, the casts and `!` do not change a condition.
The measure does not probe a constant part: `static_assert`, `sizeof`, `_Generic`, a `case` label, an `enum`, and the value of a `static` or `constexpr` variable.

## The steps

`probed` does these steps:

1. `rewrite.each` gives a syntax tree for each command that compiles a file `.c` of `src`: `.toolchain/docs/rewrite.py.md`, *The steps*.
2. In each syntax tree, `walked` finds the conditions, the labels and the functions of `src` and `include`.
   `headers_probed` then looks for the files that got no probe: *A file with no probe*.
3. `rewrite.found` finds the functions of `listed` of `fail.py` that the file uses. `rewrite.united` joins the trees of a file, and `fail.layer` gives the layer.
4. With `--part`, `mine` keeps only the probes and the gaps of the files of the named parts. With `--group`, it keeps only those of the code of the named groups.
5. `written` copies `src` and `include` into `<build>/branches/tree.new`, and writes the probes and the layers into the copies.

A header gets the probes of each tree of a file of `src` that includes it.
A file that 2 artifacts compile with different flags, for example a different `defines`, gets the probes of both trees.
`test.py` then builds the copies, runs the cases and calls `reported`: `.toolchain/docs/test.py.md`, *The branches*.

## A file with no probe

A header that no file of `src` includes, such as a public header for the users of a library, is in none of these trees.
`unprobed.py` finds each file of `src` and `include` that has a condition and got no probe: `.toolchain/docs/unprobed.py.md`.

If such a file is a header, `rewrite.each` gives a tree for each test source that reads it, of each kind of artifact.
The header then gets the probes of these trees. No other file gets a probe from them, and with no such header, no test source gets a tree.
A test source that reads the header by a path outside the copies, such as `../../include/a.h`, does not reach the probes. Then the report gives each branch of the header.

Each file that still has a condition and no probe is a fault. Nothing compiles it, or it is a file of a different language, such as `.wat` or `.cpp`.
Only an exemption of the side `file`, with its reason, excuses it: *Exemptions*.
A file that only a different target of the project compiles is no fault, because a machine of that target measures it. The report names it.

## The files of the named parts

With `--part`, a file gets probes only if it belongs to a named part. `part_of` of `shared.py` gives the part of the file, from its path after `src/` or `include/`.
A file of a different part, or of no part, compiles with no probes. Its own part measures it, and so does a run with no `--part`.
Thus a part that compiles a source or includes a header of a different part does not get the outcomes of that code.

A source with no probes still gets its layer of fail, so a case with `fail` acts as in a run with no `--part`.
The report then starts with `branches: measured parts <part>, <part>`.

## The files of the named groups

With `--group`, a file gets probes only if each group that tests it is named: `.toolchain/docs/scope.py.md`, *The code of a group*.
Some groups test a file together, for example each group of a part with no `code`. A run of only one of them does not judge that file.
Thus the cases of a group must reach each branch of the code that the group tests. A group does not get the outcomes of the code of a different group.
A source with no probes still gets its layer of fail.

## The probes

- A condition `c` becomes `c23b_((c), <number>)`. `c23b_` records if `c` was true or false, and gives `c`.
- After the `:` of a label and after the `{` of a function, `c23b_hit_(<number>);` records that it ran.
- A file `.c` starts with an array of `_Atomic` bytes, one for each outcome, a pointer to the bytes, and these two functions.
- At its end, a file `.c` has a `[[gnu::constructor]]` that gives its bytes to the file of the hits: *The hits*.
- In a wasm module, the array is in a chunk of the module, and the file has no constructor: *A wasm module*.
- A file `.c` also gets its layer: `.toolchain/docs/fail.py.md`, *The layer*. Thus a case that states `fail` reaches the branch of the failed call.
- A header starts with one block, under a guard of its own, with the same parts under names of its own.

The probes come before the first line of the file, and `#line 1` keeps the numbers of the lines.
A file `.c` includes no header before its own lines. Thus its own macros, such as `_POSIX_C_SOURCE`, come first.

## The hits

The file of the hits holds one byte for each outcome of each file, in the order of the paths. `parts` gives the part of each file.
`test.py` writes the file with a byte 0 for each outcome, and the variable `C23_BRANCHES` names it.

The constructor of a file calls `c23_outcomes_keep` of `.toolchain/runtime/outcomes.h` with its bytes, its first byte and its number of bytes.
`c23_outcomes_keep` maps the file of the hits into memory, and sets the byte of each outcome that the probes set before the constructor ran.
Then the pointer of the probes points to the mapped part: `.toolchain/docs/outcomes.h.md`.
A probe sets the byte of its outcome to 1 only the first time that the outcome is reached. After that, the probe only reads the byte.

The system keeps the bytes of a mapped file when the program ends. Thus an outcome stays, also when the program ends with `_Exit` or `abort`.
Each program, and each library that a program opens, maps the same file. Thus the file holds the outcomes of all the programs of the cases.

`test.py` writes the file of the hits only before the cases run. During the cases, each write goes through the mapping of `c23_outcomes_keep`.
A probe writes into the mapping, after the constructor of its file. A host of wasm modules gives each chunk to `c23_outcomes_keep`.

## A wasm module

In a wasm module, the probes cannot map a file or read the environment. Thus they choose the target with `__wasm__`, which clang defines for wasm.
The tree of a wasm source comes from the command `dump` of its kind, with the flags of wasm: `.toolchain/docs/presets.md`, *wasm_module*.

- The bytes of a file are in a chunk in the section `c23b` of the module. The chunk also tells where the bytes go in the file of the hits.
- The end of the file has no constructor and includes no header.
- The kind adds `c23b_area.c` of the tree to the module, and exports its address as the global `c23b_outcomes`: `.toolchain/docs/rewrite.py.md`, *The area*.

At the end of each instance, a host of the module gives each chunk to `c23_outcomes_keep`: `.toolchain/docs/outcomes.h.md`, *A host of wasm modules*.
A module holds only the chunks of its own files, so its memory grows only with its own outcomes.

## Macros

- An end of a condition in a macro with no arguments, such as `UINT32_MAX`, gets its probe after the name of the macro.
- If a condition starts or ends in a call of a macro, its probe starts or ends at the edge of the full call. This is also true for an argument, such as `y` in `x == SAME(y)`.
- If a condition holds only a part of a call, it cannot get a probe. An example is `x == y` in `x == PICK(y) + 1`, with `#define PICK(c) c ? 0 : 1`. The report writes it as not measured, at the name of the call.

## The report

`reported` reads the file of the hits. An outcome is reached if its byte is 1.
It writes `branches: files that only a different target compiles, and this run does not measure: <path>, <path>`, if there is one.

It writes `branches: files of a different language, whose branches this run does not count: <number>`, also for a file that an exemption excuses.

Then it writes these lines, in the order of the files, the lines and the columns:

- `<path>:<line>:<column>: no case makes this condition true`
- `<path>:<line>:<column>: no case makes this condition false`
- `<path>:<line>:<column>: no case reaches this case`
- `<path>:<line>:<column>: no case calls this function`
- `<path>:<line>:<column>: this condition is in a macro, and is not measured`, or `this case`, or `this function`
- `<path>: this file has a condition and no probe`
- `<path>:<line>:<column>: this exemption states no reason`
- `<path>:<line>:<column>: this exemption excuses no unreached branch`

Then it writes `branches: <outcomes> branches, <reached> reached`, and `, <exempt> exempt` when an exemption excuses an outcome.
If an outcome is not reached, or a branch is not measured, it stops: `branches not reached: <number>; branches not measured: <number>`. With a file that has no probe, `; files with no probe: <number>` follows.

## Exemptions

`[[branches.exception]]` of `project.toml` marks a defensive branch that stays though no test drives it.
Each exemption names a branch by `path`, `line`, `column` and `side`, and states a `why`.
The `side` is `true`, `false`, `function`, `case`, `macro` or `file`. The side `macro` excuses a branch in the body of a macro, which no probe measures, for example a macro of a third party.

An exemption of the side `file` takes no `line` and no `col`. It excuses a file that has a condition and no probe. Its `why` tells what tests the file instead.

An exemption can also name a `system`. It applies, and is checked, only on that system, so a platform-only branch gets a platform-only exemption.

`reported` excuses an unreached outcome, or a branch in a macro, that an exemption matches, and counts it as exempt, not as missed.
An exemption with no `why` excuses nothing and is a fault.
An exemption that matches no unreached outcome is a fault, so a branch that a case reaches again loses its exemption.

An exemption with `may_reach = true` is for a branch that some runs reach and others do not, by an order outside the code. An example is the order of the callbacks of a library against the rounds.
It excuses the branch when a run does not reach it, and it is no fault when a run reaches it. Its `why` names that order.

It must still name a branch of the code: `this exemption names no branch`. A `may_reach` that is not `true` or `false` is a fault: `may_reach is true or false`.
`.toolchain/docs/project.toml.md`, *[[branches.exception]]*.

## Limits

- A probe that runs before the constructor of its file keeps its outcome only if the constructor runs later.
- A header can have a part that only the macros of a test turn on. If a source of `src` reads the header too, the header gets its probes there. That part then has no probe and no line in the report.
- The measure uses only the target of this machine and wasm. The files of a different system, for example `src/posix` on Windows, are measured on a machine of that system.
- A wasm module gives its outcomes only through a host that reads its area. If the process of the host ends before the end of an instance, the outcomes of that instance are lost.
- A header that two artifacts compile with different macros gets the probes of both.
- A probe holds the full text of each call that it touches. Thus an operator at an edge of a body, such as `&&` in `#define AND(a) a &&`, breaks the build of the copy. A parenthesis in a string or in a character constant of an argument does the same.

## Functions

| Function | Result |
| --- | --- |
| `placed(loc, end, root)` | Gives the byte of a location in its file, and the path. With `end`, the byte after the last character. It gives `macro` for an argument of a macro. |
| `stripped(node)` | Gives the node in parentheses, a cast and `!`. |
| `is_logical(node)` | Tells if a node is `&&` or `||`. |
| `child(raw, index)` | Gives a child of a node, or `None`. |
| `traced(top)` | Gives the parent of each node under `top`. For each call of a macro, it gives the nodes with an end in the call, and the tokens of those ends. |
| `Probing` | Finds the probes of one syntax tree. |
| `Probing.walk(node, inside, depth)` | Walks the tree. `inside` tells that the node is in the body of a function. |
| `Probing.function(node, raw, depth)` | Adds the probe of a function, traces its body with `traced`, and walks it. |
| `Probing.label(node, raw)` | Adds the probe of a `case` or a `default`. |
| `Probing.condition(node, depth)` | Adds the probe of a condition, or of each part of a test with `&&` or `||`. A condition that holds only a part of a call is not measured. |
| `Probing.edge(loc, end)` | Gives the byte and the path of an end of a condition, as `placed`. An end in an argument of a macro goes to the name of the call. |
| `Probing.partial(node)` | Tells if a condition leaves out a node of a call that it touches. A node that holds the condition does not count if its tokens in the call are all in the condition. |
| `Probing.called(path, at)` | Gives the end of the call of a macro whose name ends at `at`, or `at` if no parenthesis follows. |
| `Probing.add(path, key, edit)` | Keeps one probe of a file. |
| `Probing.skip(loc, kind)` | Keeps a branch that cannot get a probe. |
| `walked(root, path, tree)` | Gives the probes of the syntax tree of one file and of its headers. |
| `rewritten(text, path, edits, prefix, part, outer)` | Gives a file with its probes and its layer `outer`, and the line and column of each probe. `part` gives the first byte and the number of bytes of the file in the file of the hits. The chunk of a wasm module holds them too. |
| `gathered(found, probings, only)` | Adds the probes and the gaps of syntax trees to `found`. With `only`, it adds those of these files. |
| `headers_probed(config, values, found)` | Adds the probes of the headers that only test sources read. It gives the rows of the files that have none: *A file with no probe*. |
| `mine(config, path, named, claimed)` | Tells if a file gets probes: each file with no `named`, else only a file of a part of `named`. With `claimed`, the file must also pass that function. |
| `probed(config, values, named)` | Writes the copies with the probes and the layers, as *The steps* tells. It gives the probes and the branches that are not measured. `named` holds the parts of `--part`, and `claimed` is the function of `--group`. |
| `written(root, where, edits, skips, outers)` | Copies `src` and `include` with `rewrite.copy_area`, and writes the probes and the layer of each file. `outers` gives the layer of each file. A source with a layer and no probes gets its layer with `wrapped` of `fail.py`. |
| `parts(rows)` | Gives the first byte and the number of bytes of each file in the file of the hits, and the size of that file. `rows` gives the probes of each file. |
| `joined(probes, hits)` | Gives the bits of each file, from its part of the file `hits`. |
| `excused(listed, system, name, line, col, said)` | Tells if an exemption of `listed` matches this unreached outcome on this system, and counts the match. |
| `reported(probes, gaps, hits, excepted, system, named)` | Writes the report, as *The report* tells. `excepted` holds the exemptions, and `system` is the system of the build. With `named`, it first names the measured parts. |
