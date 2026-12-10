# src/windows/os_net.h

This header gives the socket of Windows, the type of each call of Winsock that a socket loads, and the helpers of the sockets.
It includes `src/windows/os_sockets.h`, which gives the first types.

## The calls

A socket loads `ws2_32.dll` itself: `docs/extern/os.h.md`, *The sockets*.
`enum net_call` gives the place of each call in `calls` of the socket, and `NET_CALLS` their count.
`NET_CALL` gives the call at a place, of the type that it names.

| Type | Call |
| --- | --- |
| `last_error_t`, `set_error_t` | `WSAGetLastError`, `WSASetLastError` |
| `ioctl_t`, `wsa_ioctl_t` | `ioctlsocket`, `WSAIoctl` |
| `send_to_t`, `receive_from_t` | `sendto`, `recvfrom` |
| `listen_t`, `accept_t`, `connect_t` | `listen`, `accept`, `connect` |
| `send_t`, `receive_t` | `send`, `recv` |
| `select_t`, `option_t` | `select`, `getsockopt` |

## The socket

| Field | Content |
| --- | --- |
| `library` | The handle of `ws2_32.dll`, or null. |
| `handle` | The socket of the system, or `INVALID_SOCKET`. |
| `started` | Whether `WSAStartup` gave 0, so that the end calls `WSACleanup`. |
| `calls` | The calls of `enum net_call`. |

`OS_UDP_CONNRESET` is the code of `SIO_UDP_CONNRESET`. `OS_INT_MOST` is the largest `int`.
