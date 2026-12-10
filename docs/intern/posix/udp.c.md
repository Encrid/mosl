# src/posix/udp.c

This file gives the sockets of UDP on Linux and macOS: `docs/extern/os.h.md`, *The sockets*.

## The open

`os_udp_open` makes a socket of UDP bound to its address, and sets `SO_SNDBUF` to `OS_SEND_ROOM`.
macOS sends a datagram only up to the room to send of the socket, 9216 bytes by default.

## A send and a receive

`os_udp_send` refuses 0 bytes and more than `OS_DATAGRAM_MOST` bytes. Else it calls `sendto`.
`os_udp_receive` calls `recvmsg`, which sets `MSG_TRUNC` for a datagram longer than the room. The receive gives -1 then.

## Functions

| Function | Result |
| --- | --- |
| `os_udp_open(at)` | Gives a socket of UDP, or `nullptr`. |
| `os_udp_send(s, to, bytes, len)` | Gives the bytes sent, 0, or -1. |
| `os_udp_receive(s, from, room, len)` | Gives the bytes of one datagram, 0, or -1. |
