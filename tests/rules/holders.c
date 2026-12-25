/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <process.h>
    #include <windows.h>
#else
    #include <spawn.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t FILES = 2;
constexpr size_t LOCK_PATH = 8192;
constexpr size_t LEVELS = 24;
constexpr size_t HOLDERS = 3;
constexpr int NOBODY = -1;
constexpr uint64_t STEPS = 24;
constexpr uint64_t RETRY_MOST = 10 * OS_SECOND;

#ifdef _WIN32
constexpr bool GUARDS = true;
#else
constexpr bool GUARDS = false;
extern char **environ;
#endif

// The holder 0 is this process, and the others are children.
typedef struct {
    rules_run_t *run;
    char *self;
    os_process_t *children[HOLDERS];
    os_lock_t *mine[FILES];
    char paths[FILES][LOCK_PATH];
    int held[FILES];
    bool deep;
} holders_t;

// The process gets each stream and each file that the system lets it have.
int rules_start_other(char *self)
{
#ifdef _WIN32
    const char *args[] = {"rules", "child", "echo", nullptr};

    return (_spawnv(_P_NOWAIT, self, args) == -1);
#else
    char *args[] = {self, "child", "echo", nullptr};
    pid_t child = 0;

    return (posix_spawn(&child, self, nullptr, nullptr, args, environ));
#endif
}

// The paths come in the variables, since the arguments of `main` are not UTF-8
// on Windows.
static const char *const PATHS[FILES] = {"MOSL_LOCK_A", "MOSL_LOCK_B"};

// A command is a letter and the number of a file: `l` locks, `u` unlocks, and
// `s` starts a process with a call that is not of the layer. The end of the
// input ends the child, which keeps its locks.
int rules_holder(int, char **)
{
    os_lock_t *locks[FILES] = {};
    os_lock_t *taken;
    char *paths[FILES] = {os_env_get(PATHS[0]), os_env_get(PATHS[1])};
    char *self = os_get_program_path();
    char line[8];
    size_t file;
    int got;

    if (!paths[0] || !paths[1] || !self)
        return (2);
    while (fgets(line, sizeof(line), stdin)) {
        file = (size_t)(line[1] - '0') % FILES;
        got = 0;
        if (line[0] == 'l') {
            got = os_lock(paths[file], &taken);
            locks[file] = got ? locks[file] : taken;
        } else if (line[0] == 's')
            got = rules_start_other(self);
        else {
            os_unlock(locks[file]);
            locks[file] = nullptr;
        }
        fputc('0' + got, stdout);
        fflush(stdout);
    }
    free(paths[0]);
    free(paths[1]);
    free(self);
    return (0);
}

static int ask(const holders_t *h, size_t who, char what, size_t file)
{
    char line[8];
    const char *bytes = nullptr;
    size_t len = 0;

    snprintf(line, sizeof(line), "%c%zu\n", what, file);
    if (os_process_write(h->children[who], line, strlen(line))
        || os_process_read(h->children[who], RETRY_MOST, &bytes, &len)
        != OS_OUTPUT || len != 1)
        return (-9);
    return (bytes[0] - '0');
}

static int lock(holders_t *h, size_t who, size_t file)
{
    os_lock_t *taken = nullptr;
    int got;

    if (who)
        return (ask(h, who, 'l', file));
    got = os_lock(h->paths[file], &taken);
    if (!got)
        h->mine[file] = taken;
    return (got);
}

static void unlock(holders_t *h, size_t who, size_t file)
{
    h->held[file] = NOBODY;
    if (who) {
        rules_expect(h->run, "an unlock of a child", ask(h, who, 'u', file),
            0);
        return;
    }
    os_unlock(h->mine[file]);
    h->mine[file] = nullptr;
}

static FILE *open_beside(const char *path)
{
#ifdef _WIN32
    wchar_t wide[RULES_PATH];

    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, (int)RULES_PATH))
        return (nullptr);
    return (_wfopen(wide, L"r+b"));
#else
    return (fopen(path, "r+b"));
#endif
}

// On Windows, a lock stops a write through a different handle. On Linux and
// macOS, it does not.
static void check_write(const holders_t *h, size_t file)
{
    FILE *other = open_beside(h->paths[file]);
    bool made = other && fputc('x', other) != EOF && !fflush(other);

    if (other)
        fclose(other);
    rules_reach(h->run, 2);
    rules_expect(h->run, "a write to a locked file", made, !GUARDS);
}

