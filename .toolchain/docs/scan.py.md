# .toolchain/tools/scan.py

`scan.py` finds the files that a compile reads, and the macros that they name, with no run of the compiler.
`build.py` uses it for the key of a compile: `.toolchain/docs/build.py.md`, *The key of a compile*.
`rewrite.py` uses it for the key of a tree: `.toolchain/docs/rewrite.py.md`, *The kept trees*.
`build.py` imports only `scan.py` of the two, so a change of `rewrite.py` builds no artifact again.

## The flags

`split` reads the folders and the forced headers of a command:

- `-I`, `-isystem`, `-iquote` and `-idirafter` (`FOLDERS`) give a folder of headers, with the folder in the same flag or in the next flag.
- `-include` and `-imacros` (`FORCED`) give a forced header, with the file in the same flag or in the next flag. So do `--include` and `--imacros` (`FORCED_LONG`), with `=` or with the next flag.
  `forced_in` looks for the file in the folder of the run and in each folder of headers. The key holds each file that it finds, because clang can read each one.
- `-include-pch` and `-include-pth` (`PRECOMPILED`) start with `-include`, but `split` reads them as no forced header. They are the 2 exceptions of `FORCED`.
  With `-E`, clang includes the header that the precompiled header was made from, by its whole path. The scan cannot read that path, so `unscannable` is true.
- `--embed-dir` gives a folder of `#embed`. The key holds the files that the scan finds there, and not the flag. The stand-ins of 2 artifacts are in 2 folders.

`split` writes each flag with its value in 1 word, and each forced header as `-include <file>` or `-imacros <file>`.
Thus 2 spellings of 1 forced header give 1 key.

## The scan

`reached` finds the included files by a scan of each `#include`, `#include_next` and `#embed`.

For `"name"`, it looks in the folder of the file first. Then it looks in each folder of `FOLDERS`, and for `#embed` also in each folder of `--embed-dir`.
It takes each file of that name in each folder. Thus the key holds the file that the compile reads, also when clang searches the folders in another order.
It reads each included file in turn.

It also looks for each name of `__has_include`, `__has_include_next` and `__has_embed`, but it does not read the files that it finds.
A file of `#embed` or of `__has_embed` goes into the key with its digest only, since an empty file gives another value of `__has_embed`.
`read_files` gives the files that the scan reads, with no such file. So the names of a file that is only embedded keep no `-D` in the key.

The scan also follows an `#include` in a branch of `#if`, so a key can hold more files than the compile.
Before the scan, it joins each line that ends with a backslash to the next line. It also reads `%:` as `#`.
A comment between `#` and `include` hides the file from the scan, so do not write one.
A comment after `include` hides the name, so the line is an `#include` of a macro, which is safe.

## The include of a macro

An `#include` of a macro, such as `#include NAME`, gives no file name. `macro_files` reads the `#define` lines of the macro in the same file.
A value that is only a name in quotes or in angle brackets is a file of the scan, as an `#include` of it: `#define VOLK_SOURCE "volk.c"`.
Thus the file goes through `located_in`, and the key holds its files in the order of the folders, as for an `#include` of a name.
`scanned` keeps each macro with the literal values of each file that includes it, in `memo`.

`unscannable` tells if the compile can read another file than the scan:

- a `-D` gives such a macro. A `-D` with parameters, such as `-DNAME(x)=x`, gives its name too;
- a file of the scan defines such a macro with a value that is not a literal value of a file that includes it. A quoted value finds its file from the folder of the file that includes it. The scan looks for the file only with the own values of that file;
- the command has a flag of `PRECOMPILED`.

`values_of` reads the `#define` lines with no comment, so an example in a comment defines nothing. A text in quotes stays, so a `"/*"` opens no comment.
A macro that no file and no flag defines gives no file. Its `#include` is in a skipped branch, or the compile stops.
A header of zig or of the system is not in the scan, so it must not define such a macro.

An `#embed`, `__has_include` or `__has_embed` of a macro, and an `#include` with no file and no name, give no file. Then `scanned` gives `None`.

A `##` can make a name from 2 parts, so `pastes` reads each one.
With a fixed part on its left, the made name starts with that part. With a fixed part on its right, the name ends with it.
If both parts are parameters of the macro, any name can come out, and the file keeps each `-D` and `-U`.

## The headers of zig

