/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/file.h>
#include <unistd.h>

#include "os_types.h"

#if defined(MOSL_CUT_LOCK) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_LOCK cuts a step: only a test build sets it"
#endif

constexpr int FLAGS = O_RDWR | O_CREAT | O_CLOEXEC;

#ifdef MOSL_CUT_LOCK
constexpr int HOW = LOCK_SH | LOCK_NB;
#else
constexpr int HOW = LOCK_EX | LOCK_NB;
#endif

static int open_file(const char *path)
{
    const char *name = nullptr;
    int at = os_open_parent(path, &name, false);
    int file = at == -1 ? -1 : openat(at, name, FLAGS, 0644);

    os_close_parent(at);
    return (file);
}

int os_lock(const char *path, os_lock_t **lock)
{
    os_lock_t *taken = malloc(sizeof(*taken));
    bool opened = false;
    int held = -1;

    *lock = nullptr;
    if (taken)
        taken->file = open_file(path);
    opened = taken && taken->file >= 0;
    if (opened && flock(taken->file, HOW)) {
        held = errno == EWOULDBLOCK ? 1 : -1;
        close(taken->file);
    } else if (opened)
        held = 0;
    if (held)
        free(taken);
    else
        *lock = taken;
    return (held);
}

void os_unlock(os_lock_t *lock)
{
    if (!lock)
        return;
    flock(lock->file, LOCK_UN);
    close(lock->file);
    free(lock);
}
