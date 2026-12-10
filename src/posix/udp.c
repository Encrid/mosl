/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <sys/uio.h>

#include "os_net.h"

os_socket_t *os_udp_open(const os_address_t *at)
{
    os_socket_t *s = os_net_make(SOCK_DGRAM, at);
    int room = OS_SEND_ROOM;

    if (!s || !setsockopt(s->handle, SOL_SOCKET, SO_SNDBUF, &room,
        sizeof(room)))
        return (s);
    os_socket_close(s);
    return (nullptr);
}

int64_t os_udp_send(os_socket_t *s, const os_address_t *to,
    const void *bytes, size_t len)
{
    struct sockaddr_in in = {};
    ssize_t sent;

    if (!len || len > OS_DATAGRAM_MOST)
        return (-1);
    os_net_put(&in, to);
    errno = 0;
    sent = sendto(s->handle, bytes, len, 0, (struct sockaddr *)&in,
        sizeof(in));
    if (sent >= 0)
        return (sent);
    return (os_net_is_waiting() ? 0 : -1);
}

int64_t os_udp_receive(os_socket_t *s, os_address_t *from, void *room,
    size_t len)
{
    struct sockaddr_in in = {};
    struct iovec part = { .iov_base = room, .iov_len = len };
    struct msghdr message = { .msg_name = &in, .msg_namelen = sizeof(in),
        .msg_iov = &part, .msg_iovlen = 1 };
    ssize_t got;

    errno = 0;
    got = recvmsg(s->handle, &message, 0);
    if (got < 0)
        return (os_net_is_waiting() ? 0 : -1);
    if (message.msg_flags & MSG_TRUNC)
        return (-1);
    if (from)
        os_net_take(from, &in);
    return (got);
}
