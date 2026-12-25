/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#endif

#include "refusals.h"

#ifdef _WIN32
constexpr unsigned HERE = REFUSALS_WINDOWS;
#elifdef __linux__
constexpr unsigned HERE = REFUSALS_LINUX;
#else
constexpr unsigned HERE = REFUSALS_MACOS;
#endif
constexpr unsigned TURNS_MOST = 200;
constexpr uint64_t SHARE = 8;
constexpr size_t LEVELS = 22;
constexpr size_t LEVEL = 200;
static const refusals_op_t *const GROUPS[] = {REFUSALS_FILES, REFUSALS_PATHS,
    REFUSALS_SYSTEM, REFUSALS_SOCKETS, REFUSALS_PROCESSES, REFUSALS_REST};

static bool ended;
static bool ended_told;

static void clear_error(void)
{
    errno = 0;
#ifdef _WIN32
    SetLastError(ERROR_SUCCESS);
#endif
}

// Ends the refusals of a try. A try calls it before it checks its result.
void refusals_end(void)
{
    if (ended)
        return;
    ended = true;
    ended_told = rules_is_refused();
    rules_plan("");
}

int refusals_kind(bool refused, bool good)
{
    if (refused)
        return (REFUSALS_REFUSED);
    return (good ? REFUSALS_WHOLE : REFUSALS_WRONG);
}

void refusals_join(char *path, const refusals_try_t *t, const char *name)
{
    snprintf(path, REFUSALS_PATH, "%s/%s", t->folder, name);
}

bool refusals_holds(const refusals_try_t *t, const char *name)
{
    char folder[REFUSALS_PATH];
    const char *last = strrchr(name, '/');
    size_t len = 0;
    os_folder_t *f;
    char *bytes;
    bool same;

    snprintf(folder, sizeof(folder), "%s/%.*s", t->folder, last
        ? (int)(last - name) : 0, name);
    f = os_folder_open(folder);
    bytes = f ? os_folder_read_file(f, last ? last + 1 : name, &len) : nullptr;
    same = bytes && len == t->len && !memcmp(bytes, t->text, len);
    os_folder_close(f);
    return (same);
}

static int run_once(const refusals_op_t *op, refusals_try_t *t,
    const refusals_call_t *call, bool *told)
{
    char plan[128];
    int got = REFUSALS_WHOLE;

    t->turn++;
    if (op->before)
        op->before(t);
    if (call)
        snprintf(plan, sizeof(plan), "%s%s%s=%u", call->also ? call->also : "",
            call->also ? " " : "", call->name, *told ? t->turn : 1);
    rules_plan(call ? plan : "");
    ended = false;
    clear_error();
    got = op->run(t);
    *told = ended ? ended_told : rules_is_refused();
    rules_plan("");
    return (got);
}

static void check_turn(rules_run_t *run, const refusals_op_t *op,
    const refusals_call_t *call, int got)
{
    char what[128];

    snprintf(what, sizeof(what), "%s with a refused %s", op->name,
        call->name);
    if (run->cut == 1 && got == REFUSALS_REFUSED)
        got = REFUSALS_WHOLE;
    if (call->may && got == REFUSALS_WHOLE)
        got = REFUSALS_REFUSED;
    rules_expect(run, what, got, call->goes_on
        ? REFUSALS_WHOLE : REFUSALS_REFUSED);
}

// The rule goes on with the next function after a broken one, so that a run
// shows each function that is broken.
static bool is_whole(const rules_run_t *run, const refusals_try_t *t)
{
    return (run->broken == t->broken);
}

static bool is_needed(const refusals_call_t *call, const refusals_try_t *t)
{
    unsigned other = t->deep ? REFUSALS_SHALLOW : REFUSALS_DEEP;

    return (call->on & HERE && !(call->on & other));
}

static bool check_call(rules_run_t *run, const refusals_op_t *op,
    const refusals_call_t *call, refusals_try_t *t)
{
    unsigned most = call->most ? call->most : TURNS_MOST;
    unsigned refused = 0;
    char what[128];
    bool told = true;
    int got = REFUSALS_WHOLE;

    t->turn = 0;
    while (told && refused < most && is_whole(run, t)) {
        got = run_once(op, t, call, &told);
        if (told)
            check_turn(run, op, call, got);
        refused += told;
    }
    if (told && !call->most && is_whole(run, t))
        rules_expect(run, "a count of refused calls below the cap", refused,
            0);
    if (is_needed(call, t) && !refused) {
        snprintf(what, sizeof(what), "%s with a call of %s", op->name,
            call->name);
        rules_expect(run, what, 0, 1);
    }
    told = false;
    got = run_once(op, t, run->cut == 2 && refused ? call : nullptr, &told);
    rules_expect(run, op->name, got, REFUSALS_WHOLE);
    return (refused != 0);
}

static void check_op(rules_run_t *run, const refusals_op_t *op,
    refusals_try_t *t)
{
    bool refused = false;

    t->broken = run->broken;
    for (size_t i = 0; i < REFUSALS_CALLS && op->calls[i].name
        && is_whole(run, t); i++)
        refused = check_call(run, op, &op->calls[i], t) || refused;
    rules_expect(run, "a function with a refused call", refused, 1);
    if (refused)
        rules_reach(run, op->kind);
}

// Each second group of 8 seeds works in a folder past the path limit of the
// system.
static size_t make_folder(rules_run_t *run, refusals_try_t *t)
{
    size_t at = (size_t)snprintf(t->folder, REFUSALS_PATH, "%s", run->folder);
    size_t first = at + 1 + LEVEL;

    if (rules_turn(run) / SHARE % 2) {
        for (size_t i = 0; i < LEVELS; i++) {
            t->folder[at] = '/';
            memset(t->folder + at + 1, 'd', LEVEL);
            at += 1 + LEVEL;
        }
        t->folder[at] = '\0';
    }
    rules_expect(run, "a folder of the tries", os_folder_make(t->folder), 0);
    return (rules_turn(run) / SHARE % 2 ? first : 0);
}

void rules_check_refusals(rules_run_t *run)
{
    static refusals_try_t t;
    size_t first = make_folder(run, &t);
    uint64_t at = 0;

    t.deep = first != 0;
    t.base = run->folder;
    t.len = 1 + rules_below(run, sizeof(t.text) - 1);
    t.flags = (uint32_t)rules_below(run, 4);
    rules_fill(run, t.text, t.len);
    for (size_t g = 0; g < sizeof(GROUPS) / sizeof(GROUPS[0]); g++) {
        for (const refusals_op_t *op = GROUPS[g]; op->name; op++, at++) {
            if ((rules_turn(run) + at) % SHARE == 0)
                check_op(run, op, &t);
        }
    }
    if (!first)
        return;
    rules_reach(run, 7);
    t.folder[first] = '\0';
    rules_expect(run, "a remove of the long folder",
        os_path_remove(t.folder), 0);
}
