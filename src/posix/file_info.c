/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <sys/stat.h>

#include "os_types.h"

static void fill_info(const struct stat *st, os_file_info_t *info)
{
    bool folder = S_ISDIR(st->st_mode);

    info->size = folder ? 0 : (uint64_t)st->st_size;
    os_read_write_time(st, info);
    info->flags = folder ? OS_INFO_FOLDER : 0;
    if (!(st->st_mode & S_IWUSR))
        info->flags |= OS_INFO_READ_ONLY;
}

int os_get_file_info(const char *path, os_file_info_t *info)
{
    const char *name = nullptr;
    int at = os_open_parent(path, &name, false);
    struct stat st = {};
    int found = at == -1 ? -1 : fstatat(at, name, &st, 0);
    int result = 0;

    if (!found)
        fill_info(&st, info);
    else
        result = path && (errno == ENOENT || errno == ENOTDIR) ? 1 : -1;
    os_close_parent(at);
    return (result);
}
