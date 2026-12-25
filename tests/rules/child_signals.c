/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include "rules.h"

#ifdef _WIN32
int rules_signs(int, char **)
{
    return (0);
}

void rules_check_signs(rules_run_t *, const char *)
{
}
#else
    #include <signal.h>

constexpr int64_t BLOCKED = 1;
constexpr size_t RESET = 4;
constexpr uint64_t PATIENCE = 20 * OS_SECOND;
static const int NUMBERS[] = {SIGINT, SIGTERM, SIGHUP, SIGPIPE, SIGUSR1};
constexpr size_t COUNT = sizeof(NUMBERS) / sizeof(NUMBERS[0]);

// The child ends with 1 bit for a blocked signal, and 1 bit for each of the 4
// signals that does not have its default action.
int rules_signs(int, char **)
{
    int64_t found = 0;
    struct sigaction act = {};
    sigset_t held;

    sigprocmask(SIG_SETMASK, nullptr, &held);
    for (size_t i = 0; i < COUNT; i++) {
        if (sigismember(&held, NUMBERS[i]))
            found |= BLOCKED;
        sigaction(NUMBERS[i], nullptr, &act);
        if (i < RESET && act.sa_handler != SIG_DFL)
            found |= BLOCKED << (i + 1);
    }
    return ((int)found);
}

static int64_t start_signs(rules_run_t *run, const char *self, bool ignored)
{
    const char *argv[] = {self, "child", "signs", nullptr};
    os_process_t *p = os_process_start(&(os_process_start_t){.argv = argv,
        .ignore_interrupt = ignored});
    int64_t status = -1000;

    if (rules_expect(run, "a start with signals that wait", p != nullptr, 1))
        rules_expect(run, "the wait for a child with no signals",
            os_process_wait(p, PATIENCE, &status), 0);
    os_process_free(p);
    return (status);
}

// The caller blocks and ignores generated signals. The new process starts with
// no blocked signal and with the default actions, and the caller keeps its own.
void rules_check_signs(rules_run_t *run, const char *self)
{
    bool ignored = rules_below(run, 2);
    struct sigaction kept[RESET] = {};
    struct sigaction ignore = {.sa_handler = SIG_IGN};
    sigset_t held;
    sigset_t old;
    sigset_t after;

    sigemptyset(&held);
    for (size_t i = 0; i < COUNT; i++) {
        if (rules_below(run, 4))
            sigaddset(&held, NUMBERS[i]);
        if (i < RESET)
            sigaction(NUMBERS[i], rules_below(run, 4) ? &ignore : nullptr,
                &kept[i]);
    }
    pthread_sigmask(SIG_SETMASK, &held, &old);
    rules_expect(run, "the signals of a new process", start_signs(run, self,
        ignored), ignored ? BLOCKED << 1 : 0);
    pthread_sigmask(SIG_SETMASK, &old, &after);
    for (size_t i = 0; i < COUNT; i++)
        rules_expect(run, "a blocked signal of the caller after a start",
            sigismember(&after, NUMBERS[i]), sigismember(&held, NUMBERS[i]));
    for (size_t i = 0; i < RESET; i++)
        sigaction(NUMBERS[i], &kept[i], nullptr);
}
#endif
