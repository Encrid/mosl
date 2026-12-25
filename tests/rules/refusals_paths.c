/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#else
    #include <dlfcn.h>
    #include <limits.h>
    #include <sys/stat.h>
    #include <unistd.h>
#endif
#include <stdio.h>
#include <string.h>

#include "refusals.h"

#ifdef _WIN32
constexpr DWORD TOLD = 0x20000000;
#else
constexpr size_t SYNCED = 2;
#endif

static void make_read_only(const char *path)
{
#ifdef _WIN32
    SetFileAttributesA(path, FILE_ATTRIBUTE_READONLY);
#else
    chmod(path, 0444);
#endif
}

static void put_source(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];

    refusals_join(path, t, "to");
    (void)os_file_write(path, "", 0, 0);
    refusals_join(path, t, "v");
    (void)os_folder_make(path);
    refusals_join(path, t, "v/to");
    (void)os_file_write(path, "", 0, 0);
    refusals_join(path, t, "from");
    (void)os_file_write(path, t->text, t->len, 0);
}

// A refused MoveFileExW gives its flags as the error, with the bit that the
// system leaves to programs: system_fail.toml. Nothing else shows if a
// durable move asks the system to write through.
#ifdef _WIN32
static bool is_asked_right(const char *, const char *, uint32_t flags, int)
{
    DWORD told = GetLastError();
    DWORD want = MOVEFILE_REPLACE_EXISTING;

    if (flags & OS_MOVE_DURABLE)
        want |= MOVEFILE_WRITE_THROUGH;
    return (!(told & TOLD) || told == (TOLD | want));
}

static void sync_forget(void)
{
}
#else
typedef int (*sync_call_t)(int);

static ino_t synced[SYNCED];
static size_t sync_count;

// The program takes the place of `fsync` of the system, and keeps the entry of
// each file that a call of the layer flushes.
int fsync(int file)
{
    void *found = dlsym(RTLD_NEXT, "fsync");
    struct stat st = {};
    sync_call_t call;

    if (!fstat(file, &st))
        synced[sync_count++ % SYNCED] = st.st_ino;
    memcpy(&call, &found, sizeof(call));
    return (call(file));
}

static void sync_forget(void)
{
    sync_count = 0;
}

static bool is_synced(const char *path)
{
    char folder[REFUSALS_PATH];
    struct stat st = {};

    snprintf(folder, sizeof(folder), "%.*s", (int)(strrchr(path, '/') - path),
        path);
    if (strlen(folder) >= PATH_MAX)
        return (true);
    if (stat(folder, &st))
        return (false);
    for (size_t i = 0; i < SYNCED && i < sync_count; i++) {
        if (synced[i] == st.st_ino)
            return (true);
    }
    return (false);
}

// Nothing else shows if a durable move flushes the folder of each name.
static bool is_asked_right(const char *from, const char *to, uint32_t flags,
    int moved)
{
    return (moved || !(flags & OS_MOVE_DURABLE)
        || (is_synced(from) && is_synced(to)));
}
#endif

// A durable move into a folder that it cannot open to flush it gives -1.
#ifdef _WIN32
static bool is_flush_told(const refusals_try_t *)
{
    return (true);
}
#else
static bool is_flush_told(const refusals_try_t *t)
{
    char folder[REFUSALS_PATH];
    char from[REFUSALS_PATH];
    char to[REFUSALS_PATH];
    int moved = -1;

    snprintf(folder, sizeof(folder), "%s/locked", t->base);
    snprintf(from, sizeof(from), "%s/locked/from", t->base);
    snprintf(to, sizeof(to), "%s/locked/to", t->base);
    if (os_folder_make(folder) || os_file_write(from, "", 0, 0))
        return (false);
    chmod(folder, 0300);
    if (geteuid())
        moved = os_path_move(from, to, OS_MOVE_DURABLE);
    chmod(folder, 0700);
    return (moved == -1 && !os_path_remove(folder));
}
#endif

static int move(const refusals_try_t *t, const char *name, uint32_t flags)
{
    char from[REFUSALS_PATH];
    char to[REFUSALS_PATH];
    int moved;
    bool right;

    refusals_join(from, t, "from");
    refusals_join(to, t, name);
    sync_forget();
    moved = os_path_move(from, to, flags);
    right = is_asked_right(from, to, flags, moved);
    refusals_end();
    if (!right)
        return (REFUSALS_WRONG);
    if (moved == -1)
        return (refusals_holds(t, "from") || refusals_holds(t, name)
            ? REFUSALS_REFUSED : REFUSALS_WRONG);
    return (refusals_kind(false, !moved && !os_path_entry(from)
        && refusals_holds(t, name)));
}

