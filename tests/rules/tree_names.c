/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tree.h"

constexpr unsigned TRIES = 20;
constexpr unsigned DOTS = 2;
constexpr unsigned ENDED = 6;
constexpr unsigned NULLS = 32;
constexpr size_t NAMES_PATH = TREE_PATH + 64;

typedef struct {
    const tree_t *t;
    char folder[NAMES_PATH];
    char path[NAMES_PATH];
    char name[64];
    const char *in;
    bool plain;
} names_t;

// The entries beside each drawn name. The process stands in `x`. The last one
// is the name that Windows gives to each byte that is not UTF-8.
static const char *const KEPT[] = {"a", "x/a", "x/in/a", "x/\xEF\xBF\xBD"};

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

// The entries of the 3 folders. `size` gets the size of the entry that has the
// drawn name byte for byte in the folder of the path, or -1.
static int64_t count_entries(const names_t *n, int64_t *size)
{
    static const char *const FOLDERS[] = {"", "x", "x/in"};
    char path[NAMES_PATH];
    int64_t count = 0;
    bool is_folder = false;
    uint64_t bytes = 0;

    *size = -1;
    for (size_t i = 0; i < sizeof(FOLDERS) / sizeof(FOLDERS[0]); i++) {
        os_folder_t *f;
        const char *name;

        join(path, n, FOLDERS[i]);
        f = os_folder_open(path);
        name = f ? os_folder_read_entry(f, &is_folder) : nullptr;
        for (; name; name = os_folder_read_entry(f, &is_folder)) {
            count++;
            if (n->in && !strcmp(n->in, FOLDERS[i]) && !strcmp(name, n->name)
                && !os_folder_entry_size(f, n->name, &bytes))
                *size = (int64_t)bytes;
        }
        os_folder_close(f);
    }
    return (count);
}

// 1 to 3 parts of a name, and `.` and `..` first. A plain name has only parts
// that each system keeps.
static void draw_name(names_t *n, unsigned at_try)
{
    static const char *const PARTS[] = {"a", "b", "COM10", ".txt", ".", "...",
        " ", ":", "::$DATA", "::$INDEX_ALLOCATION", "NUL", "\xFF"};
    constexpr size_t PLAINS = 4;
    unsigned count = 1 + (unsigned)rules_below(n->t->run, 3);
    size_t at = 0;

    n->plain = true;
    n->name[0] = '\0';
    for (unsigned i = 0; i < count; i++) {
        size_t part = rules_below(n->t->run, sizeof(PARTS) / sizeof(PARTS[0]));

        n->plain &= part < PLAINS;
        at += (size_t)snprintf(n->name + at, sizeof(n->name) - at, "%s",
            PARTS[part]);
    }
    if (!strcmp(n->name, "a"))
        n->name[0] = 'b';
    if (at_try < DOTS) {
        snprintf(n->name, sizeof(n->name), "%s", at_try ? ".." : ".");
        n->plain = false;
    }
}

// The path of the name: from the folder of the process, through a folder that
// Windows shortens, whole, whole for Windows, or from the drive. Only a path
// with a folder of its own has a folder in `in`. The names of dots get a path
// that names a folder on each system.
static void draw_path(names_t *n, unsigned at_try)
{
    static const char *const BEFORE[] = {"", "./", "in/../", "in/", "in./"};
    bool drive = n->folder[1] == ':';
    unsigned start = (unsigned)rules_below(n->t->run, at_try < DOTS
        ? 4 : drive ? 8 : 6);

    n->in = start == 3 ? "x/in" : start == 4 || start == 7 ? nullptr : "x";
    if (start < 5)
        snprintf(n->path, NAMES_PATH, "%s%s", BEFORE[start], n->name);
    else if (start == 5)
        snprintf(n->path, NAMES_PATH, "%.8000s/x/%s", n->folder, n->name);
    else if (start == 6)
        snprintf(n->path, NAMES_PATH, "\\\\?\\%.8000s\\x\\%s", n->folder,
            n->name);
    else
        snprintf(n->path, NAMES_PATH, "%c:%s", n->folder[0], n->name);
}

// The system has the name byte for byte, so each call acts on that entry.
static void check_named(names_t *n, const char *other, int64_t count)
{
    rules_run_t *run = n->t->run;
    int64_t size = -1;

    rules_expect(run, "a move from a name", os_path_move(n->path, other, 0),
        0);
    rules_expect(run, "the entries after a move", count_entries(n, &size),
        count);
    rules_expect(run, "the name after a move from it", size, -1);
    rules_expect(run, "a move to a name", os_path_move(other, n->path, 0), 0);
    rules_expect(run, "the entries after a move back", count_entries(n, &size),
        count);
    rules_expect(run, "the name after a move to it", size, 2);
    rules_expect(run, "a remove of a name", os_path_remove(n->path), 0);
}

// The call refused the name, so no call acts on another entry in its place.
static void check_refused(names_t *n, const char *other)
{
    rules_run_t *run = n->t->run;

    rules_expect(run, "a write beside a name", os_file_write(other, "n", 1, 0),
        0);
    rules_expect(run, "a move from a refused name", os_path_move(n->path,
        other, 0), -1);
    rules_expect(run, "a move to a refused name", os_path_move(other, n->path,
        0), -1);
    rules_expect(run, "a remove of a refused name",
        os_path_remove(n->path) == 0, 0);
    rules_expect(run, "a remove beside a name", os_path_remove(other), 0);
}

