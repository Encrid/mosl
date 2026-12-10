/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include "os_net.h"

os_socket_t *os_tcp_listen(const os_address_t *at, uint32_t backlog)
{
    os_socket_t *s = os_net_make(SOCK_STREAM, IPPROTO_TCP, at);
    int most = backlog > (uint32_t)OS_INT_MOST ? OS_INT_MOST : (int)backlog;

    if (s && !NET_CALL(s, listen_t, NET_LISTEN)(s->handle, most))
        return (s);
    if (s)
        os_net_end(s);
    return (nullptr);
}

static int take_socket(os_socket_t *listener, os_socket_t *s)
{
    u_long on = 1;
    int waiting;

    s->handle = NET_CALL(s, accept_t, NET_ACCEPT)(listener->handle, nullptr,
        nullptr);
    if (s->handle == INVALID_SOCKET) {
        waiting = os_net_get_error(s) == WSAEWOULDBLOCK;
        return (waiting ? 1 : -1);
    }
    if (NET_CALL(s, ioctl_t, NET_IOCTL)(s->handle, FIONBIO, &on))
        return (-1);
    return (0);
}

int os_tcp_accept(os_socket_t *listener, os_socket_t **taken)
{
    os_socket_t *s = os_net_start();
    int result = s ? take_socket(listener, s) : -1;

    *taken = nullptr;
    if (!result)
        *taken = s;
    else if (s)
        os_net_end(s);
    return (result);
}

os_socket_t *os_tcp_connect(const os_address_t *to)
{
    os_socket_t *s = os_net_make(SOCK_STREAM, IPPROTO_TCP, nullptr);
    struct sockaddr_in in = {};

    if (!s)
        return (nullptr);
    os_net_put(&in, to);
    if (!NET_CALL(s, connect_t, NET_CONNECT)(s->handle,
        (struct sockaddr *)&in, sizeof(in))
        || os_net_get_error(s) == WSAEWOULDBLOCK)
        return (s);
    os_net_end(s);
    return (nullptr);
}
