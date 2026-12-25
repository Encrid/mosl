/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <string.h>

#include "refusals.h"

// A wait that passes its time is a wrong result: the call before it told no
// refusal, and did nothing.
constexpr uint64_t WAIT = 5 * OS_SECOND;

static int wait_kind(int waited)
{
    return (refusals_kind(waited == -1, !waited));
}

static int end_pair(os_socket_t *a, os_socket_t *b, int kind)
{
    os_socket_close(a);
    os_socket_close(b);
    return (kind);
}

static int send_datagram(const refusals_try_t *t)
{
    os_socket_t *s = os_udp_open(&RULES_LOOPBACK);
    os_address_t at = {};
    char room[sizeof(t->text)] = {};
    int kind;
    int64_t got;

    if (!s || os_socket_get_address(s, &at)
        || os_udp_send(s, &at, t->text, t->len) == -1)
        return (end_pair(s, nullptr, REFUSALS_REFUSED));
    kind = wait_kind(os_socket_wait(s, WAIT));
    if (kind)
        return (end_pair(s, nullptr, kind));
    got = os_udp_receive(s, nullptr, room, sizeof(room));
    return (end_pair(s, nullptr, refusals_kind(got == -1,
        got == (int64_t)t->len && !memcmp(room, t->text, t->len))));
}

static int send_bytes(const refusals_try_t *t, os_socket_t *client,
    os_socket_t *server)
{
    char room[sizeof(t->text)] = {};
    int kind;
    int64_t got;

    if (os_tcp_write(client, t->text, t->len) == -1)
        return (REFUSALS_REFUSED);
    kind = wait_kind(os_socket_wait(server, WAIT));
    if (kind)
        return (kind);
    got = os_tcp_read(server, room, sizeof(room));
    return (refusals_kind(got == -1, got == (int64_t)t->len
        && !memcmp(room, t->text, t->len)));
}

static int take_connection(const refusals_try_t *t, os_socket_t *listener,
    os_socket_t *client)
{
    os_socket_t *server = nullptr;
    int kind = wait_kind(os_tcp_wait_connect(client, WAIT));

    if (!kind)
        kind = wait_kind(os_socket_wait(listener, WAIT));
    if (kind)
        return (kind);
    kind = refusals_kind(os_tcp_accept(listener, &server) == -1 && !server,
        server != nullptr);
    if (kind)
        return (kind);
    kind = send_bytes(t, client, server);
    os_socket_close(server);
    return (kind);
}

static int connect_pair(const refusals_try_t *t)
{
    os_socket_t *listener = os_tcp_listen(&RULES_LOOPBACK, 4);
    os_socket_t *client = nullptr;
    os_address_t at = {};

    if (listener && !os_socket_get_address(listener, &at)) {
        if (!at.port)
            return (end_pair(listener, client, REFUSALS_WRONG));
        client = os_tcp_connect(&at);
    }
    if (!client)
        return (end_pair(listener, client, REFUSALS_REFUSED));
    return (end_pair(listener, client, take_connection(t, listener, client)));
}

const refusals_op_t REFUSALS_SOCKETS[] = {
    {"a datagram", 5, nullptr, send_datagram,
        {{"calloc", .on = REFUSALS_EVERY},
        {"LoadLibraryW", .on = REFUSALS_WINDOWS},
        {"GetProcAddress", .on = REFUSALS_WINDOWS},
        {"WSAStartup", .on = REFUSALS_WINDOWS},
        {"socket", .on = REFUSALS_EVERY},
        {"ioctlsocket", .on = REFUSALS_WINDOWS},
        {"bind", .on = REFUSALS_EVERY},
        {"WSAIoctl", .on = REFUSALS_WINDOWS},
        {"setsockopt", .on = REFUSALS_POSIX},
        {"getsockname", .on = REFUSALS_EVERY},
        {"sendto", .on = REFUSALS_EVERY},
        {"select", .on = REFUSALS_WINDOWS},
        {"poll", .on = REFUSALS_POSIX},
        {"getsockopt", .on = REFUSALS_POSIX},
        {"recvfrom", .on = REFUSALS_WINDOWS},
        {"recvmsg", .on = REFUSALS_POSIX}}},
    {"a connection", 5, nullptr, connect_pair,
        {{"calloc", .on = REFUSALS_EVERY},
        {"LoadLibraryW", .on = REFUSALS_WINDOWS},
        {"WSAStartup", .on = REFUSALS_WINDOWS},
        {"socket", .on = REFUSALS_EVERY},
        {"ioctlsocket", .on = REFUSALS_WINDOWS},
        {"bind", .on = REFUSALS_EVERY},
        {"listen", .on = REFUSALS_EVERY},
        {"getsockname", .on = REFUSALS_EVERY},
        {"connect", .on = REFUSALS_EVERY},
        {"select", .on = REFUSALS_WINDOWS},
        {"poll", .on = REFUSALS_POSIX},
        {"getsockopt", .on = REFUSALS_EVERY},
        {"accept", .on = REFUSALS_WINDOWS | REFUSALS_MACOS},
        {"accept4", .on = REFUSALS_LINUX},
        {"send", .on = REFUSALS_EVERY},
        {"recv", .on = REFUSALS_EVERY}}},
    {},
};
