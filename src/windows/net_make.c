/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <string.h>

#include "os_net.h"

static bool bind_at(os_socket_t *s, const os_address_t *at)
{
    struct sockaddr_in in = {};

    if (!at)
        return (true);
    os_net_put(&in, at);
    return (!NET_CALL(s, bind_t, NET_BIND)(s->handle, (struct sockaddr *)&in,
        sizeof(in)));
}

os_socket_t *os_net_make(int type, int protocol, const os_address_t *at)
{
    os_socket_t *s = os_net_start();
    u_long on = 1;

    if (!s)
        return (nullptr);
    s->handle = NET_CALL(s, socket_t, NET_SOCKET)(AF_INET, type, protocol);
    if (s->handle != INVALID_SOCKET
        && !NET_CALL(s, ioctl_t, NET_IOCTL)(s->handle, FIONBIO, &on)
        && bind_at(s, at))
        return (s);
    os_net_end(s);
    return (nullptr);
}

void os_net_put(struct sockaddr_in *in, const os_address_t *at)
{
    in->sin_family = AF_INET;
    memcpy(&in->sin_addr, at->ip, sizeof(at->ip));
    os_set_port(&in->sin_port, at->port);
}

void os_net_take(os_address_t *at, const struct sockaddr_in *in)
{
    *at = (os_address_t){};
    memcpy(at->ip, &in->sin_addr, sizeof(at->ip));
    at->port = (uint16_t)os_get_port(&in->sin_port);
}

int os_net_clamp(size_t len)
{
    return (len > (size_t)OS_INT_MOST ? OS_INT_MOST : (int)len);
}
