# src/windows/net_make.c

On Windows, this file creates each socket, and converts each address between mosl and Winsock.

## The make

`os_net_make` starts the library, makes the socket, and sets it to never wait, with `ioctlsocket` and `FIONBIO`.
With an address, it binds the socket to it. A failure ends the socket and gives `nullptr`.

## The address

The conversion is the one of POSIX: `docs/intern/posix/net_address.c.md`, *The address*.

## Functions

| Function | Result |
| --- | --- |
| `bind_at(s, at)` | Binds the socket when `at` is not null. Gives false when Winsock refuses the bind. |
| `os_net_make(type, protocol, at)` | Gives a socket that never waits, bound to `*at` if `at` is not null, or `nullptr`. |
| `os_net_put(in, at)` | Fills `struct sockaddr_in` from `os_address_t`. |
| `os_net_take(at, in)` | Fills `os_address_t` from `struct sockaddr_in`. |
| `os_net_clamp(len)` | Gives `len`, or the largest `int` for a larger `len`. |
