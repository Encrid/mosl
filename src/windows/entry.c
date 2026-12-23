/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>

#include "os_types.h"
#include "os_whole.h"

int os_get_whole_info(const wchar_t *whole, BY_HANDLE_FILE_INFORMATION *info)
{
    HANDLE file = CreateFileW(whole, 0, OS_SHARE_ALL, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    DWORD error = GetLastError();
    int found = -1;

    if (file == INVALID_HANDLE_VALUE)
        return (error == ERROR_FILE_NOT_FOUND
            || error == ERROR_PATH_NOT_FOUND ? 0 : -1);
    if (GetFileInformationByHandle(file, info))
        found = 1;
    CloseHandle(file);
    return (found);
}

int os_path_entry(const char *path)
{
    wchar_t *whole = os_get_whole(path);
    BY_HANDLE_FILE_INFORMATION info = {};
    int found = whole ? os_get_whole_info(whole, &info) : -1;

    free(whole);
    if (found != 1)
        return (found);
    return (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? 3 : 1);
}
