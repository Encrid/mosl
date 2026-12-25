/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tree.h"

constexpr size_t LEN_MOST = 300;
constexpr size_t LEN_LONG = (2u << 20) + 17;

static void do_write(tree_t *t, int slot, bool grown)
{
    rules_run_t *run = t->run;
    size_t len = grown ? LEN_LONG : rules_below(run, LEN_MOST);
    uint32_t flags = (uint32_t)rules_below(run, 4);
    int place = tree_place(t, slot);
    int to = tree_follow(t, place);
    char *bytes = malloc(len + 1);
    char path[TREE_PATH];
    bool good;
    bool is_new;
    tree_node_t *n;

    // A write through a link that hangs is a matter of the system.
    if (!bytes || to == TREE_UNKNOWN || (to == TREE_NOTHING && place >= 0
        && tree_kind(t, place) == TREE_LINK)) {
        free(bytes);
        return;
    }
    if (to == TREE_NOTHING && place >= 0)
        to = place;
    n = to >= 0 ? &t->nodes[to] : nullptr;
    good = n && n->kind != TREE_FOLDER && (n->kind == TREE_FILE
        ? !tree_is_fixed(t, to) : !tree_is_locked(t, tree_parent(to)));
    tree_fill(bytes, len, ++t->marks);
    tree_path(t, path, slot);
    rules_expect(run, "a write", os_file_write(path, bytes, len, flags),
        good ? 0 : -1);
    free(bytes);
    if (!good) {
        rules_reach(run, 1);
        return;
    }
    is_new = n->kind == TREE_NONE;
    if (is_new)
        *n = (tree_node_t){.kind = TREE_FILE, .mode = 0666 & ~t->mask};
    else if (n->executable != (flags & OS_FILE_EXECUTABLE))
        rules_reach(run, 2);
    n->executable = flags & OS_FILE_EXECUTABLE;
    n->mode &= 0666;
    if (n->executable)
        n->mode |= is_new ? 0111 & ~t->mask : (n->mode & 0444) >> 2;
    n->timed = false;
    n->len = len;
    n->mark = t->marks;
}

static bool make_places(tree_t *t, int slot)
{
    int parent = tree_parent(slot);
    int place;

    if (parent != TREE_ROOT && !make_places(t, parent))
        return (false);
    place = tree_place(t, slot);
    if (place < 0)
        return (false);
    if (t->nodes[place].kind != TREE_NONE)
        return (tree_kind(t, tree_follow(t, place)) == TREE_FOLDER);
    if (tree_is_locked(t, tree_parent(place)))
        return (false);
    t->nodes[place] = (tree_node_t){.kind = TREE_FOLDER};
    return (true);
}

static bool is_known(const tree_t *t, int slot)
{
    for (int s = slot; s != TREE_ROOT; s = tree_parent(s)) {
        if (tree_follow(t, tree_place(t, s)) == TREE_UNKNOWN)
            return (false);
    }
    return (true);
}

// Through a link, a new folder can have its child below the last level of the
// model. The model does not know that child, so it leaves out such a make.
static void do_make(tree_t *t, int slot)
{
    char path[TREE_PATH];
    tree_node_t kept[TREE_SLOTS];
    int place = tree_place(t, slot);
    bool good;

    if (!is_known(t, slot))
        return;
    if (place >= 0 && t->nodes[place].kind != TREE_NONE)
        rules_reach(t->run, tree_kind(t, tree_follow(t, place)) == TREE_FOLDER
            ? 3 : 4);
    memcpy(kept, t->nodes, sizeof(kept));
    good = make_places(t, slot);
    if (!is_known(t, slot)) {
        memcpy(t->nodes, kept, sizeof(kept));
        return;
    }
    tree_path(t, path, slot);
    tree_grant(t, true);
    rules_expect(t->run, "a make of a folder", os_folder_make(path),
        good ? 0 : -1);
    tree_grant(t, false);
}

static bool is_below(int slot, int folder)
{
    for (int s = slot; s != TREE_ROOT; s = tree_parent(s)) {
        if (s == folder)
            return (true);
    }
    return (false);
}

