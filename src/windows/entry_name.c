/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <string.h>

#include "os_types.h"
#include "os_whole.h"

static bool is_separator(char c)
{
    return (c == '/' || c == '\\');
}

bool os_is_kept(const char *path)
{
    size_t len = path ? strlen(path) : 0;

    while (len > 0 && is_separator(path[len - 1]))
        len--;
    if (!len || strchr(". :", path[len - 1]))
        return (false);
    for (size_t i = 2; i < len; i++) {
        if (is_separator(path[i]) && path[i - 1] == '.'
            && !strchr("/\\.:", path[i - 2]))
            return (false);
    }
    return (true);
}
