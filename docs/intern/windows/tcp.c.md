# src/windows/tcp.c

On Windows, this file gives each call of TCP that makes a socket: `os_tcp_listen`, `os_tcp_accept` and `os_tcp_connect`.

## The accept

`os_tcp_accept` starts the library for a new socket, then calls `accept`.
With no connection, `accept` gives `WSAEWOULDBLOCK`, and the call gives 1.
A taken connection is set to never wait, as `os_net_make` does.

## The connect

The connect works as on POSIX: `docs/intern/posix/tcp.c.md`, *The connect*. On Windows, the error of a connection that starts is `WSAEWOULDBLOCK`.

## Functions

| Function | Result |
| --- | --- |
| `os_tcp_listen(at, backlog)` | Makes, binds and listens. Gives `nullptr` when a call fails. |
| `take_socket(listener, s)` | Moves a waiting connection into `s`. Gives 0, 1 with no connection, or -1. |
| `os_tcp_accept(listener, taken)` | Gives 0 and the connection in `*taken`, 1 with none, or -1. |
| `os_tcp_connect(to)` | Starts a connection to `*to`. Gives the socket, or `nullptr`. |
