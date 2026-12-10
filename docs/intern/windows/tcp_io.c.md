# src/windows/tcp_io.c

On Windows, this file gives the read, the write and the wait for the connect of TCP.

## The results

The results are those of POSIX: `docs/intern/posix/tcp_io.c.md`, *The results*.
`WSAEWOULDBLOCK` gives 0, and each other error -1.
`os_tcp_wait_connect` waits with `os_net_select` on the set to write.

## Functions

| Function | Result |
| --- | --- |
| `os_tcp_read(s, room, len)` | Gives the bytes read, 0, or -1. |
| `os_tcp_write(s, bytes, len)` | Gives the bytes written, 0, or -1. |
| `os_tcp_wait_connect(s, nanos)` | Gives 0 once connected, 1 when `nanos` ran out, or -1. |
