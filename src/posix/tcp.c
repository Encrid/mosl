/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <stdlib.h>

#include "os_net.h"

os_socket_t *os_tcp_listen(const os_address_t *at, uint32_t backlog)
{
    os_socket_t *s = os_net_make(SOCK_STREAM, at);
    int most = backlog > INT32_MAX ? INT32_MAX : (int)backlog;

    if (s && !listen(s->handle, most))
        return (s);
    os_net_end(s);
    return (nullptr);
}

static int accept_one(int listener)
{
#ifdef SOCK_CLOEXEC
    return (accept4(listener, nullptr, nullptr, OS_SOCKET_FLAGS));
#else
    return (accept(listener, nullptr, nullptr));
#endif
}

static int take_socket(os_socket_t *listener, os_socket_t *s)
{
    errno = 0;
    s->handle = accept_one(listener->handle);
    if (s->handle < 0)
        return (os_net_is_waiting() ? 1 : -1);
    os_net_set_nonblocking(s->handle);
    return (0);
}

int os_tcp_accept(os_socket_t *listener, os_socket_t **taken)
{
    os_socket_t *s = calloc(1, sizeof(*s));
    int result = s ? take_socket(listener, s) : -1;

    *taken = nullptr;
    if (!result)
        *taken = s;
    else
        free(s);
    return (result);
}

os_socket_t *os_tcp_connect(const os_address_t *to)
{
    os_socket_t *s = os_net_make(SOCK_STREAM, nullptr);
    struct sockaddr_in in = {};

    if (!s)
        return (nullptr);
    os_net_put(&in, to);
    errno = 0;
    if (!connect(s->handle, (struct sockaddr *)&in, sizeof(in))
        || errno == EINPROGRESS)
        return (s);
    os_net_end(s);
    return (nullptr);
}
