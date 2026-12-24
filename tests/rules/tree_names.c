/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tree.h"

constexpr unsigned TRIES = 12;
constexpr unsigned ENDED = 5;
constexpr unsigned NULLS = 32;
constexpr size_t NAMES_PATH = TREE_PATH + 64;

typedef struct {
    const tree_t *t;
    char folder[NAMES_PATH];
    char path[NAMES_PATH];
    const char *name;
} names_t;

// The entries beside each drawn name. The process stands in `x`.
static const char *const KEPT[] = {"a", "x/a", "x/in/a"};

static void join(char *path, const names_t *n, const char *name)
{
    snprintf(path, NAMES_PATH, "%.8000s/%s", n->folder, name);
}

static void put_kept(const names_t *n)
{
    char path[NAMES_PATH];

    join(path, n, "x/in");
    rules_expect(n->t->run, "a make beside the names", os_folder_make(path),
        0);
    for (size_t i = 0; i < sizeof(KEPT) / sizeof(KEPT[0]); i++) {
        join(path, n, KEPT[i]);
        rules_expect(n->t->run, "a write beside the names",
            os_file_write(path, KEPT[i], strlen(KEPT[i]), 0), 0);
    }
}

static bool is_kept(const names_t *n)
{
    char path[NAMES_PATH];
    os_file_info_t info = {};

    for (size_t i = 0; i < sizeof(KEPT) / sizeof(KEPT[0]); i++) {
        join(path, n, KEPT[i]);
        if (os_get_file_info(path, &info) || info.size != strlen(KEPT[i]))
            return (false);
    }
    return (true);
}

// A name that ends in dots or spaces, or a dot at the end of a folder. The
// name can start at the folder of the process, at the drive or whole.
static void draw_name(names_t *n)
{
    static const char *const TAILS[] = {".", "..", "...", " .", ". ", ".. ",
        ". ."};
    bool drive = n->folder[1] == ':';
    unsigned start = (unsigned)rules_below(n->t->run, drive ? 4 : 3);
    const char *base = rules_below(n->t->run, 2) ? "a" : "";
    const char *tail = TAILS[rules_below(n->t->run, 7)];
    static char name[64];

    if (rules_below(n->t->run, 4) == 0)
        snprintf(name, sizeof(name), "in./a");
    else
        snprintf(name, sizeof(name), "%s%s", base, start == 3 && !*base
            && rules_below(n->t->run, 2) ? "" : tail);
    n->name = name;
    if (start == 0)
        snprintf(n->path, NAMES_PATH, "%s", name);
    else if (start == 1)
        snprintf(n->path, NAMES_PATH, "in/%s", name);
    else if (start == 2)
        snprintf(n->path, NAMES_PATH, "%.8000s/x/%s", n->folder, name);
    else
        snprintf(n->path, NAMES_PATH, "%c:%s", n->folder[0], name);
}

// Windows gives such a name to another entry, so each call fails. On Linux and
// macOS the name is a plain one that nothing has, except for `.` and `..`.
static void check_name(names_t *n)
{
#ifdef _WIN32
    constexpr bool PLAIN = false;
#else
    constexpr bool PLAIN = true;
#endif
    char from[NAMES_PATH];
    bool dots = !strcmp(n->name, ".") || !strcmp(n->name, "..");
    bool open = PLAIN && !dots && !strstr(n->path, "in./");
    rules_run_t *run = n->t->run;

    join(from, n, "from");
    rules_expect(run, "a write beside a name", os_file_write(from, "n", 1, 0),
        0);
    rules_expect(run, "a remove of a name", os_path_remove(n->path),
        PLAIN && !dots ? 1 : -1);
    rules_expect(run, "a move from a name", os_path_move(n->path, from, 0),
        -1);
    rules_expect(run, "a write to a name", os_file_write(n->path, "n", 1, 0),
        open ? 0 : -1);
    rules_expect(run, "a move to a name", os_path_move(from, n->path, 0),
        open ? 0 : -1);
    rules_expect(run, "a remove of the moved name", os_path_remove(n->path),
        open ? 0 : PLAIN && !dots ? 1 : -1);
    rules_expect(run, "a remove beside a name", os_path_remove(from),
        open ? 1 : 0);
    rules_expect(run, "the entries beside a name", is_kept(n), 1);
}