static void do_remove(tree_t *t, int slot)
{
    char path[TREE_PATH];
    int place = tree_place(t, slot);
    int kind = place >= 0 ? t->nodes[place].kind : TREE_NONE;
    int want = kind == TREE_NONE ? 1 : 0;

    if (place == TREE_UNKNOWN)
        return;
    if (!want && tree_is_locked(t, tree_parent(place)))
        want = -1;
    if (kind == TREE_LINK)
        rules_reach(t->run, 5);
    if (kind == TREE_FOLDER)
        rules_reach(t->run, 6);
    if (want == 1)
        rules_reach(t->run, 7);
    tree_path(t, path, slot);
    rules_expect(t->run, "a remove", os_path_remove(path), want);
    for (int s = 0; !want && s < (int)TREE_SLOTS; s++) {
        if (is_below(s, place))
            t->nodes[s] = (tree_node_t){};
    }
}

static void move_nodes(tree_t *t, int from, int to)
{
    tree_node_t kept = t->nodes[from];

    t->nodes[from] = (tree_node_t){};
    t->nodes[to] = kept;
    for (int i = 0; i < (int)TREE_NAMES; i++) {
        if (tree_child(from, i) >= 0 && tree_child(to, i) >= 0)
            move_nodes(t, tree_child(from, i), tree_child(to, i));
    }
}

// The model leaves out a move of a folder onto a file, and of a file onto a
// folder: each system has its own result. It also leaves out a move that takes
// an entry past the last level.
// Windows refuses a move onto a link to a folder, as onto a folder.
static bool is_folder_link(const tree_node_t *n)
{
#ifdef _WIN32
    return (n->kind == TREE_LINK && n->to_folder);
#else
    (void)n;
    return (false);
#endif
}

// Each entry below the folder must have a place below the new name.
static bool is_in_depth(const tree_t *t, int from, int to)
{
    int child;

    for (int i = 0; tree_child(from, 0) >= 0 && i < (int)TREE_NAMES; i++) {
        child = tree_child(from, i);
        if (t->nodes[child].kind != TREE_NONE && (tree_child(to, i) < 0
            || !is_in_depth(t, child, tree_child(to, i))))
            return (false);
    }
    return (true);
}

static bool is_plain_move(const tree_t *t, int from, int to)
{
    const tree_node_t *a = from >= 0 ? &t->nodes[from] : nullptr;
    const tree_node_t *b = to >= 0 ? &t->nodes[to] : nullptr;

    if (from == TREE_UNKNOWN || to == TREE_UNKNOWN || (a && from == to))
        return (false);
    if (!a || !b || a->kind == TREE_NONE)
        return (true);
    if (is_folder_link(b))
        return (false);
    if (a->kind == TREE_FOLDER && (b->kind != TREE_NONE || a->read_only
        || is_below(to, from)))
        return (false);
    if (a->kind == TREE_FOLDER && !is_in_depth(t, from, to))
        return (false);
    return (a->kind == TREE_FOLDER || (b->kind != TREE_FOLDER
        && !b->read_only));
}

static void do_move(tree_t *t, int slot, int other)
{
    char from[TREE_PATH];
    char to[TREE_PATH];
    int a = tree_place(t, slot);
    int b = tree_place(t, other);
    uint32_t flags = (uint32_t)rules_below(t->run, 2);
    bool good = a >= 0 && b >= 0 && t->nodes[a].kind != TREE_NONE
        && !tree_is_locked(t, tree_parent(a))
        && !tree_is_locked(t, tree_parent(b));

    if (!is_plain_move(t, a, b))
        return;
    if (good && t->nodes[a].kind == TREE_FOLDER)
        rules_reach(t->run, 8);
    if (good && t->nodes[b].kind != TREE_NONE)
        rules_reach(t->run, 9);
    tree_path(t, from, slot);
    tree_path(t, to, other);
    if (t->run->cut && good && !t->skipped)
        t->skipped = true;
    else
        rules_expect(t->run, "a move", os_path_move(from, to, flags),
            good ? 0 : -1);
    if (good)
        move_nodes(t, a, b);
}

static void put_target(tree_t *t, char *target, tree_node_t *n)
{
    char whole[TREE_PATH];

    if (n->form == TREE_HANGS)
        snprintf(target, TREE_PATH, "none/%u", ++t->marks);
    else if (n->form == TREE_BESIDE)
        snprintf(target, TREE_PATH, "%s", tree_name(n->target));
    else if (n->form == TREE_ABOVE)
        snprintf(target, TREE_PATH, "../%s", tree_name(n->target));
    else {
        // On Windows, a path from the root can leave out the drive.
        tree_path(t, whole, n->target);
        snprintf(target, TREE_PATH, "%s", whole + (whole[1] == ':'
            && rules_below(t->run, 2) ? 2 : 0));
    }
}

