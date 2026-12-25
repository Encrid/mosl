/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t COPIES = 5;
constexpr unsigned PINS = 70;
constexpr uint64_t STEPS = 40;
constexpr size_t COPY_MOST = 1 << 25;
constexpr int ANSWER = 42;
constexpr int LEVEL = 100;
static const char *const NOWHERE[] = {"mosl_no_library", "no/such/library",
    "no\\such\\library"};

#ifdef _WIN32
static const char *const BARE[] = {"kernel32", "ntdll.dll", "ws2_32.dll"};
#elifdef __linux__
static const char *const BARE[] = {"libc.so.6", "libm.so.6"};
#else
static const char *const BARE[] = {"libSystem.B.dylib"};
#endif

typedef struct {
    char path[RULES_PATH];
    void *handles[COPIES];
    size_t open;
    bool pinned;
} library_t;

// A folder below more than 260 characters, the old limit of Windows. It has 3 to
// 5 levels of 100 characters.
static void put_deep(rules_run_t *run, char *deep, const char *folder)
{
    size_t at = (size_t)snprintf(deep, RULES_PATH, "%s", folder);

    for (uint64_t i = 0; i < 3 + rules_turn(run) % 3; i++)
        at += (size_t)snprintf(deep + at, RULES_PATH - at, "/%0*d", LEVEL, 0);
    rules_expect(run, "a make of a deep folder", os_folder_make(deep), 0);
}

bool rules_copy(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb");
    char *bytes = malloc(COPY_MOST);
    size_t len = in && bytes ? fread(bytes, 1, COPY_MOST, in) : 0;
    bool made = len && len < COPY_MOST && !os_file_write(to, bytes, len,
        OS_FILE_EXECUTABLE);

    if (in)
        fclose(in);
    free(bytes);
    return (made);
}

static void do_open(rules_run_t *run, library_t *l)
{
    int (*answer)(void) = nullptr;
    void *lib = os_lib_open(l->path);
    void *symbol = lib ? os_lib_get_symbol(lib, "fixture_answer") : nullptr;

    rules_expect(run, "an open of a library", lib != nullptr, 1);
    rules_expect(run, "a symbol of a library", symbol != nullptr, 1);
    if (!lib || !symbol)
        return;
    rules_expect(run, "a symbol that no library has",
        os_lib_get_symbol(lib, "mosl_no_symbol") != nullptr, 0);
    memcpy(&answer, &symbol, sizeof(answer));
    rules_expect(run, "a call of the library", answer(), ANSWER);
    l->handles[l->open++] = lib;
}

static void do_pin(rules_run_t *run, library_t *l)
{
    bool good = l->open || l->pinned;

    if (l->pinned)
        rules_reach(run, l->open ? 2 : 3);
    else
        rules_reach(run, l->open ? 0 : 1);
    rules_expect(run, "a pin", os_lib_pin(l->path), good && !run->cut ? 0
        : -1);
    l->pinned = good;
}

// A process can pin any number of libraries, and each pin stays.
static void check_pins(rules_run_t *run, const char *folder)
{
    char path[RULES_PATH];
    void *lib = nullptr;

    for (unsigned i = 0; i < 2 * PINS && !run->broken; i++) {
        snprintf(path, sizeof(path), "%s/pin_%u%s", folder, i % PINS,
            BUILT_SUFFIX);
        if (i < PINS) {
            rules_expect(run, "a copy of a library to pin",
                rules_copy(FIXTURE_PATH, path), 1);
            lib = os_lib_open(path);
        }
        rules_expect(run, "a pin of 1 of many libraries", os_lib_pin(path), 0);
        if (i < PINS && lib)
            os_lib_close(lib);
    }
}

