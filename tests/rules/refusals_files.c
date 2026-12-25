/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifndef _WIN32
    #include <unistd.h>
#endif
#include <stdio.h>

#include "refusals.h"

static void name_of(char *path, const refusals_try_t *t, const char *name)
{
    char text[32];

    snprintf(text, sizeof(text), "%s%u", name, t->turn);
    refusals_join(path, t, text);
}

static int write_new(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];
    char name[32];
    int wrote;

    snprintf(name, sizeof(name), "w%u", t->turn);
    refusals_join(path, t, name);
    wrote = os_file_write(path, t->text, t->len, t->flags | OS_FILE_DURABLE);
    refusals_end();
    return (refusals_kind(wrote == -1, !wrote && refusals_holds(t, name)));
}

// A refused close leaves the file open, so the rule closes it. The system gives
// the lowest free number to the next file.
#ifdef _WIN32
static void find_next(const refusals_try_t *)
{
}

static void close_next(void)
{
}
#else
static int next;

static void find_next(const refusals_try_t *)
{
    next = dup(STDERR_FILENO);
    close(next);
}

static void close_next(void)
{
    close(next);
}
#endif

static int write_closed(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];
    int wrote;

    snprintf(path, sizeof(path), "%s/c%u", t->base, t->turn);
    wrote = os_file_write(path, t->text, t->len, 0);
    refusals_end();
    if (wrote == -1)
        close_next();
    return (refusals_kind(wrote == -1, !wrote && os_path_entry(path) == 1));
}

static void put_old(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];

    refusals_join(path, t, "o");
    (void)os_path_remove(path);
    (void)os_file_write(path, "old text of the file", 20, 0);
}

static int write_over(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];
    int wrote;

    refusals_join(path, t, "o");
    wrote = os_file_write(path, t->text, t->len, OS_FILE_EXECUTABLE);
    refusals_end();
    return (refusals_kind(wrote == -1, !wrote && refusals_holds(t, "o")));
}

static void put_text(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];

    refusals_join(path, t, "t");
    (void)os_file_write(path, t->text, t->len, 0);
}

static int read_text(const refusals_try_t *t)
{
    os_folder_t *f = os_folder_open(t->folder);
    size_t len = 0;
    const char *bytes = f ? os_folder_read_file(f, "t", &len) : nullptr;
    bool read = bytes != nullptr;

    refusals_end();
    os_folder_close(f);
    return (refusals_kind(!read, len == t->len));
}

static int read_size(const refusals_try_t *t)
{
    os_folder_t *f = os_folder_open(t->folder);
    uint64_t size = 7;
    int got = f ? os_folder_entry_size(f, "t", &size) : -1;

    refusals_end();
    os_folder_close(f);
    if (got == -1)
        return (size == 7 ? REFUSALS_REFUSED : REFUSALS_WRONG);
    return (refusals_kind(false, !got && size == t->len));
}

static int read_info(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];
    os_file_info_t info = {.size = 777};
    int got;

    refusals_join(path, t, "t");
    got = os_get_file_info(path, &info);
    refusals_end();
    if (got == -1)
        return (info.size == 777 ? REFUSALS_REFUSED : REFUSALS_WRONG);
    return (refusals_kind(false, !got && info.size == t->len));
}

static int read_entry(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];
    int kind;

    refusals_join(path, t, "t");
    kind = os_path_entry(path);
    refusals_end();
    return (refusals_kind(kind == -1, kind == 1));
}

static int link_hard(const refusals_try_t *t)
{
    char from[REFUSALS_PATH];
    char to[REFUSALS_PATH];
    int linked;

    refusals_join(from, t, "t");
    name_of(to, t, "h");
    linked = os_file_link(from, to);
    refusals_end();
    return (refusals_kind(linked == -1, !linked && os_path_entry(to) == 1));
}

static int link_soft(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];
    int linked;

    name_of(path, t, "l");
    linked = os_link_make(path, "t");
    refusals_end();
    return (refusals_kind(linked == -1, !linked && os_path_entry(path) == 1));
}

static void put_nothing(const refusals_try_t *t)
{
    char path[REFUSALS_PATH];

    put_text(t);
    name_of(path, t, "l");
    (void)os_path_remove(path);
    name_of(path, t, "h");
    (void)os_path_remove(path);
}

const refusals_op_t REFUSALS_FILES[] = {
    {"a write of a new file", 0, nullptr, write_new,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"CreateFileW", .on = REFUSALS_WINDOWS, .most = 1},
        {"WriteFile", .on = REFUSALS_WINDOWS},
        {"FlushFileBuffers", .on = REFUSALS_WINDOWS},
        {"MultiByteToWideChar", .on = REFUSALS_WINDOWS},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS},
        {"write", .on = REFUSALS_POSIX},
        {"fsync", .on = REFUSALS_POSIX}}},
    {"a write with a refused close", 0, find_next, write_closed,
        {{"CloseHandle", .on = REFUSALS_WINDOWS, .most = 1},
        {"close", .on = REFUSALS_POSIX, .most = 1}}},
    {"a write over a file", 0, put_old, write_over,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"WriteFile", .on = REFUSALS_WINDOWS},
        {"write", .on = REFUSALS_POSIX},
        {"fstat", .on = REFUSALS_POSIX, .most = 1},
        {"fchmod", .on = REFUSALS_POSIX, .most = 1}}},
    {"a read of a file", 1, put_text, read_text,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"calloc", .on = REFUSALS_EVERY},
        {"realloc", .on = REFUSALS_EVERY},
        {"ferror", .on = REFUSALS_EVERY},
        {"FindFirstFileExW", .on = REFUSALS_WINDOWS},
        {"CreateFileW", .on = REFUSALS_WINDOWS},
        {"_open_osfhandle", .on = REFUSALS_WINDOWS},
        {"_fdopen", .on = REFUSALS_WINDOWS},
        {"fstat", .on = REFUSALS_POSIX},
        {"os_read_stream", .on = REFUSALS_EVERY},
        {"fdopendir", .on = REFUSALS_POSIX | REFUSALS_DEEP},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS}}},
    {"a size of a file", 1, put_text, read_size,
        {{"malloc"},
        {"calloc", .on = REFUSALS_EVERY},
        {"FindFirstFileExW", .on = REFUSALS_WINDOWS},
        {"CreateFileW", .on = REFUSALS_WINDOWS},
        {"GetFileInformationByHandle", .on = REFUSALS_WINDOWS},
        {"fstatat", .on = REFUSALS_POSIX},
        {"fdopendir", .on = REFUSALS_POSIX | REFUSALS_DEEP}}},
    {"an info of a file", 1, put_text, read_info,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"CreateFileW", .on = REFUSALS_WINDOWS},
        {"GetFileInformationByHandle", .on = REFUSALS_WINDOWS},
        {"fstatat", .on = REFUSALS_POSIX},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS}}},
    {"an entry of a path", 1, put_text, read_entry,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"CreateFileW", .on = REFUSALS_WINDOWS},
        {"GetFileInformationByHandle", .on = REFUSALS_WINDOWS},
        {"fstatat", .on = REFUSALS_POSIX},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS}}},
    {"a hard link", 2, put_nothing, link_hard,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"CreateHardLinkW", .on = REFUSALS_WINDOWS},
        {"linkat", .on = REFUSALS_POSIX}}},
    {"a symbolic link", 2, put_nothing, link_soft,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"CreateSymbolicLinkW", .on = REFUSALS_WINDOWS},
        {"symlinkat", .on = REFUSALS_POSIX},
        {"GetFileAttributesW", .on = REFUSALS_WINDOWS, .may = true},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS}}},
    {},
};
