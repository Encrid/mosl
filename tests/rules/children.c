/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t PARTS = 6;
constexpr size_t VARIABLES = 4;
constexpr size_t ROOM = 4096;
constexpr size_t PART = 200;
constexpr size_t INPUT_LONG = 1 << 20;
constexpr unsigned MIX = 31;
static const char LAST[] = "last;";
constexpr uint64_t BRIEF = OS_SECOND / 1000;
#ifdef _WIN32
constexpr int64_t KILLED = 1;
#else
constexpr int64_t KILLED = -9;
#endif

typedef struct {
    char out[ROOM];
    char err[ROOM];
    size_t out_len;
    size_t err_len;
} texts_t;

typedef struct {
    rules_run_t *run;
    char self[RULES_PATH];
    char parts[PARTS][8];
    const char *argv[PARTS + 5];
    char set[RULES_NAME + 8];
    const char *env[2];
    const char *unset[2];
    texts_t want;
    size_t input;
    unsigned mixed;
} child_t;

static void add(texts_t *t, bool err, const char *bytes, size_t len)
{
    char *room = err ? t->err : t->out;
    size_t *at = err ? &t->err_len : &t->out_len;

    if (*at + len > ROOM)
        len = ROOM - *at;
    memcpy(room + *at, bytes, len);
    *at += len;
}

// Each part of the script is a letter and a number. The child writes `number`
// times the letter: o and p go to the output, and e and f to the errors.
static void make_parts(child_t *c, bool apart)
{
    static const char LETTERS[] = "eopf";
    char bytes[PART];
    size_t count;
    char letter;

    for (size_t i = 0; i < PARTS; i++) {
        letter = LETTERS[i < 2 ? i : rules_below(c->run, 4)];
        count = 1 + rules_below(c->run, PART);
        snprintf(c->parts[i], sizeof(c->parts[i]), "%c%zu", letter, count);
        memset(bytes, letter, count);
        add(&c->want, apart && (letter == 'e' || letter == 'f'), bytes,
            count);
        c->argv[3 + i] = c->parts[i];
    }
}

static const char *const NAMES[VARIABLES] = {"MOSL_CHILD_0", "MOSL_CHILD_1",
    "MOSL_CHILD_2", "MOSL_CHILD"};

// The child writes the value of each variable: the first one stays, env
// changes the second one, and unset removes the third one. The last one stays:
// its name is the start of a name of env and of unset.
static void make_variables(child_t *c)
{
    static const char *const VALUES[VARIABLES] = {"kept;", "new;", "none;",
        "kept;"};

    for (size_t i = 0; i < VARIABLES; i++) {
        rules_put(NAMES[i], "kept");
        add(&c->want, false, VALUES[i], strlen(VALUES[i]));
    }
    snprintf(c->set, sizeof(c->set), "%s=new", NAMES[1]);
    c->env[0] = c->set;
    c->unset[0] = c->run->cut == 2 ? "MOSL_OTHER" : NAMES[2];
}

static os_process_t *start(child_t *c, const char *mode, bool apart)
{
    os_process_start_t with = {.argv = c->argv, .env = c->env,
        .unset = c->unset, .errors_apart = apart,
        .signals = c->run->cut == 6 && !strcmp(mode, "hold")};
    os_process_t *p;

    c->argv[0] = c->self;
    c->argv[1] = "child";
    c->argv[2] = mode;
    p = os_process_start(&with);
    rules_expect(c->run, "a start of the child", p != nullptr, 1);
    return (p);
}

static void read_all(os_process_t *p, texts_t *got, int *end)
{
    const char *bytes = nullptr;
    size_t len = 0;

    *end = os_process_read(p, OS_FOREVER, &bytes, &len);
    while (*end > 0) {
        add(got, *end == OS_ERRORS, bytes, len);
        *end = os_process_read(p, OS_FOREVER, &bytes, &len);
    }
}

