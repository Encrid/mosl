# src/posix/tcp.c

This file gives the listen, the accept and the connect of TCP on Linux and macOS.

## The accept

On Linux, `accept_one` calls `accept4` with `SOCK_CLOEXEC`: `docs/intern/posix/net_make.c.md`. On macOS, it calls `accept`.
The new descriptor waits, on Linux. Thus `take_socket` sets it to never wait, as `os_net_make` does.
With no connection, `accept` sets `EAGAIN`, and the call gives 1. Each other error frees the socket, which holds no descriptor.

## The connect

`os_tcp_connect` makes a socket with no bind, and calls `connect`. A socket that never waits gives `EINPROGRESS` while the connection starts.
Thus that error keeps the socket. Each other error ends it with `os_net_end`, also a refusal that the system knows at once.

## Functions

| Function | Result |
| --- | --- |
| `os_tcp_listen(at, backlog)` | Gives a socket that waits for connections, or `nullptr`. |
| `take_socket(listener, s)` | Takes one connection into `s`, and sets it to never wait. Gives 0, 1 when no connection waits, or -1. |

| `os_tcp_accept(listener, taken)` | Gives 0 with the new socket in `*taken`, 1, or -1. |
| `os_tcp_connect(to)` | Gives a socket whose connection started, or `nullptr`. |
