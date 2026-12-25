# src/posix/net_make.c

This file makes a socket of the system that never waits.

## The make

1. `os_net_make` takes the memory of the socket, and makes the socket of the system.
2. `os_net_set_nonblocking` sets the flags of the descriptor to `O_NONBLOCK`, with `fcntl`. A new socket has no other status flag to keep.
   The file ignores the result of `fcntl`: `docs/intern/posix/process_start.c.md` tells why.
   It also sets `OS_SOCKET_KEPT`, which is `FD_CLOEXEC`, so that a child process gets no socket. A child with a copy would keep the port and the connection after `os_socket_close`.
3. `os_net_set_nonblocking` also calls `os_quiet_pipe`. On macOS, a write to a closed connection then sends no `SIGPIPE`.
4. With an address, `bind_at` binds the socket to it.

On Linux, `OS_SOCKET_FLAGS` sets `FD_CLOEXEC` in the call that makes the socket. macOS has no such flag.
There, a process that a different thread starts between the 2 calls gets the socket.
The rule `starts` holds the flag of Linux. It makes the system refuse the second call, and a child process must still not get the socket.

A failure closes the descriptor, frees the memory, and gives `nullptr`.

## A call that would wait

`os_net_is_waiting` tells if `errno` is `EAGAIN` or `EINTR`. On Linux and macOS, `EWOULDBLOCK` is `EAGAIN`, and a `static_assert` keeps that true. Each call sets `errno` to 0 first.
Thus a call that a case makes fail, which sets no `errno`, gives -1 and not 0.

## Functions

| Function | Result |
| --- | --- |
| `os_net_is_waiting()` | Gives true if the last call would wait, or a signal stopped it. |
| `os_net_set_nonblocking(handle)` | Sets the descriptor to never wait, to stay out of a child process, and to send no `SIGPIPE`. |
| `bind_at(handle, at)` | Binds the descriptor to `*at`, or does nothing with no address. Gives false if the bind fails. |
| `os_net_make(type, at)` | Gives a socket that never waits, or `nullptr`. |
