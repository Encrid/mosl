/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <string.h>

#include "rules.h"

constexpr uint64_t ENTRIES_MOST = 64;
constexpr unsigned CALLS_MOST = 32;
static const char *const CALLS[] = {"malloc", "calloc", "CreateFileW",
    "FindFirstFileExW", "GetFileInformationByHandle", "GetFileAttributesW",
    "ReadFile", "fstatat", "fstat", "read", "fdopendir"};

static void get_size(const char *folder)
{
    os_folder_t *f = os_folder_open(folder);
    uint64_t size = 0;

    if (f)
        (void)os_folder_entry_size(f, "t", &size);
    os_folder_close(f);
}

static void read_file(const char *folder)
{
    os_folder_t *f = os_folder_open(folder);
    size_t len = 0;

    if (f)
        (void)os_folder_read_file(f, "t", &len);
    os_folder_close(f);
}

static void get_info(const char *folder)
{
    char path[RULES_PATH];
    os_file_info_t info = {};

    rules_join(path, folder, "t");
    (void)os_get_file_info(path, &info);
}

static void get_entry(const char *folder)
{
    char path[RULES_PATH];

    rules_join(path, folder, "t");
    (void)os_path_entry(path);
}

static void (*const OPS[])(const char *folder) = {get_size, read_file,
    get_info, get_entry};

static void visit_each(const char *folder)
{
    os_folder_t *f = os_folder_open(folder);
    const char *name = f ? os_folder_read_entry(f, &(bool){}) : nullptr;
    char path[RULES_PATH];

    while (name) {
        rules_join(path, folder, name);
        (void)os_path_entry(path);
        name = os_folder_read_entry(f, &(bool){});
    }
    os_folder_close(f);
}

static int64_t count_calls(rules_run_t *run, size_t op, const char *folder,
    const char *call)
{
    unsigned at = 0;
    bool refused;

    do {
        at++;
        rules_refuse(call, at);
        if (run->cut)
            visit_each(folder);
        OPS[op](folder);
        refused = rules_is_refused();
    } while (refused && at < CALLS_MOST);
    rules_plan("");
    return (refused ? -1 : (int64_t)at - 1);
}

static void check_op(rules_run_t *run, size_t op, const char *alone,
    const char *crowd)
{
    size_t calls = sizeof(CALLS) / sizeof(CALLS[0]);
    int64_t counted = 0;
    int64_t count;

    for (size_t i = 0; i < calls; i++) {
        count = count_calls(run, op, alone, CALLS[i]);
        counted += count > 0 ? count : 0;
        rules_expect(run, "a count of calls below the cap", count >= 0, 1);
        rules_expect(run, CALLS[i], count_calls(run, op, crowd, CALLS[i]),
            count);
    }
    rules_expect(run, "a lookup that makes a counted call", counted > 0, 1);
}

static bool fill_folder(rules_run_t *run, const char *folder, uint64_t count)
{
    char path[RULES_PATH];
    char name[32];
    bool made = !os_folder_make(folder);

    for (uint64_t i = 0; made && i < count; i++) {
        snprintf(name, sizeof(name), "e%u", (unsigned)rules_next(run));
        rules_join(path, folder, name);
        made = !os_file_write(path, "e", 1, 0);
    }
    rules_join(path, folder, "t");
    return (made && !os_file_write(path, "target", 6, 0));
}

void rules_check_scale(rules_run_t *run)
{
    char alone[RULES_PATH];
    char crowd[RULES_PATH];
    uint64_t count = 1 + rules_below(run, ENTRIES_MOST);

    rules_join(alone, run->folder, "alone");
    rules_join(crowd, run->folder, "crowd");
    if (!fill_folder(run, alone, 0) || !fill_folder(run, crowd, count)) {
        rules_expect(run, "the folders of the entries", -1, 0);
        return;
    }
    rules_took(run, count);
    for (size_t op = 0; op < sizeof(OPS) / sizeof(OPS[0]); op++)
        check_op(run, op, alone, crowd);
}
