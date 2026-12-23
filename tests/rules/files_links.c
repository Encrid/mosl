/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>

#include "rules.h"

constexpr size_t TEXTS = 4;
constexpr size_t DEEP_NAMES = 4;
constexpr size_t DEEP_LEVELS = 22;
constexpr size_t DEEP_PATH = 8192;
constexpr int64_t KEPT_BYTES = 5;
constexpr unsigned CALLS_MOST = 32;

// Each pair is a source and a target in one folder: one text, a case of
// ASCII, a case of Unicode, and NFC to NFD. A volume that ignores case or
// the Unicode form takes each pair as one entry.
static const char *const TEXT_PAIRS[TEXTS][2] = {
    {"s", "s"}, {"s", "S"}, {"\xC3\xA9", "\xC3\x89"}, {"\xC3\xA9", "e\xCC\x81"},
};

// Each name starts with a byte below '/', in a path past the limit of the
// system.
static const char *const DEEP_NAME[DEEP_NAMES] = {
    ".x", "-x", " x", "\xC3\xA9x",
};

#ifdef _WIN32
static const char *const MOVE_CALLS[] = {"malloc", "calloc", "CreateFileW",
    "SetFileInformationByHandle"};
#else
static const char *const MOVE_CALLS[] = {"fstatat", "openat", "fdopendir",
    "readdir", "renameat", "unlinkat"};
#endif

static int64_t count_entries(const char *folder)
{
    os_folder_t *f = os_folder_open(folder);
    bool is_folder = false;
    int64_t count = f ? 0 : -1;

    while (f && os_folder_read_entry(f, &is_folder))
        count++;
    os_folder_close(f);
    return (count);
}

static void make_links(rules_run_t *run, const char *from, const char *keep)
{
    rules_expect(run, "a write of the first link",
        os_file_write(from, "kept.", (size_t)KEPT_BYTES, 0), 0);
    rules_expect(run, "a second link", os_file_link(from, keep), 0);
}

static void expect_kept(rules_run_t *run, const char *what, const char *path)
{
    os_file_info_t info = {};

    rules_expect(run, what, os_get_file_info(path, &info), 0);
    rules_expect(run, "the size of the file that the move keeps",
        (int64_t)info.size, KEPT_BYTES);
}

static void check_texts(rules_run_t *run, const char *folder)
{
    char from[RULES_PATH];
    char to[RULES_PATH];
    char keep[RULES_PATH];

    rules_join(keep, folder, "keep");
    for (size_t i = 0; i < TEXTS && !run->broken; i++) {
        rules_join(from, folder, TEXT_PAIRS[i][0]);
        rules_join(to, folder, TEXT_PAIRS[i][1]);
        rules_reach(run, i < 3 ? 8 + (unsigned)i : 10);
        make_links(run, from, keep);
        rules_expect(run, "a move onto another text of one entry",
            os_path_move(from, to, 0), 0);
        expect_kept(run, "the info of the target text", to);
        expect_kept(run, "the info of the other link", keep);
        rules_expect(run, "the entries after a move onto another text",
            count_entries(folder), 2);
        rules_expect(run, "a remove of the target text", os_path_remove(to), 0);
        rules_expect(run, "a remove of the other link", os_path_remove(keep),
            0);
    }
}

static void check_other_file(rules_run_t *run, const char *folder)
{
    char from[RULES_PATH];
    char to[RULES_PATH];
    char keep[RULES_PATH];

    rules_join(from, folder, "a");
    rules_join(to, folder, "b");
    rules_join(keep, folder, "keep");
    rules_reach(run, 13);
    make_links(run, from, keep);
    rules_expect(run, "a write of another file", os_file_write(to, "x", 1, 0),
        0);
    rules_expect(run, "a move of a link onto another file",
        os_path_move(from, to, 0), 0);
    rules_expect(run, "the source after a move onto another file",
        os_path_entry(from), 0);
    expect_kept(run, "the info of the file that the link replaced", to);
    expect_kept(run, "the info of the link that stays", keep);
    rules_reach(run, 14);
    (void)os_path_move(folder, folder, 0);
    rules_expect(run, "a folder after a move onto itself",
        os_path_entry(folder), 3);
}

static void check_refused(rules_run_t *run, const char *from, const char *to,
    const char *call)
{
    unsigned at = 0;
    int got = 0;
    bool refused = false;

    do {
        at++;
        (void)os_path_remove(from);
        (void)os_path_remove(to);
        make_links(run, from, to);
        rules_refuse(call, at);
        got = os_path_move(from, to, 0);
        refused = rules_is_refused();
        rules_plan("");
        expect_kept(run, "the info of the target after a refused move", to);
        rules_expect(run, "the source after a move between 2 links",
            got ? 0 : os_path_entry(from), 0);
        rules_expect(run, "a refused move", got ? got : -1, -1);
    } while (refused && at < CALLS_MOST && !run->broken);
}

static void check_deep(rules_run_t *run, const char *top)
{
    static char deep[DEEP_PATH];
    static char path[DEEP_PATH];
    static char keep[DEEP_PATH];
    size_t len = (size_t)snprintf(deep, sizeof(deep), "%s", top);

    for (size_t i = 0; i < DEEP_LEVELS; i++)
        len += (size_t)snprintf(deep + len, sizeof(deep) - len, "/%0200d", 0);
    snprintf(keep, sizeof(keep), "%s/keep", deep);
    rules_expect(run, "a deep folder", os_folder_make(deep), 0);
    rules_expect(run, "a deep file", os_file_write(keep, "kept.", 5, 0), 0);
    rules_reach(run, 12);
    for (size_t i = 0; i < DEEP_NAMES && !run->broken; i++) {
        snprintf(path, sizeof(path), "%s/%s", deep, DEEP_NAME[i]);
        rules_expect(run, "a write of a deep name",
            os_file_write(path, "x", 1, 0), 0);
        rules_expect(run, "a remove of a deep name", os_path_remove(path), 0);
        rules_expect(run, "the deep name after its remove",
            os_path_entry(path), 0);
        rules_expect(run, "the file beside a removed deep name",
            os_path_entry(keep), 1);
    }
}

void rules_check_links(rules_run_t *run)
{
    char texts[RULES_PATH];
    char other[RULES_PATH];
    char from[RULES_PATH];
    char to[RULES_PATH];

    rules_join(texts, run->folder, "texts");
    rules_join(other, run->folder, "other");
    rules_join(from, run->folder, "r");
    rules_expect(run, "a folder of texts", os_folder_make(texts), 0);
    rules_expect(run, "a second folder", os_folder_make(other), 0);
    check_texts(run, texts);
    check_other_file(run, texts);
    rules_reach(run, 11);
    for (size_t i = 0; i < 2 * sizeof(MOVE_CALLS) / sizeof(*MOVE_CALLS); i++) {
        rules_join(to, i % 2 ? other : run->folder, "t");
        check_refused(run, from, to, MOVE_CALLS[i / 2]);
        (void)os_path_remove(to);
    }
    check_deep(run, other);
    (void)os_path_remove(texts);
    (void)os_path_remove(other);
    (void)os_path_remove(from);
}
