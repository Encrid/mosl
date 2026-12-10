/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sockets.h"

int sockets_udp_pair(char **)
{
    os_socket_t *a = os_udp_open(&LOOPBACK);
    os_socket_t *b = os_udp_open(&LOOPBACK);
    os_address_t at_a = {};
    os_address_t at_b = {};
    os_address_t from = {};
    char room[16] = "";
    int64_t got = -2;

    if (a && b && !os_socket_get_address(a, &at_a)
        && !os_socket_get_address(b, &at_b)) {
        got = os_udp_send(a, &at_b, "hello", 5);
        printf("send: %lld\n", (long long)got);
        if (got > 0)
            printf("wait: %d\n", os_socket_wait(b, OS_FOREVER - 1));
        got = os_udp_receive(b, &from, room, sizeof(room));
    }
    printf("udp: %lld %.*s from %s\n", (long long)got, got > 0 ? (int)got : 0,
        room, from.port && from.port == at_a.port
        && !memcmp(from.ip, at_a.ip, 4) ? "a" : "elsewhere");
    os_socket_close(a);
    os_socket_close(b);
    return (0);
}

static void send_short(os_socket_t *a, const os_address_t *at,
    const char *bytes, size_t len)
{
    char room[4] = "";
    int64_t sent = os_udp_send(a, at, bytes, len);

    printf("send: %lld\n", (long long)sent);
    printf("wait: %d\n", sent > 0 ? os_socket_wait(a, OS_FOREVER) : -1);
    printf("receive: %lld\n", (long long)os_udp_receive(a, nullptr, room,
        sizeof(room)));
}

int sockets_udp_alone(char **words)
{
    os_socket_t *a = os_udp_open(&LOOPBACK);
    size_t len = strtoull(words[2], nullptr, 10);
    char *bytes = calloc(len + 1, 1);
    os_address_t at = {};
    char room[4] = "";

    if (!a || !bytes || os_socket_get_address(a, &at))
        printf("udp: open refused\n");
    else if (!strcmp(words[1], "send"))
        printf("send: %lld\n", (long long)os_udp_send(a, &at, bytes, len));
    else if (!strcmp(words[1], "short"))
        send_short(a, &at, bytes, len);
    else {
        printf("receive: %lld\n", (long long)os_udp_receive(a, nullptr, room,
            sizeof(room)));
        printf("wait: %d\n", os_socket_wait(a, SHORT_NANOS));
    }
    free(bytes);
    os_socket_close(a);
    return (0);
}
