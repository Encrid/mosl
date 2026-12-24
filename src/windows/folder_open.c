/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>
#include <wchar.h>

#include "os_types.h"
#include "os_whole.h"

#if defined(MOSL_CUT_WHOLE) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_WHOLE cuts a step: only a test build sets it"
#endif

#ifdef MOSL_CUT_WHOLE
static bool is_fitting(wchar_t *text, DWORD got, DWORD)
{
    if (!got)
        text[0] = L'\0';
    return (true);
}

#else
static bool is_fitting(const wchar_t *, DWORD got, DWORD size)
{
    return (got && got < size);
}

#endif

wchar_t *os_get_whole(const char *path)
{
    wchar_t *wide = os_widen(path);
    wchar_t *whole = nullptr;
    DWORD size = 0;

    if (wide)
        size = GetFullPathNameW(wide, 0, nullptr, nullptr);
    if (size)
        whole = malloc((OS_PLACE + size + 1 + OS_NAME_ROOM) * sizeof(*whole));
    if (whole && is_fitting(whole + OS_PLACE, GetFullPathNameW(wide, size,
        whole + OS_PLACE, nullptr), size))
        os_mark_whole(whole, size);
    else {
        free(whole);
        whole = nullptr;
    }
    free(wide);
    return (whole);
}

os_folder_t *os_folder_open(const char *path)
{
    os_folder_t *f = calloc(1, sizeof(*f));
    size_t len = 0;

    if (!f)
        return (nullptr);
    f->find = INVALID_HANDLE_VALUE;
    f->whole = os_get_whole(path);
    if (f->whole) {
        len = wcslen(f->whole);
        wmemcpy(f->whole + len, L"\\*", 3);
        f->find = FindFirstFileExW(f->whole, FindExInfoBasic, &f->data,
            FindExSearchNameMatch, nullptr, 0);
        f->whole[len] = L'\0';
    }
    f->pending = f->find != INVALID_HANDLE_VALUE;
    if (f->pending)
        return (f);
    os_folder_close(f);
    return (nullptr);
}

void os_folder_close(os_folder_t *f)
{
    if (!f)
        return;
    if (f->find != INVALID_HANDLE_VALUE)
        FindClose(f->find);
    free(f->whole);
    free(f->bytes);
    free(f);
}
