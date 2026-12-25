/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#else
    #include <fcntl.h>
    #include <unistd.h>
#endif
#include <stdio.h>
#include <string.h>

#include "refusals.h"

constexpr size_t RANGE = 1 << 20;
constexpr size_t FIRST = 1 << 12;
constexpr size_t LATER = 1 << 16;

static int use_range(const refusals_try_t *)
{
    char *base = os_reserve(RANGE, FIRST);
    int got = base ? os_commit(base, LATER) : -1;
    bool good = !got && !base[LATER - 1];

    if (good)
        base[LATER - 1] = 1;
    if (base)
        os_release(base, RANGE);
    return (refusals_kind(got != 0, good));
}

static int use_library(const refusals_try_t *)
{
    void *lib = os_lib_open(FIXTURE_PATH);
    bool symbol = lib && os_lib_get_symbol(lib, "fixture_answer");
    int pinned = symbol ? os_lib_pin(FIXTURE_PATH) : -1;

    if (lib)
        os_lib_close(lib);
    return (refusals_kind(pinned != 0, true));
}

static void put_list(const refusals_try_t *t)
{
    char path[RULES_PATH];

    snprintf(path, sizeof(path), "%s/listed", t->base);
    (void)os_folder_make(path);
    snprintf(path, sizeof(path), "%s/listed/one", t->base);
    (void)os_file_write(path, "", 0, 0);
}

static int list(const refusals_try_t *t)
{
    char path[RULES_PATH];
    const char *name;
    bool is_folder = true;
    bool found = false;
    os_folder_t *f;

    snprintf(path, sizeof(path), "%s/listed", t->base);
    f = os_folder_open(path);
    name = f ? os_folder_read_entry(f, &is_folder) : nullptr;
    found = name && !strcmp(name, "one");
    os_folder_close(f);
    return (refusals_kind(!name, found && !is_folder));
}

#ifdef _WIN32
static int write_to(const char *path, const refusals_try_t *t)
{
    HANDLE kept = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
        0, nullptr);
    int got;

    SetStdHandle(STD_OUTPUT_HANDLE, file);
    got = os_output_write(t->text, t->len);
    SetStdHandle(STD_OUTPUT_HANDLE, kept);
    CloseHandle(file);
    return (got);
}

#else
static int write_to(const char *path, const refusals_try_t *t)
{
    int kept = dup(STDOUT_FILENO);
    int file = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    int got;

    dup2(file, STDOUT_FILENO);
    got = os_output_write(t->text, t->len);
    dup2(kept, STDOUT_FILENO);
    close(kept);
    close(file);
    return (got);
}

#endif

static int write_output(const refusals_try_t *t)
{
    char path[RULES_PATH];
    os_file_info_t info = {};
    int got;

    fflush(stdout);
    snprintf(path, sizeof(path), "%s/output", t->base);
    got = write_to(path, t);
    refusals_end();
    return (refusals_kind(got == -1, !os_get_file_info(path, &info)
        && info.size == t->len));
}

static int catch_signals(const refusals_try_t *)
{
    return (refusals_kind(os_signal_catch("") != 0, !os_signal_is_caught()));
}

static void measure(void *arg)
{
    *(size_t *)arg = os_thread_stack_left();
}

static int measure_stack(const refusals_try_t *)
{
    size_t left = 0;
    os_thread_t *t = os_thread_start(measure, &left, LATER);

    if (t)
        os_thread_join(t);
    return (refusals_kind(!left, left > FIRST));
}

const refusals_op_t REFUSALS_REST[] = {
    {"a range of memory", 11, nullptr, use_range,
        {{"VirtualAlloc", .on = REFUSALS_WINDOWS},
        {"mmap", .on = REFUSALS_POSIX},
        {"mprotect", .on = REFUSALS_POSIX}}},
    {"a library", 11, nullptr, use_library,
        {{"LoadLibraryExW", .on = REFUSALS_WINDOWS},
        {"malloc", .on = REFUSALS_WINDOWS},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS, .may = true},
        {"GetProcAddress", .on = REFUSALS_WINDOWS},
        {"GetModuleHandleExW", .on = REFUSALS_WINDOWS},
        {"dlopen", .on = REFUSALS_POSIX},
        {"dlsym", .on = REFUSALS_POSIX}}},
    {"a list of a folder", 11, put_list, list,
        {{"calloc", .on = REFUSALS_EVERY},
        {"FindNextFileW", .on = REFUSALS_WINDOWS},
        {"readdir", .on = REFUSALS_POSIX}}},
    {"a write to the output", 11, nullptr, write_output,
        {{"GetStdHandle", .on = REFUSALS_WINDOWS},
        {"WriteFile", .on = REFUSALS_WINDOWS},
        {"write", .on = REFUSALS_POSIX}}},
    {"a catch of the signals", 11, nullptr, catch_signals,
        {{"SetConsoleCtrlHandler", .on = REFUSALS_WINDOWS},
        {"signal", .on = REFUSALS_POSIX}}},
    {"a count of the stack", 11, nullptr, measure_stack,
        {{"malloc", .on = REFUSALS_EVERY},
        {"pthread_getattr_np", .on = REFUSALS_LINUX}}},
    {},
};
