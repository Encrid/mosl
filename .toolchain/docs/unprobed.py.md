# .toolchain/tools/unprobed.py

`unprobed.py` finds the files of `src` and `include` that hold a condition and that `test --branches` gave no probe.
`branches.py` calls it: `.toolchain/docs/branches.py.md`, *A file with no probe*. It reads texts and runs no compiler.

## A condition in a text

`has_condition` reads the text of a file of any language. A condition is one of these:

- `if`, `while`, `for` or `switch` with a `(` after it;
- `&&`, `||` or `?`;
- `(if`, `br_if` or `br_table` of the text format of wasm.

It leaves out the comments, the texts in quotes, the lines of the preprocessor and each `static_assert`. A `#define` counts where a file calls it, so its body holds no condition of its own file.
Thus a file whose only conditions are constants, for example in a `constexpr` variable, can be a fault. It then needs an exemption.

## The files that a target compiles

`compiled` gives the sources of each artifact that has a step `each`, and each file that they include, by the scan of `.toolchain/docs/scan.py.md`.
An artifact with a `target` of its own does not count, because `test --branches` does not measure it.
If the scan cannot tell the includes of a source, only the source counts.

`elsewhere` compares the target of the run with the other targets of the project. Its result is each file that one of them compiles and that the target of the run does not compile.

## Functions

| Function | Result |
| --- | --- |
| `has_condition(text)` | Tells if a text holds a condition. |
| `conditioned(root)` | Gives the files of `src` and `include` that hold a condition. |
| `read_by(root, start, folders, memo)` | Gives the files of the project that the source `start` reads, with itself. |
| `compiled(config, values, row, memo)` | Gives the files that a target compiles. `row` holds the values of the target that differ from `values`. |
| `elsewhere(config, values)` | Gives the files that only a different target compiles. |
| `reads(root, command, headers, memo)` | Tells if the source of a command `dump` reads one of the `headers`, or if the scan cannot tell. |
| `tests_reading(root, headers)` | Gives the function `picked` of `rewrite.each`: a source of `tests` that `reads` one of the `headers`. |
| `rows_of(config, values, missing)` | Gives the row of each file with no probe: `UNPROBED`, or `ELSEWHERE` for a file of a different target. |
| `tell(gaps)` | Writes the line of the report that names the files of a different target, if there is one. |
