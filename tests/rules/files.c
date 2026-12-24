/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t SLOTS = 4;
constexpr uint64_t STEPS = 40;
constexpr uint64_t BYTES_MOST = 300;
constexpr int KIND_NONE = 0;
constexpr int KIND_FILE = 1;
constexpr int KIND_FOLDER = 3;
constexpr size_t FORCED = 7;
#ifdef _WIN32
constexpr bool WINDOWS = true;
#else
constexpr bool WINDOWS = false;
#endif

static const uint8_t FORCED_STEPS[FORCED][3] = {
    {0, 0, 0}, {5, 0, 1}, {3, 0, 1}, {0, 2, 2}, {5, 2, 3}, {0, 3, 3}, {3, 3, 1},
};

typedef struct {
    char path[RULES_PATH];
    char name[8];
    char *bytes;
    size_t len;
    int kind;
    int group;
    bool lost_link;
} slot_t;

typedef struct {
    rules_run_t *run;
    slot_t slots[SLOTS];
    int groups;
} model_t;

static void clear(slot_t *s)
{
    free(s->bytes);
    s->bytes = nullptr;
    s->len = 0;
    s->kind = KIND_NONE;
    s->group = 0;
    s->lost_link = false;
}

static bool is_shared(const model_t *m, size_t i)
{
    for (size_t j = 0; j < SLOTS; j++) {
        if (j != i && m->slots[i].group
            && m->slots[j].group == m->slots[i].group)
            return (true);
    }
    return (false);
}

// Marks each other name of the file of a slot, before the slot loses it.
static void lose_link(model_t *m, size_t i)
{
    for (size_t j = 0; j < SLOTS; j++) {
        if (j != i && m->slots[i].group
            && m->slots[j].group == m->slots[i].group)
            m->slots[j].lost_link = true;
    }
}

static void do_write(model_t *m, size_t i)
{
    slot_t *s = &m->slots[i];
    bool lost_link = s->lost_link;
    size_t len = rules_below(m->run, BYTES_MOST);
    char *bytes = malloc(len + 1);

    if (!bytes || s->kind == KIND_FOLDER) {
        free(bytes);
        return;
    }
    if (is_shared(m, i)) {
        rules_reach(m->run, 0);
        rules_expect(m->run, "a remove of a linked name",
            os_path_remove(s->path), 0);
        lose_link(m, i);
        lost_link = false;
    }
    rules_fill(m->run, bytes, len);
    rules_expect(m->run, "a write", os_file_write(s->path, bytes, len, 0), 0);
    clear(s);
    s->bytes = bytes;
    s->len = len;
    s->kind = KIND_FILE;
    s->group = ++m->groups;
    s->lost_link = lost_link;
}

static void do_read(model_t *m, size_t i)
{
    slot_t *s = &m->slots[i];
    os_folder_t *f = os_folder_open(m->run->folder);
    size_t len = 0;
    char *bytes = f ? os_folder_read_file(f, s->name, &len) : nullptr;
    bool same = bytes && len == s->len && !bytes[len]
        && !memcmp(bytes, s->bytes, len);

    if (s->kind == KIND_FILE)
        rules_reach(m->run, 1);
    if (s->kind != KIND_FOLDER)
        rules_expect(m->run, "the bytes read back", s->kind == KIND_FILE
            ? same : bytes != nullptr, s->kind == KIND_FILE);
    os_folder_close(f);
}

static void do_info(model_t *m, size_t i)
{
    slot_t *s = &m->slots[i];
    os_file_info_t info = {};
    int status = os_get_file_info(s->path, &info);

    if (s->kind == KIND_FOLDER)
        return;
    if (s->kind == KIND_NONE)
        rules_reach(m->run, 7);
    rules_expect(m->run, "the info", status, s->kind == KIND_FILE ? 0 : 1);
    if (s->kind == KIND_FILE)
        rules_expect(m->run, "the size of the info", (int64_t)info.size,
            (int64_t)s->len);
}

// Windows can refuse a move onto a file that lost a link, for more than 1
// minute. Then both files stay, and the move works after a remove of `to`.
// The run counts these refusals, and too many of them break the rule.
static int move(rules_run_t *run, const slot_t *a, const slot_t *b)
{
    bool can_refuse = WINDOWS && a->kind == KIND_FILE && b->lost_link;
    int got = os_path_move(a->path, b->path, 0);

    run->can_refuse += can_refuse;
    if (!can_refuse || got != -1)
        return (got);
    run->refused++;
    if (os_path_entry(a->path) != KIND_FILE
        || os_path_entry(b->path) != KIND_FILE || os_path_remove(b->path))
        return (-2);
    return (os_path_move(a->path, b->path, 0));
}

