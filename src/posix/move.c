/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "os_types.h"
#include "../common/os_common.h"

#if defined(MOSL_CUT_MOVE_LINK) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_MOVE_LINK cuts a step: only a test build sets it"
#endif

#if defined(MOSL_CUT_LISTED) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_LISTED cuts a step: only a test build sets it"
#endif

#ifdef MOSL_CUT_MOVE_LINK
constexpr nlink_t LINKS_LEAST = (nlink_t)-1;
#else
constexpr nlink_t LINKS_LEAST = 2;
#endif

#ifdef MOSL_CUT_LISTED
constexpr int LISTED_LEAST = 0;
#else
constexpr int LISTED_LEAST = 2;
#endif

static bool is_same_folder(const char *a, const char *b)
{
    size_t last = os_get_last_start(a);

    return (last == os_get_last_start(b) && !strncmp(a, b, last));
}

static int stat_folder(int at, const char *name, char *folder,
    struct stat *st)
{
    snprintf(folder, PATH_MAX, "%.*s.", (int)os_get_last_start(name), name);
    return (fstatat(at, folder, st, 0));
}

static int is_listed(int at, const char *folder, const char *from,
    const char *to)
{
    int fd = openat(at, folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR *list = fd < 0 ? nullptr : fdopendir(fd);
    struct dirent *entry = nullptr;
    int count = 0;

    if (fd >= 0 && !list)
        close(fd);
    errno = 0;
    entry = list ? readdir(list) : nullptr;
    while (entry) {
        count += !strcmp(entry->d_name, from) || !strcmp(entry->d_name, to);
        entry = readdir(list);
    }
    count = !list || errno ? -1 : count >= LISTED_LEAST;
    if (list)
        closedir(list);
    return (count);
}

static int are_links(int from_at, const char *from, int to_at,
    const char *to)
{
    char folder[PATH_MAX];
    struct stat a = {};
    struct stat b = {};

    if (fstatat(from_at, from, &a, AT_SYMLINK_NOFOLLOW))
        return (-1);
    if (fstatat(to_at, to, &b, AT_SYMLINK_NOFOLLOW))
        return (errno == ENOENT ? 0 : -1);
    if (S_ISDIR(a.st_mode) || a.st_nlink < LINKS_LEAST
        || ((a.st_dev ^ b.st_dev) | (a.st_ino ^ b.st_ino)) != 0)
        return (0);
    if (stat_folder(to_at, to, folder, &b)
        || stat_folder(from_at, from, folder, &a))
        return (-1);
    if (((a.st_dev ^ b.st_dev) | (a.st_ino ^ b.st_ino)) != 0)
        return (1);
    return (is_listed(from_at, folder, from + os_get_last_start(from),
        to + os_get_last_start(to)));
}

int os_path_move(const char *from, const char *to, uint32_t flags)
{
    bool known = !(flags & ~OS_MOVE_FLAGS);
    const char *from_name = nullptr;
    const char *to_name = nullptr;
    int from_at = known ? os_open_parent(from, &from_name, false) : -1;
    int to_at = known ? os_open_parent(to, &to_name, false) : -1;
    int links = from_at != -1 && to_at != -1
        ? are_links(from_at, from_name, to_at, to_name) : -1;
    int moved = -1;

    if (links >= 0)
        moved = renameat(from_at, from_name, to_at, to_name) ? -1 : 0;
    if (!moved && links > 0 && unlinkat(from_at, from_name, 0))
        moved = -1;
    if (!moved && flags & OS_MOVE_DURABLE)
        moved = os_sync_folder(to_at, to_name);
    if (!moved && flags & OS_MOVE_DURABLE && !is_same_folder(from, to))
        moved = os_sync_folder(from_at, from_name);
    os_close_parent(from_at);
    os_close_parent(to_at);
    return (moved);
}
