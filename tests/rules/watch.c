/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <string.h>

#include "rules.h"

constexpr size_t LEVELS = 4;
constexpr size_t FILES_MOST = 128;
constexpr size_t NAME = 32;
constexpr uint64_t STEPS_FEW = 12;
constexpr uint64_t STEPS_BURST = 100;
constexpr uint64_t WAIT_MOST = 30 * OS_SECOND;
constexpr uint64_t WAIT_CUT = OS_SECOND / 4;
constexpr uint64_t MISS_SHARE = 8;
#ifdef __linux__
constexpr bool ORDERED = true;
#else
constexpr bool ORDERED = false;
#endif
static const char *const PLACES[LEVELS] = {"", "a/", "a/b/", "a/b/c/"};

typedef enum {
    ACT_NEW,
    ACT_CHANGE,
    ACT_REMOVE,
    ACT_RENAME,
} act_t;

typedef struct {
    char name[NAME];
    size_t level;
    bool there;
    bool changed;
    bool came;
} entry_t;

typedef struct {
    rules_run_t *run;
    os_watch_t *w;
    os_event_t *pause;
    entry_t files[FILES_MOST];
    size_t count;
    size_t depth;
    size_t last;
    int64_t early;
    int64_t deep;
    int64_t strange;
} watch_t;

static void path_of(const watch_t *t, char *path, const char *name)
{
    snprintf(path, RULES_PATH, "%s/watched/%s", t->run->folder, name);
}

static void put(const watch_t *t, const char *name)
{
    char path[RULES_PATH];

    path_of(t, path, name);
    rules_expect(t->run, "a write in the watched folder",
        os_file_write(path, name, strlen(name), 0), 0);
}

static bool is_place(const char *name)
{
    return (!strcmp(name, "a") || !strcmp(name, "a/b")
        || !strcmp(name, "a/b/c") || !strcmp(name, "ready")
        || !strcmp(name, "marker"));
}

static void note(watch_t *t, const char *name)
{
    size_t names = 1;
    bool known = is_place(name);

    for (const char *c = name; *c; c++)
        names += *c == '/';
    t->deep += names > t->depth;
    for (size_t i = 0; i < t->count; i++) {
        if (strcmp(t->files[i].name, name))
            continue;
        if (!t->files[i].came && i >= LEVELS) {
            t->early += i < t->last;
            t->last = i;
        }
        t->files[i].came = true;
        known = true;
    }
    t->strange += !known;
}

static int take_until(watch_t *t, const char *end)
{
    uint64_t end_at = os_get_now() + WAIT_MOST;
    const char *name = nullptr;
    int got = 0;

    while (os_get_now() < end_at) {
        got = os_watch_take(t->w, &name);
        while (got == 1 && strcmp(name, end)) {
            note(t, name);
            got = os_watch_take(t->w, &name);
        }
        if (got == 1 || got == -1)
            return (got);
        os_event_wait(t->pause, OS_SECOND / 1000);
    }
    return (0);
}

static int64_t count_missing(const watch_t *t)
{
    int64_t missing = 0;

    for (size_t i = 0; i < t->count; i++)
        missing += t->files[i].changed && t->files[i].level < t->depth
            && !t->files[i].came;
    return (missing);
}

static entry_t *add_file(watch_t *t, size_t level)
{
    entry_t *e = &t->files[t->count];

    snprintf(e->name, NAME, "%sf%zu", PLACES[level], t->count);
    e->level = level;
    e->there = true;
    t->count++;
    return (e);
}

static void rename_file(watch_t *t, entry_t *e)
{
    char from[RULES_PATH];
    char to[RULES_PATH];
    entry_t *made = add_file(t, e->level);

    path_of(t, from, e->name);
    path_of(t, to, made->name);
    rules_expect(t->run, "a move in the watched folder",
        os_path_move(from, to, 0), 0);
    e->there = false;
    made->changed = true;
}

static void change(watch_t *t, act_t act, entry_t *e, bool skip)
{
    char path[RULES_PATH];

    e->changed = true;
    if (skip) {
        e->there = false;
        return;
    }
    if (act == ACT_NEW || e == &t->files[0])
        rules_reach(t->run, act);
    if (act == ACT_RENAME)
        rename_file(t, e);
    else if (act == ACT_REMOVE) {
        path_of(t, path, e->name);
        rules_expect(t->run, "a remove in the watched folder",
            os_path_remove(path), 0);
        e->there = false;
    } else
        put(t, e->name);
}

// The first step is at the last level of the depth, and the second step is
// below it. So each seed has a name that must come, and one that must not.
// Only the step 3 changes the first file, which was there before the watch. So
// its name comes from that change alone.
static void step(watch_t *t, uint64_t k)
{
    size_t level = k < 2 ? t->depth - 1 + (size_t)k
        : rules_below(t->run, LEVELS);
    act_t act = (act_t)rules_below(t->run, 4);
    size_t at = 1 + rules_below(t->run, t->count - 1);
    bool skip = t->run->cut == 2 && k == 2
        && rules_turn(t->run) % MISS_SHARE == 0;

    if (k == 1)
        rules_reach(t->run, 4);
    if (k < 3 || !t->files[at].there || t->count + 1 >= FILES_MOST)
        act = ACT_NEW;
    if (k == 2)
        level = 0;
    if (k == 3) {
        at = 0;
        act = (act_t)(1 + rules_turn(t->run) % 3);
    }
    if (act == ACT_NEW && t->count < FILES_MOST)
        change(t, act, add_file(t, level), skip);
    else if (act != ACT_NEW)
        change(t, act, &t->files[at], false);
}