// On Windows, a library finds the library that it needs in its own folder,
// also when no other place of the search has it.
static void check_beside(rules_run_t *run, const char *folder)
{
    library_t needs = {};
    char path[RULES_PATH];

    snprintf(path, sizeof(path), "%s/beside", folder);
    rules_expect(run, "the folder of 2 libraries", os_folder_make(path), 0);
    snprintf(needs.path, RULES_PATH, "%s/needs%s", path, BUILT_SUFFIX);
    rules_expect(run, "a copy of a library that needs another one",
        rules_copy(FIXTURE_NEEDS_PATH, needs.path), 1);
#ifdef _WIN32
    rules_expect(run, "an open with no library beside",
        os_lib_open(needs.path) != nullptr, 0);
#endif
    snprintf(path, sizeof(path), "%s/beside/%s", folder,
        strrchr(FIXTURE_TWO_PATH, '/') + 1);
    rules_expect(run, "a copy of the library beside",
        rules_copy(FIXTURE_TWO_PATH, path), 1);
    // Windows gives this name to a byte that is not UTF-8.
    snprintf(path, sizeof(path), "%s/beside/\xEF\xBF\xBD%s", folder,
        BUILT_SUFFIX);
    rules_expect(run, "a copy of a library with a name of UTF-8",
        rules_copy(FIXTURE_TWO_PATH, path), 1);
    snprintf(path, sizeof(path), "%s/beside/\xFF%s", folder, BUILT_SUFFIX);
    rules_expect(run, "an open of a library by a path that is not UTF-8",
        os_lib_open(path) != nullptr, 0);
#ifdef _WIN32
    do_open(run, &needs);
    if (needs.open)
        os_lib_close(needs.handles[0]);
#endif
}

// The search of the system finds a bare name, and a path would not.
static void check_bare(rules_run_t *run)
{
    const char *name = BARE[rules_below(run, sizeof(BARE) / sizeof(*BARE))];
    void *lib = os_lib_open(name);

    rules_expect(run, "an open of a library by its bare name", lib != nullptr,
        1);
    if (!lib)
        return;
    rules_expect(run, "a pin of a library by its bare name", os_lib_pin(name),
        0);
    os_lib_close(lib);
}

static void check_nowhere(rules_run_t *run)
{
    char name[RULES_NAME] = {};
    const char *none = NOWHERE[rules_below(run, 3)];

    memset(name, 'a', 300 + rules_below(run, 200));
    rules_expect(run, "an open of a long name", os_lib_open(name) != nullptr,
        0);
    rules_expect(run, "a pin of a long name", os_lib_pin(name), -1);
    rules_expect(run, "an open of a name that is not there",
        os_lib_open(none) != nullptr, 0);
    rules_expect(run, "a pin of a name that is not there", os_lib_pin(none),
        -1);
}

void rules_check_libraries(rules_run_t *run)
{
    library_t libs[COPIES] = {};
    char *folder = os_path_whole(run->folder);
    char deep[RULES_PATH];
    library_t *l;
    uint64_t op;

    if (folder)
        put_deep(run, deep, folder);
    for (size_t i = 0; folder && i < COPIES; i++) {
        snprintf(libs[i].path, RULES_PATH, "%s/lib_%zu%s", i % 2 ? deep
            : folder, i, BUILT_SUFFIX);
        rules_expect(run, "a copy of the library", rules_copy(FIXTURE_PATH,
            libs[i].path),
            1);
    }
    for (uint64_t k = 0; k < STEPS && !run->broken; k++) {
        l = &libs[k < COPIES ? k : rules_below(run, COPIES)];
        op = rules_below(run, 3);
        if (op == 0 && l->open < COPIES)
            do_open(run, l);
        else if (op == 1 && l->open)
            os_lib_close(l->handles[--l->open]);
        else
            do_pin(run, l);
    }
    for (size_t i = 0; i < COPIES; i++) {
        while (libs[i].open)
            os_lib_close(libs[i].handles[--libs[i].open]);
    }
    if (folder && !run->cut && rules_turn(run) % 16 == 0)
        check_pins(run, folder);
    if (folder) {
        check_beside(run, folder);
        check_beside(run, deep);
    }
    check_bare(run);
    check_nowhere(run);
    free(folder);
}
