/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifndef _WIN32
    #include <unistd.h>
#endif
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t LINE = 32;
constexpr size_t SAID = 256;
constexpr uint64_t PATIENCE = 20 * OS_SECOND;
constexpr uint64_t QUIET = OS_SECOND / 4;
constexpr uint64_t STEP = OS_SECOND / 500;
constexpr uint64_t ROOM_AFTER = OS_SECOND / 100;
// More than the 100 ms that the handler waits for room.
constexpr uint64_t ROOM_PAST = 3 * OS_SECOND / 20;
constexpr uint64_t ROOM_LATE = OS_SECOND / 20;
constexpr size_t ALL = 1 << 20;
constexpr uint64_t FILLS = OS_SECOND / 50;
static uint64_t late = OS_SECOND / 20;
static const char FLAG[] = "MOSL_FLAG";
constexpr int64_t ENDED = 7;
#ifdef _WIN32
constexpr bool WINDOWS = true;
static const char REFUSED[] = "CreateThread";
constexpr int64_t HUNG = 0xC000'013A;
#else
constexpr bool WINDOWS = false;
static const char REFUSED[] = "poll";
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
    char flag[RULES_PATH];
    size_t out_len;
    size_t err_len;
    act_t act;
} signals_t;

static void say(const char *text)
{
    fputs(text, stderr);
    fflush(stderr);
}

static void rest(uint64_t nanos)
{
    os_event_t *pause = os_event_create();

    if (pause)
        os_event_wait(pause, nanos);
    os_event_free(pause);
}

static void tell_flag(void *ends)
{
    os_event_t *pause = os_event_create();
    char *path = os_env_get(FLAG);

    while (pause && !os_signal_is_caught() && !atomic_load((atomic_bool *)ends))
        os_event_wait(pause, STEP);
    if (path && os_signal_is_caught())
        (void)os_file_write(path, "", 0, 0);
    if (os_signal_is_caught())
        say("flag\n");
    free(path);
    os_event_free(pause);
}

static void close_output(void)
{
#ifndef _WIN32
    close(STDOUT_FILENO);
#endif
}

// A signal comes to the first thread, so a second one can see the flag first.
static void leave(void *pause)
{
    while (!os_signal_is_caught())
        continue;
    if (pause)
        rest(*(const uint64_t *)pause);
    _Exit((int)ENDED);
}

// The child tells on its errors, so its output can be full or closed. It ends
// at the end of its input. A command `w` writes on the output, a command `f`
// fills it, and a command `b` works with no end. A command `q` ends the child
// at once when the flag is set, and a command `l` ends it 50 ms after that. A
// command `e` also ends it at once, and fills the output while a signal of a
// timer comes each 1 ms. A command `g` does the same, and never ends the child.
// A command `n` closes the output of the child itself, on Linux and macOS. With
// a last argument, the system refuses the call that the line needs first: the
// thread on Windows, and the wait for room on Linux and macOS.
int rules_signalled(int argc, char **argv)
{
    static char said[LINE];
    static atomic_bool ends;
    os_thread_t *told = nullptr;
    int c = 0;
    volatile unsigned work = 0;

    if (argc != 4 && argc != 5)
        return (2);
    snprintf(said, sizeof(said), "%s\n", argv[3]);
    if (!os_signal_catch(said))
        told = os_thread_start(tell_flag, &ends, RULES_STACK);
    if (!told)
        return (3);
    if (argc == 5)
        rules_refuse(REFUSED, 1);
    say("ready\n");
    c = fgetc(stdin);
    while (c == 'b')
        work = work + 1;
    if (c == 'q' || c == 'l' || c == 'e') {
        if (!os_thread_start(leave, c == 'l' ? &late : nullptr, RULES_STACK))
            return (3);
        if (c != 'e')
            rest(OS_FOREVER);
    }
    rules_ring(c == 'e' || c == 'g');
    while (c == 'f' || c == 'e' || c == 'g')
        fputs("the output is full\n", stdout);
    if (c == 'n') {
        close_output();
        say("closed\n");
        c = fgetc(stdin);
    }
    while (c != EOF) {
        fputs("x", stdout);
        fflush(stdout);
        say("wrote\n");
        c = fgetc(stdin);
    }
    atomic_store(&ends, true);
    os_thread_join(told);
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

// The errors of a child have the line end of its system, so `want` has none.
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

    wait_text(s, "the start of the child", s->err, "ready");
    if (s->act == ACT_CLOSED)
        os_process_close(s->p, OS_OUTPUT);
    if (s->act == ACT_CLOSED && !WINDOWS && rules_below(s->run, 2)) {
        rules_expect(s->run, "a close of the output", os_process_write(s->p,
            "n", 1), 0);
        wait_text(s, "the end of the output", s->err, "closed");
    }
    if (s->act == ACT_FULL || s->act == ACT_BUSY)
        rules_expect(s->run, "a command", os_process_write(s->p,
            COMMANDS[s->act], 1), 0);
}

// Nobody reads the output here, so it stays full. The flag then comes in a file.
static void check_full(signals_t *s, int which)
{
    uint64_t end = os_get_now() + PATIENCE;

    rest(FILLS);
    send(s, which);
    while (os_path_entry(s->flag) != 1 && os_get_now() < end)
        rest(STEP);
    rules_expect(s->run, "the flag with a full output",
        os_path_entry(s->flag), 1);
}

