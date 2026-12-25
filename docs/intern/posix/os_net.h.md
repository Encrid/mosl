# src/posix/os_net.h

This header gives the socket of Linux and macOS, and the helpers of the sockets.
It includes `<fcntl.h>`, `<netinet/in.h>` and `<sys/socket.h>`.

## The socket

`struct os_socket` holds `handle`, the descriptor of the system.

## The constants

| Constant | Content |
| --- | --- |
| `OS_SOCKET_FLAGS` | `SOCK_CLOEXEC` where the system has it, as on Linux, else 0. |
| `OS_SOCKET_KEPT` | `FD_CLOEXEC`: the flag that keeps a socket out of a child process, set after the make of the socket. |
| `OS_SEND_FLAGS` | `MSG_NOSIGNAL` where the headers of the system have it, else 0. Thus a write to a closed connection sends no `SIGPIPE`. |
| `OS_SEND_ROOM` | 65536: the room to send that `os_udp_open` gives a socket. |

The define `MOSL_CUT_GIVEN` makes `OS_SOCKET_FLAGS` 0, and on macOS also `OS_SOCKET_KEPT`. `docs/tests/rules.md`, *The cuts*, tells which build sets it.

On macOS, `os_net_set_nonblocking` also calls `os_quiet_pipe`, which sets `F_SETNOSIGPIPE` on the socket. Thus a macOS that does not know `MSG_NOSIGNAL` sends no signal too.