// Each call acts on the entry that has the name byte for byte, or it fails and
// changes nothing. Linux and macOS take each name except for `.` and `..`, and
// macOS takes only UTF-8.
static void check_name(names_t *n)
{
#ifdef _WIN32
    bool taken = n->plain;
#else
    bool taken = strcmp(n->name, ".") && strcmp(n->name, "..")
        && !strchr(n->name, '\xFF');
#endif
    char other[NAMES_PATH];
    rules_run_t *run = n->t->run;
    int64_t size = -1;
    int64_t count = count_entries(n, &size);
    int wrote = os_file_write(n->path, "nn", 2, 0);

    join(other, n, "from");
    if (n->in && taken)
        rules_expect(run, "a write to a plain name", wrote, 0);
    rules_expect(run, "the entries after a write", count_entries(n, &size),
        count + !wrote);
    rules_expect(run, "the size of the named entry", size, wrote ? -1 : 2);
    if (!run->broken && !wrote)
        check_named(n, other, count + 1);
    else if (!run->broken)
        check_refused(n, other);
    rules_expect(run, "the entries after a remove", count_entries(n, &size),
        count);
    rules_expect(run, "the entries beside a name", is_kept(n), 1);
}

// A file, a folder, and a link to a folder: beside it, whole, or from the root
// with no drive, by each separator. A target past the path limit of the system
// makes no link.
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
    for (char *at = target; kind == 5 && *at; at++) {
        if (*at == '\\')
            *at = '/';
    }
    return (os_link_make(path, target + (kind >= 4 && target[1] == ':'
        ? 2 : 0)));
}

// A separator at the end changes nothing: the link itself moves and goes, and
// its target stays.
static void check_ends(const names_t *n, unsigned kind)
{
    static const char *const ENDS[] = {"", "/", "//"};
    char path[NAMES_PATH];
    char ended[NAMES_PATH + 4];
    char other[NAMES_PATH];

    join(path, n, "ended");
    join(other, n, "other");
    rules_expect(n->t->run, "a make of an entry", make_ended(n, path, kind),
        0);
    rules_expect(n->t->run, "the kind of an entry", os_path_entry(path),
        kind ? TREE_FOLDER : TREE_FILE);
    snprintf(ended, sizeof(ended), "%s%s", path,
        ENDS[rules_below(n->t->run, 3)]);
    rules_expect(n->t->run, "a move with separators at the end",
        os_path_move(ended, other, 0), 0);
    rules_expect(n->t->run, "the kind of a moved entry", os_path_entry(other),
        kind ? TREE_FOLDER : TREE_FILE);
    rules_expect(n->t->run, "the name of a moved entry", os_path_entry(path),
        0);
    rules_expect(n->t->run, "a move to separators at the end",
        os_path_move(other, ended, 0), 0);
    rules_expect(n->t->run, "a remove with separators at the end",
        os_path_remove(ended), 0);
    rules_expect(n->t->run, "a remove of an entry that went",
        os_path_remove(path), 1);
    rules_expect(n->t->run, "the target of the link", is_kept(n), 1);
}

// The entry with the name that Windows gives to such a byte is there.
static void check_bytes_past(const names_t *n)
{
    char path[NAMES_PATH];
    uint64_t size = 0;
    size_t len = 0;
    os_folder_t *f;

    join(path, n, "x");
    f = os_folder_open(path);
    rules_expect(n->t->run, "the entry of a path that is not UTF-8",
        os_path_entry("\xFF") == TREE_FILE, 0);
    rules_expect(n->t->run, "the size of a name that is not UTF-8", f
        ? os_folder_entry_size(f, "\xFF", &size) : 0, -1);
    rules_expect(n->t->run, "a read of a name that is not UTF-8", f
        && os_folder_read_file(f, "\xFF", &len), 0);
    os_folder_close(f);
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
            draw_name(&n, i);
            draw_path(&n, i);
            check_name(&n);
        }
        check_bytes_past(&n);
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

// A relative path starts in the current folder. The 2 folders of the move have
// names of 1 length, and a durable move flushes both.
void tree_check_here(const tree_t *t)
{
    rules_run_t *run = t->run;
    char *kept = os_path_whole(".");
    char path[TREE_PATH + 16];

    if (t->deep || !rules_expect(run, "a set of the current folder", kept
        ? os_folder_set(t->base) : -1, 0)) {
        free(kept);
        return;
    }
    rules_expect(run, "a make in the current folder", os_folder_make("here1/a")
        || os_folder_make("here2/a"), 0);
    rules_expect(run, "a write in the current folder", os_file_write(
        "here1/a/f", "h", 1, 0), 0);
    rules_expect(run, "a move in the current folder", os_path_move("here1/a/f",
        "here2/a/f", OS_MOVE_DURABLE), 0);
    rules_expect(run, "a set of the folder of before", os_folder_set(kept),
        0);
    snprintf(path, sizeof(path), "%s/here2/a/f", t->base);
    rules_expect(run, "the file of the current folder", os_path_entry(path),
        TREE_FILE);
    snprintf(path, sizeof(path), "%s/here1", t->base);
    rules_expect(run, "a remove of the first folder", os_path_remove(path),
        0);
    snprintf(path, sizeof(path), "%s/here2", t->base);
    rules_expect(run, "a remove of the second folder", os_path_remove(path),
        0);
    free(kept);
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
