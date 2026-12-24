/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>
#include <wchar.h>

#include "os_types.h"
#include "os_whole.h"

static bool is_separator(wchar_t c)
{
    return (c == L'/' || c == L'\\');
}

static size_t find_name(const wchar_t *path, size_t *end)
{
    size_t at = *end;

    while (at > 0 && is_separator(path[at - 1]))
        at--;
    *end = at;
    while (at > 0 && !is_separator(path[at - 1]))
        at--;
    return (at);
}

static size_t count_dots(const wchar_t *name, size_t len)
{
    if (len > 2 || wcsncmp(name, L"..", len))
        return (0);
    return (len);
}

static bool is_same_entry(const wchar_t *path, const wchar_t *whole)
{
    size_t end = wcslen(path);
    size_t left = wcslen(whole);
    size_t at = find_name(path, &end);
    size_t above = 0;
    bool same = end > at && !count_dots(path + at, end - at);

    for (size_t start = 0; same && end > at; at = find_name(path, &end)) {
        if (count_dots(path + at, end - at))
            above += end - at - 1;
        else if (above > 0)
            above--;
        else {
            start = find_name(whole, &left);
            same = left - start == end - at
                && !wmemcmp(whole + start, path + at, end - at);
            left = start;
        }
        end = at;
    }
    return (same);
}

wchar_t *os_get_named(const char *path)
{
    wchar_t *wide = os_widen(path);
    wchar_t *whole = wide ? os_get_whole(path) : nullptr;
    const wchar_t *rest = whole ? whole + os_get_root_end(whole) : L"";

    if (!*rest || wcschr(rest, L':') || !is_same_entry(wide, whole)) {
        free(whole);
        whole = nullptr;
    }
    free(wide);
    return (whole);
}
