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
    DIR *list = fdopendir(fd);
    struct dirent *entry = nullptr;
    int count = 0;

    if (!list)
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

int os_are_links(int from_at, const char *from, int to_at, const char *to)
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
