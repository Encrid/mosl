/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t FOLDERS = 3;
constexpr size_t NAMES = 2;
constexpr size_t ENDS = 4;
constexpr size_t ITEMS_MOST = 5;
constexpr unsigned SEARCHES = 24;
constexpr size_t LIST = 8 * RULES_PATH;

typedef enum {
    KIND_NONE,
    KIND_PLAIN,
    KIND_PROGRAM,
    KIND_FOLDER,
} kind_t;

typedef struct {
    rules_run_t *run;
    char base[RULES_PATH];
    kind_t kinds[FOLDERS][NAMES][ENDS];
    int items[ITEMS_MOST];
    size_t item_count;
    int exts[ENDS];
    size_t ext_count;
    size_t here;
} search_t;

static const char *const NAME[NAMES] = {"tool", "to.ol"};
static const char *const END[ENDS] = {"", ".EXE", ".BAT", ".COM"};
constexpr int ITEM_EMPTY = 3;
constexpr int ITEM_MISSING = 4;
constexpr int ITEM_DOT = 5;
constexpr uint64_t ITEM_KINDS = 6;

#ifdef _WIN32
constexpr char BETWEEN = ';';
constexpr bool WINDOWS = true;
#else
constexpr char BETWEEN = ':';
constexpr bool WINDOWS = false;
#endif

static void make_files(search_t *s)
{
    char path[RULES_PATH];
    kind_t kind;

    for (size_t i = 0; i < FOLDERS * NAMES * ENDS; i++) {
        kind = (kind_t)rules_below(s->run, 6);
        kind = kind > KIND_FOLDER ? KIND_PROGRAM : kind;
        s->kinds[i / (NAMES * ENDS)][i / ENDS % NAMES][i % ENDS] = kind;
        snprintf(path, sizeof(path), "%s/d%zu", s->base, i / (NAMES * ENDS));
        if (i % (NAMES * ENDS) == 0)
            rules_expect(s->run, "a folder of programs", os_folder_make(path),
                0);
        snprintf(path, sizeof(path), "%s/d%zu/%s%s", s->base,
            i / (NAMES * ENDS), NAME[i / ENDS % NAMES], END[i % ENDS]);
        if (kind == KIND_FOLDER)
            rules_expect(s->run, "a folder of a name", os_folder_make(path),
                0);
        else if (kind != KIND_NONE)
            rules_expect(s->run, "a file of a name", os_file_write(path, "", 0,
                kind == KIND_PROGRAM ? OS_FILE_EXECUTABLE : 0), 0);
    }
}

// No list names these programs, so no search of PATH can find them.
static void make_hidden(const search_t *s)
{
    char path[RULES_PATH];

    for (size_t i = 0; i < FOLDERS * NAMES; i++) {
        snprintf(path, sizeof(path), "%s/d%zu/bin", s->base, i / NAMES);
        rules_expect(s->run, "a folder that no list names",
            os_folder_make(path), 0);
        snprintf(path, sizeof(path), "%s/d%zu/bin/%s", s->base, i / NAMES,
            NAME[i % NAMES]);
        rules_expect(s->run, "a program that no list names",
            os_file_write(path, "", 0, OS_FILE_EXECUTABLE), 0);
    }
}

static void put_path(search_t *s, bool set)
{
    char list[LIST] = "";
    size_t at = 0;

    s->item_count = set ? 1 + rules_below(s->run, ITEMS_MOST) : 0;
    for (size_t i = 0; i < s->item_count; i++) {
        s->items[i] = (int)rules_below(s->run, ITEM_KINDS);
        if (i)
            list[at++] = BETWEEN;
        list[at] = '\0';
        if (s->items[i] == ITEM_DOT)
            list[at++] = '.';
        else if (s->items[i] == ITEM_MISSING)
            at += (size_t)snprintf(list + at, LIST - at, "%s/none", s->base);
        else if (s->items[i] != ITEM_EMPTY)
            at += (size_t)snprintf(list + at, LIST - at, "%s/d%d", s->base,
                s->items[i]);
        list[at] = '\0';
    }
    // Windows has no variable with an empty value.
    if (s->item_count == 1 && s->items[0] == ITEM_EMPTY && WINDOWS)
        s->item_count = 0;
    rules_put("PATH", s->item_count ? list : nullptr);
}