static void check_first(signals_t *s, int which)
{
    if (s->act == ACT_FULL) {
        check_full(s, which);
        return;
    }
    send(s, which);
    if (which == OS_HANG_UP)
        rules_expect(s->run, "a signal after a hang-up",
            os_process_signal(s->p, OS_TERMINATION), -1);
    if (s->act == ACT_PLAIN || s->act == ACT_BUSY)
        wait_text(s, "the line of the signal", s->out, s->line);
    if (which == OS_HANG_UP && WINDOWS)
        return;
    wait_text(s, "the flag of the signal", s->err, "flag");
    if (s->act == ACT_PLAIN || s->act == ACT_CLOSED) {
        rules_expect(s->run, "a command after a signal",
            os_process_write(s->p, "w", 1), 0);
        wait_text(s, "the work after a signal", s->err, "wrote");
    }
}

static void check_signals(signals_t *s, bool ignored)
{
    uint64_t draw = rules_below(s->run, ignored ? 1 : s->act == ACT_FULL ? 2
        : 3);
    int first = ignored ? OS_TERMINATION : OS_INTERRUPT + (int)draw;
    bool again = s->act == ACT_FULL || s->act == ACT_BUSY
        || rules_below(s->run, 2);

    prepare(s);
    if (ignored)
        check_ignored(s);
    rules_reach(s->run, (unsigned)first - 1);
    check_first(s, first);
    if (first == OS_HANG_UP) {
        if (s->act == ACT_BUSY)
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

// A program that ends as soon as it sees the flag still gives the line.
static void check_leaving(rules_run_t *run, const os_process_start_t *with,
    const char *line)
{
    signals_t s = {.run = run, .p = os_process_start(with)};
    int which = OS_INTERRUPT + (int)rules_below(run, 3);

    snprintf(s.line, sizeof(s.line), "%s", line);
    if (!rules_expect(run, "a start of a child that leaves", s.p != nullptr,
        1))
        return;
    wait_text(&s, "the start of a child that leaves", s.err, "ready");
    rules_expect(run, "a command to leave", os_process_write(s.p,
        which == OS_HANG_UP ? "l" : "q", 1), 0);
    send(&s, which);
    while (take(&s, PATIENCE) > 0)
        continue;
    rules_reach(run, 9);
    rules_expect(run, "the line of a program that ends at the flag",
        strstr(s.out, line) != nullptr, 1);
    if (which != OS_HANG_UP || !WINDOWS)
        expect_end(&s, ENDED);
    os_process_free(s.p);
}

// The output is full at the signal, and gets room some ms later. Then the line
// comes before the flag, also while other signals come. The flag can come first
// if the room comes late. In 1 seed of 2, it does, and the child does not end at the flag: the
// write of the line then waits for the room, and the line comes.
static void check_room(rules_run_t *run, const os_process_start_t *with,
    const char *line)
{
    signals_t s = {.run = run, .p = os_process_start(with)};
    char *all = calloc(ALL, 1);
    const char *bytes = nullptr;
    size_t len = 0;
    size_t at = 0;
    uint64_t start = 0;
    uint64_t gone = 0;
    bool past = rules_turn(run) % 2;
    int got = 1;

    if (rules_expect(run, "a start of a child that fills its output", s.p
        && all, 1)) {
        wait_text(&s, "the start of a child that fills", s.err, "ready");
        rules_expect(run, "a command to fill", os_process_write(s.p, past
            ? "g" : "e", 1), 0);
        rest(FILLS);
        start = os_get_now();
        send(&s, OS_INTERRUPT + (int)rules_below(run, 2));
        rest(past ? ROOM_PAST : ROOM_AFTER);
    }
    while (s.p && all && got > 0 && !(past && strstr(all, line))) {
        got = os_process_read(s.p, PATIENCE, &bytes, &len);
        gone = gone ? gone : os_get_now() - start;
        if (got != OS_OUTPUT || at + len >= ALL)
            continue;
        memcpy(all + at, bytes, len);
        at += len;
    }
    rules_expect(run, "the line on an output that gets room", (!past
        && gone > ROOM_LATE) || (all && strstr(all, line)), 1);
    if (s.p)
        os_process_kill(s.p);
    os_process_free(s.p);
    free(all);
}

void rules_check_signals(rules_run_t *run)
{
    signals_t s = {.run = run, .act = (act_t)(rules_turn(run) % 4)};
    char *self = os_get_program_path();
    bool refused = s.act != ACT_FULL && rules_below(run, 3) == 0;
    const char *argv[] = {self, "child", "signal", s.line, refused
        ? "refuse" : nullptr, nullptr};
    bool ignored = rules_turn(run) / 4 % 4 == 0 && s.act != ACT_FULL;
    char flag[RULES_PATH + 16];
    const char *env[] = {flag, nullptr};
    os_process_start_t with = {.argv = argv, .env = env, .signals = true,
        .errors_apart = true, .ignore_interrupt = ignored};

    snprintf(s.line, sizeof(s.line), "stop %llu",
        (unsigned long long)rules_next(run));
    rules_join(s.flag, run->folder, "flag");
    snprintf(flag, sizeof(flag), "%s=%s", FLAG, s.flag);
    s.p = self ? os_process_start(&with) : nullptr;
    rules_reach(run, 3 + (unsigned)s.act);
    if (ignored)
        rules_reach(run, 8);
    if (refused)
        rules_reach(run, 10);
    if (rules_expect(run, "a start with signals", s.p != nullptr, 1)) {
        check_signals(&s, ignored);
        os_process_free(s.p);
        argv[4] = nullptr;
        with.ignore_interrupt = false;
        check_leaving(run, &with, s.line);
        if (!WINDOWS && !run->cut)
            check_room(run, &with, s.line);
    }
    free(self);
}
