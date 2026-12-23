/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "os_types.h"
#include "../common/os_common.h"

#if defined(MOSL_CUT_MOVE_LINK) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_MOVE_LINK cuts a step: only a test build sets it"
#endif

#ifdef MOSL_CUT_MOVE_LINK
constexpr bool UNLINK_LINKS = false;
#else
constexpr bool UNLINK_LINKS = true;
#endif

static bool is_same_folder(const char *a, const char *b)
{
    size_t last = os_get_last_start(a);

    return (last == os_get_last_start(b) && !strncmp(a, b, last));
}

static int stat_folder(int at, const char *path, struct stat *st)
{
    size_t last = os_get_last_start(path);
    char folder[PATH_MAX] = ".";

    if (at != AT_FDCWD)
        return (fstat(at, st));
    if (last) {
        memcpy(folder, path, last);
        folder[last] = '\0';
    }
    return (stat(folder, st));
}

static bool is_one_entry(int from_at, const char *from, int to_at,
    const char *to)
{
    struct stat a = {};
    struct stat b = {};

    if (stat_folder(from_at, from, &a) || stat_folder(to_at, to, &b))
        return (true);
    return (a.st_dev == b.st_dev && a.st_ino == b.st_ino
        && !strcasecmp(from + os_get_last_start(from),
        to + os_get_last_start(to)));
}

static bool are_links(int from_at, const char *from, int to_at,
    const char *to)
{
    struct stat a = {};
    struct stat b = {};

    if (from_at == -1 || to_at == -1
        || fstatat(from_at, from, &a, AT_SYMLINK_NOFOLLOW)
        || fstatat(to_at, to, &b, AT_SYMLINK_NOFOLLOW))
        return (false);
    return (!S_ISDIR(a.st_mode) && a.st_dev == b.st_dev
        && a.st_ino == b.st_ino && !is_one_entry(from_at, from, to_at, to));
}

int os_path_move(const char *from, const char *to, uint32_t flags)
{
    bool known = !(flags & ~OS_MOVE_FLAGS);
    const char *from_name = nullptr;
    const char *to_name = nullptr;
    int from_at = known ? os_open_parent(from, &from_name, false) : -1;
    int to_at = known ? os_open_parent(to, &to_name, false) : -1;
    bool links = are_links(from_at, from_name, to_at, to_name);
    int moved = -1;

    if (from_at != -1 && to_at != -1)
        moved = renameat(from_at, from_name, to_at, to_name) ? -1 : 0;
    if (!moved && links && UNLINK_LINKS && unlinkat(from_at, from_name, 0)
        && errno != ENOENT)
        moved = -1;
    if (!moved && flags & OS_MOVE_DURABLE)
        moved = os_sync_folder(to_at, to_name);
    if (!moved && flags & OS_MOVE_DURABLE && !is_same_folder(from, to))
        moved = os_sync_folder(from_at, from_name);
    os_close_parent(from_at);
    os_close_parent(to_at);
    return (moved);
}
