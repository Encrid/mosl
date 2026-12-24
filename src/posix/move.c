/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "os_types.h"
#include "../common/os_common.h"

static bool is_same_folder(const char *a, const char *b)
{
    size_t last = os_get_last_start(a);

    return (last == os_get_last_start(b) && !strncmp(a, b, last));
}

static int move_entry(const char *from, const char *to, bool durable)
{
    const char *from_name = nullptr;
    const char *to_name = nullptr;
    int from_at = os_open_parent(from, &from_name, false);
    int to_at = os_open_parent(to, &to_name, false);
    int links = from_at != -1 && to_at != -1
        ? os_are_links(from_at, from_name, to_at, to_name) : -1;
    int moved = -1;

    if (links >= 0)
        moved = renameat(from_at, from_name, to_at, to_name) ? -1 : 0;
    if (!moved && links > 0 && unlinkat(from_at, from_name, 0))
        moved = -1;
    if (!moved && durable)
        moved = os_sync_folder(to_at, to_name);
    if (!moved && durable && !is_same_folder(from, to))
        moved = os_sync_folder(from_at, from_name);
    os_close_parent(from_at);
    os_close_parent(to_at);
    return (moved);
}

int os_path_move(const char *from, const char *to, uint32_t flags)
{
    bool known = !(flags & ~OS_MOVE_FLAGS);
    char *from_entry = known ? os_copy_entry(from) : nullptr;
    char *to_entry = known ? os_copy_entry(to) : nullptr;
    int moved = -1;

    if (from_entry && to_entry)
        moved = move_entry(from_entry, to_entry, flags & OS_MOVE_DURABLE);
    free(from_entry);
    free(to_entry);
    return (moved);
}
