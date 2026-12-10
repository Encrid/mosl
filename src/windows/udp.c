/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include "os_net.h"

os_socket_t *os_udp_open(const os_address_t *at)
{
    os_socket_t *s = os_net_make(SOCK_DGRAM, IPPROTO_UDP, at);
    BOOL off = FALSE;
    DWORD got = 0;

    if (s && !NET_CALL(s, wsa_ioctl_t, NET_WSA_IOCTL)(s->handle,
        OS_UDP_CONNRESET, &off, sizeof(off), nullptr, 0, &got, nullptr,
        nullptr))
        return (s);
    if (s)
        os_net_end(s);
    return (nullptr);
}

int64_t os_udp_send(os_socket_t *s, const os_address_t *to,
    const void *bytes, size_t len)
{
    struct sockaddr_in in = {};
    int sent;

    if (!len || len > OS_DATAGRAM_MOST)
        return (-1);
    os_net_put(&in, to);
    sent = NET_CALL(s, send_to_t, NET_SEND_TO)(s->handle, bytes, (int)len, 0,
        (struct sockaddr *)&in, sizeof(in));
    if (sent >= 0)
        return (sent);
    return (os_net_get_error(s) == WSAEWOULDBLOCK ? 0 : -1);
}

int64_t os_udp_receive(os_socket_t *s, os_address_t *from, void *room,
    size_t len)
{
    struct sockaddr_in in = {};
    int size = sizeof(in);
    int got = NET_CALL(s, receive_from_t, NET_RECEIVE_FROM)(s->handle, room,
        os_net_clamp(len), 0, (struct sockaddr *)&in, &size);

    if (got < 0)
        return (os_net_get_error(s) == WSAEWOULDBLOCK ? 0 : -1);
    if (from)
        os_net_take(from, &in);
    return (got);
}
