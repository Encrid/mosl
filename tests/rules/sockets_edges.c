/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <string.h>

#include "rules.h"

constexpr size_t ROOM = 1024;
constexpr size_t FULL_CHUNK = 1 << 16;
constexpr unsigned FULL_MOST = 1 << 12;
constexpr unsigned TAKES = 8;
constexpr unsigned AGAIN = 2;
constexpr uint64_t LONG_WAIT = 20 * OS_SECOND;
constexpr uint64_t YEARS = 0x8000'0000 * OS_SECOND;
constexpr uint64_t NO_WAIT = OS_SECOND / 100;

#ifdef _WIN32
constexpr bool WINDOWS = true;
#else
constexpr bool WINDOWS = false;
#endif

// A datagram that is longer than the room is lost, and the receive gives -1. A
// shorter one is taken, also with no place for its sender.
static void take_one(rules_run_t *run, os_socket_t *a, os_socket_t *b,
    const os_address_t *to)
{
    char bytes[ROOM];
    char room[ROOM] = {};
    size_t len = 2 + rules_below(run, ROOM - 2);
    size_t size = rules_below(run, 2) ? len : 1 + rules_below(run, len - 1);
    bool fits = size == len;
    uint64_t nanos = rules_below(run, NO_WAIT);
    bool early = rules_below(run, 2);
    uint64_t start;

    rules_reach(run, fits ? 0 : 1);
    rules_fill(run, bytes, len);
    rules_expect(run, "a receive with no datagram", os_udp_receive(b, nullptr,
        room, size), 0);
    if (early)
        rules_end_early("select", "poll");
    start = os_get_now();
    rules_expect(run, "a wait with no datagram", os_socket_wait(b, nanos), 1);
    rules_expect(run, "a wait that ends before its time",
        os_get_now() - start < nanos, 0);
    if (early && (!WINDOWS || rules_is_refused()))
        rules_reach(run, 4);
    rules_plan("");
    rules_expect(run, "a wait of no time", os_socket_wait(b, 0), 1);
    rules_expect(run, "a send", os_udp_send(a, to, bytes, len), (int64_t)len);
    rules_expect(run, "a wait for a datagram", os_socket_wait(b, LONG_WAIT),
        0);
    rules_expect(run, "a wait of many years for a datagram that came",
        os_socket_wait(b, YEARS + rules_below(run, YEARS)), 0);
    if (!run->broken)
        rules_expect(run, "a wait with no bound for a datagram",
            os_socket_wait(b, OS_FOREVER), 0);
    rules_expect(run, "a receive in a short room", os_udp_receive(b, nullptr,
        room, size), fits && !run->cut ? (int64_t)len : -1);
    if (fits)
        rules_expect(run, "the bytes in the room", memcmp(room, bytes, len),
            0);
}

// A different program can take the port of a socket that is gone, and answer.
// Such a datagram does not count.
static int64_t receive(os_socket_t *s, const os_address_t *gone, bool wait)
{
    os_address_t from = *gone;
    char room[ROOM];
    int64_t got = 1;

    while (got > 0 && from.port == gone->port) {
        if (wait && os_socket_wait(s, LONG_WAIT))
            return (0);
        got = os_udp_receive(s, &from, room, ROOM);
    }
    return (got);
}

// A datagram to a port with no socket can come back as an error. The sender
// then still takes the datagrams that others send to it.
static void check_back(rules_run_t *run, os_socket_t *a, os_socket_t *b)
{
    os_socket_t *gone = os_udp_open(&RULES_LOOPBACK);
    os_address_t at = {};
    os_address_t back = {};
    char room[ROOM];
    size_t len = 1 + rules_below(run, ROOM);

    rules_expect(run, "a socket that goes", gone
        && !os_socket_get_address(gone, &at)
        && !os_socket_get_address(a, &back), 1);
    os_socket_close(gone);
    rules_fill(run, room, len);
    for (unsigned i = 0; i < 1 + rules_turn(run) % 3; i++)
        rules_expect(run, "a send to no socket", os_udp_send(a, &at, room,
            len), (int64_t)len);
    (void)os_socket_wait(a, NO_WAIT);
    rules_expect(run, "a receive after a send to no socket",
        receive(a, &at, false), 0);
    rules_expect(run, "a send back", os_udp_send(b, &back, room, len),
        (int64_t)len);
    rules_expect(run, "a receive of the send back", receive(a, &at, true),
        (int64_t)len);
}

