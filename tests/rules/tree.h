/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/

#ifndef TREE_H
    #define TREE_H

    #include "rules.h"

constexpr size_t TREE_NAMES = 3;
constexpr size_t TREE_SLOTS = 39;
constexpr size_t TREE_PATH = 8192;
constexpr int TREE_ROOT = -1;
constexpr int TREE_NOTHING = -2;
constexpr int TREE_UNKNOWN = -3;
constexpr int TREE_NONE = 0;
constexpr int TREE_FILE = 1;
constexpr int TREE_FOLDER = 3;
constexpr int TREE_LINK = 4;
constexpr int TREE_BESIDE = 0;
constexpr int TREE_ABOVE = 1;
constexpr int TREE_WHOLE = 2;
constexpr int TREE_HANGS = 3;

// A slot is a place of the tree: 3 names, 9 names in those, and 27 names in
// those. The target of a link is a name beside the link, a name beside the
// folder of the link, the whole path of a slot, or a name that nothing has.
typedef struct {
    int kind;
    size_t len;
    unsigned mark;
    bool executable;
    bool read_only;
    unsigned mode;
    bool timed;
    int64_t seconds;
    uint32_t nanos;
    int form;
    int target;
    bool to_folder;
} tree_node_t;

typedef struct {
    rules_run_t *run;
    char base[TREE_PATH];
    bool deep;
    unsigned marks;
    unsigned mask;
    bool skipped;
    tree_node_t nodes[TREE_SLOTS];
} tree_t;

void tree_path(const tree_t *t, char *path, int slot);

const char *tree_name(int slot);

int tree_parent(int slot);

int tree_child(int folder, int name);

int tree_kind(const tree_t *t, int slot);

bool tree_is_locked(const tree_t *t, int folder);

// A read-only file takes no write, except from root on Linux and macOS.
bool tree_is_fixed(const tree_t *t, int file);

int tree_place(const tree_t *t, int slot);

int tree_follow(const tree_t *t, int slot);

void tree_fill(char *bytes, size_t len, unsigned mark);

void tree_check(tree_t *t, int slot);

void tree_grant(const tree_t *t, bool all);

void tree_step(tree_t *t, uint64_t step);

void tree_check_edges(tree_t *t);

void tree_check_names(const tree_t *t);

void tree_check_null(const tree_t *t);

void tree_check_here(const tree_t *t);

// Draws the umask of a run from its seed, or puts the old one back. On Linux, 1
// seed in 4 also gives the base an access list for its new files. The system
// then uses that list, and not the umask, so the model takes the mask that a new
// file of the base shows. A tree past the path limit has no claim on the modes.
void tree_mask(tree_t *t, bool on);

void tree_lock(const char *path, bool locked, unsigned mode, bool folder);

void tree_set_time(const char *path, int64_t seconds, uint32_t nanos);

#endif