static void write_input(child_t *c, os_process_t *p)
{
    char *bytes = calloc(c->input + 1, 1);

    if (bytes)
        rules_fill(c->run, bytes, c->input);
    c->mixed = 0;
    for (size_t i = 0; bytes && i < c->input; i++)
        c->mixed = c->mixed * MIX + (unsigned char)bytes[i];
    // A signal ends a wait for room in the pipe, and on some systems the write.
    rules_ring(true);
    rules_expect(c->run, "a write of the input", bytes
        ? os_process_write(p, bytes, c->input) : -1, 0);
    rules_ring(false);
    free(bytes);
    os_process_close(p, OS_INPUT);
}

static void check_texts(child_t *c, const texts_t *got, bool apart)
{
    char count[32];

    snprintf(count, sizeof(count), "%zu %u;", c->input, c->mixed);
    add(&c->want, false, count, strlen(count));
    add(&c->want, apart, LAST, strlen(LAST));
    rules_expect(c->run, "the length of the output", (int64_t)got->out_len,
        (int64_t)c->want.out_len);
    rules_expect(c->run, "the bytes of the output",
        memcmp(got->out, c->want.out, ROOM), 0);
    rules_expect(c->run, "the length of the errors", (int64_t)got->err_len,
        (int64_t)c->want.err_len);
    rules_expect(c->run, "the bytes of the errors",
        memcmp(got->err, c->want.err, ROOM), 0);
}

static void check_ended(child_t *c, os_process_t *p, int64_t want)
{
    const char *bytes = nullptr;
    size_t len = 0;
    int64_t status = -1000;

    rules_expect(c->run, "the wait for the end", os_process_wait(p, OS_FOREVER,
        &status), 0);
    rules_expect(c->run, "the status of the end", status, want);
    rules_expect(c->run, "a write after the end", os_process_write(p, "x", 1),
        -1);
    os_process_kill(p);
    status = -1000;
    rules_expect(c->run, "a wait after a late kill", os_process_wait(p, 0,
        &status), 0);
    rules_expect(c->run, "the status after a late kill", status, want);
    rules_expect(c->run, "a read after the end", os_process_read(p, OS_FOREVER,
        &bytes, &len), 0);
    os_process_free(p);
}

static void check_script(child_t *c)
{
    bool apart = rules_below(c->run, 2);
    bool full = rules_turn(c->run) % 4 == 0;
    texts_t got = {};
    int end = -1;
    os_process_t *p;

    rules_reach(c->run, apart ? 0 : 1);
    if (full)
        rules_reach(c->run, 2);
    c->input = full ? INPUT_LONG : rules_below(c->run, 1000);
    make_parts(c, apart);
    make_variables(c);
    p = start(c, "script", apart != (c->run->cut == 1));
    if (!p)
        return;
    write_input(c, p);
    read_all(p, &got, &end);
    rules_expect(c->run, "the end of the streams", end, 0);
    check_texts(c, &got, apart);
    check_ended(c, p, 0);
}

static void check_open(child_t *c, os_process_t *p)
{
    const char *bytes = nullptr;
    size_t len = 0;
    int64_t status = 0;

    rules_expect(c->run, "a write to a child that runs",
        os_process_write(p, "x", 1), 0);
    rules_expect(c->run, "a read with no byte", os_process_read(p,
        rules_below(c->run, 2) * BRIEF, &bytes, &len), -2);
    rules_expect(c->run, "a wait for a child that runs", os_process_wait(p,
        rules_below(c->run, 2) * BRIEF, &status), 1);
    rules_expect(c->run, "a signal with no signals", os_process_signal(p,
        OS_TERMINATION), -1);
}

// The child reads nothing, so the pipe gets full and the write waits for room.
#ifdef _WIN32
static void check_room(const child_t *, os_process_t *)
{
}
#else
static void check_room(const child_t *c, os_process_t *p)
{
    char *bytes = calloc(INPUT_LONG, 1);

    rules_refuse("poll", 1);
    rules_expect(c->run, "a write whose wait for room fails", bytes
        ? os_process_write(p, bytes, INPUT_LONG) : 0, -1);
    rules_plan("");
    free(bytes);
}
#endif

