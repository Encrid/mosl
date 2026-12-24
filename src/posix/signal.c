/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "os_types.h"

#ifdef MOSL_CUT_LINE
    #ifndef MOSL_TEST_BUILD
        #error MOSL_CUT_LINE cuts a step: only a test build sets it
    #endif
constexpr bool FLAG_FIRST = true;
#else
constexpr bool FLAG_FIRST = false;
#endif
constexpr int LINE_WAIT = 100;

static struct os_stop *get_stop(void)
{
    static struct os_stop stop;

    return (&stop);
}

static void catch_stop([[maybe_unused]] int number)
{
    struct os_stop *stop = get_stop();
    struct pollfd output = {.fd = STDOUT_FILENO, .events = POLLOUT};
    [[maybe_unused]] ssize_t written;
    int kept = errno;

    if (atomic_exchange_explicit(&stop->began, true, memory_order_seq_cst))
        _Exit(1);
    if (FLAG_FIRST)
        atomic_store_explicit(&stop->caught, true, memory_order_seq_cst);
    if (poll(&output, !FLAG_FIRST, LINE_WAIT) <= 0
        || output.revents & POLLNVAL)
        atomic_store_explicit(&stop->caught, true, memory_order_seq_cst);
    written = write(STDOUT_FILENO,
        (const char *)atomic_load_explicit(&stop->line, memory_order_seq_cst),
        atomic_load_explicit(&stop->length, memory_order_seq_cst));
    atomic_store_explicit(&stop->caught, true, memory_order_seq_cst);
    errno = kept;
}

static int catch_one(int number, const struct sigaction *act)
{
    struct sigaction old = {};

    sigaction(number, nullptr, &old);
    if (old.sa_handler == SIG_IGN)
        return (0);
    return (sigaction(number, act, nullptr));
}

int os_signal_catch(const char *line)
{
    struct os_stop *stop = get_stop();
    struct sigaction act = {};

    atomic_store_explicit(&stop->line, (uintptr_t)line, memory_order_seq_cst);
    atomic_store_explicit(&stop->length, strlen(line), memory_order_seq_cst);
    act.sa_handler = catch_stop;
    act.sa_flags = SA_RESTART | SA_NODEFER;
    sigemptyset(&act.sa_mask);
    return (catch_one(SIGINT, &act) | catch_one(SIGTERM, &act)
        | catch_one(SIGHUP, &act) | (signal(SIGPIPE, SIG_IGN) == SIG_ERR));
}

bool os_signal_is_caught(void)
{
    return (atomic_load_explicit(&get_stop()->caught, memory_order_seq_cst));
}
