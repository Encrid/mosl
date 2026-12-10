# src/windows/socket.c

On Windows, this file gives the wait, the address and the close of each socket.

## Functions

| Function | Result |
| --- | --- |
| `os_socket_wait(s, nanos)` | Waits with `os_net_select` on the set to read. Gives 0, 1, or -1. |
| `os_socket_get_address(s, at)` | Reads the address with `getsockname`. Gives 0, or -1. |
| `os_socket_close(s)` | Ends the socket with `os_net_end`. A null `s` does nothing. |
