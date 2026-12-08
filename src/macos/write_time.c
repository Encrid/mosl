/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include "../posix/os_types.h"

void os_read_write_time(const struct stat *st, os_file_info_t *info)
{
    info->write_seconds = st->st_mtimespec.tv_sec;
    info->write_nanos = (uint32_t)st->st_mtimespec.tv_nsec;
}