static void do_move(model_t *m, size_t i, size_t j)
{
    slot_t *a = &m->slots[i];
    slot_t *b = &m->slots[j];
    bool lost_link;

    if (i == j || a->kind == KIND_FOLDER || b->kind == KIND_FOLDER)
        return;
    rules_expect(m->run, "a move", move(m->run, a, b),
        a->kind == KIND_FILE ? 0 : -1);
    if (a->kind != KIND_FILE)
        return;
    if (b->kind == KIND_FILE)
        rules_reach(m->run, a->group == b->group ? 3 : 2);
    lose_link(m, a->group == b->group ? i : j);
    lost_link = a->lost_link || a->group == b->group;
    clear(b);
    *b = (slot_t){.bytes = a->bytes, .len = a->len, .kind = a->kind,
        .group = a->group, .lost_link = lost_link};
    snprintf(b->name, sizeof(b->name), "n%zu", j);
    rules_join(b->path, m->run->folder, b->name);
    if (m->run->cut) {
        a->bytes = malloc(b->len + 1);
        if (a->bytes)
            memcpy(a->bytes, b->bytes, b->len);
        return;
    }
    a->bytes = nullptr;
    clear(a);
}

static void do_remove(model_t *m, size_t i)
{
    slot_t *s = &m->slots[i];

    if (s->kind == KIND_NONE)
        rules_reach(m->run, 4);
    rules_expect(m->run, "a remove", os_path_remove(s->path),
        s->kind == KIND_NONE ? 1 : 0);
    lose_link(m, i);
    clear(s);
}

static void do_link(model_t *m, size_t i, size_t j)
{
    slot_t *a = &m->slots[i];
    slot_t *b = &m->slots[j];
    bool good = i != j && a->kind == KIND_FILE && b->kind == KIND_NONE;
    char *bytes = good ? malloc(a->len + 1) : nullptr;

    if (good && !bytes)
        return;
    rules_expect(m->run, "a hard link", os_file_link(a->path, b->path),
        good ? 0 : -1);
    if (!good)
        return;
    rules_reach(m->run, 5);
    memcpy(bytes, a->bytes, a->len);
    b->bytes = bytes;
    b->len = a->len;
    b->kind = KIND_FILE;
    b->group = a->group;
    b->lost_link = a->lost_link;
}

static void do_make(model_t *m, size_t i)
{
    slot_t *s = &m->slots[i];

    if (s->kind == KIND_FILE)
        return;
    rules_reach(m->run, 6);
    rules_expect(m->run, "a folder make", os_folder_make(s->path), 0);
    s->kind = KIND_FOLDER;
}

static void check_all(model_t *m)
{
    os_folder_t *f = os_folder_open(m->run->folder);
    bool is_folder = false;
    const char *entry = f ? os_folder_read_entry(f, &is_folder) : nullptr;
    int64_t count = f ? 0 : -1;
    int64_t want = 0;

    for (size_t i = 0; i < SLOTS; i++) {
        want += m->slots[i].kind != KIND_NONE;
        rules_expect(m->run, "the entry", os_path_entry(m->slots[i].path),
            m->slots[i].kind);
    }
    while (entry) {
        count++;
        entry = os_folder_read_entry(f, &is_folder);
    }
    os_folder_close(f);
    rules_expect(m->run, "the entries listed", count, want);
}

static void step(model_t *m, uint64_t k)
{
    uint64_t op = rules_below(m->run, 7);
    size_t i = rules_below(m->run, SLOTS);
    size_t j = rules_below(m->run, SLOTS);

    if (k < FORCED) {
        op = FORCED_STEPS[k][0];
        i = FORCED_STEPS[k][1];
        j = FORCED_STEPS[k][2];
    }

    rules_mix(m->run, (int64_t)(op * 16 + i * 4 + j));
    if (op == 0)
        do_write(m, i);
    else if (op == 1)
        do_read(m, i);
    else if (op == 2)
        do_info(m, i);
    else if (op == 3)
        do_move(m, i, j);
    else if (op == 4)
        do_remove(m, i);
    else if (op == 5)
        do_link(m, i, j);
    else
        do_make(m, i);
    check_all(m);
}

void rules_check_files(rules_run_t *run)
{
    model_t m = {.run = run};

    for (size_t i = 0; i < SLOTS; i++) {
        snprintf(m.slots[i].name, sizeof(m.slots[i].name), "n%zu", i);
        rules_join(m.slots[i].path, run->folder, m.slots[i].name);
    }
    for (uint64_t k = 0; k < STEPS && !run->broken; k++)
        step(&m, k);
    for (size_t i = 0; i < SLOTS; i++) {
        if (m.slots[i].kind != KIND_NONE)
            rules_expect(run, "a remove at the end",
                os_path_remove(m.slots[i].path), 0);
        clear(&m.slots[i]);
    }
    if (!run->broken)
        rules_check_links(run);
}
