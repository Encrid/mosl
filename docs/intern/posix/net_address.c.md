# src/posix/net_address.c

This file turns an address of the layer into an address of the system and back, and waits for a socket with `poll`.

## The address

The 4 bytes of `ip` go into `sin_addr` in their order.
`os_set_port` and `os_get_port` of `src/common/port_bytes.c` write and read the port in the order of the network.

## The wait

`os_net_poll` waits with `poll` for `POLLIN` or for `POLLOUT`, until the deadline of `os_get_deadline`. `os_get_wait` gives the milliseconds that are left.
A signal ends `poll` with `EINTR`, and 1 call of `poll` waits at most about 24 days. In both cases, the wait goes on until the deadline.
After a wait that ends, `getsockopt` reads `SO_ERROR`. A failed call or an error of the socket gives -1.

The define `MOSL_CUT_AGAIN` ends the wait at a signal. `docs/tests/rules.md`, *The cuts*, tells which build sets it.

## Functions

| Function | Result |
| --- | --- |
| `os_net_put(in, at)` | Writes the address of the layer into the address of the system. |
| `os_net_take(at, in)` | Writes the address of the system into the address of the layer. |
| `os_net_poll(s, write, nanos)` | Gives 0 when the socket is ready, 1 when the time passed, or -1. |
