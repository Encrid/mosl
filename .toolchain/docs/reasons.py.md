# .toolchain/tools/reasons.py

`reasons.py` finds the rows that a person wrote with no reason: `docs/contributing/tests.md`, *The reason of a row*. `check.py` runs it.

```sh
python .toolchain/tools/reasons.py [--root <folder>] [--commits <range>]
```

## The rows

`reasons.py` reads each file `.toml` in the folder `[test] cases`, `tests/cases` by default. These are the cases that `test` runs.
A case with no `rows` counts as 1 row. A table counts as its rows.

A row is a rule if its case states `seeds`, or if it holds `--seeds <count>` and a claim names the seeds. Else it has the `kind` that it states, or the `kind` of its case.
A `kind` cannot make a row a rule: `rule` is not a kind.
The `catches` of a row is its own text, or the text of its case. `reasons.py` cannot tell if the text is true: the review does.

`reasons.py` does not run a program. A claim of the seeds is proof only because `test` checks the claim.

## The output

The output follows `.toolchain/docs/shared.py.md`, *The report of a check*. `<files>` is the 5 files with the most of these rows, each with its count, the largest first.

| Fault | Line |
| --- | --- |
| A kind that is not in the list. | `<file>: the row <name> states the kind <kind>, and a kind is message, format, wire, code, whole` |
| A row of the kind `whole` with no `catches`, or with one that is no text. | `<file>: the row <name> has the kind whole and no catches: state the fault that it catches and no rule of a part can see` |
| A row with no reason, in a project with no `[test] no_reason`. | `<file>: the row <name> is written by hand with no reason: make it a rule, or state its kind: message, format, wire, code, whole` |
| A `[test] no_reason` that is no whole number of 1 or more. | `[test] no_reason is <value>, and it is a whole number of 1 or more: at 0, remove the key` |
| More rows with no reason than the number. | `<n> rows are written by hand with no reason, and [test] no_reason states <m>: make the new rows rules. The largest files: <files>` |
| Fewer rows with no reason than the number. | `<n> rows are written by hand with no reason, and [test] no_reason states <m>: write <n>. The largest files: <files>` |
| No row with no reason, and the number is still there. | `0 rows are written by hand with no reason, and [test] no_reason states <m>: remove the key` |
| A commit that raises the number. | `<commit>: [test] no_reason goes from <n> to <m>, and it may only fall` |

## The range

With `--commits <range>`, `reasons.py` reads each commit that changes `.toolchain/project.toml` or `.toolchain/config`. It compares `no_reason` in the commit with `no_reason` in its first parent. No key counts as 0.

A commit whose parent has no `.toolchain/tools/reasons.py` can state any number. Thus the commit that brings `reasons.py` into a project also states the first number.
`commits.py` stops on a range that git does not know, and on a machine with no git. `reasons.py` then reads no commit.

## Functions

| Function | Result |
| --- | --- |
| `names_seeds(given, claims)` | Tells if the text `given` holds `--seeds <count>`, and a claim names the seeds and this count. |
| `reasons_of(path, cases)` | Gives the path, the name and the reason of each row of a file: `RULE`, a kind, `BARE` for `whole` with no `catches`, or `None`. |
| `largest(rows)` | Gives the `<files>` of the rows. |
| `row_faults(found, stated)` | Gives the faults of the rows, with the number of `[test] no_reason` or `None`. |
| `run_git(root, *words)` | Starts git with the arguments `words` in the project. Its result holds the output as UTF-8. |
| `number_at(root, commit)` | Gives the number of a commit: 0 with no key, and `None` if the commit has no `reasons.py`. |
| `raised(root, span)` | Gives the faults of the commits of a range. |
| `main()` | Writes the report. |
