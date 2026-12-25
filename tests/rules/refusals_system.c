/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "refusals.h"

constexpr size_t STACK = 1 << 16;
constexpr uint64_t WAIT = 5 * OS_SECOND;
static char kept_path[32768];

static void put_variable(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

static int free_text(char *text, bool good)
{
    bool made = text != nullptr;

    free(text);
    return (refusals_kind(!made, good));
}

static void put_value(const refusals_try_t *)
{
    put_variable("MOSL_REFUSED", "a value");
}

static int get_value(const refusals_try_t *)
{
    char *text = os_env_get("MOSL_REFUSED");

    return (free_text(text, text && !strcmp(text, "a value")));
}

static void put_program(const refusals_try_t *t)
{
    const char *path = getenv("PATH");
    char file[RULES_PATH];

#ifdef _WIN32
    put_variable("PATHEXT", ".EXE");
    snprintf(file, sizeof(file), "%s/tool.EXE", t->base);
#else
    snprintf(file, sizeof(file), "%s/tool", t->base);
#endif
    snprintf(kept_path, sizeof(kept_path), "%s", path ? path : "");
    (void)os_file_write(file, "", 0, OS_FILE_EXECUTABLE);
    put_variable("PATH", t->base);
}

static int find_program(const refusals_try_t *)
{
    char *text = os_path_find("tool");

    put_variable("PATH", kept_path);
    return (free_text(text, text && strstr(text, "tool")));
}

static int get_program(const refusals_try_t *)
{
    char *text = os_get_program_path();

    return (free_text(text, text && strstr(text, "rules")));
}

static int get_whole(const refusals_try_t *)
{
    char *text = os_path_whole(".");

    return (free_text(text, text && (text[0] == '/' || text[1] == ':')));
}

static void put_base(const refusals_try_t *)
{
    put_variable("XDG_DATA_HOME", "/data");
    put_variable("HOME", "/home");
}

static int get_base(const refusals_try_t *)
{
    char *text = os_folder_base(OS_FOLDER_LOCAL);

    return (free_text(text, text && strlen(text) > 1));
}

static int get_port(const refusals_try_t *)
{
    int port = os_get_free_port();

    return (refusals_kind(port == -1, port > 0 && port < 65536));
}

static int get_count(const refusals_try_t *)
{
    uint32_t count = os_get_processor_count();

    return (refusals_kind(!count, count > 0));
}

static int make_event(const refusals_try_t *)
{
    os_event_t *e = os_event_create();
    uint64_t start = os_get_now();

    if (e) {
        os_event_set(e);
        os_event_wait(e, WAIT);
    }
    os_event_free(e);
    return (refusals_kind(!e, os_get_now() - start < WAIT));
}

static int make_mutex(const refusals_try_t *)
{
    os_mutex_t *m = os_mutex_create();

    if (m) {
        os_mutex_lock(m);
        os_mutex_unlock(m);
    }
    os_mutex_free(m);
    return (refusals_kind(!m, true));
}

static void set_seven(void *arg)
{
    *(int *)arg = 7;
}

static int start_thread(const refusals_try_t *)
{
    int value = 0;
    os_thread_t *t = os_thread_start(set_seven, &value, STACK);

    if (t)
        os_thread_join(t);
    return (refusals_kind(!t && !value, value == 7));
}

static void put_folders(const refusals_try_t *t)
{
    char path[RULES_PATH];

    for (int i = 0; t->turn == 1 && i < 20; i++) {
        snprintf(path, sizeof(path), "%s/watched/f%d", t->base, i);
        (void)os_folder_make(path);
    }
}

static int start_watch(const refusals_try_t *t)
{
    char path[RULES_PATH];
    const char *name = nullptr;
    os_watch_t *w;
    int took;

    snprintf(path, sizeof(path), "%s/watched", t->base);
    w = os_watch_start(path, 2);
    took = w ? os_watch_take(w, &name) : 0;
    os_watch_stop(w);
    return (refusals_kind(!w, took >= 0));
}

const refusals_op_t REFUSALS_SYSTEM[] = {
    {"a value of a variable", 4, put_value, get_value,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"GetEnvironmentVariableW", .on = REFUSALS_WINDOWS},
        {"strdup", .on = REFUSALS_POSIX}}},
    {"a find of a program", 4, put_program, find_program,
        {{"malloc", .on = REFUSALS_EVERY},
        {"GetEnvironmentVariableW", .on = REFUSALS_WINDOWS},
        {"GetFileAttributesW", .on = REFUSALS_WINDOWS},
        {"GetFullPathNameW"},
        {"realpath", .on = REFUSALS_POSIX}}},
    {"a path of the program", 4, nullptr, get_program,
        {{"malloc", .on = REFUSALS_EVERY},
        {"realloc", .on = REFUSALS_LINUX},
        {"GetModuleFileNameW", .on = REFUSALS_WINDOWS},
        {"readlink", .on = REFUSALS_LINUX},
        {"_NSGetExecutablePath", .on = REFUSALS_MACOS},
        {"realpath", .on = REFUSALS_MACOS}}},
    {"a whole path", 4, nullptr, get_whole,
        {{"malloc", .on = REFUSALS_WINDOWS},
        {"MultiByteToWideChar", .on = REFUSALS_WINDOWS},
        {"WideCharToMultiByte", .on = REFUSALS_WINDOWS},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS},
        {"realpath", .on = REFUSALS_POSIX}}},
    {"a base folder", 4, put_base, get_base,
        {{"malloc", .on = REFUSALS_EVERY},
        {"LoadLibraryW", .on = REFUSALS_WINDOWS},
        {"GetProcAddress", .on = REFUSALS_WINDOWS},
        {"SHGetKnownFolderPath", .on = REFUSALS_WINDOWS}}},
    {"a free port", 5, nullptr, get_port,
        {{"LoadLibraryW", .on = REFUSALS_WINDOWS},
        {"GetProcAddress", .on = REFUSALS_WINDOWS},
        {"WSAStartup", .on = REFUSALS_WINDOWS},
        {"socket", .on = REFUSALS_EVERY},
        {"bind", .on = REFUSALS_EVERY},
        {"getsockname", .on = REFUSALS_EVERY}}},
    {"a count of the processors", 4, nullptr, get_count,
        {{"GetProcessAffinityMask", .on = REFUSALS_WINDOWS, .may = true},
        {"GetActiveProcessorCount", .may = true},
        {"sched_getaffinity", .on = REFUSALS_LINUX, .may = true},
        {"sysconf", .on = REFUSALS_POSIX, .most = 1,
            .also = "sched_getaffinity=1"}}},
    {"an event", 6, nullptr, make_event,
        {{"malloc", .on = REFUSALS_EVERY},
        {"CreateEventA", .on = REFUSALS_WINDOWS},
        {"pthread_mutex_init", .on = REFUSALS_POSIX},
        {"pthread_cond_init", .on = REFUSALS_POSIX}}},
    {"a mutex", 6, nullptr, make_mutex,
        {{"malloc", .on = REFUSALS_EVERY},
        {"pthread_mutex_init", .on = REFUSALS_POSIX}}},
    {"a start of a thread", 6, nullptr, start_thread,
        {{"malloc", .on = REFUSALS_EVERY},
        {"CreateThread", .on = REFUSALS_WINDOWS},
        {"pthread_attr_setstacksize", .on = REFUSALS_POSIX},
        {"pthread_create", .on = REFUSALS_POSIX}}},
    {"a start of a watch", 8, put_folders, start_watch,
        {{"calloc", .on = REFUSALS_EVERY},
        {"malloc", .on = REFUSALS_LINUX},
        {"realloc", .on = REFUSALS_LINUX},
        {"GetFinalPathNameByHandleW", .on = REFUSALS_WINDOWS},
        {"CreateFileW", .on = REFUSALS_WINDOWS},
        {"ReadDirectoryChangesW", .on = REFUSALS_WINDOWS, .most = 2},
        {"GetFullPathNameW", .on = REFUSALS_WINDOWS},
        {"inotify_init1", .on = REFUSALS_LINUX},
        {"inotify_add_watch", .on = REFUSALS_LINUX},
        {"os_path_whole", .on = REFUSALS_POSIX},
        {"os_folder_open", .on = REFUSALS_POSIX},
        {"os_mutex_create", .on = REFUSALS_MACOS},
        {"os_lib_open", .on = REFUSALS_MACOS},
        {"os_lib_get_symbol", .on = REFUSALS_MACOS},
        {"os_core_string", .on = REFUSALS_MACOS},
        {"os_core_array", .on = REFUSALS_MACOS},
        {"os_core_create", .on = REFUSALS_MACOS},
        {"os_core_start", .on = REFUSALS_MACOS}}},
    {},
};
