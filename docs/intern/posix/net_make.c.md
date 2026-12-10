# src/posix/net_make.c

This file makes a socket of the system that never waits.

## The make

1. `os_net_make` takes the memory of the socket, and makes the socket of the system.
2. `os_net_set_nonblocking` sets the flags of the descriptor to `O_NONBLOCK`, with `fcntl`. A new socket has no other status flag to keep.
   The file ignores the result of `fcntl`: `docs/intern/posix/process_start.c.md` tells why.
3. Where the system has `SO_NOSIGPIPE`, as macOS, it sets that option too.
4. With an address, `bind_at` binds the socket to it.

A failure closes the descriptor, frees the memory, and gives `nullptr`.

## A call that would wait

`os_net_is_waiting` tells if `errno` is `EAGAIN`, `EWOULDBLOCK` or `EINTR`. Each call sets `errno` to 0 first.
Thus a call that a case makes fail, which sets no `errno`, gives -1 and not 0.

## Functions

| Function | Result |
| --- | --- |
| `os_net_is_waiting()` | Gives true if the last call would wait, or a signal stopped it. |
| `hush_pipe(handle)` | Sets `SO_NOSIGPIPE` where the system has it. Gives false if the call fails. |
| `os_net_set_nonblocking(handle)` | Sets the descriptor to never wait. Gives false if `hush_pipe` fails. |
| `bind_at(handle, at)` | Binds the descriptor to `*at`, or does nothing with no address. Gives false if the bind fails. |
| `os_net_make(type, at)` | Gives a socket that never waits, or `nullptr`. |
