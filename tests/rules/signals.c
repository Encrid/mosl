/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t LINE = 32;
constexpr size_t SAID = 256;
constexpr uint64_t PATIENCE = 20 * OS_SECOND;
constexpr uint64_t QUIET = OS_SECOND / 4;
constexpr int64_t ENDED = 7;
#ifdef _WIN32
constexpr bool WINDOWS = true;
constexpr int64_t HUNG = 0xC000'013A;
#else
constexpr bool WINDOWS = false;
constexpr int64_t HUNG = ENDED;
#endif

typedef enum {
    ACT_PLAIN,
    ACT_CLOSED,
    ACT_FULL,
    ACT_BUSY,
} act_t;

typedef struct {
    rules_run_t *run;
    os_process_t *p;
    char line[LINE];
    char out[SAID];
    char err[SAID];
    size_t out_len;
    size_t err_len;
    act_t act;
} signals_t;

static void tell(const char *text)
{
    fputs(text, stderr);
    fflush(stderr);
}

static void tell_flag(void *)
{
    os_event_t *pause = os_event_create();

    while (pause && !os_signal_is_caught())
        os_event_wait(pause, OS_SECOND / 500);
    tell("flag\n");
    os_event_free(pause);
}

// The child tells on its errors, so its output can be full or closed. It ends
// at the end of its input. A command `w` writes on the output, a command `f`
// fills it, and a command `b` works with no end.
int rules_signalled(int argc, char **argv)
{
    static char said[LINE];
    int c = 0;
    volatile unsigned work = 0;

    if (argc != 4)
        return (2);
    snprintf(said, sizeof(said), "%s\n", argv[3]);
    if (os_signal_catch(said) || !os_thread_start(tell_flag, nullptr,
        RULES_STACK))
        return (3);
    tell("ready\n");
    c = fgetc(stdin);
    while (c == 'b')
        work = work + 1;
    while (c == 'f')
        fputs("the output is full\n", stdout);
    while (c != EOF) {
        fputs("x", stdout);
        fflush(stdout);
        tell("wrote\n");
        c = fgetc(stdin);
    }
    return ((int)ENDED);
}

static void add(char *text, size_t *at, const char *bytes, size_t len)
{
    if (*at + len >= SAID)
        len = SAID - 1 - *at;
    memcpy(text + *at, bytes, len);
    *at += len;
    text[*at] = '\0';
}

static int take(signals_t *s, uint64_t nanos)
{
    const char *bytes = nullptr;
    size_t len = 0;
    int got = os_process_read(s->p, nanos, &bytes, &len);

    if (got == OS_OUTPUT)
        add(s->out, &s->out_len, bytes, len);
    if (got == OS_ERRORS)
        add(s->err, &s->err_len, bytes, len);
    return (got);
}

static void wait_text(signals_t *s, const char *what, const char *text,
    const char *want)
{
    uint64_t end = os_get_now() + PATIENCE;

    while (!strstr(text, want) && os_get_now() < end) {
        if (take(s, PATIENCE) <= 0)
            break;
    }
    rules_expect(s->run, what, strstr(text, want) != nullptr, 1);
}

static void send(signals_t *s, int which)
{
    rules_expect(s->run, "a signal", os_process_signal(s->p, which), 0);
}

static void expect_end(signals_t *s, int64_t want)
{
    int64_t status = -1000;
    int waited = os_process_wait(s->p, PATIENCE, &status);

    rules_expect(s->run, "the wait for the end", waited, 0);
    if (!waited)
        rules_expect(s->run, "the status of the end", status, want);
}

// An interrupt that the start ignores has no effect, and a later termination
// has its effect. A child that fills its output is never quiet, so it takes no
// part here.
static void check_ignored(signals_t *s)
{
    send(s, OS_INTERRUPT);
    while (take(s, QUIET) > 0)
        continue;
    rules_expect(s->run, "the flag after an ignored signal",
        (int64_t)(s->out_len + (strstr(s->err, "flag") != nullptr)), 0);
}

static void prepare(signals_t *s)
{
    static const char *const COMMANDS[] = {"w", "w", "f", "b"};

    wait_text(s, "the start of the child", s->err, "ready\n");
    if (s->act == ACT_CLOSED)
        os_process_close(s->p, OS_OUTPUT);
    if (s->act == ACT_FULL || s->act == ACT_BUSY)
        rules_expect(s->run, "a command", os_process_write(s->p,
            COMMANDS[s->act], 1), 0);
}

static void check_first(signals_t *s, int which)
{
    send(s, which);
    if (which == OS_HANG_UP)
        rules_expect(s->run, "a signal after a hang-up",
            os_process_signal(s->p, OS_TERMINATION), -1);
    if (s->act == ACT_PLAIN || s->act == ACT_BUSY)
        wait_text(s, "the line of the signal", s->out, s->line);
    if (which == OS_HANG_UP && WINDOWS)
        return;
    wait_text(s, "the flag of the signal", s->err, "flag\n");
    if (s->act == ACT_PLAIN || s->act == ACT_CLOSED) {
        rules_expect(s->run, "a command after a signal",
            os_process_write(s->p, "w", 1), 0);
        wait_text(s, "the work after a signal", s->err, "wrote\n");
    }
}

static void check_signals(signals_t *s, bool ignored)
{
    uint64_t draw = rules_below(s->run, ignored ? 1 : 3);
    int first = ignored ? OS_TERMINATION : OS_INTERRUPT + (int)draw;
    bool again = s->act == ACT_FULL || s->act == ACT_BUSY
        || rules_below(s->run, 2);

    prepare(s);
    if (ignored)
        check_ignored(s);
    rules_reach(s->run, (unsigned)first - 1);
    check_first(s, first);
    if (first == OS_HANG_UP) {
        if (s->act == ACT_FULL || s->act == ACT_BUSY)
            os_process_kill(s->p);
        os_process_close(s->p, OS_INPUT);
        if (s->act == ACT_PLAIN || s->act == ACT_CLOSED)
            expect_end(s, HUNG);
        return;
    }
    if (again && !s->run->cut) {
        rules_reach(s->run, 7);
        send(s, OS_INTERRUPT + (ignored ? 1 : (int)rules_below(s->run, 2)));
        expect_end(s, 1);
        return;
    }
    os_process_close(s->p, OS_INPUT);
    if (s->run->cut && (s->act == ACT_FULL || s->act == ACT_BUSY))
        os_process_kill(s->p);
    expect_end(s, s->run->cut ? 1 : ENDED);
}

void rules_check_signals(rules_run_t *run)
{
    signals_t s = {.run = run, .act = (act_t)(run->seed % 4)};
    char *self = os_get_program_path();
    const char *argv[] = {self, "child", "signal", s.line, nullptr};
    bool ignored = run->seed / 4 % 4 == 0 && s.act != ACT_FULL;
    os_process_start_t with = {.argv = argv, .signals = true,
        .errors_apart = true, .ignore_interrupt = ignored};

    snprintf(s.line, sizeof(s.line), "stop %llu",
        (unsigned long long)rules_next(run));
    s.p = self ? os_process_start(&with) : nullptr;
    free(self);
    rules_reach(run, 3 + (unsigned)s.act);
    if (ignored)
        rules_reach(run, 8);
    if (!rules_expect(run, "a start with signals", s.p != nullptr, 1))
        return;
    check_signals(&s, ignored);
    os_process_free(s.p);
}
