# src/posix/tcp_io.c

This file reads and writes a connection of TCP on Linux and macOS.

## The results

`recv` gives 0 when the other end closed the connection. `os_tcp_read` gives -1 then, so its 0 always means that no byte waits.
`send` takes `OS_SEND_FLAGS`, so a write to a closed connection gives -1 and no signal.
`os_tcp_wait_connect` waits with `os_net_poll` for `POLLOUT`.

## Functions

| Function | Result |
| --- | --- |
| `os_tcp_read(s, room, len)` | Gives the bytes read, 0, or -1. |
| `os_tcp_write(s, bytes, len)` | Gives the bytes written, 0, or -1. |
| `os_tcp_wait_connect(s, nanos)` | Gives 0 when the connection is made, 1, or -1. |
