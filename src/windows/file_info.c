/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>

#include "os_types.h"
#include "os_whole.h"

constexpr uint64_t TICKS_PER_SECOND = 10'000'000;
constexpr uint32_t NANOS_PER_TICK = 100;
constexpr int64_t SECONDS_TO_1970 = 11'644'473'600;

static void fill_info(const BY_HANDLE_FILE_INFORMATION *data,
    os_file_info_t *info)
{
    uint64_t ticks = (uint64_t)data->ftLastWriteTime.dwHighDateTime << 32
        | data->ftLastWriteTime.dwLowDateTime;
    bool folder = data->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;

    info->size = (uint64_t)data->nFileSizeHigh << 32 | data->nFileSizeLow;
    if (folder)
        info->size = 0;
    info->write_seconds = (int64_t)(ticks / TICKS_PER_SECOND)
        - SECONDS_TO_1970;
    info->write_nanos = (uint32_t)(ticks % TICKS_PER_SECOND) * NANOS_PER_TICK;
    info->flags = folder ? OS_INFO_FOLDER : 0;
    if (data->dwFileAttributes & FILE_ATTRIBUTE_READONLY)
        info->flags |= OS_INFO_READ_ONLY;
}

int os_get_file_info(const char *path, os_file_info_t *info)
{
    wchar_t *whole = os_get_whole(path);
    BY_HANDLE_FILE_INFORMATION data = {};
    int found = whole ? os_get_whole_info(whole, &data) : -1;

    free(whole);
    if (found != 1)
        return (found ? -1 : 1);
    fill_info(&data, info);
    return (0);
}
