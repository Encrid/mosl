/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "refusals.h"

// A child that gives no answer in this time is a wrong result, not a refusal.
constexpr uint64_t WAIT = 20 * OS_SECOND;
static char self[RULES_PATH];

static void put_self(const refusals_try_t *)
{
    char *path = os_get_program_path();

    snprintf(self, sizeof(self), "%s", path ? path : "");
    free(path);
}

static os_process_t *start(const refusals_try_t *t, bool signals)
{
    static const char *const ENV[] = {"MOSL_REFUSED=1", nullptr};
    static const char *const UNSET[] = {"MOSL_OTHER", nullptr};
    const char *argv[] = {self, "child", "echo", nullptr};
    os_process_start_t with = {.argv = argv, .folder = t->base, .env = ENV,
        .unset = UNSET, .errors_apart = true, .signals = signals};

    return (os_process_start(&with));
}

// A call that the system refuses with no errno reads the errno of an earlier
// call: each read starts with none.
static int read_once(os_process_t *p, const char **bytes, size_t *len)
{
    errno = 0;
    return (os_process_read(p, WAIT, bytes, len));
}

static int read_back(const refusals_try_t *t, os_process_t *p)
{
    char room[sizeof(t->text)];
    const char *bytes = nullptr;
    size_t at = 0;
    size_t len = 0;
    int got = read_once(p, &bytes, &len);

    while (got > 0 && at + len <= sizeof(room)) {
        memcpy(room + at, bytes, len);
        at += len;
        got = read_once(p, &bytes, &len);
    }
    if (got > 0 || got == -2)
        return (REFUSALS_WRONG);
    return (refusals_kind(got == -1, at == t->len && !memcmp(room, t->text, at)));
}

static int run_echo(const refusals_try_t *t)
{
    os_process_t *p = start(t, false);
    int64_t status = -1;
    int kind = REFUSALS_REFUSED;
    int waited = 0;

    if (!p)
        return (kind);
    if (!os_process_write(p, t->text, t->len)) {
        os_process_close(p, OS_INPUT);
        kind = read_back(t, p);
    }
    if (!kind) {
        waited = os_process_wait(p, WAIT, &status);
        kind = refusals_kind(waited == -1, !waited && !status);
    }
    refusals_end();
    os_process_free(p);
    return (kind);
}

static int send_signal(const refusals_try_t *t)
{
    os_process_t *p = start(t, true);
    int sent = p ? os_process_signal(p, OS_TERMINATION) : -1;

    refusals_end();
    os_process_free(p);
    return (refusals_kind(sent == -1, !sent));
}

const refusals_op_t REFUSALS_PROCESSES[] = {
    {"a process", 9, put_self, run_echo,
        {{"calloc", .on = REFUSALS_EVERY},
        {"malloc", .on = REFUSALS_EVERY},
        {"MultiByteToWideChar", .on = REFUSALS_WINDOWS},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS},
        {"GetEnvironmentStringsW", .on = REFUSALS_WINDOWS},
        {"CreateEventW", .on = REFUSALS_WINDOWS},
        {"CreateNamedPipeW", .on = REFUSALS_WINDOWS},
        {"CreateFileW", .on = REFUSALS_WINDOWS},
        {"InitializeProcThreadAttributeList", .on = REFUSALS_WINDOWS},
        {"CreateProcessW", .on = REFUSALS_WINDOWS},
        {"WriteFile", .on = REFUSALS_WINDOWS},
        {"ReadFile", .on = REFUSALS_WINDOWS},
        {"WaitForMultipleObjects", .on = REFUSALS_WINDOWS, .may = true},
        {"GetOverlappedResult", .on = REFUSALS_WINDOWS},
        {"WaitForSingleObject", .on = REFUSALS_WINDOWS},
        {"GetExitCodeProcess", .on = REFUSALS_WINDOWS},
        {"fork", .on = REFUSALS_POSIX},
        {"pipe2", .on = REFUSALS_LINUX},
        {"pipe", .on = REFUSALS_MACOS},
        {"os_pidfd_open", .on = REFUSALS_LINUX},
        {"kqueue", .on = REFUSALS_MACOS},
        {"kevent", .on = REFUSALS_MACOS},
        {"poll", .on = REFUSALS_POSIX},
        {"waitid", .on = REFUSALS_POSIX},
        {"read", .on = REFUSALS_POSIX, .may = true},
        {"write", .on = REFUSALS_POSIX, .may = true}}},
    {"a signal", 10, put_self, send_signal,
        {{"malloc", .on = REFUSALS_WINDOWS, .most = 1},
        {"CreateFileW", .on = REFUSALS_WINDOWS},
        {"CreatePipe", .on = REFUSALS_WINDOWS},
        {"WriteFile", .on = REFUSALS_WINDOWS},
        {"InitializeProcThreadAttributeList", .on = REFUSALS_WINDOWS},
        {"kill", .on = REFUSALS_POSIX}}},
    {},
};