static int move_plain(const refusals_try_t *t)
{
    return (move(t, "to", 0));
}

// The 2 names are in 2 folders, and the system can refuse the flush of each.
static int move_durable(const refusals_try_t *t)
{
    int moved = move(t, "v/to", OS_MOVE_DURABLE);

    return (moved != REFUSALS_WHOLE || is_flush_told(t) ? moved
        : REFUSALS_WRONG);
}

static void put_tree(const refusals_try_t *t)
{
    static const char *const FILES[] = {"d/f", "d/s/g", "d/s/h"};
    char path[REFUSALS_PATH];

    refusals_join(path, t, "d/s");
#ifndef _WIN32
    chmod(path, 0755);
#endif
    (void)os_folder_make(path);
    for (size_t i = 0; i < sizeof(FILES) / sizeof(FILES[0]); i++) {
        refusals_join(path, t, FILES[i]);
        (void)os_path_remove(path);
        (void)os_file_write(path, t->text, t->len, 0);
        if (i == 1)
            make_read_only(path);
    }
    refusals_join(path, t, "d/l");
    (void)os_path_remove(path);
    (void)os_link_make(path, "../t");
#ifndef _WIN32
    refusals_join(path, t, "d/s");
    chmod(path, 0555);
#endif
}

static int remove_tree(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];
    int removed;

    refusals_join(path, t, "d");
    removed = os_path_remove(path);
    refusals_end();
    return (refusals_kind(removed == -1, !removed && !os_path_entry(path)));
}

static void drop_folders(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];

    refusals_join(path, t, "a");
    (void)os_path_remove(path);
}

static int make_folders(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];
    int made;

    refusals_join(path, t, "a/b");
    made = os_folder_make(path);
    refusals_end();
    return (refusals_kind(made == -1, !made && os_path_entry(path) == 3));
}

static int set_folder(const refusals_try_t *)
{
    int set = os_folder_set(".");

    return (refusals_kind(set == -1, !set));
}

const refusals_op_t REFUSALS_PATHS[] = {
    {"a move", 3, put_source, move_plain,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"calloc", .on = REFUSALS_WINDOWS, .goes_on = true},
        {"CreateFileW", .on = REFUSALS_WINDOWS, .goes_on = true},
        {"SetFileInformationByHandle", .on = REFUSALS_WINDOWS,
            .goes_on = true},
        {"MoveFileExW", .on = REFUSALS_WINDOWS, .most = 1,
            .also = "SetFileInformationByHandle=1"},
        {"MultiByteToWideChar", .on = REFUSALS_WINDOWS},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS},
        {"renameat", .on = REFUSALS_POSIX},
        {"fstatat", .on = REFUSALS_POSIX}}},
    {"a durable move", 3, put_source, move_durable,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"SetFileInformationByHandle", .on = REFUSALS_WINDOWS,
            .goes_on = true},
        {"MoveFileExW", .on = REFUSALS_WINDOWS, .most = 1,
            .also = "SetFileInformationByHandle=1"},
        {"renameat", .on = REFUSALS_POSIX},
        {"fsync", .on = REFUSALS_POSIX}}},
    {"a remove of a folder", 3, put_tree, remove_tree,
        {{"malloc"},
        {"GetFileAttributesW", .on = REFUSALS_WINDOWS},
        {"SetFileAttributesW", .on = REFUSALS_WINDOWS | REFUSALS_SHALLOW},
        {"DeleteFileW", .on = REFUSALS_WINDOWS},
        {"RemoveDirectoryW", .on = REFUSALS_WINDOWS},
        {"FindFirstFileExW", .on = REFUSALS_WINDOWS},
        {"fstatat", .on = REFUSALS_POSIX},
        {"unlinkat", .on = REFUSALS_POSIX},
        {"fchmodat", .on = REFUSALS_POSIX | REFUSALS_SHALLOW},
        {"fdopendir", .on = REFUSALS_POSIX},
        {"readdir", .on = REFUSALS_POSIX, .may = true},
        {"MultiByteToWideChar", .on = REFUSALS_WINDOWS},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS}}},
    {"a make of folders", 3, drop_folders, make_folders,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"CreateDirectoryW", .on = REFUSALS_WINDOWS, .may = true},
        {"GetFileAttributesW", .on = REFUSALS_WINDOWS},
        {"mkdirat", .on = REFUSALS_POSIX, .may = true},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS}}},
    {"a set of the folder of the process", 3, nullptr, set_folder,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"SetCurrentDirectoryW", .on = REFUSALS_WINDOWS},
        {"chdir", .on = REFUSALS_POSIX}}},
    {},
};