static void check_held(child_t *c)
{
    os_process_t *p = start(c, "hold", false);
    const char *bytes = nullptr;
    size_t len = 0;
    unsigned act = (unsigned)(rules_turn(c->run) / 4 % 3);

    if (!p)
        return;
    rules_reach(c->run, 3 + act);
    check_open(c, p);
    if (act == 0 || c->run->cut == 5) {
        for (int i = 0; i < 2 && c->run->cut != 5; i++)
            os_process_close(p, OS_INPUT);
        os_process_close(p, OS_OUTPUT);
        rules_expect(c->run, "a write after the close of the input",
            os_process_write(p, "x", 1), -1);
        rules_expect(c->run, "a read after the close of the output",
            os_process_read(p, OS_FOREVER, &bytes, &len), 0);
    }
    if (act == 1) {
        if (c->run->cut == 3)
            os_process_close(p, OS_INPUT);
        else
            os_process_kill(p);
        check_ended(c, p, KILLED);
    } else {
        if (act == 2)
            check_room(c, p);
        os_process_free(p);
    }
}

static void refuse_start(child_t *c, const char *what, const char *program,
    const char *folder)
{
    const char *argv[] = {c->run->cut == 4 ? c->self : program, "child",
        "exit", "0", nullptr};
    os_process_start_t with = {.argv = argv,
        .folder = c->run->cut == 4 ? nullptr : folder};
    os_process_t *p = os_process_start(&with);

    rules_expect(c->run, what, p != nullptr, 0);
    os_process_free(p);
}

static void check_refused(child_t *c)
{
    char data[RULES_PATH];
    char none[RULES_PATH];

    rules_join(data, c->run->folder, "data.txt");
    rules_join(none, c->run->folder, "none");
    rules_expect(c->run, "the file of data", os_file_write(data, "data", 4,
        0), 0);
    refuse_start(c, "a start of a name that is not there", "mosl_none",
        nullptr);
    refuse_start(c, "a start of a path that is not there", none, nullptr);
    refuse_start(c, "a start of a file that is no program", data, nullptr);
    refuse_start(c, "a start in a folder that is not there", c->self, none);
}

// The end of the output comes some time before the end of the errors.
int rules_script(int argc, char **argv)
{
    const char *value;
    os_event_t *pause = os_event_create();
    size_t got = 0;
    unsigned mixed = 0;

    for (int byte = fgetc(stdin); byte != EOF; byte = fgetc(stdin)) {
        mixed = mixed * MIX + (unsigned)byte;
        got++;
    }
    for (int i = 3; i < argc; i++) {
        FILE *to = strchr("ef", argv[i][0]) ? stderr : stdout;

        for (int n = atoi(argv[i] + 1); n > 0; n--)
            fputc(argv[i][0], to);
        fflush(to);
    }
    for (size_t i = 0; i < VARIABLES; i++) {
        value = getenv(NAMES[i]);
        printf("%s;", value ? value : "none");
    }
    printf("%zu %u;", got, mixed);
    fclose(stdout);
    if (!pause)
        return (1);
    os_event_wait(pause, BRIEF);
    os_event_free(pause);
    fputs(LAST, stderr);
    return (0);
}

void rules_check_children(rules_run_t *run)
{
    static child_t c;
    char *self = os_get_program_path();

    c = (child_t){.run = run};
    snprintf(c.self, sizeof(c.self), "%s", self ? self : "");
    free(self);
    check_script(&c);
    c.argv[3] = nullptr;
    check_held(&c);
    if (rules_turn(run) % 4 == 1 || run->cut == 4) {
        rules_reach(run, 6);
        check_refused(&c);
    }
}
