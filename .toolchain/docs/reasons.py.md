# .toolchain/tools/reasons.py

`reasons.py` finds the rows that a person wrote with no reason: `docs/contributing/tests.md`, *The reason of a row*. `check.py` runs it.

```sh
python .toolchain/tools/reasons.py [--root <folder>] [--commits <range>]
```

## The rows

`reasons.py` reads each file `.toml` in the folder `[test] cases`, `tests/cases` by default. These are the cases that `test` runs.
A case with no `rows` counts as 1 row. A table counts as its rows.

A row holds seeds if its case states `seeds`, or if it holds `--seeds <count>` and a claim names the seeds. With the claim `inputs = true`, it is a rule. With no such claim, it counts for `no_inputs`.
A row of a case with `sweep` is a rule if it claims `inputs = true`, and does not claim `order` or `output`.

Each other row has the `kind` that it states, or the `kind` of its case. A `kind` cannot make a row a rule: `rule` is not a kind.
The `catches` of a row is its own text, or the text of its case. `reasons.py` cannot tell if the text is true: the review does.

`reasons.py` does not run a program. A claim is proof only because `test` checks it.

## The cases of the toolchain

Only the repository `mc23t` has the folder `.toolchain/tests`. There, `reasons.py` also reads `.toolchain/tests/cases`.
The numbers of these cases are in `[test]` of the file `settings.toml` of that folder, and not in the settings that a project takes over. With no such file, each number is 0.

## The output

The output follows `.toolchain/docs/shared.py.md`, *The report of a check*. In the lines:

- `<key>` is `no_reason` or `no_inputs`.
- `<rows>` is `<n> rows are written by hand with no reason` for `no_reason`, and `<n> rows are rules that do not claim their inputs` for `no_inputs`.
- `<more>` is `make the new rows rules` for `no_reason`, and `claim the inputs of the new rows` for `no_inputs`.
- `<files>` is the 5 files with the most of these rows, each with its count, the largest first.

| Fault | Line |
| --- | --- |
| A kind that is not in the list. | `<file>: the row <name> states the kind <kind>, and a kind is message, format, wire, code, whole` |
| A row of the kind `whole` with no `catches`, or with one that is no text. | `<file>: the row <name> has the kind whole and no catches: state the fault that it catches and no rule of a part can see` |
| A row with no reason, with no `[test] no_reason`. | `<file>: the row <name> is written by hand with no reason: make it a rule, or state its kind: message, format, wire, code, whole` |
| A rule with no claim of its inputs, with no `[test] no_inputs`. | `<file>: the row <name> is a rule that does not claim its inputs: write inputs = true in its claims` |
| A number that is no whole number of 1 or more. | `[test] <key> is <value>, and it is a whole number of 1 or more: at 0, remove the key` |
| More rows than the number. | `<rows>, and [test] <key> states <m>: <more>. The largest files: <files>` |
| Fewer rows than the number. | `<rows>, and [test] <key> states <m>: write <n>. The largest files: <files>` |
| No such row, and the number is still there. | `<rows>, and [test] <key> states <m>: remove the key` |
| A commit that raises a number. | `<commit>: [test] <key> goes from <n> to <m>, and it may only fall` |

For a number of the toolchain, `.toolchain/tests/settings.toml: ` comes before `[test]`.

## The range

With `--commits <range>`, `reasons.py` reads each commit that changes a file of these numbers.
These files are `.toolchain/project.toml`, the files of `.toolchain/config`, and `settings.toml` of `.toolchain/tests`.
It compares each number in the commit with the number in its first parent. No key counts as 0.

A commit can state any number that the `reasons.py` of its parent does not know. Thus the commit that brings `reasons.py` into a project also states the first numbers.
`commits.py` stops on a range that git does not know, and on a machine with no git. `reasons.py` then reads no commit.

## Functions

| Function | Result |
| --- | --- |
| `names_seeds(given, claims)` | Tells if the text `given` holds `--seeds <count>`, and a claim names the seeds and this count. |
| `reason_of(case, row, rows)` | Gives the reason of a row: `RULE`, `SEEDED`, a kind, `BARE` or `None`. `SEEDED` is a rule with no claim of its inputs. `BARE` is `whole` with no `catches`. |
| `largest(rows)` | Gives the `<files>` of the rows. |
| `number_faults(rows, key, stated, mark)` | Gives the faults of the rows of 1 key, with its number or `None`. `mark` is the text before `[test]`. |
| `row_faults(found, stated, mark)` | Gives the faults of all rows of a folder, with the table `[test]` of its settings. |
| `run_git(root, *words)` | Starts git with the arguments `words` in the project. Its result holds the output as UTF-8. |
| `numbers_at(root, commit)` | Gives each number that the `reasons.py` of a commit knows: 0 with no key. |
| `raised(root, span)` | Gives the faults of the commits of a range. |
| `main()` | Writes the report. |
