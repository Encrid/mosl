/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <stdlib.h>
#include <sys/locking.h>
#include <sys/stat.h>

#include "os_types.h"
#include "os_whole.h"

#if defined(MOSL_CUT_LOCK) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_LOCK cuts a step: only a test build sets it"
#endif

constexpr int FLAGS = _O_RDWR | _O_CREAT | _O_NOINHERIT;
constexpr int MODE = _S_IREAD | _S_IWRITE;

#ifdef MOSL_CUT_LOCK
static wchar_t *(*const WIDEN)(const char *path) = os_widen;
#else
static wchar_t *(*const WIDEN)(const char *path) = os_get_whole;
#endif

static int open_file(const char *path)
{
    wchar_t *whole = WIDEN(path);
    int file = whole ? _wopen(whole, FLAGS, MODE) : -1;

    free(whole);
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
    if (opened && _locking(taken->file, _LK_NBLCK, 1)) {
        held = _doserrno == ERROR_LOCK_VIOLATION ? 1 : -1;
        _close(taken->file);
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
    _locking(lock->file, _LK_UNLCK, 1);
    _close(lock->file);
    free(lock);
}
