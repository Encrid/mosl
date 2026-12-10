# src/posix/socket.c

This file waits for a socket, reads its address, and closes it, on Linux and macOS.

## Functions

| Function | Result |
| --- | --- |
| `os_socket_wait(s, nanos)` | Waits with `os_net_poll` for `POLLIN`. Gives 0, 1, or -1. |
| `os_socket_get_address(s, at)` | Reads the address with `getsockname`. Gives 0, or -1. |
| `os_socket_close(s)` | Closes the descriptor and frees the socket. A null `s` does nothing. |
