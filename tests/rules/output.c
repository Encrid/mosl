/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#else
    #include <errno.h>
    #include <pthread.h>
    #include <signal.h>
    #include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "rules.h"

constexpr size_t TEXT_MOST = 1 << 18;
constexpr size_t CELLS = 60;
constexpr unsigned STATES = 6;

typedef enum {
    STATE_PIPE,
    STATE_CONSOLE,
    STATE_CLOSED,
    STATE_NONE,
    STATE_CAUGHT,
    STATE_PENDING,
} state_t;

static const char *const PARTS[] = {"\n", "\r\n", "\xC3\xA9", "\xCE\xA9",
    "\xD0\xB6", "a", " ", "~"};

// The child and its parent make the same text from the same number. The text
// of a console has no line end, and each character has 1 cell.
static size_t make_text(char *text, uint64_t number, bool console)
{
    rules_run_t run = {.state = number};
    size_t most = 1 + rules_below(&run, console ? CELLS : TEXT_MOST);
    size_t first = console ? 2 : 0;
    size_t len = 0;
    const char *part;

    for (size_t i = 0; i < most && len + 3 < TEXT_MOST; i++) {
        part = PARTS[first + rules_below(&run, 8 - first)];
        memcpy(text + len, part, strlen(part));
        len += strlen(part);
    }
    return (len);
}

#ifdef _WIN32
static HANDLE open_screen(void)
{
    typedef HRESULT (WINAPI *alloc_t)(void *options, int *result);
    struct { int mode; BOOL use_show; WORD show; } hidden = {2, FALSE, 0};
    alloc_t alloc = (alloc_t)(void *)GetProcAddress(
        GetModuleHandleW(L"kernel32.dll"), "AllocConsoleWithOptions");
    int result = 0;

    FreeConsole();
    if (!alloc || alloc(&hidden, &result) < 0)
        AllocConsole();
    return (CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
        nullptr));
}

static bool is_refused(const char *call, unsigned at)
{
    int wrote;
    bool refused;

    rules_refuse(call, at);
    wrote = os_output_write("x", 1);
    refused = rules_is_refused();
    rules_plan("");
    return (wrote == (refused ? -1 : 0));
}

static int tell_console(const char *text, size_t len)
{
    HANDLE screen = open_screen();
    CONSOLE_SCREEN_BUFFER_INFO info = {};
    wchar_t want[CELLS + 1] = {};
    wchar_t shown[CELLS + 1] = {};
    int count = MultiByteToWideChar(CP_UTF8, 0, text, (int)len, want, CELLS);
    DWORD got = 0;

    SetStdHandle(STD_OUTPUT_HANDLE, screen);
    if (!GetConsoleScreenBufferInfo(screen, &info)
        || os_output_write("", 0) || os_output_write(text, len))
        return (2);
    ReadConsoleOutputCharacterW(screen, shown, (DWORD)count,
        info.dwCursorPosition, &got);
    if (got != (DWORD)count || wmemcmp(shown, want, (size_t)count))
        return (3);
    return (is_refused("WriteConsoleW", 1) && is_refused("malloc", 1)
        && is_refused("MultiByteToWideChar", 1)
        && is_refused("MultiByteToWideChar", 2) ? 0 : 4);
}

static int tell_state(state_t state)
{
    HANDLE pipe[2] = {};

    if (state == STATE_CAUGHT && os_signal_catch("caught\n"))
        return (5);
    CreatePipe(&pipe[0], &pipe[1], nullptr, 0);
    CloseHandle(pipe[0]);
    SetStdHandle(STD_OUTPUT_HANDLE, state == STATE_NONE ? nullptr : pipe[1]);
    return (os_output_write("x", 1) == -1 ? 0 : 6);
}
#else
static int tell_console(const char *text, size_t len)
{
    return (freopen("/dev/null", "w", stdout) && !os_output_write(text, len)
        ? 0 : 2);
}

static bool is_pending(void)
{
    sigset_t waiting;

    sigemptyset(&waiting);
    sigpending(&waiting);
    return (sigismember(&waiting, SIGPIPE) == 1);
}

static int tell_state(state_t state)
{
    int pipe_ends[2] = {-1, -1};
    sigset_t only;

    sigemptyset(&only);
    sigaddset(&only, SIGPIPE);
    if (state == STATE_CAUGHT && os_signal_catch("caught\n"))
        return (5);
    if (state == STATE_PENDING) {
        pthread_sigmask(SIG_BLOCK, &only, nullptr);
        raise(SIGPIPE);
    }
    if (pipe(pipe_ends))
        return (7);
    close(pipe_ends[0]);
    dup2(pipe_ends[1], STDOUT_FILENO);
    if (state == STATE_NONE)
        close(STDOUT_FILENO);
    if (os_output_write("x", 1) != -1)
        return (6);
    if (state == STATE_CAUGHT) {
        errno = 0;
        raise(SIGTERM);
        if (errno)
            return (10);
    }
    return (is_pending() == (state == STATE_PENDING) ? 0 : 8);
}
#endif

int rules_out(int argc, char **argv)
{
    static char text[TEXT_MOST];
    state_t state = argc == 5 ? (state_t)atoi(argv[3]) : STATE_NONE;
    size_t len;

    if (argc != 5)
        return (9);
    if (state > STATE_CONSOLE)
        return (tell_state(state));
    len = make_text(text, strtoull(argv[4], nullptr, 10),
        state == STATE_CONSOLE);
    if (state == STATE_CONSOLE)
        return (tell_console(text, len));
    rules_end_early(nullptr, "write");
    return (os_output_write(text, len) ? 1 : 0);
}

static void check_state(rules_run_t *run, state_t state)
{
    static char want[TEXT_MOST];
    uint64_t number = rules_next(run);
    size_t len = state == STATE_PIPE ? make_text(want, number, false) : 0;
    char *self = os_get_program_path();
    char which[8];
    char text[32];
    const char *argv[] = {self, "child", "out", which, text, nullptr};
    const char *bytes = nullptr;
    size_t at = 0;
    size_t got = 0;
    int64_t status = -1;
    bool same = true;
    os_process_t *p;

    snprintf(which, sizeof(which), "%u", (unsigned)state);
    snprintf(text, sizeof(text), "%llu", (unsigned long long)number + run->cut);
    p = self ? os_process_start(&(os_process_start_t){.argv = argv}) : nullptr;
    free(self);
    if (!rules_expect(run, "a start of a child that writes", p != nullptr, 1))
        return;
    while (os_process_read(p, OS_FOREVER, &bytes, &got) == OS_OUTPUT) {
        same = same && at + got <= len && !memcmp(want + at, bytes, got);
        at += got;
    }
    rules_took(run, state);
    rules_took(run, at);
    rules_expect(run, "the wait for the child", os_process_wait(p, OS_FOREVER,
        &status), 0);
    rules_expect(run, "the status of the output", status, 0);
    rules_expect(run, "the bytes of the output", same && at == len, 1);
    os_process_free(p);
}

void rules_check_output(rules_run_t *run)
{
    unsigned state = 1 + (unsigned)(rules_turn(run) % (STATES - 1));

    rules_reach(run, state);
    rules_reach(run, 0);
    check_state(run, STATE_PIPE);
    check_state(run, (state_t)state);
}
