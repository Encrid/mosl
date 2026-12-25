/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#else
    #include <sys/stat.h>
    #include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tree.h"

constexpr uint64_t STEPS = 56;
constexpr int FOLLOW_MOST = 8;
constexpr size_t DEEP_LEVELS = 26;
constexpr int ZEROS = 200;
constexpr int64_t HELD_MOST = 8;

static const char *const NAMES[TREE_NAMES] = {"a", "\xC3\xA9 b", "C.d"};

int tree_parent(int slot)
{
    if (slot < (int)TREE_NAMES)
        return (TREE_ROOT);
    return (slot / (int)TREE_NAMES - 1);
}

int tree_child(int folder, int name)
{
    int slot = (folder + 1) * (int)TREE_NAMES + name;

    return (slot < (int)TREE_SLOTS ? slot : TREE_UNKNOWN);
}

const char *tree_name(int slot)
{
    return (NAMES[slot % (int)TREE_NAMES]);
}

int tree_kind(const tree_t *t, int slot)
{
    if (slot < TREE_ROOT)
        return (TREE_NONE);
    return (slot == TREE_ROOT ? TREE_FOLDER : t->nodes[slot].kind);
}

// On Windows, a read-only folder takes new entries, so it locks nothing.
bool tree_is_locked(const tree_t *t, int folder)
{
#ifdef _WIN32
    (void)t;
    (void)folder;
    return (false);
#else
    return (folder >= 0 && t->nodes[folder].read_only && geteuid());
#endif
}

bool tree_is_fixed(const tree_t *t, int file)
{
#ifdef _WIN32
    return (t->nodes[file].read_only);
#else
    return (t->nodes[file].read_only && geteuid());
#endif
}

void tree_path(const tree_t *t, char *path, int slot)
{
    int slots[3];
    int count = 0;
    size_t at = (size_t)snprintf(path, TREE_PATH, "%s", t->base);

    for (int s = slot; s != TREE_ROOT; s = tree_parent(s))
        slots[count++] = s;
    while (count--)
        at += (size_t)snprintf(path + at, TREE_PATH - at, "/%s",
            tree_name(slots[count]));
}

static int follow_to(const tree_t *t, int slot, int depth);

static int get_target(const tree_node_t *n, int slot)
{
    int parent = tree_parent(slot);

    if (n->form == TREE_HANGS)
        return (TREE_NOTHING);
    if (n->form == TREE_WHOLE)
        return (n->target);
    if (n->form == TREE_BESIDE)
        return (tree_child(parent, n->target));
    return (parent == TREE_ROOT ? TREE_UNKNOWN
        : tree_child(tree_parent(parent), n->target));
}

// The place of a path is the slot that the path names when each link of its
// folders is followed, with no follow of the last name.
// A link can lead through itself, so the depth has a limit.
static int get_place(const tree_t *t, int slot, int depth)
{
    int parent = tree_parent(slot);

    if (depth > FOLLOW_MOST)
        return (TREE_UNKNOWN);
    if (parent != TREE_ROOT)
        parent = follow_to(t, get_place(t, parent, depth), depth + 1);
    if (parent == TREE_UNKNOWN)
        return (TREE_UNKNOWN);
    if (parent == TREE_NOTHING || tree_kind(t, parent) != TREE_FOLDER)
        return (TREE_NOTHING);
    return (tree_child(parent, slot % (int)TREE_NAMES));
}

// On Windows, a link is made for a file or for a folder. A link whose target
// changed its kind is not known to the model.
static int follow_to(const tree_t *t, int slot, int depth)
{
    int at = slot;
    int place = 0;
    bool to_folder = false;

    for (int i = 0; i < FOLLOW_MOST && at >= 0; i++) {
        if (t->nodes[at].kind == TREE_NONE)
            return (TREE_NOTHING);
        if (t->nodes[at].kind != TREE_LINK)
            return (i && to_folder != (t->nodes[at].kind == TREE_FOLDER)
                ? TREE_UNKNOWN : at);
        if (i && to_folder != t->nodes[at].to_folder)
            return (TREE_UNKNOWN);
        to_folder = t->nodes[at].to_folder;
        at = get_target(&t->nodes[at], at);
        place = at >= 0 ? get_place(t, at, depth) : at;
        at = place == at || place == TREE_NOTHING ? place : TREE_UNKNOWN;
    }
    return (at >= 0 ? TREE_UNKNOWN : at);
}

int tree_place(const tree_t *t, int slot)
{
    return (get_place(t, slot, 0));
}

int tree_follow(const tree_t *t, int slot)
{
    return (follow_to(t, slot, 0));
}

void tree_fill(char *bytes, size_t len, unsigned mark)
{
    for (size_t i = 0; i < len; i++)
        bytes[i] = (char)(mark * 31 + i * 7 + i / 251);
}

static void make_base(tree_t *t)
{
    rules_run_t *run = t->run;
    char *whole = os_path_whole(run->folder);
    size_t at = (size_t)snprintf(t->base, TREE_PATH, "%s",
        whole ? whole : run->folder);

    free(whole);
    t->deep = rules_turn(run) % 4 == 3;
    for (size_t i = 0; t->deep && i < DEEP_LEVELS; i++)
        at += (size_t)snprintf(t->base + at, TREE_PATH - at, "/%0*d", ZEROS,
            0);
    rules_expect(run, "a make of the base", os_folder_make(t->base), 0);
}

// A folder above the tree grants only the search of its names, or all rights.
// A make of a folder opens each folder above it to read, so it needs all.
// Windows opens no folder above the last one, so it has no such right.
void tree_grant(const tree_t *t, bool all)
{
#ifdef _WIN32
    (void)t;
    (void)all;
#else
    char path[TREE_PATH];
    char *zeros;

    snprintf(path, sizeof(path), "%s", t->base);
    zeros = strstr(path, "/00000000");
    if (t->deep && zeros) {
        zeros[1 + ZEROS] = '\0';
        chmod(path, all ? 0755 : 0111);
    }
#endif
}

// The count of the files that the process holds open.
static int64_t count_open(void)
{
#ifdef _WIN32
    DWORD count = 0;

    GetProcessHandleCount(GetCurrentProcess(), &count);
    return (count);
#else
    int next = dup(STDIN_FILENO);

    if (next >= 0)
        close(next);
    return (next);
#endif
}

void rules_check_tree(rules_run_t *run)
{
    static tree_t t;
    char path[TREE_PATH];
    int64_t held = count_open();

    t = (tree_t){.run = run};
    make_base(&t);
    tree_mask(&t, true);
    if (t.deep)
        rules_reach(run, 0);
    tree_grant(&t, false);
    for (uint64_t step = 0; step < STEPS && !run->broken; step++)
        tree_step(&t, step);
    for (int slot = 0; slot < (int)TREE_SLOTS && !run->broken; slot++)
        tree_check(&t, slot);
    if (!run->broken) {
        tree_grant(&t, true);
        tree_check_edges(&t);
        tree_grant(&t, false);
    }
    for (int slot = 0; slot < (int)TREE_NAMES && !run->broken; slot++) {
        tree_path(&t, path, slot);
        rules_expect(run, "a remove at the end", os_path_remove(path),
            t.nodes[slot].kind == TREE_NONE ? 1 : 0);
    }
    tree_grant(&t, true);
    tree_mask(&t, false);
    rules_expect(run, "the files that the calls keep open",
        count_open() - held < HELD_MOST, 1);
}