static void put_exts(search_t *s)
{
    char list[64] = "";

    s->ext_count = rules_below(s->run, ENDS);
    for (size_t i = 0; i < s->ext_count; i++) {
        s->exts[i] = 1 + (int)rules_below(s->run, ENDS - 1);
        snprintf(list + strlen(list), sizeof(list) - strlen(list), "%s%s",
            i ? ";" : "", END[s->exts[i]]);
    }
    rules_put("PATHEXT", s->ext_count ? list : nullptr);
}

static bool is_found(const search_t *s, size_t folder, size_t name, int end)
{
    kind_t kind = s->kinds[folder][name][end];

    return (kind == KIND_PROGRAM || (kind == KIND_PLAIN && WINDOWS));
}

// The name with a point takes no extension of PATHEXT, and only Windows has
// one. Each extension comes before the name alone.
static int find_end(const search_t *s, size_t folder, size_t name)
{
    for (size_t i = 0; WINDOWS && !name && i < s->ext_count; i++) {
        if (is_found(s, folder, name, s->exts[i]))
            return (s->exts[i]);
    }
    return (is_found(s, folder, name, 0) ? 0 : -1);
}

static bool find_model(const search_t *s, size_t name, char *want)
{
    size_t folder;
    int end;

    for (size_t i = 0; i < s->item_count; i++) {
        if (s->items[i] == ITEM_MISSING
            || (s->items[i] == ITEM_EMPTY && WINDOWS))
            continue;
        folder = s->items[i] >= ITEM_EMPTY ? s->here : (size_t)s->items[i];
        end = find_end(s, folder, name);
        if (end < 0)
            continue;
        rules_reach(s->run, s->items[i] == ITEM_DOT ? 1 : 0);
        if (i)
            rules_reach(s->run, 2);
        snprintf(want, RULES_PATH, "%s/d%zu/%s%s", s->base, folder,
            NAME[name], END[end]);
        return (true);
    }
    return (false);
}

static void expect_path(rules_run_t *run, const char *what, char *got,
    const char *want)
{
    char *whole = want ? os_path_whole(want) : nullptr;

    rules_expect(run, what, got != nullptr, want != nullptr);
    if (got && whole)
        rules_expect(run, "the path of the program", strcmp(got, whole), 0);
    free(whole);
    free(got);
}

static void search_one(search_t *s)
{
    char want[RULES_PATH];
    char name[RULES_PATH];
    size_t which = rules_below(s->run, NAMES);
    size_t end = rules_below(s->run, ENDS);
    size_t folder = rules_below(s->run, FOLDERS);
    bool found;

    s->here = rules_below(s->run, FOLDERS);
    snprintf(name, sizeof(name), "%s/d%zu", s->base, s->here);
    rules_expect(s->run, "a set of the folder", os_folder_set(name), 0);
    put_exts(s);
    put_path(s, rules_below(s->run, 8));
    found = find_model(s, which, want);
    if (!found)
        rules_reach(s->run, 3);
    if (s->run->cut)
        rules_put("PATH", nullptr);
    expect_path(s->run, "a search of PATH", os_path_find(NAME[which]),
        found ? want : nullptr);
    found = is_found(s, folder, which, (int)end);
    rules_reach(s->run, found ? 4 : 5);
    snprintf(name, sizeof(name), "../d%zu/%s%s", folder, NAME[which],
        END[end]);
    snprintf(want, sizeof(want), "%s/d%zu/%s%s", s->base, folder, NAME[which],
        END[end]);
    expect_path(s->run, "a search of a path", os_path_find(name),
        found ? want : nullptr);
}

void rules_check_search(rules_run_t *run)
{
    char *base = os_path_whole(run->folder);
    char *here = os_path_whole(".");
    char *path = os_env_get("PATH");
    char *exts = os_env_get("PATHEXT");
    search_t s = {.run = run};

    if (rules_expect(run, "the folders of the search", base && here, 1)) {
        snprintf(s.base, sizeof(s.base), "%s", base);
        make_files(&s);
        make_hidden(&s);
        for (unsigned i = 0; i < SEARCHES && !run->broken; i++)
            search_one(&s);
        rules_expect(run, "a set of the first folder", os_folder_set(here), 0);
    }
    rules_put("PATH", path);
    rules_put("PATHEXT", exts);
    free(base);
    free(here);
    free(path);
    free(exts);
}
