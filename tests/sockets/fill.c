/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>

#include "sockets.h"

constexpr size_t FILL_CHUNK = 65536;
constexpr uint32_t FILL_MOST = 4096;

static void fill(os_socket_t *client)
{
    char *chunk = calloc(FILL_CHUNK, 1);
    int64_t sent = chunk ? 1 : -1;

    for (uint32_t i = 0; i < FILL_MOST && sent > 0; i++)
        sent = os_tcp_write(client, chunk, FILL_CHUNK);
    printf("fill: %lld\n", (long long)sent);
    free(chunk);
}

int sockets_tcp_fill(char **)
{
    os_socket_t *listener = os_tcp_listen(&LOOPBACK, 1);
    os_socket_t *client = nullptr;
    os_socket_t *server = nullptr;
    os_address_t at = {};

    if (listener && !os_socket_get_address(listener, &at))
        client = os_tcp_connect(&at);
    if (client && !os_tcp_wait_connect(client, WAIT_NANOS)
        && !os_socket_wait(listener, WAIT_NANOS)
        && !os_tcp_accept(listener, &server))
        fill(client);
    else
        printf("fill: refused\n");
    os_socket_close(server);
    os_socket_close(client);
    os_socket_close(listener);
    return (0);
}
