/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
    #include <fcntl.h>
    #include <io.h>
#endif

#include "rules.h"

constexpr size_t ARGS = 6;
constexpr size_t ARG_LEN = 12;
constexpr size_t INPUT = 1024;
constexpr size_t TAKEN = 8192;

typedef struct {
    char bytes[TAKEN];
    size_t len;
} taken_t;

static void set_binary(void)
{
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
}

typedef struct {
    const char *name;
    int (*run)(int argc, char **argv);
} child_mode_t;

static const child_mode_t MODES[] = {
    {"script", rules_script}, {"out", rules_out}, {"signal", rules_signalled},
    {"holder", rules_holder}, {"deep", rules_deep}, {"said", rules_said},
    {"shown", rules_shown}, {"stall", rules_stall},
    {"brief", rules_brief}, {"signs", rules_signs},
    {"late", rules_late},
};

int rules_child(int argc, char **argv)
{
    int c = 0;

    set_binary();
    for (size_t i = 0; i < sizeof(MODES) / sizeof(MODES[0]); i++) {
        if (!strcmp(argv[2], MODES[i].name))
            return (MODES[i].run(argc, argv));
    }
    if (!strcmp(argv[2], "exit") && argc == 4)
        return (atoi(argv[3]));
    if (!strcmp(argv[2], "args")) {
        for (int i = 3; i < argc; i++)
            fwrite(argv[i], 1, strlen(argv[i]) + 1, stdout);
        return (0);
    }
    while ((c = fgetc(stdin)) != EOF)
        fputc(c, stdout);
    return (0);
}

static os_process_t *start(const char **argv)
{
    char *self = os_get_program_path();
    os_process_t *p = nullptr;

    if (!self)
        return (nullptr);
    argv[0] = self;
    p = os_process_start(&(os_process_start_t){.argv = argv});
    free(self);
    return (p);
}

static int take(rules_run_t *run, os_process_t *p, taken_t *out,
    int64_t *status)
{
    const char *bytes = nullptr;
    size_t len = 0;
    int got = 0;

    out->len = 0;
    while ((got = os_process_read(p, OS_FOREVER, &bytes, &len)) > 0) {
        if (out->len + len > TAKEN)
            break;
        memcpy(out->bytes + out->len, bytes, len);
        out->len += len;
    }
    rules_expect(run, "the end of the output", got, 0);
    return (os_process_wait(p, OS_FOREVER, status));
}

// The force 1 puts a backslash before a quote. The force 2 puts a space in
// the argument and ends it in a backslash, so Windows quotes it and doubles
// the last backslash: the 2 edges of the quotes of Windows. The force 3 gives
// an empty argument.
static void make_arg(rules_run_t *run, char *arg, unsigned force)
{
    size_t len = rules_below(run, ARG_LEN + 1);
    const char edges[] = " \"\\\t'";
    size_t at = 0;

    if (force == 3)
        len = 0;
    else if (force && len < 3)
        len = 3;
    at = len > 1 ? rules_below(run, len - 1) : 0;
    for (size_t i = 0; i < len; i++) {
        if (rules_below(run, 3) == 0)
            arg[i] = edges[rules_below(run, sizeof(edges) - 1)];
        else
            arg[i] = (char)(0x21 + rules_below(run, 0x7E - 0x21 + 1));
    }
    if (force == 1)
        memcpy(arg + at, "\\\"", 2);
    if (force == 2) {
        arg[at] = ' ';
        arg[len - 1] = '\\';
    }
    arg[len] = '\0';
}

static void reach_arg(rules_run_t *run, const char *arg)
{
    size_t len = strlen(arg);

    if (strstr(arg, "\\\""))
        rules_reach(run, 0);
    if (len && arg[len - 1] == '\\' && strpbrk(arg, " \t"))
        rules_reach(run, 1);
    if (!len)
        rules_reach(run, 2);
    if (strpbrk(arg, " \t"))
        rules_reach(run, 3);
}

static void check_args(rules_run_t *run)
{
    char args[ARGS][ARG_LEN + 1];
    const char *argv[ARGS + 5] = {nullptr, "child", "args"};
    size_t count = 3 + rules_below(run, ARGS - 2);
    char want[TAKEN];
    size_t len = 0;
    taken_t out = {};
    int64_t status = -1;
    os_process_t *p = nullptr;

    for (size_t i = 0; i < count; i++) {
        make_arg(run, args[i], i < 3 ? (unsigned)i + 1 : 0);
        reach_arg(run, args[i]);
        argv[3 + i] = args[i];
        memcpy(want + len, args[i], strlen(args[i]) + 1);
        len += strlen(args[i]) + 1;
    }
    argv[3 + count - (run->cut == 1)] = nullptr;
    p = start(argv);
    if (!rules_expect(run, "a start of the program", p != nullptr, 1))
        return;
    rules_expect(run, "the wait", take(run, p, &out, &status), 0);
    rules_expect(run, "the length of the arguments back", (int64_t)out.len,
        (int64_t)len);
    rules_expect(run, "the arguments back as they went",
        out.len == len && !memcmp(out.bytes, want, len), 1);
    os_process_free(p);
}

static void check_status(rules_run_t *run)
{
    int64_t code = (int64_t)rules_below(run, 126);
    char text[8];
    const char *argv[] = {nullptr, "child", "exit", text, nullptr};
    taken_t out = {};
    int64_t status = -1;
    os_process_t *p = nullptr;

    snprintf(text, sizeof(text), "%d", (int)(code + (run->cut == 2)));
    p = start(argv);
    if (!rules_expect(run, "a start of the program", p != nullptr, 1))
        return;
    rules_expect(run, "the wait", take(run, p, &out, &status), 0);
    rules_expect(run, "the status of the exit code", status, code);
    os_process_free(p);
}

static void check_input(rules_run_t *run)
{
    size_t len = rules_below(run, INPUT + 1);
    char bytes[INPUT];
    const char *argv[] = {nullptr, "child", "echo", nullptr};
    taken_t out = {};
    int64_t status = -1;
    os_process_t *p = start(argv);

    rules_fill(run, bytes, len);
    if (!rules_expect(run, "a start of the program", p != nullptr, 1))
        return;
    rules_expect(run, "a write of the input",
        os_process_write(p, bytes, len - (run->cut == 3 && len)), 0);
    os_process_close(p, OS_INPUT);
    rules_expect(run, "the wait", take(run, p, &out, &status), 0);
    rules_expect(run, "the length of the bytes back", (int64_t)out.len,
        (int64_t)len);
    rules_expect(run, "the bytes back as they went",
        out.len == len && !memcmp(out.bytes, bytes, len), 1);
    os_process_free(p);
}

void rules_check_process(rules_run_t *run)
{
    check_args(run);
    check_status(run);
    check_input(run);
}
