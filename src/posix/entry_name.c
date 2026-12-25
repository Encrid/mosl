/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>
#include <string.h>

#include "os_types.h"

char *os_copy_entry(const char *path)
{
    size_t start = path ? os_get_last_start(path) : 0;
    size_t len = path ? strcspn(path + start, "/") : 0;
    char *copy = nullptr;

    if (!len || (len == 1 && path[start] == '.')
        || (len == 2 && !strncmp(path + start, "..", 2)))
        return (nullptr);
    copy = malloc(start + len + 1);
    if (!copy)
        return (nullptr);
    memcpy(copy, path, start + len);
    copy[start + len] = '\0';
    return (copy);
}
