# src/posix/os_net.h

This header gives the socket of Linux and macOS, and the helpers of the sockets.
It includes `<netinet/in.h>` and `<sys/socket.h>`.

## The socket

`struct os_socket` holds `handle`, the descriptor of the system.

## The constants

| Constant | Content |
| --- | --- |
| `OS_SEND_FLAGS` | `MSG_NOSIGNAL` where the system has it, as on Linux, else 0. Thus a write to a closed connection sends no `SIGPIPE`. |
| `OS_SEND_ROOM` | 65536: the room to send that `os_udp_open` gives a socket. |

macOS has no `MSG_NOSIGNAL`. There, `os_net_set_nonblocking` calls `os_quiet_pipe`, which sets `F_SETNOSIGPIPE` on the socket in its place.
