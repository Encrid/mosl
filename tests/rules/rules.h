/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/

#ifndef RULES_H
    #define RULES_H

    #include <stdint.h>

    #include "os.h"

constexpr size_t RULES_PATH = 1024;
constexpr size_t RULES_NAME = 512;
constexpr unsigned RULES_TOLD = 16;
constexpr size_t RULES_STACK = 1 << 16;
constexpr unsigned RULES_REACH = 16;
constexpr size_t RULES_SEEDS = 64;

typedef struct {
    const char *rule;
    const char *folder;
    uint64_t seed;
    uint64_t state;
    uint64_t digest;
    uint64_t inputs;
    unsigned broken;
    unsigned cut;
    unsigned hits;
    unsigned can_refuse;
    unsigned refused;
} rules_run_t;

typedef struct {
    const char *rule;
    const char *name;
    void (*check)(rules_run_t *run);
    bool digest;
    unsigned cuts;
    const char *reach[RULES_REACH];
} rules_rule_t;

typedef struct {
    os_mutex_t *mutex;
    uint64_t count;
    uint64_t rounds;
    uint64_t reads;
    bool back;
    bool cut;
} rules_shared_t;

typedef struct {
    rules_shared_t *shared;
    os_event_t *told;
    uint64_t id;
} rules_slot_t;

typedef struct {
    char name[RULES_NAME];
    char path[RULES_PATH];
    char *bytes;
    size_t len;
} rules_file_t;

constexpr os_address_t RULES_LOOPBACK = {.ip = {127, 0, 0, 1}};

uint64_t rules_start(uint64_t seed);

uint64_t rules_turn(const rules_run_t *run);

uint64_t rules_next(rules_run_t *run);

uint64_t rules_below(rules_run_t *run, uint64_t bound);

void rules_reach(rules_run_t *run, unsigned kind);

void rules_mix(rules_run_t *run, int64_t value);

void rules_took(rules_run_t *run, uint64_t value);

bool rules_expect(rules_run_t *run, const char *what, int64_t got,
    int64_t want);

void rules_join(char *path, const char *folder, const char *name);

void rules_fill(rules_run_t *run, char *bytes, size_t len);

void rules_put(const char *name, const char *value);

bool rules_copy(const char *from, const char *to);

void rules_refuse(const char *call, unsigned at);

void rules_plan(const char *calls);

void rules_ring(bool on);

void rules_end_early(const char *windows, const char *posix);

bool rules_is_refused(void);

void rules_check_names(rules_run_t *run);

void rules_check_wrap(rules_run_t *run);

void rules_check_flags(rules_run_t *run);

void rules_check_sizes(rules_run_t *run);

void rules_check_clock(rules_run_t *run);

void rules_check_waits(rules_run_t *run);

void rules_check_order(rules_run_t *run);

void rules_check_scale(rules_run_t *run);

void rules_check_streams(rules_run_t *run);

void rules_check_environment(rules_run_t *run);
void rules_check_datagrams(rules_run_t *run);

void rules_check_connections(rules_run_t *run);
void rules_check_process(rules_run_t *run);

int rules_child(int argc, char **argv);

int rules_start_other(char *self);
void rules_check_memory(rules_run_t *run);

void rules_check_files(rules_run_t *run);

void rules_check_links(rules_run_t *run);

void rules_check_lock(rules_run_t *run);

void rules_check_refusals(rules_run_t *run);

void rules_check_watch(rules_run_t *run);

void rules_check_children(rules_run_t *run);

int rules_script(int argc, char **argv);

void rules_check_tree(rules_run_t *run);

void rules_check_search(rules_run_t *run);

void rules_check_system(rules_run_t *run);

void rules_check_output(rules_run_t *run);

void rules_check_forms(rules_run_t *run);

void rules_check_libraries(rules_run_t *run);

void rules_check_stacks(rules_run_t *run);

void rules_check_replace(rules_run_t *run);

void rules_check_holders(rules_run_t *run);

void rules_check_rooms(rules_run_t *run);

void rules_check_edges(rules_run_t *run);

void rules_check_starts(rules_run_t *run);

void rules_check_signals(rules_run_t *run);

int rules_out(int argc, char **argv);

int rules_signalled(int argc, char **argv);

int rules_holder(int argc, char **argv);

int rules_deep(int argc, char **argv);

int rules_said(int argc, char **argv);

int rules_shown(int argc, char **argv);

int rules_stall(int argc, char **argv);

int rules_brief(int argc, char **argv);

int rules_signs(int argc, char **argv);

int rules_late(int argc, char **argv);

void rules_check_signs(rules_run_t *run, const char *self);

#endif
