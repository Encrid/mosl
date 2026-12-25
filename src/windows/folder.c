/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>
#include <wchar.h>

#include "os_types.h"
#include "os_whole.h"

#if defined(MOSL_CUT_HANGS) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_HANGS cuts a step: only a test build sets it"
#endif

#if defined(MOSL_CUT_DENIED) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_DENIED cuts a step: only a test build sets it"
#endif

#ifdef MOSL_CUT_HANGS
constexpr DWORD LINK = 0;
#else
constexpr DWORD LINK = FILE_ATTRIBUTE_REPARSE_POINT;
#endif

#ifdef MOSL_CUT_DENIED
constexpr DWORD DENIED = ERROR_SUCCESS;
#else
constexpr DWORD DENIED = ERROR_ACCESS_DENIED;
#endif

int os_folder_set(const char *folder)
{
    wchar_t *wide = os_widen(folder);
    int set = wide && SetCurrentDirectoryW(wide) ? 0 : -1;

    free(wide);
    return (set);
}

static bool is_target_there(const wchar_t *link)
{
    HANDLE file = CreateFileW(link, 0, OS_SHARE_ALL, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS, nullptr);

    if (file == INVALID_HANDLE_VALUE)
        return (GetLastError() == DENIED);
    CloseHandle(file);
    return (true);
}

static int make_one(const wchar_t *whole)
{
    DWORD attributes = 0;

    if (CreateDirectoryW(whole, nullptr))
        return (0);
    attributes = GetFileAttributesW(whole);
    if (attributes == INVALID_FILE_ATTRIBUTES)
        return (-1);
    if (attributes & LINK && !is_target_there(whole))
        return (-1);
    return (attributes & FILE_ATTRIBUTE_DIRECTORY ? 0 : -1);
}

int os_folder_make(const char *folder)
{
    wchar_t *whole = os_get_whole(folder);
    size_t at = whole ? os_get_root_end(whole) : 0;
    int made = whole ? 0 : -1;
    size_t end = 0;
    wchar_t kept = L'\0';

    while (!made && whole[at]) {
        end = at + 1 + wcscspn(whole + at + 1, L"\\");
        kept = whole[end];
        whole[end] = L'\0';
        made = make_one(whole);
        whole[end] = kept;
        at = end;
    }
    free(whole);
    return (made);
}
