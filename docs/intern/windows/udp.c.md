# src/windows/udp.c

On Windows, this file gives the open, the send and the receive of UDP: `docs/extern/os.h.md`, *The sockets*.

## The open

`os_udp_open` binds a new socket of UDP with `os_net_make`.
Then `WSAIoctl` turns `SIO_UDP_CONNRESET` off. Else a datagram of the system that tells of a port with no socket ends the next read with an error.

## A send and a receive

The send checks the length as on POSIX: `docs/intern/posix/udp.c.md`, *A send and a receive*.
`os_udp_receive` calls `recvfrom`. A datagram longer than the room gives `WSAEMSGSIZE`, so the receive gives -1.
Each one gives 0 for `WSAEWOULDBLOCK`, and -1 for each other error.

## Functions

| Function | Result |
| --- | --- |
| `os_udp_open(at)` | Gives a socket of UDP, or `nullptr`. |
| `os_udp_send(s, to, bytes, len)` | Gives the bytes sent, 0, or -1. |
| `os_udp_receive(s, from, room, len)` | Gives the size of the datagram, 0 with none, or -1. |
