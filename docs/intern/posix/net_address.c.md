# src/posix/net_address.c

This file turns an address of the layer into an address of the system and back, and waits for a socket with `poll`.

## The address

The 4 bytes of `ip` go into `sin_addr` in their order.
`os_set_port` and `os_get_port` of `src/common/port_bytes.c` write and read the port in the order of the network.

## The wait

`os_net_poll` waits with `poll` for `POLLIN` or for `POLLOUT`, in milliseconds. `nanos` rounds up to a millisecond, so the wait does not end before its time. `OS_FOREVER` gives -1, a wait with no end.
After a wait that ends, `getsockopt` reads `SO_ERROR`. A failed call or an error of the socket gives -1.

The define `MOSL_CUT_ROUND` rounds `nanos` down. `docs/tests/rules.md`, *The cuts*, tells which build sets it.

## Functions

| Function | Result |
| --- | --- |
| `os_net_put(in, at)` | Writes the address of the layer into the address of the system. |
| `os_net_take(at, in)` | Writes the address of the system into the address of the layer. |
| `get_wait(nanos)` | Gives the milliseconds of `nanos` for `poll`, at most `INT32_MAX`, or -1 for `OS_FOREVER`. |
| `os_net_poll(s, write, nanos)` | Gives 0 when the socket is ready, 1 when the time passed, or -1. |
