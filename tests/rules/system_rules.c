/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#else
    #include <unistd.h>
#endif
#ifdef __linux__
    #include <sched.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr unsigned BASES = 16;
constexpr unsigned COUNTS = 4;
constexpr unsigned PORTS = 2;

// The state 0 has no variable, 1 an empty one, 2 a relative path and 3 a whole
// path.
static const char *const VALUES[] = {nullptr, "", "data/x", "/mosl a/x"};

#ifdef _WIN32
// The user can move the 2 folders. Windows then keeps the path in the registry.
static bool find_moved(char *want, uint32_t kind)
{
    wchar_t wide[RULES_PATH];
    DWORD size = sizeof(wide);

    return (!RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows"
        L"\\CurrentVersion\\Explorer\\User Shell Folders",
        kind == OS_FOLDER_USER ? L"{4C5C32FF-BB9D-43B0-B5B4-2D72E54EAAA4}"
        : L"Local AppData", RRF_RT_REG_SZ, nullptr, wide, &size)
        && WideCharToMultiByte(CP_UTF8, 0, wide, -1, want, RULES_PATH, nullptr,
            nullptr));
}

static bool want_base(char *want, uint32_t kind, uint64_t, uint64_t)
{
    char *top = os_env_get(kind == OS_FOLDER_USER ? "USERPROFILE"
        : "LOCALAPPDATA");

    if (!find_moved(want, kind))
        snprintf(want, RULES_PATH, "%s%s", top ? top : "",
            kind == OS_FOLDER_USER ? "\\Saved Games" : "");
    free(top);
    return (true);
}
#else
static bool want_base(char *want, uint32_t, uint64_t data, uint64_t home)
{
    #ifdef __APPLE__
    constexpr char REST[] = "/Library/Application Support";

    data = 0;
    #else
    constexpr char REST[] = "/.local/share";
    #endif
    if (data == 3)
        snprintf(want, RULES_PATH, "%s", VALUES[data]);
    else
        snprintf(want, RULES_PATH, "%s%s", home == 3 ? VALUES[home] : "",
            REST);
    return (data == 3 || home == 3);
}
#endif

static void check_base(rules_run_t *run)
{
    uint32_t kind = OS_FOLDER_USER + (uint32_t)rules_below(run, 2);
    uint64_t data = rules_below(run, 4);
    uint64_t home = rules_below(run, 4);
    char want[RULES_PATH];
    bool good = want_base(want, kind, data, home);
    char *got;

    rules_reach(run, (unsigned)data);
    rules_reach(run, 4 + (unsigned)home);
    rules_put("XDG_DATA_HOME", VALUES[data]);
    rules_put("HOME", VALUES[home]);
    got = os_folder_base(run->cut ? 0 : kind);
    rules_expect(run, "a base folder", got != nullptr, good);
    if (got && good)
        rules_expect(run, "the path of the base folder", strcmp(got, want), 0);
    free(got);
}

static void check_bases(rules_run_t *run)
{
    char *home = os_env_get("HOME");
    char *data = os_env_get("XDG_DATA_HOME");

    for (unsigned i = 0; i < BASES; i++)
        check_base(run);
    rules_put("HOME", home);
    rules_put("XDG_DATA_HOME", data);
    free(home);
    free(data);
}

// Limits the process to some of its processors, and gives their count. On
// macOS, no call limits a process.
#ifdef _WIN32
static const char *const COUNT_CALL = "GetProcessAffinityMask";

static uint32_t limit(rules_run_t *run, bool back)
{
    static DWORD_PTR all;
    DWORD_PTR system = 0;
    DWORD_PTR some = 0;

    if (!all)
        GetProcessAffinityMask(GetCurrentProcess(), &all, &system);
    some = back ? all : all & rules_next(run);
    some = some ? some : all;
    SetProcessAffinityMask(GetCurrentProcess(), some);
    return ((uint32_t)__builtin_popcountg(some));
}

static uint32_t get_online(void)
{
    return ((uint32_t)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
}
#elif defined(__linux__)
static const char *const COUNT_CALL = "sched_getaffinity";

static uint32_t limit(rules_run_t *run, bool back)
{
    static cpu_set_t all;
    cpu_set_t some;

    if (!CPU_COUNT(&all))
        sched_getaffinity(0, sizeof(all), &all);
    CPU_ZERO(&some);
    for (int i = 0; i < CPU_SETSIZE; i++) {
        if (CPU_ISSET(i, &all) && (back || rules_below(run, 2)))
            CPU_SET(i, &some);
    }
    some = CPU_COUNT(&some) ? some : all;
    sched_setaffinity(0, sizeof(some), &some);
    return ((uint32_t)CPU_COUNT(&some));
}
#else
static const char *const COUNT_CALL = "none";

static uint32_t limit(rules_run_t *, bool)
{
    return ((uint32_t)sysconf(_SC_NPROCESSORS_ONLN));
}
#endif

#ifndef _WIN32
static uint32_t get_online(void)
{
    return ((uint32_t)sysconf(_SC_NPROCESSORS_ONLN));
}
#endif

static void check_counts(rules_run_t *run)
{
    uint32_t want;
    uint32_t got;

    for (unsigned i = 0; i < COUNTS; i++) {
        want = limit(run, i == 0);
        rules_expect(run, "the processors of the process",
            os_get_processor_count(), want);
        rules_refuse(COUNT_CALL, 1);
        got = os_get_processor_count();
        want = rules_is_refused() ? get_online() : want;
        rules_plan("");
        rules_expect(run, "the processors after a refused call", got, want);
    }
    limit(run, true);
}

// A different program can take the port first, so a second port can stand in.
static void check_ports(rules_run_t *run)
{
    os_address_t at = RULES_LOOPBACK;
    os_socket_t *s = nullptr;
    int port;

    for (unsigned i = 0; !s && i < PORTS; i++) {
        port = os_get_free_port();
        rules_expect(run, "a free port", port > 0 && port < 65536, 1);
        at.port = (uint16_t)port;
        s = os_tcp_listen(&at, 1);
    }
    rules_expect(run, "a listener at the free port", s != nullptr, 1);
    os_socket_close(s);
}

void rules_check_system(rules_run_t *run)
{
    check_bases(run);
    check_counts(run);
    check_ports(run);
}
