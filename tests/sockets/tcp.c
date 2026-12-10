/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>

#include "sockets.h"

static void tcp_read(os_socket_t *client, os_socket_t *server)
{
    char room[16] = "";
    int64_t got = os_tcp_write(client, "ping", 4);

    printf("write: %lld\n", (long long)got);
    if (got > 0)
        printf("read wait: %d\n", os_socket_wait(server, WAIT_NANOS));
    got = os_tcp_read(server, room, sizeof(room));
    printf("read: %lld%s%.*s\n", (long long)got, got > 0 ? " " : "",
        got > 0 ? (int)got : 0, room);
    printf("none: %lld\n", (long long)os_tcp_read(server, room, 4));
    os_socket_close(client);
    printf("end wait: %d\n", os_socket_wait(server, WAIT_NANOS));
    printf("end: %lld\n", (long long)os_tcp_read(server, room, 4));
}

static void tcp_talk(os_socket_t *client, os_socket_t *listener)
{
    os_socket_t *server = nullptr;

    printf("connect: %d\n", os_tcp_wait_connect(client, WAIT_NANOS));
    printf("listen wait: %d\n", os_socket_wait(listener, WAIT_NANOS));
    printf("accept: %d\n", os_tcp_accept(listener, &server));
    if (server)
        tcp_read(client, server);
    else
        os_socket_close(client);
    os_socket_close(server);
}

int sockets_tcp_pair(char **)
{
    os_socket_t *listener = os_tcp_listen(&LOOPBACK, UINT32_MAX);
    os_socket_t *client = nullptr;
    os_socket_t *none = nullptr;
    os_address_t at = {};

    if (!listener || os_socket_get_address(listener, &at)) {
        printf("tcp: listen refused\n");
        os_socket_close(listener);
        return (0);
    }
    printf("accept none: %d\n", os_tcp_accept(listener, &none));
    client = os_tcp_connect(&at);
    if (!client)
        printf("tcp: connect refused\n");
    else
        tcp_talk(client, listener);
    os_socket_close(listener);
    return (0);
}

int sockets_tcp_nobody(char **)
{
    os_socket_t *listener = os_tcp_listen(&LOOPBACK, 1);
    os_socket_t *client = nullptr;
    os_address_t at = {};

    if (!listener || os_socket_get_address(listener, &at)) {
        printf("tcp: listen refused\n");
        os_socket_close(listener);
        return (0);
    }
    os_socket_close(listener);
    client = os_tcp_connect(&at);
    printf("connect: %d\n", client ? os_tcp_wait_connect(client, WAIT_NANOS)
        : -1);
    os_socket_close(client);
    return (0);
}
