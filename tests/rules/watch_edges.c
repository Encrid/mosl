/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr uint64_t WAIT_MOST = 30 * OS_SECOND;
constexpr uint64_t BURST_LEAST = 500;
constexpr uint64_t BURST_MOST = 16'000;
constexpr size_t LONG_NAME = 180;
constexpr unsigned TOP_TAKES = 3;

typedef struct {
    rules_run_t *run;
    os_watch_t *w;
    os_event_t *pause;
    char folder[RULES_PATH];
} edges_t;

static void put(const edges_t *t, const char *name)
{
    char path[RULES_PATH];

    rules_join(path, t->folder, name);
    rules_expect(t->run, "a write of an edge", os_file_write(path, "x", 1, 0),
        0);
}

static void move(const edges_t *t, const char *from, const char *to)
{
    char a[RULES_PATH];
    char b[RULES_PATH];

    rules_join(a, t->folder, from);
    rules_join(b, t->folder, to);
    rules_expect(t->run, "a move of a folder", os_path_move(a, b, 0), 0);
}

static void check_quiet(edges_t *t)
{
    const char *name = nullptr;
    int got = os_watch_take(t->w, &name);

    while (got == 1)
        got = os_watch_take(t->w, &name);
    rules_expect(t->run, "a take with no change", got, 0);
}

// Takes names until both came, in any order. No system states the order of 2
// names.
static bool take_both(edges_t *t, const char *a, const char *b)
{
    uint64_t end_at = os_get_now() + WAIT_MOST;
    const char *name = nullptr;
    bool came[2] = {};
    int got = 0;

    while (!(came[0] && came[1]) && got != -1 && os_get_now() < end_at) {
        got = os_watch_take(t->w, &name);
        if (got == 1) {
            came[0] |= !strcmp(name, a);
            came[1] |= !strcmp(name, b);
        } else if (!got)
            os_event_wait(t->pause, OS_SECOND / 1000);
    }
    return (came[0] && came[1]);
}

// A folder with folders in it comes into the watched folder. Then it gets a
// new name. Each change in it comes with the present name, down to the depth.
static void check_moved(edges_t *t, size_t levels)
{
    static const char *const BELOW[] = {"", "/s", "/s/s"};
    char in[RULES_NAME / 4];
    char now[RULES_NAME / 4];
    char name[RULES_NAME];
    char end[RULES_NAME];

    snprintf(in, sizeof(in), "in%u", (unsigned)rules_below(t->run, 1000));
    snprintf(now, sizeof(now), "now%u", (unsigned)rules_below(t->run, 1000));
    snprintf(name, sizeof(name), "../out%s", BELOW[levels - 1]);
    rules_join(end, t->folder, name);
    rules_expect(t->run, "a folder outside", os_folder_make(end), 0);
    move(t, "../out", in);
    rules_expect(t->run, "the name of the folder that came", take_both(t, in,
        in), 1);
    snprintf(name, sizeof(name), "%s%s/f", in, BELOW[levels - 1]);
    put(t, name);
    put(t, "end1");
    rules_expect(t->run, "a change in the folder that came", take_both(t,
        name, "end1"), 1);
    move(t, in, now);
    put(t, "end2");
    rules_expect(t->run, "the old name of the folder", take_both(t, in,
        "end2"), 1);
    snprintf(name, sizeof(name), "%s%s/g", now, BELOW[levels - 1]);
    put(t, name);
    rules_expect(t->run, "a change with the new name", take_both(t, name,
        name), 1);
}

// Makes a file and removes it, count times, with a new name each time. No take
// comes between them.
static void change(const edges_t *t, uint64_t count)
{
    char name[LONG_NAME + 24];
    char path[RULES_PATH];

    memset(name, 'n', LONG_NAME);
    for (uint64_t i = 0; i < count; i++) {
        snprintf(name + LONG_NAME, 24, "%llu", (unsigned long long)i);
        rules_join(path, t->folder, name);
        (void)os_file_write(path, "x", 1, 0);
        (void)os_path_remove(path);
    }
}

// Changes that nobody takes fill the room of the system, which is not the same
// on each one. So each try makes 2 times the changes of the one before. Then a
// take gives 2, and the watch goes on.
static void check_dropped(edges_t *t)
{
    const char *taken = nullptr;
    uint64_t count = BURST_LEAST;
    int got = 0;

    while (got != 2 && got != -1 && count <= BURST_MOST) {
        change(t, count);
        count *= 2;
        do {
            got = os_watch_take(t->w, &taken);
        } while (got == 1);
    }
    rules_expect(t->run, "a take after changes that do not fit", got,
        t->run->cut ? 0 : 2);
    put(t, "later");
    rules_expect(t->run, "a change after a take of 2", take_both(t, "later",
        "later"), 1);
}

static void check_top(rules_run_t *run)
{
    char top[4] = "/";
    const char *name = nullptr;
    char *whole = os_path_whole(run->folder);
    os_watch_t *w;
    os_folder_t *f;
    bool is_folder = false;

    if (whole && whole[1] == ':')
        snprintf(top, sizeof(top), "%.2s/", whole);
    free(whole);
    w = os_watch_start(top, 1);
    rules_expect(run, "a watch of the top folder", w != nullptr, 1);
    for (unsigned i = 0; w && i < TOP_TAKES; i++)
        rules_expect(run, "a take of the top folder", os_watch_take(w, &name)
            == -1, 0);
    os_watch_stop(w);
    f = os_folder_open(top);
    rules_expect(run, "a list of the top folder", f
        && os_folder_read_entry(f, &is_folder), 1);
    os_folder_close(f);
}

void rules_check_edges(rules_run_t *run)
{
    edges_t t = {.run = run, .pause = os_event_create()};
    size_t levels = 1 + rules_below(run, 3);
    char path[RULES_PATH];

    rules_join(t.folder, run->folder, "watched");
    rules_expect(run, "the watched folder", os_folder_make(t.folder), 0);
    t.w = os_watch_start(t.folder, (uint32_t)levels + 1);
    if (rules_expect(run, "a start of the watch", t.w && t.pause, 1)) {
        check_quiet(&t);
        check_moved(&t, levels);
        if (rules_below(run, 4) == 0 || run->cut) {
            rules_reach(run, 1);
            check_dropped(&t);
        }
        rules_reach(run, 0);
        check_quiet(&t);
    }
    os_watch_stop(t.w);
    os_event_free(t.pause);
    check_top(run);
    rules_join(path, run->folder, "watched");
    (void)os_path_remove(path);
}
