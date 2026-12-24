# .toolchain/tools/copied.py

A project that takes over the toolchain has copies of its tools. The toolchain tests its tools, and the project does not test them again.
`copied.py` makes sure that such a copy is still the text that the toolchain tests. `check` runs it: `.toolchain/docs/check.py.md`.

## The list

The table `[copied]` of the configuration lists the copies, for example in the file `copied.toml` of `.toolchain/config`. A key is the name of a file of `.toolchain/tools`.

- The value is the hash of the file, if the whole file is a copy.
- Else the value is a table: each key is the name of a part, and its value is the hash of the part.

```toml
[copied]
"locks.py" = "4c8583c6809dc90432b58b6b931339123b8b014fe20591b8982d88cf903d3cc5"

[copied."rewrite.py"]
KEPT = "c48b1f8b51f291d726faa51ba2199d0fe751aee5cfa438b8670253b9b39a883b"
```

A part is a function, a class or a constant at the top of the file, also in a block such as `if` or `try`. Its text goes from its first decorator to its last line.

The text of a part has each of these statements at the top of the file, one after the other:

- a statement that binds or deletes its name: an assignment, `+=`, `:=`, `del`, an import, a loop, an `except` or a `match`;
- a function or a class that names it in a `global`;
- a block or an expression that takes an attribute or an item of it, such as `NAMES.append(3)`.

A block counts as 1 statement. The third kind also holds a statement that only reads the part, such as `assert NAMES[0]`.

`copied.py` runs nothing, so it does not see each change. It does not see one of these:

- a change from a different file, from `import *` or from `exec`;
- a call that changes a part and does not start with its name: `random.shuffle(NAMES)`, or `LAST = NAMES.pop()`;
- a change through a second name of the same list, or in a decorator, a default value or the body of a class.

A hash is the SHA-256 digest of the text in UTF-8, with `\n` at the end of each line.
The hash of a file leaves out the lines of comments at its start, because a project can state its own license there.

A part that is not in the list can change. A project that needs a part of its own keeps it off the list, and tests it.
A project with no `[copied]` has no copies to compare.

## The option --of

`copied.py --of <file>` writes the list for a file, and `copied.py --of <file>:<name>` writes it for a part. The option can come more than once.
Run it in the tree of the toolchain that the project takes the text from.

With a part, the list also has each part of the same file that this part reads, and each part that those read.
It does not follow a name into a different file.

`--of` stops on a name that it does not find: `--of: .toolchain/tools/<file> is not there`, or `--of: .toolchain/tools/<file> has no <names>`.

## The faults

| Fault | Line |
| --- | --- |
| A text with a different hash. | `<path> is not the text that the toolchain tests: take that text back, or bring the change to the toolchain` |
| A file or a part that is not there. | `<path> is not there, and [copied] lists it` |
| A value that is no hash and no table of hashes. | `[copied] <file>: write the hash of the file, or a table with the hash of each name` |

`<path>` is the path of the file. For a part, `: <name>` follows.

## Functions

| Function | Result |
| --- | --- |
| `sum_of(text)` | Gives the hash of a text. |
| `body_of(text)` | Gives the text of a file from its first line that is no comment. |
| `own_nodes(node)` | Gives the nodes of a statement, without the inside of a function, a class, a `lambda` or a list. |
| `places_of(node)` | Gives the targets of an assignment, or else the statement itself. |
| `names_bound(node)` | Gives the names that a statement at the top of a file binds or deletes. |
| `names_touched(node)` | Gives the names that a statement at the top of a file can change. The names of an import and of a `global` count, and the base of an attribute or an item. |
| `parts_of(text)` | Gives the text of each part of a file, and the names that each part reads. |
| `copy_faults(root, name, listed)` | Gives the faults of 1 entry of the list. |
| `closed(reads, names)` | Gives the parts `names`, and each part of the file that they read, also through other parts. |
| `listed_of(root, asked)` | Gives the lines of the list for the values of `--of`. |
| `main()` | Writes the list with `--of`, else the report. |
