# src/windows/net_calls.c

This file starts and ends the library of sockets for one socket.

## The start

1. `os_net_start` takes the memory of the socket, and loads `ws2_32.dll` with `LoadLibraryW`.
2. It finds each call of `NAMES` with `GetProcAddress`, in the order of `enum net_call`.
3. It calls `WSAStartup` for the version 2.2.

A failure at any step ends what the steps before it took, and gives `nullptr`.

## The error

`os_net_get_error` reads the error of the last call, and sets it to 0.
Thus a refused call of a case, with no error of its own, cannot report the error of an older call.

## Functions

| Function | Result |
| --- | --- |
| `load_calls(s)` | Finds each call of `NAMES`. Gives false if one is not there. |
| `os_net_start()` | Gives a socket with the library started and no handle, or `nullptr`. |
| `os_net_end(s)` | Closes the handle, calls `WSACleanup`, frees the library, and frees the socket. |
| `os_net_get_error(s)` | Gives the error of the last call of the library, and clears it. |