static bool is_to_folder(tree_t *t, int slot, const tree_node_t *n)
{
    tree_node_t kept = t->nodes[slot];
    int to = 0;
    bool to_folder = false;

    t->nodes[slot] = *n;
    t->nodes[slot].to_folder = false;
    to = tree_follow(t, slot);
    if (to == TREE_UNKNOWN) {
        t->nodes[slot].to_folder = true;
        to_folder = tree_follow(t, slot) >= 0;
    }
    t->nodes[slot] = kept;
    return (to_folder);
}

static void do_link(tree_t *t, int slot)
{
    char path[TREE_PATH];
    char target[TREE_PATH];
    int place = tree_place(t, slot);
    tree_node_t n = {.kind = TREE_LINK, .form = (int)rules_below(t->run, 4)};
    bool good = place >= 0 && t->nodes[place].kind == TREE_NONE
        && !tree_is_locked(t, tree_parent(place));

    n.target = (int)rules_below(t->run, n.form == TREE_WHOLE ? TREE_SLOTS
        : TREE_NAMES);
    if (place == TREE_UNKNOWN || (place >= 0 && place != slot)
        || (n.form == TREE_WHOLE && t->deep)
        || (n.form == TREE_ABOVE && tree_parent(slot) == TREE_ROOT))
        return;
    put_target(t, target, &n);
    if (place >= 0)
        n.to_folder = is_to_folder(t, place, &n);
    tree_path(t, path, slot);
    rules_expect(t->run, "a link", os_link_make(path, target), good ? 0 : -1);
    if (!good)
        return;
    rules_reach(t->run, n.form == TREE_HANGS ? 11 : 10);
    t->nodes[place] = n;
}

static void do_lock(tree_t *t, int slot)
{
    char path[TREE_PATH];
    int place = tree_place(t, slot);
    tree_node_t *n = place >= 0 ? &t->nodes[place] : nullptr;
    unsigned mode = (unsigned)rules_below(t->run, 01000);

    if (!n || t->deep || (n->kind != TREE_FILE && n->kind != TREE_FOLDER))
        return;
    n->read_only = rules_below(t->run, 2);
    n->executable = false;
    rules_reach(t->run, n->kind == TREE_FILE ? 12 : 13);
    tree_path(t, path, slot);
    n->mode = (n->read_only ? 0400 : 0600) | (mode & 066);
    tree_lock(path, n->read_only, n->mode, n->kind == TREE_FOLDER);
}

static void do_time(tree_t *t, int slot)
{
    char path[TREE_PATH];
    int place = tree_place(t, slot);
    tree_node_t *n = place >= 0 ? &t->nodes[place] : nullptr;

    if (!n || t->deep || n->kind != TREE_FILE || n->read_only)
        return;
    n->timed = true;
    n->seconds = (int64_t)rules_below(t->run, 4'000'000'000) - 2'000'000'000;
    n->nanos = (uint32_t)rules_below(t->run, 10'000'000) * 100;
    rules_reach(t->run, n->seconds < 0 ? 14 : 15);
    tree_path(t, path, slot);
    tree_set_time(path, n->seconds, n->nanos);
}

// 1 step in 3 makes a folder until the tree has some, so that the names of the
// lower levels have a parent.
void tree_step(tree_t *t, uint64_t step)
{
    rules_run_t *run = t->run;
    uint64_t op = step < 4 ? 3 : rules_below(run, 16);
    int slot = (int)rules_below(run, rules_below(run, 3) ? 12 : TREE_SLOTS);
    int other = (int)rules_below(run, rules_below(run, 3) ? 12 : TREE_SLOTS);

    if (op < 4)
        do_make(t, slot);
    else if (op < 8)
        do_write(t, slot, step % 16 == 15);
    else if (op < 9)
        do_remove(t, slot);
    else if (op < 11)
        do_move(t, slot, other);
    else if (op < 13)
        do_link(t, slot);
    else if (op < 14)
        do_lock(t, slot);
    else
        do_time(t, slot);
    tree_check(t, slot);
    tree_check(t, other);
    tree_check(t, (int)rules_below(run, TREE_SLOTS));
}
