/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t NAME_MOST = 255;
constexpr size_t BYTES_MOST = 600;
constexpr int64_t KEPT = 77;
constexpr uint64_t PAST_EACH = 4;
constexpr char ENDS[] = "abcdefghijklmnopqrstuvwxyz0123456789-_";
constexpr char INNER[] = "abcdefghijklmnopqrstuvwxyz0123456789-_ .";
static const char *const PIECES[] = {"a", "q", "7", "-", "_", "\xC3\xA9",
    "\xC3\x9F", "\xD0\xB6", "\xE4\xB8\xAD", "\xF0\x9F\x98\x80"};

static void make_plain(rules_run_t *run, char *name, bool past)
{
    size_t len = rules_below(run, 4) ? 1 + rules_below(run, 400)
        : NAME_MOST + rules_below(run, 2);

    if (past)
        len = NAME_MOST + 1 + rules_below(run, 4);
    if (rules_turn(run) % PAST_EACH == 2)
        len = NAME_MOST;

    for (size_t i = 0; i < len; i++) {
        if (i == 0 || i == len - 1)
            name[i] = ENDS[rules_below(run, sizeof(ENDS) - 1)];
        else
            name[i] = INNER[rules_below(run, sizeof(INNER) - 1)];
    }
    name[len] = '\0';
}

static void make_wide(rules_run_t *run, char *name)
{
    size_t count = 1 + rules_below(run, 60);
    size_t pieces = sizeof(PIECES) / sizeof(PIECES[0]);

    name[0] = '\0';
    for (size_t i = 0; i < count; i++)
        strcat(name, PIECES[rules_below(run, pieces)]);
}

static void reach_name(rules_run_t *run, const char *name)
{
    size_t len = strlen(name);
    bool wide = false;

    for (size_t i = 0; i < len; i++)
        wide = wide || (unsigned char)name[i] >= 0x80;
    if (len == NAME_MOST)
        rules_reach(run, 0);
    if (len > NAME_MOST)
        rules_reach(run, 1);
    if (wide)
        rules_reach(run, 2);
}

static int64_t count_entries(const char *folder, const char *name)
{
    os_folder_t *f = os_folder_open(folder);
    const char *entry = f ? os_folder_read_entry(f, &(bool){}) : nullptr;
    int64_t count = f ? 0 : -1;

    while (entry) {
        count += name && !strcmp(entry, name) ? 1 : 100;
        entry = os_folder_read_entry(f, &(bool){});
    }
    os_folder_close(f);
    return (count);
}

static int64_t get_size(const char *folder, const char *name, uint64_t *size)
{
    os_folder_t *f = os_folder_open(folder);
    int status = f ? os_folder_entry_size(f, name, size) : -2;

    os_folder_close(f);
    return (status);
}

static int64_t is_read_back(const rules_file_t *file, const char *folder)
{
    os_folder_t *f = os_folder_open(folder);
    size_t len = 0;
    char *bytes = f ? os_folder_read_file(f, file->name, &len) : nullptr;
    bool same = bytes && len == file->len && !bytes[len]
        && !memcmp(bytes, file->bytes, len);

    os_folder_close(f);
    return (same);
}

static void check_refused(rules_run_t *run, const rules_file_t *file)
{
    char cut[RULES_PATH];
    size_t keep = strlen(run->folder) + 1 + NAME_MOST;
    os_file_info_t info = {.size = KEPT};
    uint64_t size = KEPT;

    snprintf(cut, sizeof(cut), "%.*s", (int)(run->cut ? keep
        : strlen(file->path)), file->path);
    rules_expect(run, "a write of a long name",
        os_file_write(cut, file->bytes, file->len, 0), -1);
    rules_expect(run, "the entry", os_path_entry(file->path), -1);
    rules_expect(run, "the info", os_get_file_info(file->path, &info), -1);
    rules_expect(run, "the size the info keeps", (int64_t)info.size, KEPT);
    rules_expect(run, "the size", get_size(run->folder, file->name, &size),
        -1);
    rules_expect(run, "the size the call keeps", (int64_t)size, KEPT);
    rules_expect(run, "the entries left", count_entries(run->folder,
        nullptr), 0);
    rules_expect(run, "a remove", os_path_remove(file->path), -1);
}

static void check_whole(rules_run_t *run, const rules_file_t *file)
{
    char *whole = os_path_whole(file->path);

    rules_expect(run, "the entry of the whole path",
        whole ? os_path_entry(whole) : -2, 1);
    free(whole);
}

static void check_kept(rules_run_t *run, const rules_file_t *file)
{
    os_file_info_t info = {};
    uint64_t size = KEPT;

    rules_expect(run, "a write", os_file_write(file->path, file->bytes,
        file->len, 0), 0);
    rules_expect(run, "the entry", os_path_entry(file->path), 1);
    rules_expect(run, "the info", os_get_file_info(file->path, &info), 0);
    rules_expect(run, "the size of the info", (int64_t)info.size,
        (int64_t)file->len);
    rules_expect(run, "the flags of the info", info.flags, 0);
    rules_expect(run, "the size", get_size(run->folder, file->name, &size),
        0);
    rules_expect(run, "the size given", (int64_t)size, (int64_t)file->len);
    rules_expect(run, "the bytes read back", is_read_back(file,
        run->folder), 1);
    rules_expect(run, "the entries listed", count_entries(run->folder,
        file->name), 1);
    check_whole(run, file);
}

static void check_gone(rules_run_t *run, const rules_file_t *file)
{
    rules_expect(run, "a remove", os_path_remove(file->path), 0);
    rules_expect(run, "the entry after a remove", os_path_entry(file->path),
        0);
    rules_expect(run, "the entries left", count_entries(run->folder,
        nullptr), 0);
    rules_expect(run, "a second remove", os_path_remove(file->path), 1);
}

void rules_check_names(rules_run_t *run)
{
    rules_file_t file = {.len = rules_below(run, BYTES_MOST)};

    file.bytes = malloc(file.len + 1);
    if (rules_turn(run) % PAST_EACH % 2 == 0 || rules_below(run, 2))
        make_plain(run, file.name, rules_turn(run) % PAST_EACH == 0);
    else
        make_wide(run, file.name);
    rules_join(file.path, run->folder, file.name);
    rules_mix(run, (int64_t)strlen(file.name));
    reach_name(run, file.name);
    if (file.bytes)
        rules_fill(run, file.bytes, file.len);
    if (!file.bytes)
        rules_expect(run, "the memory of the bytes", -1, 0);
    else if (strlen(file.name) > NAME_MOST)
        check_refused(run, &file);
    else {
        check_kept(run, &file);
        check_gone(run, &file);
    }
    free(file.bytes);
}