// The system can take some writes after the end of the other side. Then each
// write gives -1, and no signal ends the process. The first one that fails can
// tell a reset, and only a later one can send the signal of a broken pipe.
static void check_ended(rules_run_t *run, os_socket_t *client)
{
    uint64_t end = os_get_now() + LONG_WAIT;
    os_event_t *pause = os_event_create();
    int64_t got = 0;

    while (pause && got >= 0 && os_get_now() < end) {
        got = os_tcp_write(client, "after", 5);
        os_event_wait(pause, OS_SECOND / 1000);
    }
    rules_expect(run, "a write after the end of the other side", got, -1);
    for (unsigned i = 0; i < AGAIN; i++)
        rules_expect(run, "a write after a write that failed",
            os_tcp_write(client, "after", 5), -1);
    os_event_free(pause);
}

// A write to a full connection gives 0. After a read, a write works again.
static void fill(rules_run_t *run, os_socket_t *client, os_socket_t *server)
{
    static char chunk[FULL_CHUNK];
    int64_t got = 1;
    unsigned wrote = 0;

    while (got > 0 && wrote++ < FULL_MOST)
        got = os_tcp_write(client, chunk, FULL_CHUNK);
    rules_reach(run, 2);
    rules_expect(run, "a write to a full connection", got, 0);
    rules_expect(run, "a wait for data", os_socket_wait(server, LONG_WAIT), 0);
    rules_expect(run, "a read of a full connection", os_tcp_read(server, chunk,
        FULL_CHUNK) > 0, 1);
}

// The port of an open client has no listener, and no other program can take it.
// Windows tries such a connect again for 2 s, so only 1 seed in 16 does it.
static void check_refused(rules_run_t *run, const os_socket_t *open)
{
    os_socket_t *client = nullptr;
    os_address_t at = {};
    int got = -2;

    if (rules_turn(run) % 16)
        return;
    rules_reach(run, 3);
    if (!os_socket_get_address(open, &at)) {
        client = os_tcp_connect(&at);
        got = client ? os_tcp_wait_connect(client, LONG_WAIT) : -1;
    }
    rules_expect(run, "a connect to a port with no listener", got, -1);
    os_socket_close(client);
}

static void check_connection(rules_run_t *run)
{
    os_socket_t *listener = os_tcp_listen(&RULES_LOOPBACK, UINT32_MAX);
    os_socket_t *client = nullptr;
    os_socket_t *server = nullptr;
    os_address_t at = {};

    if (listener && !os_socket_get_address(listener, &at)) {
        rules_expect(run, "an accept with no client", os_tcp_accept(listener,
            &server), 1);
        client = os_tcp_connect(&at);
    }
    if (rules_expect(run, "a client", client != nullptr, 1)
        && !os_socket_wait(listener, LONG_WAIT)
        && !os_tcp_accept(listener, &server))
        fill(run, client, server);
    rules_expect(run, "a server", server != nullptr, 1);
    if (client)
        check_refused(run, client);
    os_socket_close(server);
    if (server)
        check_ended(run, client);
    os_socket_close(client);
    os_socket_close(listener);
    os_socket_close(nullptr);
}

void rules_check_rooms(rules_run_t *run)
{
    os_socket_t *a = os_udp_open(&RULES_LOOPBACK);
    os_socket_t *b = os_udp_open(&RULES_LOOPBACK);
    os_address_t to = {};

    if (rules_expect(run, "a pair of sockets", a && b
        && !os_socket_get_address(b, &to), 1)) {
        for (unsigned i = 0; i < TAKES && !run->broken; i++)
            take_one(run, a, b, &to);
        check_back(run, a, b);
    }
    os_socket_close(a);
    os_socket_close(b);
    check_connection(run);
}
