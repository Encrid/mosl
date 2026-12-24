# .toolchain/tools/unprobed.py

`unprobed.py` finds the files of `src` and `include` that hold a condition and that `test --branches` gave no probe.
`branches.py` calls it: `.toolchain/docs/branches.py.md`, *A file with no probe*. It reads texts and runs no compiler.

## A condition in a text

`has_condition` reads the text of each file, whatever its language is. It knows only the forms of C, C++ and the text format of wasm. A condition is one of these:

- `if`, `while`, `for` or `switch` with a `(` after it;
- `&&`, `||` or `?`;
- `(if`, `br_if` or `br_table` of the text format of wasm.

It leaves out the comments, the texts in quotes, the lines of the preprocessor and each `static_assert`. A `#define` counts where a file calls it, so its body holds no condition of its own file.
Thus a file whose only conditions are constants, for example in a `constexpr` variable, can be a fault. It then needs an exemption.

A condition of a language with other words, such as an `if` with no `(`, is not found.

In a repository of git, `kept_files` leaves out each file that git ignores, such as the output of a build. A file that git tracks always counts.
It also leaves out the folder `.git` of an inner repository. The other files of an inner repository, such as a submodule, all count.
If git ends with an error, the run stops: `git did not tell the files that it ignores: <error of git>`.

## The files that a target compiles

`compiled` gives the sources of each artifact that has a step `each`, and each file that they include, by the scan of `.toolchain/docs/scan.py.md`.
An artifact with a `target` of its own does not count, because `test --branches` does not measure it.
If the scan cannot tell the includes of a source, only the source counts.

`elsewhere` compares the target of the run with the other targets of the project. Its result is each file that one of them compiles and that the target of the run does not compile.

## A file of a different language

`test --branches` writes probes only into C. The report tells in 1 line how many files it did not count.
A file that ends with neither `.c` nor `.h` is of a different language.
So is a header with no probe that such a file includes, also through a different header.
`foreign` compares the name of the include with the end of the path of the header, so it needs no folders.

## Functions

| Function | Result |
| --- | --- |
| `has_condition(text)` | Tells if a text holds a condition. |
| `kept_files(root)` | Gives the files of `src` and `include`, with no file that git ignores. |
| `conditioned(root)` | Gives the files of `src` and `include` that hold a condition. |
| `read_by(root, start, folders, memo)` | Gives the files of the project that the source `start` reads, with itself. |
| `compiled(config, values, row, memo)` | Gives the files that a target compiles. `row` holds the values of the target that differ from `values`. |
| `elsewhere(config, values)` | Gives the files that only a different target compiles. |
| `reads(root, command, headers, memo)` | Tells if the source of a command `dump` reads one of the `headers`, or if the scan cannot tell. |
| `tests_reading(root, headers)` | Gives the function `picked` of `rewrite.each`: a source of `tests` that `reads` one of the `headers`. |
| `foreign(root, missing)` | Gives the files of `missing` that are of a different language. |
| `rows_of(config, values, missing)` | Gives the row of each file with no probe: `UNPROBED`, or `ELSEWHERE` for a file of a different target. The key `foreign` tells if its language is a different one. |
| `tell(gaps)` | Writes the 2 lines on the files of a different target and of a different language, if there are such files. |
