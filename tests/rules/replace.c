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
#ifdef _WIN32
constexpr bool GAPS = true;
#else
constexpr bool GAPS = false;
#endif

// Each version of the file holds its number and 1, len times. So a read that
// mixes 2 versions shows. The count of the steps goes up before each move and
// after it, so an odd count tells that a move runs.
typedef struct {
    const char *folder;
    atomic_bool stop;
    atomic_uint steps;
    atomic_uint reads;
    atomic_uint broken;
} replace_t;

static bool is_whole(const char *bytes, size_t len)
{
    return (len && !memcmp(bytes, bytes + 1, len - 1));
}

// A read gives the version of the last move before it, or of a move that runs
// at its time. On Windows, a read can fail while a move runs.
static bool is_right(const char *bytes, size_t len, unsigned before,
    unsigned after)
{
    unsigned version = 0;

    if (!bytes)
        return (GAPS && (before != after || before % 2));
    if (!is_whole(bytes, len))
        return (false);
    version = (unsigned)bytes[0] - 1;
    return (version >= before / 2 && version <= (after + 1) / 2);
}

static void read_versions(void *arg)
{
    replace_t *r = arg;
    os_folder_t *f = os_folder_open(r->folder);
    const char *bytes;
    unsigned before;
    size_t len = 0;

    while (f && !atomic_load(&r->stop)) {
        before = atomic_load(&r->steps);
        bytes = os_folder_read_file(f, "file", &len);
        atomic_fetch_add(&r->reads, 1);
        if (!is_right(bytes, len, before, atomic_load(&r->steps)))
            atomic_fetch_add(&r->broken, 1);
    }
    os_folder_close(f);
}

static bool put_version(rules_run_t *run, const char *path, unsigned version,
    char *room)
{
    size_t len = LEN_MOST / 2 + rules_below(run, LEN_MOST / 2);

    memset(room, 1 + (int)version, len);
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
    os_folder_t *f = os_folder_open(run->folder);
    const char *bytes;
    size_t len = 0;

    rules_expect(run, "an open of the folder", f != nullptr, 1);
    rules_join(from, run->folder, "next");
    rules_join(to, run->folder, "file");
    for (unsigned i = 1; f && i < VERSIONS && !run->broken; i++) {
        rules_expect(run, "a write of a version",
            put_version(run, from, i, room), 1);
        atomic_fetch_add(&r->steps, 1);
        rules_expect(run, "a move onto a file that is read",
            os_path_move(from, to, 0), 0);
        atomic_fetch_add(&r->steps, 1);
        bytes = os_folder_read_file(f, "file", &len);
        rules_expect(run, "the version after a move", bytes ? bytes[0] : 0,
            1 + (int64_t)i);
        wait_reads(r, i);
    }
    os_folder_close(f);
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
    rules_expect(run, "the reads while the versions change",
        atomic_load(&r.reads) >= VERSIONS - 1, 1);
    rules_expect(run, "the reads that give no version of their time",
        atomic_load(&r.broken), 0);
    free(room);
}
