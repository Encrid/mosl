/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t READERS = 3;
constexpr unsigned VERSIONS = 40;
constexpr size_t LEN_MOST = 1 << 18;

// Each version of the file holds 1 byte, len times. So a read that mixes 2
// versions shows.
typedef struct {
    const char *folder;
    atomic_bool stop;
    atomic_uint reads;
    atomic_uint broken;
} replace_t;

static bool is_whole(const char *bytes, size_t len)
{
    return (len && !memcmp(bytes, bytes + 1, len - 1));
}

static void read_versions(void *arg)
{
    replace_t *r = arg;
    os_folder_t *f = os_folder_open(r->folder);
    const char *bytes;
    size_t len;

    while (f && !atomic_load(&r->stop)) {
        bytes = os_folder_read_file(f, "file", &len);
        atomic_fetch_add(&r->reads, 1);
        if (!bytes || !is_whole(bytes, len))
            atomic_fetch_add(&r->broken, 1);
    }
    os_folder_close(f);
}

static bool put_version(rules_run_t *run, const char *path, unsigned version,
    char *room)
{
    size_t len = LEN_MOST / 2 + rules_below(run, LEN_MOST / 2);

    memset(room, 'a' + (int)(version % 26), len);
    if (run->cut)
        room[len / 2] = '-';
    rules_took(run, len);
    return (!os_file_write(path, room, len, 0));
}

static void wait_reads(replace_t *r, unsigned count)
{
    uint64_t end = os_get_now() + 10 * OS_SECOND;

    while (atomic_load(&r->reads) < count && os_get_now() < end)
        continue;
}

static void move_versions(rules_run_t *run, replace_t *r, char *room)
{
    char from[RULES_PATH];
    char to[RULES_PATH];

    rules_join(from, run->folder, "next");
    rules_join(to, run->folder, "file");
    for (unsigned i = 1; i < VERSIONS && !run->broken; i++) {
        rules_expect(run, "a write of a version",
            put_version(run, from, i, room), 1);
        rules_expect(run, "a move onto a file that is read",
            os_path_move(from, to, 0), 0);
        wait_reads(r, i);
    }
}

void rules_check_replace(rules_run_t *run)
{
    replace_t r = {.folder = run->folder};
    os_thread_t *threads[READERS] = {};
    char *room = malloc(LEN_MOST);
    char path[RULES_PATH];

    rules_join(path, run->folder, "file");
    if (!room || !put_version(run, path, 0, room)) {
        rules_expect(run, "a write of the first version", 0, 1);
        free(room);
        return;
    }
    for (size_t i = 0; i < READERS; i++) {
        threads[i] = os_thread_start(read_versions, &r, RULES_STACK);
        rules_expect(run, "a start of a reader", threads[i] != nullptr, 1);
    }
    move_versions(run, &r, room);
    atomic_store(&r.stop, true);
    for (size_t i = 0; i < READERS; i++) {
        if (threads[i])
            os_thread_join(threads[i]);
    }
    rules_expect(run, "the reads that mix 2 versions or fail",
        atomic_load(&r.broken), 0);
    free(room);
}
