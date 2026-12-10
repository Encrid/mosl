/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "os_net.h"

bool os_net_is_waiting(void)
{
    return (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR);
}

static bool hush_pipe(int handle)
{
#ifdef SO_NOSIGPIPE
    int on = 1;

    return (!setsockopt(handle, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on)));
#else
    return (handle >= 0);
#endif
}

bool os_net_set_nonblocking(int handle)
{
    int flags = fcntl(handle, F_GETFL);

    return (flags >= 0 && !fcntl(handle, F_SETFL, flags | O_NONBLOCK)
        && hush_pipe(handle));
}

static bool bind_at(int handle, const os_address_t *at)
{
    struct sockaddr_in in = {};

    if (!at)
        return (true);
    os_net_put(&in, at);
    return (!bind(handle, (struct sockaddr *)&in, sizeof(in)));
}

os_socket_t *os_net_make(int type, const os_address_t *at)
{
    os_socket_t *s = calloc(1, sizeof(*s));

    if (!s)
        return (nullptr);
    s->handle = socket(AF_INET, type, 0);
    if (s->handle >= 0 && os_net_set_nonblocking(s->handle)
        && bind_at(s->handle, at))
        return (s);
    if (s->handle >= 0)
        close(s->handle);
    free(s);
    return (nullptr);
}