static void step(holders_t *h)
{
    size_t file = rules_below(h->run, FILES);
    size_t who = rules_below(h->run, HOLDERS);
    int holder = h->held[file];

    if (holder != NOBODY && rules_below(h->run, 3) == 0) {
        unlock(h, (size_t)holder, file);
        return;
    }
    rules_reach(h->run, holder == NOBODY ? 0 : 1);
    rules_expect(h->run, "a lock", lock(h, who, file), holder == NOBODY ? 0
        : 1);
    if (holder == NOBODY)
        h->held[file] = (int)who;
    rules_expect(h->run, "the entry of the file of a lock",
        os_path_entry(h->paths[file]), 1);
    if (!h->deep && rules_below(h->run, 3) == 0)
        check_write(h, file);
}

// The end of a process ends its locks, also while a process that it started
// still runs. Windows can take some time for it.
static void check_end(holders_t *h)
{
    os_event_t *pause = os_event_create();
    uint64_t start = os_get_now();
    int got = 1;

    if (h->held[0] != NOBODY)
        unlock(h, (size_t)h->held[0], 0);
    rules_expect(h->run, "a lock of the child that ends", lock(h, 1, 0), 0);
    rules_expect(h->run, "a start of a process by the child", ask(h, 1, 's',
        0), 0);
    rules_reach(h->run, 3);
    if (!h->run->cut)
        os_process_kill(h->children[1]);
    while (got == 1 && pause && os_get_now() - start < (h->run->cut
        ? OS_SECOND / 100 : RETRY_MOST)) {
        got = lock(h, 0, 0);
        os_event_wait(pause, OS_SECOND / 200);
    }
    rules_expect(h->run, "a lock after the end of its process", got, 0);
    os_event_free(pause);
    // The process that the child started still runs. Windows removes no file
    // that a process has from such a lock.
    os_unlock(h->mine[0]);
    h->mine[0] = nullptr;
    rules_expect(h->run, "a remove of the file of the lock",
        os_path_remove(h->paths[0]), 0);
}

// The names are UTF-8. Each second seed has a path past the limit of the
// system.
static void put_paths(holders_t *h)
{
    static char folder[LOCK_PATH];
    char *whole = os_path_whole(h->run->folder);
    size_t at = (size_t)snprintf(folder, sizeof(folder), "%s", whole ? whole
        : "");

    free(whole);
    h->deep = rules_turn(h->run) % 2;
    rules_reach(h->run, h->deep ? 4 : 5);
    for (size_t i = 0; h->deep && i < LEVELS; i++)
        at += (size_t)snprintf(folder + at, sizeof(folder) - at, "/%0200d", 0);
    rules_expect(h->run, "the folder of the locks", os_folder_make(folder),
        0);
    for (size_t i = 0; i < FILES; i++) {
        snprintf(h->paths[i], LOCK_PATH, "%.8000s/\xC3\xA9 \xE2\x82\xAC%zu.lock",
            folder, i);
        h->held[i] = NOBODY;
    }
}

static void start_children(holders_t *h)
{
    static char vars[FILES][LOCK_PATH + 16];
    const char *argv[] = {h->self, "child", "holder", nullptr};
    const char *env[] = {vars[0], vars[1], nullptr};

    for (size_t i = 0; i < FILES; i++)
        snprintf(vars[i], sizeof(vars[i]), "%s=%s", PATHS[i], h->paths[i]);

    for (size_t i = 1; i < HOLDERS; i++) {
        h->children[i] = os_process_start(&(os_process_start_t){
            .argv = argv, .env = env});
        rules_expect(h->run, "a start of a holder", h->children[i] != nullptr,
            1);
    }
}

void rules_check_holders(rules_run_t *run)
{
    static holders_t h;

    h = (holders_t){.run = run, .self = os_get_program_path()};
    put_paths(&h);
    start_children(&h);
    for (uint64_t k = 0; k < STEPS && !run->broken; k++)
        step(&h);
    if (!run->broken)
        check_end(&h);
    for (size_t i = 0; i < FILES; i++)
        os_unlock(h.mine[i]);
    for (size_t i = 1; i < HOLDERS; i++)
        os_process_free(h.children[i]);
    free(h.self);
}
