# src/windows/wide.c

This file turns a text of UTF-8 into UTF-16, and back, on Windows.
Each text of the layer is UTF-8, and each call of Windows takes UTF-16.

Windows gives a size of 0 for a null text. `malloc(0)` can give a block that nothing writes, and its old bytes would then be the path of a call.
Thus a size of 0 gives `nullptr`, as a second call that fails does, and the call that needs the text fails.

With no flag, `MultiByteToWideChar` gives U+FFFD for each wrong byte, so 2 different texts can become 1 path. `MB_ERR_INVALID_CHARS` makes the call fail for such a text.
`os_narrow` has no such flag: its texts come from the system, and a name that is not whole UTF-16 still shows.

## Functions

| Function | Result |
| --- | --- |
| `os_widen(text)` | Gives a copy of `text` in UTF-16, made with `MultiByteToWideChar`, or `nullptr`. The caller frees it. |
| `os_widen_texts(texts)` | Gives a list of copies of `texts` in UTF-16, with `nullptr` after the last, or `nullptr`. A null `texts` gives an empty list. |
| `os_free_texts(texts)` | Frees each copy and the list. A null `texts` does nothing. |
| `os_narrow(wide)` | Gives a copy of `wide` in UTF-8, made with `WideCharToMultiByte`, or `nullptr`. The caller frees it. |