An `#include` that the scan does not find is a header of zig or of the system, and the scan does not read it.
Such a header can read the macro of a `-D` that no file of the project names, for example `NDEBUG`, `UNICODE` or `NOMINMAX`.
So `system_read` keeps each `-D` and `-U` of a name with a leading `_`, or of a name that a header of zig holds.

`system_names` reads each name of each file in `lib/include` and in `lib/libc/include` of the zig of the command.
It keeps the names in `mc23t-names-<digest>.txt` beside `lib`, in the folder of zig in the build folder. The digest is of `scan.py`.
A run writes a temporary file, then renames it. On Windows, the rename fails while another run reads the file. Then the run uses the names that it made, and removes the temporary file.

It does the same when it cannot write in the folder, for example because the folder can only be read or the disk is full.

A read of the file can fail for the same cause, or because a run of another `scan.py` removed it. Then the run scans the headers again.

The threads of 1 run share 1 read under `NAMED`.
It removes the files of the names of an older `scan.py`.

For zig 0.17.1 on Windows, the first scan reads 11094 files, 127 MB, in 4.4 s, and gives 982061 names. A later run reads the file in 0.01 s.
With no folder `lib/include`, `system_read` keeps a name with a leading `_` and `NDEBUG`, `SYSTEM_READ`. An example is a command that is not of zig.

The names cover more than the headers of 1 target, so a key can hold a `-D` that no header of the target reads.
A common macro of a project, for example `DEBUG`, `VERSION` or `MA`, is also a name of these headers. Its `-D` thus stays in each key and in each compile.
This costs trees and compiles, and never gives a wrong tree.

A set of only the names on the lines of `#` is not safe. A line of code of a header that names the macro changes the text too.
A header of the system out of zig, for example of a macOS SDK, is not in the names. Put a macro that only such a header reads in `flags`.

## Functions

| Function | Result |
| --- | --- |
| `full(path)` | Gives the whole path, with no `..`, and with no call of the system. |
| `joined(flags, at)` | Gives the flag at `at` with its value in 1 word, and the place of its last word. |
| `forced_in(root, dirs, value)` | Gives the paths of a forced header: each file `value` in `root` and in the folders of `dirs`. With no such file, it gives the path in `root`. |
| `split(root, flags)` | Gives the folders of headers, the flags of the key, the forced headers and the folders of `#embed` of a command: *The flags*. |
| `pastes(text)` | Gives the fixed starts and ends of the names that each `##` of a file can make, or `None` if a `##` joins 2 parameters. |
| `facts(path, memo)` | Gives the bytes, the SHA-256, the names and the `pastes` of a file, read 1 time for each run. |
| `reached(source, dirs, memo, embeds)` | Gives each file that a source includes or embeds, from `scanned`, 1 time for each source and folders. |
| `scanned(source, dirs, memo, embeds)` | Gives each file that a source includes or embeds: *The scan*. It gives `None` for an `#include` with no file and no macro. It keeps each name that it looks for, with the files that the name finds, and each macro of an `#include`, in `memo`. |
| `macro_files(one, text, match, how, macros, memo)` | Gives the mark and the name of each literal value of the macro of an `#include`: *The include of a macro*. |
| `values_of(name, path, memo)` | Gives the value of each `#define` of a macro in a file, with no comment. It reads the `#define` lines of a file 1 time for each run. |
| `unscannable(starts, dirs, flags, memo, embeds)` | Gives `unscannable_now` 1 time for each starts, folders and flags. |
| `unscannable_now(starts, dirs, flags, memo, embeds)` | Tells if the compile can read another file than the scan: *The include of a macro*. |
| `located_in(name, places, memo)` | Gives each file `name` in the places, and keeps the answer for the run. |
| `macro_used(flag, files, memo)` | Gives `macro_named` 1 time for each flag and files. |
| `macro_named(flag, files, memo)` | Tells if a file names the macro of a `-D` or `-U`, or can make it with `##`. |
| `read_files(starts, dirs, memo, embeds)` | Gives the files that the scans of the starts read, with no file that they only embed or probe: *The scan*. |
| `digest(path, memo)` | Gives the SHA-256 of a file, from `facts` if the run read it, else from its bytes only. |
| `names_kept(lib)` | Gives the names of the headers of zig from the kept file, or scans them and keeps them. A failed read scans too: *The headers of zig*. |

| `system_names(zig)` | Gives the names of the headers of a zig, 1 on each line, or `None` with no such headers: *The headers of zig*. |
| `system_read(flag, zig)` | Tells if a header of zig can read the macro of a `-D` or `-U`: *The headers of zig*. |