// A name can come after the marker. A cut that loses a name waits less.
static void take_late(watch_t *t)
{
    uint64_t end_at = os_get_now() + (t->run->cut == 2 ? WAIT_CUT : WAIT_MOST);
    const char *name = nullptr;

    while (count_missing(t) && os_get_now() < end_at) {
        while (os_watch_take(t->w, &name) == 1)
            note(t, name);
        os_event_wait(t->pause, OS_SECOND / 1000);
    }
}

static void check_names(watch_t *t)
{
    bool burst = rules_turn(t->run) % 4 == 1;
    uint64_t steps = burst ? STEPS_BURST : STEPS_FEW;
    char path[RULES_PATH];

    if (burst)
        rules_reach(t->run, 5);
    for (uint64_t k = 0; k < steps; k++)
        step(t, k);
    snprintf(path, sizeof(path), "%s/beside/b", t->run->folder);
    rules_expect(t->run, "a write beside", os_file_write(path, "b", 1, 0), 0);
    put(t, "marker");
    rules_expect(t->run, "the marker comes", take_until(t, "marker"), 1);
    take_late(t);
    rules_expect(t->run, "the changed entries whose names do not come",
        count_missing(t), 0);
    rules_expect(t->run, "the names past the depth", t->deep, 0);
    rules_expect(t->run, "the names that no change made", t->strange, 0);
    // The files of the rule have numbers in the order in which it makes them.
    if (ORDERED)
        rules_expect(t->run, "the new names that come out of their order",
            t->early, 0);
}

// The end 0 removes the folder. The ends 1 and 2 move it, to a name of the
// same length and to a longer name. The end 3 moves the folder beside it.
static void check_end(watch_t *t)
{
    static const char *const NAMES[] = {"", "wetched", "watched_no_more",
        "beside_moved"};
    size_t end = rules_turn(t->run) / 4 % 4;
    bool stays = end == 3;
    char from[RULES_PATH];
    char to[RULES_PATH];
    const char *name = nullptr;

    rules_reach(t->run, 6 + (unsigned)end);
    rules_join(from, t->run->folder, stays == (t->run->cut == 3) ? "watched"
        : "beside");
    rules_join(to, t->run->folder, NAMES[end]);
    rules_expect(t->run, "the end of the folder", end ? os_path_move(from, to,
        0) : os_path_remove(from), 0);
    path_of(t, to, "last");
    (void)os_file_write(to, "last", 4, 0);
    rules_expect(t->run, "a take after the end of the folder",
        take_until(t, "last"), stays ? 1 : -1);
    if (!stays)
        rules_expect(t->run, "a later take", os_watch_take(t->w, &name), -1);
}

// The remove of an empty folder ends the read that waits for its changes. A
// folder with entries ends the watch at the next start of a read.
static void check_empty(const watch_t *t)
{
    watch_t empty = {.run = t->run, .pause = t->pause, .depth = 1};
    char path[RULES_PATH];
    const char *name = nullptr;

    rules_join(path, t->run->folder, "empty");
    rules_expect(t->run, "an empty folder", os_folder_make(path), 0);
    empty.w = os_watch_start(path, 1);
    if (!rules_expect(t->run, "a start in the empty folder",
        empty.w != nullptr, 1))
        return;
    rules_expect(t->run, "the remove of the empty folder",
        os_path_remove(path), 0);
    rules_expect(t->run, "a take after the remove of the empty folder",
        take_until(&empty, "last"), -1);
    rules_expect(t->run, "a later take after the remove",
        os_watch_take(empty.w, &name), -1);
    os_watch_stop(empty.w);
}

static void refuse_start(rules_run_t *run, const char *what, const char *name,
    uint32_t depth)
{
    char path[RULES_PATH];
    os_watch_t *w;

    rules_join(path, run->folder, name);
    w = os_watch_start(path, depth);
    rules_expect(run, what, w != nullptr, 0);
    os_watch_stop(w);
}

static void check_refused(rules_run_t *run)
{
    bool cut = run->cut == 4;

    refuse_start(run, "a watch of the depth 0", "watched", cut);
    refuse_start(run, "a watch of no folder", cut ? "watched" : "none", 1);
    refuse_start(run, "a watch of a file", cut ? "watched" : "file", 1);
    refuse_start(run, "a watch below a file", cut ? "watched" : "file/x", 1);
}

static bool prepare(watch_t *t)
{
    char path[RULES_PATH];
    uint32_t depth = (uint32_t)t->depth + (t->run->cut == 1);

    path_of(t, path, "a/b/c");
    rules_expect(t->run, "the folders", os_folder_make(path), 0);
    rules_join(path, t->run->folder, "beside");
    rules_expect(t->run, "the folder beside", os_folder_make(path), 0);
    rules_join(path, t->run->folder, "file");
    rules_expect(t->run, "the file", os_file_write(path, "f", 1, 0), 0);
    for (size_t level = 0; level < LEVELS; level++)
        put(t, add_file(t, level)->name);
    check_refused(t->run);
    rules_join(path, t->run->folder, "watched");
    t->w = os_watch_start(path, depth);
    t->pause = os_event_create();
    return (t->w && t->pause);
}

void rules_check_watch(rules_run_t *run)
{
    watch_t t = {.run = run, .depth = 1 + rules_below(run, LEVELS - 1)};

    if (!prepare(&t))
        rules_expect(run, "a start of the watch", 0, 1);
    else {
        put(&t, "ready");
        rules_expect(run, "the first name", take_until(&t, "ready"), 1);
        for (size_t i = 0; i < t.count; i++)
            t.files[i].came = false;
        check_names(&t);
        check_end(&t);
        check_empty(&t);
    }
    os_watch_stop(t.w);
    os_event_free(t.pause);
}
