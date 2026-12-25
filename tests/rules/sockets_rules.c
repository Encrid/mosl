/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr unsigned DATAGRAMS = 6;
constexpr size_t STREAM_MOST = 1 << 18;
constexpr size_t CHUNK_MOST = 1 << 14;
constexpr uint64_t LONG_WAIT = 5 * OS_SECOND;

static size_t datagram_len(rules_run_t *run)
{
    if (!rules_below(run, 4)) {
        rules_reach(run, 0);
        return (OS_DATAGRAM_MOST);
    }
    rules_reach(run, 1);
    return (1 + rules_below(run, OS_DATAGRAM_MOST));
}

static bool same_address(const os_address_t *a, const os_address_t *b)
{
    return (a->port == b->port && !memcmp(a->ip, b->ip, 4));
}

static void send_one(rules_run_t *run, os_socket_t *a, os_socket_t *b,
    char *bytes)
{
    size_t len = datagram_len(run);
    char *room = calloc(OS_DATAGRAM_MOST + 1, 1);
    os_address_t at_a = {};
    os_address_t at_b = {};
    os_address_t from = {};
    int64_t got = -2;

    rules_fill(run, bytes, len);
    if (room && !os_socket_get_address(a, &at_a)
        && !os_socket_get_address(b, &at_b)) {
        rules_expect(run, "a send", os_udp_send(a, &at_b, bytes, len),
            (int64_t)len);
        rules_expect(run, "a wait", os_socket_wait(b, LONG_WAIT), 0);
        got = os_udp_receive(b, &from, room, OS_DATAGRAM_MOST + 1);
    }
    if (run->cut)
        bytes[rules_below(run, len)] ^= 1;
    rules_expect(run, "a receive", got, (int64_t)len);
    rules_expect(run, "the bytes", got == (int64_t)len
        && !memcmp(room, bytes, len), 1);
    rules_expect(run, "the sender", same_address(&from, &at_a), 1);
    rules_expect(run, "the address of a socket", memcmp(at_a.ip,
        RULES_LOOPBACK.ip, sizeof(at_a.ip)), 0);
    free(room);
}

void rules_check_datagrams(rules_run_t *run)
{
    os_socket_t *a = os_udp_open(&RULES_LOOPBACK);
    os_socket_t *b = os_udp_open(&RULES_LOOPBACK);
    char *bytes = calloc(OS_DATAGRAM_MOST, 1);

    if (!a || !b || !bytes)
        rules_expect(run, "a pair of sockets", -1, 0);
    else {
        for (unsigned i = 0; i < DATAGRAMS && !run->broken; i++)
            send_one(run, a, b, bytes);
    }
    free(bytes);
    os_socket_close(a);
    os_socket_close(b);
}

static size_t read_all(rules_run_t *run, os_socket_t *server, char *room,
    size_t from, size_t to)
{
    int64_t got;

    while (from < to) {
        if (os_socket_wait(server, LONG_WAIT))
            return (from);
        got = os_tcp_read(server, room + from, 1 + rules_below(run,
            CHUNK_MOST));
        if (got <= 0)
            return (from);
        from += (size_t)got;
    }
    return (from);
}

static void carry(rules_run_t *run, os_socket_t *client, os_socket_t *server,
    size_t len)
{
    char *bytes = malloc(len);
    char *room = malloc(len + CHUNK_MOST);
    size_t sent = 0;
    size_t taken = 0;
    int64_t got = 1;

    if (bytes && room) {
        rules_fill(run, bytes, len);
        while (sent < len && got > 0 && taken == sent) {
            size_t chunk = 1 + rules_below(run,
                len - sent < CHUNK_MOST ? len - sent : CHUNK_MOST);

            if (!sent)
                chunk = 1;
            if (chunk == 1)
                rules_reach(run, 0);
            got = os_tcp_write(client, bytes + sent, chunk);
            sent += got > 0 ? (size_t)got : 0;
            taken = read_all(run, server, room, taken, sent);
        }
        if (run->cut)
            bytes[rules_below(run, len)] ^= 1;
        rules_expect(run, "the bytes taken", (int64_t)taken, (int64_t)len);
        rules_expect(run, "the bytes", taken == len
            && !memcmp(room, bytes, len), 1);
    }
    free(bytes);
    free(room);
}

static void talk(rules_run_t *run, os_socket_t *client, os_socket_t *listener)
{
    os_socket_t *server = nullptr;
    char room[4];

    rules_expect(run, "a connect", os_tcp_wait_connect(client, LONG_WAIT), 0);
    if (rules_expect(run, "a listen wait", os_socket_wait(listener, LONG_WAIT),
        0))
        rules_expect(run, "an accept", os_tcp_accept(listener, &server), 0);
    if (server) {
        size_t len = 1 + rules_below(run, STREAM_MOST);

        if (rules_turn(run) % 4 == 0)
            len = STREAM_MOST;
        if (len == STREAM_MOST)
            rules_reach(run, 1);
        carry(run, client, server, len);
        rules_expect(run, "a read of none", os_tcp_read(server, room, 4), 0);
        os_socket_close(client);
        client = nullptr;
        rules_expect(run, "an end wait", os_socket_wait(server, LONG_WAIT),
            0);
        rules_expect(run, "an end", os_tcp_read(server, room, 4), -1);
    }
    os_socket_close(client);
    os_socket_close(server);
}

void rules_check_connections(rules_run_t *run)
{
    os_socket_t *listener = os_tcp_listen(&RULES_LOOPBACK, 1);
    os_socket_t *client = nullptr;
    os_address_t at = {};

    if (!listener || os_socket_get_address(listener, &at))
        rules_expect(run, "a listener", -1, 0);
    else {
        client = os_tcp_connect(&at);
        if (!client)
            rules_expect(run, "a client", -1, 0);
        else
            talk(run, client, listener);
    }
    os_socket_close(listener);
}
