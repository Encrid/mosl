/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdint.h>
#include <stdlib.h>
#include <wchar.h>

#include "os_types.h"
#include "os_whole.h"

#if defined(MOSL_CUT_LIMIT) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_LIMIT cuts a step: only a test build sets it"
#endif

#ifdef MOSL_CUT_LIMIT
constexpr DWORD LONGEST = MAX_PATH - 1;
#else
constexpr DWORD LONGEST = UINT32_MAX;
#endif

static wchar_t *get_form(const char *path, bool *bare)
{
    wchar_t *wide = os_widen(path);
    wchar_t *whole = nullptr;
    DWORD size = 0;

    *bare = wide && !wcspbrk(wide, L"/\\");
    if (!wide || *bare)
        return (wide);
    size = GetFullPathNameW(wide, 0, nullptr, nullptr);
    if (size - 1 < LONGEST)
        whole = os_get_whole(path);
    if (whole && size <= MAX_PATH)
        GetFullPathNameW(wide, size, whole, nullptr);
    free(wide);
    return (whole);
}

void *os_lib_open(const char *path)
{
    bool bare = false;
    wchar_t *form = get_form(path, &bare);
    HMODULE lib = nullptr;

    if (form && bare)
        lib = LoadLibraryW(form);
    else if (form)
        lib = LoadLibraryExW(form, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    free(form);
    return ((void *)lib);
}

void *os_lib_get_symbol(void *lib, const char *name)
{
    return ((void *)GetProcAddress((HMODULE)lib, name));
}

void os_lib_close(void *lib)
{
    FreeLibrary((HMODULE)lib);
}

int os_lib_pin(const char *path)
{
    bool bare = false;
    wchar_t *form = get_form(path, &bare);
    HMODULE lib = nullptr;
    int pinned = -1;

    if (form && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN, form, &lib))
        pinned = 0;
    free(form);
    return (pinned);
}
