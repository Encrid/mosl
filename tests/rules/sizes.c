/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>

#include "rules.h"

constexpr uint64_t QUIET = 20'000'000;
constexpr uint64_t SPREAD = 1 << 20;

static size_t make_len(rules_run_t *run)
{
    uint64_t kind = rules_below(run, 3);
    size_t len = 0;

    if (kind == 1)
        len = OS_DATAGRAM_MOST + 1 + rules_below(run, SPREAD);
    if (kind == 2)
        len = SIZE_MAX - rules_below(run, SPREAD);
    rules_mix(run, (int64_t)len);
    return (len);
}

static int64_t send_bad(rules_run_t *run, os_socket_t *a,
    const os_address_t *to, size_t len)
{
    char small[8] = "";
    char *big = nullptr;
    int64_t sent = -2;

    if (!run->cut)
        return (os_udp_send(a, to, small, len));
    big = calloc(OS_DATAGRAM_MOST, 1);
    if (big)
        sent = os_udp_send(a, to, big, len && len <= OS_DATAGRAM_MOST ? len
            : OS_DATAGRAM_MOST);
    free(big);
    return (sent);
}

static void check_datagram(rules_run_t *run)
{
    os_socket_t *a = os_udp_open(&RULES_LOOPBACK);
    os_socket_t *b = os_udp_open(&RULES_LOOPBACK);
    os_address_t at = {};
    size_t len = make_len(run);

    if (!a || !b || os_socket_get_address(b, &at))
        rules_expect(run, "a pair of sockets", -1, 0);
    else {
        rules_expect(run, "a send of a bad length", send_bad(run, a, &at,
            len), -1);
        rules_expect(run, "a wait for a datagram that no send gave",
            os_socket_wait(b, QUIET), 1);
    }
    os_socket_close(a);
    os_socket_close(b);
}

static void stay(void *arg)
{
    *(bool *)arg = true;
}

static void check_space(rules_run_t *run)
{
    size_t reserve = SIZE_MAX - rules_below(run, SPREAD) * 4096;
    size_t stack = SIZE_MAX - rules_below(run, SPREAD);
    void *base = os_reserve(reserve, rules_below(run, SPREAD));
    bool ran = false;
    os_thread_t *t = os_thread_start(stay, &ran, stack);

    rules_expect(run, "a reservation past the address space",
        base != nullptr, 0);
    rules_expect(run, "a thread with a stack past the address space",
        t != nullptr, 0);
    if (base)
        os_release(base, reserve);
    if (t)
        os_thread_join(t);
    rules_expect(run, "a run of a refused thread", ran, 0);
}

static void check_link(rules_run_t *run)
{
    char path[RULES_PATH];

    rules_join(path, run->folder, "l");
    rules_expect(run, "a link to an empty target", os_link_make(path, ""),
        -1);
    rules_expect(run, "the entry of the refused link", os_path_entry(path),
        0);
}

void rules_check_sizes(rules_run_t *run)
{
    check_datagram(run);
    check_space(run);
    check_link(run);
}
