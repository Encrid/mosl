/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/

#ifndef REFUSALS_H
    #define REFUSALS_H

    #include "rules.h"

constexpr int REFUSALS_WHOLE = 0;
constexpr int REFUSALS_REFUSED = 1;
constexpr int REFUSALS_WRONG = 2;
constexpr unsigned REFUSALS_WINDOWS = 1;
constexpr unsigned REFUSALS_LINUX = 2;
constexpr unsigned REFUSALS_MACOS = 4;
constexpr unsigned REFUSALS_POSIX = 6;
constexpr unsigned REFUSALS_EVERY = 7;
constexpr unsigned REFUSALS_DEEP = 8;
constexpr unsigned REFUSALS_SHALLOW = 16;
constexpr size_t REFUSALS_CALLS = 32;
constexpr size_t REFUSALS_PATH = 8192;

// The folder can be past the path limit of the system, and base is not. The
// turn of a try starts at 1: a try that needs a new name takes it from there.
typedef struct {
    char folder[REFUSALS_PATH];
    const char *base;
    char text[16];
    size_t len;
    uint32_t flags;
    unsigned turn;
    unsigned broken;
    bool deep;
} refusals_try_t;

// Each refused call of the list must refuse the function. With `may`, the
// layer can also go on without the call, and must then do all of its work.
// With `goes_on`, it must go on.
// `most` limits the calls that the rule refuses: 0 for no limit. `also` is a
// call that the rule refuses together with each one. `on` gives the systems
// where the function must make the call, so the rule refuses it there. With
// REFUSALS_DEEP it must make the call only in a folder past the path limit,
// and with REFUSALS_SHALLOW only in a folder below it.
typedef struct {
    const char *name;
    bool may;
    bool goes_on;
    unsigned most;
    const char *also;
    unsigned on;
} refusals_call_t;

typedef struct {
    const char *name;
    unsigned kind;
    void (*before)(const refusals_try_t *t);
    int (*run)(const refusals_try_t *t);
    refusals_call_t calls[REFUSALS_CALLS];
} refusals_op_t;

extern const refusals_op_t REFUSALS_FILES[];
extern const refusals_op_t REFUSALS_PATHS[];
extern const refusals_op_t REFUSALS_SYSTEM[];
extern const refusals_op_t REFUSALS_SOCKETS[];
extern const refusals_op_t REFUSALS_PROCESSES[];
extern const refusals_op_t REFUSALS_REST[];

void refusals_join(char *path, const refusals_try_t *t, const char *name);

void refusals_end(void);

int refusals_kind(bool refused, bool good);

bool refusals_holds(const refusals_try_t *t, const char *name);

#endif
