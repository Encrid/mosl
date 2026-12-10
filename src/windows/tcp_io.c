/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include "os_net.h"

int64_t os_tcp_read(os_socket_t *s, void *room, size_t len)
{
    int got = NET_CALL(s, receive_t, NET_RECEIVE)(s->handle, room,
        os_net_clamp(len), 0);

    if (got > 0)
        return (got);
    if (got < 0 && os_net_get_error(s) == WSAEWOULDBLOCK)
        return (0);
    return (-1);
}

int64_t os_tcp_write(os_socket_t *s, const void *bytes, size_t len)
{
    int sent = NET_CALL(s, send_t, NET_SEND)(s->handle, bytes,
        os_net_clamp(len), 0);

    if (sent >= 0)
        return (sent);
    return (os_net_get_error(s) == WSAEWOULDBLOCK ? 0 : -1);
}

int os_tcp_wait_connect(os_socket_t *s, uint64_t nanos)
{
    return (os_net_select(s, true, nanos));
}