// A file, a folder, and a link to a folder: beside it, whole, or from the root
// with no drive. A target past the path limit of the system makes no link.
static int make_ended(const names_t *n, const char *path, unsigned kind)
{
    char target[NAMES_PATH];

    if (kind == 0)
        return (os_file_write(path, "n", 1, 0));
    if (kind == 1)
        return (os_folder_make(path));
    join(target, n, "x");
    if (kind == 2 || n->t->deep)
        return (os_link_make(path, "x"));
    return (os_link_make(path, target + (kind == 4 && target[1] == ':'
        ? 2 : 0)));
}

// A separator at the end changes nothing: a link goes, and its target stays.
static void check_ends(const names_t *n, unsigned kind)
{
    static const char *const ENDS[] = {"", "/", "//"};
    char path[NAMES_PATH];
    char ended[NAMES_PATH + 4];

    join(path, n, "ended");
    rules_expect(n->t->run, "a make of an entry", make_ended(n, path, kind),
        0);
    rules_expect(n->t->run, "the kind of an entry", os_path_entry(path),
        kind ? TREE_FOLDER : TREE_FILE);
    snprintf(ended, sizeof(ended), "%s%s", path,
        ENDS[rules_below(n->t->run, 3)]);
    rules_expect(n->t->run, "a remove with separators at the end",
        os_path_remove(ended), 0);
    rules_expect(n->t->run, "a remove of an entry that went",
        os_path_remove(path), 1);
    rules_expect(n->t->run, "the target of the link", is_kept(n), 1);
}

void tree_check_names(const tree_t *t)
{
    static names_t n;
    char stand[NAMES_PATH];
    char *here = os_path_whole(".");
    char *base = t->deep ? nullptr : os_path_whole(t->base);

    n = (names_t){.t = t};
    snprintf(n.folder, sizeof(n.folder), "%.8000s/names", base ? base
        : t->base);
    free(base);
    put_kept(&n);
    rules_expect(t->run, "a remove of no name", os_path_remove(""), -1);
    for (unsigned i = 0; i < ENDED && !t->run->broken; i++)
        check_ends(&n, i);
    join(stand, &n, "x");
    // A tree past the path limit of the system can not hold the process.
    if (here && !t->deep && rules_expect(t->run, "a set of the folder",
        os_folder_set(stand), 0)) {
        for (unsigned i = 0; i < TRIES && !t->run->broken; i++) {
            draw_name(&n);
            check_name(&n);
        }
        rules_expect(t->run, "a set of the first folder",
            os_folder_set(here), 0);
    }
    free(here);
    rules_expect(t->run, "a remove of the names", os_path_remove(n.folder),
        0);
}

// The calls that change nothing. A layer that takes the rest of the heap as
// the path gets blocks that held a name.
static bool is_no_path(void)
{
    char *volatile used = nullptr;
    char *text = nullptr;
    os_file_info_t info = {};

    for (unsigned i = 0; i < NULLS && !text; i++) {
        used = malloc(sizeof(L"abc"));
        if (used)
            memcpy(used, L"abc", sizeof(L"abc"));
        free(used);
        text = os_path_whole(nullptr);
    }
    free(text);
    return (!text && os_path_entry(nullptr) == -1
        && os_get_file_info(nullptr, &info) == -1
        && !os_folder_open(nullptr) && !os_watch_start(nullptr, 1)
        && !os_path_find(nullptr) && !os_lib_open(nullptr)
        && os_lib_pin(nullptr) == -1 && os_folder_set(nullptr) == -1);
}

// A null path is no path. The remove comes last: a layer that takes a null
// path breaks the rule before it.
void tree_check_null(const tree_t *t)
{
    os_lock_t *lock = nullptr;
    rules_run_t *run = t->run;

    if (!rules_expect(run, "a null path is no path", is_no_path(), 1))
        return;
    rules_expect(run, "a lock of a null path", os_lock(nullptr, &lock), -1);
    rules_expect(run, "a make of a null path", os_folder_make(nullptr), -1);
    rules_expect(run, "a write to a null path", os_file_write(nullptr, "n",
        1, 0), -1);
    rules_expect(run, "a link at a null path", os_link_make(nullptr, "n"),
        -1);
    rules_expect(run, "a link to a null path", os_link_make(t->base, nullptr),
        -1);
    rules_expect(run, "a second name of a null path", os_file_link(nullptr,
        t->base), -1);
    rules_expect(run, "a null second name", os_file_link(t->base, nullptr),
        -1);
    rules_expect(run, "a move from a null path", os_path_move(nullptr,
        t->base, 0), -1);
    rules_expect(run, "a move to a null path", os_path_move(t->base, nullptr,
        0), -1);
    if (!run->broken)
        rules_expect(run, "a remove of a null path", os_path_remove(nullptr),
            -1);
}
