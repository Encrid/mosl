/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #include <io.h>
    #include <windows.h>
#else
    #include <fcntl.h>
    #include <signal.h>
    #include <unistd.h>
#endif
#ifdef __linux__
    #include <linux/filter.h>
    #include <linux/seccomp.h>
    #include <stddef.h>
    #include <sys/prctl.h>
    #include <sys/syscall.h>
#endif
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t STARTERS = 4;
constexpr unsigned FAILS = 32;
constexpr uint64_t PARTS = 4;
constexpr size_t STREAMS = 3;
constexpr size_t SAID = 4096;
constexpr size_t INPUT_MOST = 1 << 22;
constexpr uint64_t BRIEF = OS_SECOND / 100;
constexpr size_t FULL = 1 << 18;
constexpr uint64_t REST = 125;
constexpr uint64_t SHORT_MOST = OS_SECOND / 250;
constexpr uint64_t SHARED_MOST = 2 * OS_SECOND;
constexpr uint64_t LEFT_MOST = 30 * OS_SECOND;
// 2^32 ms
constexpr uint64_t WAIT_WRAP = 0x1'0000'0000 * 1'000'000;

#ifdef _WIN32
constexpr bool WINDOWS = true;
constexpr uint64_t MS = OS_SECOND / 1000;
#else
constexpr bool WINDOWS = false;
#endif

// The call that waits for the end of a child.
#ifdef __APPLE__
static const char *const END_CALL = "kevent";
#else
static const char *const END_CALL = "poll";
#endif

typedef struct {
    rules_run_t *run;
    char self[RULES_PATH];
    char folder[RULES_PATH];
    char name[RULES_NAME];
} edges_t;

typedef enum {
    ACT_READ,
    ACT_WRITE,
    ACT_WAIT,
    ACTS,
} act_t;

typedef struct {
    os_process_t *p;
    int result;
    act_t act;
    uint64_t nanos;
    atomic_bool began;
} job_t;

typedef struct {
    const char *self;
    unsigned number;
    int broken;
} starter_t;

// Gives the output of a child, or the text `none` for no start.
static void take(const os_process_start_t *with, const char *input, char *said)
{
    os_process_t *p = os_process_start(with);
    const char *bytes = nullptr;
    size_t len = 0;
    size_t at = 0;
    int64_t status = 0;

    snprintf(said, SAID, "none");
    if (!p)
        return;
    if (input && os_process_write(p, input, strlen(input)))
        at = SAID;
    os_process_close(p, OS_INPUT);
    while (os_process_read(p, OS_FOREVER, &bytes, &len) > 0) {
        if (at + len < SAID)
            memcpy(said + at, bytes, len);
        at += len;
    }
    said[at < SAID ? at : 0] = '\0';
    if (os_process_wait(p, OS_FOREVER, &status) || status)
        snprintf(said, SAID, "status %d", (int)status);
    os_process_free(p);
}

static void expect_said(const edges_t *e, const char *what,
    const os_process_start_t *with, const char *want)
{
    char said[SAID];

    take(with, nullptr, said);
    rules_expect(e->run, what, strcmp(said, want), 0);
}

// The start of a process in a folder that is not there fails, whenever a signal
// comes. The system tells it only after the process began.
static void check_failed(const edges_t *e)
{
    const char *argv[] = {e->self, "child", "said", "0", nullptr};
    os_process_t *p = nullptr;

    for (unsigned i = 0; i < FAILS && !p; i++)
        p = os_process_start(&(os_process_start_t){.argv = argv,
            .folder = "mosl_none"});
    rules_expect(e->run, "a start in a folder that is not there", p != nullptr,
        0);
    os_process_free(p);
}

// A name with no separator is found on the PATH. A relative path starts in
// the folder of the process, or in the folder of the caller if there is none.
static void check_names(const edges_t *e)
{
    char mark[16];
    char want[17];
    char name[RULES_PATH];
    const char *argv[] = {e->name, "child", "said", mark, nullptr};
    os_process_start_t with = {.argv = argv};
    char *kept = os_env_get("PATH");
    char *here = os_path_whole(".");
    unsigned number = (unsigned)rules_below(e->run, 100'000);

    snprintf(want, sizeof(want), "=%u", number);
    snprintf(mark, sizeof(mark), "%u", number + e->run->cut);
    rules_put("PATH", e->folder);
    expect_said(e, "a start of a name of the PATH", &with, want);
    rules_put("PATH", kept);
    snprintf(name, sizeof(name), "./%s", e->name);
    argv[0] = name;
    with.folder = e->folder;
    expect_said(e, "a start of a path in the folder", &with, want);
    with.folder = nullptr;
    expect_said(e, "a start of a path that is not there", &with, "none");
    if (here && !os_folder_set(e->folder)) {
        expect_said(e, "a start in the folder of the caller", &with, want);
        rules_expect(e->run, "a set of the folder", os_folder_set(here), 0);
    }
    check_failed(e);
    snprintf(name, sizeof(name), "/%s", e->name);
    with.folder = e->folder;
    expect_said(e, "a start of a path from the root", &with, "none");
    argv[0] = nullptr;
    expect_said(e, "a start of no program", &with, "none");
    free(kept);
    free(here);
}

// The names of variables have no case on Windows, and their case on Linux and
// macOS.
static void check_case(const edges_t *e)
{
    const char *argv[] = {e->self, "child", "shown", "MOSL_CASE_A",
        "MOSL_CASE_B", nullptr};
    const char *env[] = {"mosl_case_a=new", nullptr};
    const char *unset[] = {"mosl_case_b", nullptr};
    os_process_start_t with = {.argv = argv, .env = env, .unset = unset};

    rules_put("MOSL_CASE_A", "old");
    rules_put("MOSL_CASE_B", "old");
    expect_said(e, "the case of the names of variables", &with, WINDOWS
        ? "new;none;" : "old;old;");
    rules_put("MOSL_CASE_A", nullptr);
    rules_put("MOSL_CASE_B", nullptr);
}

static void start_some(void *arg)
{
    starter_t *s = arg;
    char mark[16];
    char want[17];
    char said[SAID];
    const char *argv[] = {s->self, "child", "said", mark, nullptr};

    for (unsigned i = 0; i < 2; i++) {
        snprintf(mark, sizeof(mark), "%u", s->number * 10 + i);
        snprintf(want, sizeof(want), "=%s", mark);
        take(&(os_process_start_t){.argv = argv}, nullptr, said);
        s->broken += strcmp(said, want) != 0;
    }
}

static void check_crowd(const edges_t *e)
{
    starter_t starters[STARTERS] = {};
    os_thread_t *threads[STARTERS] = {};
    size_t count = 2 + rules_below(e->run, STARTERS - 1);

    for (size_t i = 0; i < count; i++) {
        starters[i] = (starter_t){e->self, (unsigned)i, 0};
        threads[i] = os_thread_start(start_some, &starters[i], RULES_STACK);
    }
    for (size_t i = 0; i < count; i++) {
        if (threads[i])
            os_thread_join(threads[i]);
        rules_expect(e->run, "the starts of a thread", threads[i]
            ? starters[i].broken : -1, 0);
    }
}

static void wait_job(void *arg)
{
    job_t *job = arg;
    const char *bytes = nullptr;
    char *input = calloc(INPUT_MOST, 1);
    size_t len = 0;
    int64_t status = 0;

    atomic_store(&job->began, true);
    if (job->act == ACT_WAIT)
        job->result = os_process_wait(job->p, job->nanos, &status);
    else if (job->act == ACT_WRITE)
        job->result = input ? os_process_write(job->p, input, INPUT_MOST) : -9;
    else
        job->result = os_process_read(job->p, job->nanos, &bytes, &len);
    free(input);
}

// Gives OS_FOREVER, a time that has only some ms past a multiple of 2^32 ms, or
// a time so long that its sum with the clock is past UINT64_MAX.
static uint64_t get_long(rules_run_t *run)
{
    uint64_t kind = rules_below(run, 4);

    if (!kind)
        return (OS_FOREVER);
    if (kind == 1)
        return ((1 + rules_below(run, 4)) * WAIT_WRAP + rules_below(run,
            SHORT_MOST));
    return (OS_FOREVER - 1 - rules_below(run, os_get_now() / 2));
}

// Waits until the child has started a process that keeps its streams.
static bool is_ready(os_process_t *p)
{
    const char *bytes = nullptr;
    size_t len = 0;

    return (p && os_process_read(p, OS_FOREVER, &bytes, &len) == OS_OUTPUT);
}

// With `on`, the timer of rules_ring interrupts the other thread of the program,
// and not this one.
#ifdef _WIN32
static void pass_ring(bool)
{
}
#else
static void pass_ring(bool on)
{
    sigset_t ring;

    sigemptyset(&ring);
    sigaddset(&ring, SIGALRM);
    pthread_sigmask(on ? SIG_BLOCK : SIG_UNBLOCK, &ring, nullptr);
}
#endif

// A kill from this thread ends a read, a write or a wait of a different
// thread, and no time ends it before. The child reads and writes nothing.
// With `shares`, a process that the child started keeps its output open, and
// the kill must end the read all the same.
static void check_killed(const edges_t *e, act_t act, bool shares)
{
    static const char *const WHAT[ACTS] = {"a read that a kill ends",
        "a write that a kill ends", "a wait that a kill ends"};
    const char *argv[] = {e->self, "child", "stall", shares ? "shares"
        : nullptr, nullptr};
    job_t job = {.act = act, .result = -8,
        .nanos = shares ? SHARED_MOST : get_long(e->run),
        .p = os_process_start(&(os_process_start_t){.argv = argv})};
    os_event_t *pause = os_event_create();
    bool ready = job.p && (!shares || is_ready(job.p));
    os_thread_t *t = ready && pause ? os_thread_start(wait_job, &job,
        RULES_STACK) : nullptr;

    rules_expect(e->run, "a start of a thread that waits", t != nullptr, 1);
    pass_ring(true);
    while (t && !atomic_load(&job.began))
        continue;
    if (pause)
        os_event_wait(pause, BRIEF);
    if (job.p)
        os_process_kill(job.p);
    if (t)
        os_thread_join(t);
    pass_ring(false);
    rules_expect(e->run, WHAT[act], job.result, act == ACT_WRITE ? -1 : 0);
    os_process_free(job.p);
    os_process_free(nullptr);
    os_event_free(pause);
}

static void end_early(const edges_t *e, bool early, unsigned kind)
{
    if (early && (!WINDOWS || rules_is_refused()))
        rules_reach(e->run, kind);
    rules_plan("");
}

// A read and a wait of a child that does nothing end by their time, and not
// before it, also when Windows ends each second one early.
static void check_short(const edges_t *e)
{
    const char *argv[] = {e->self, "child", "stall", nullptr};
    os_process_t *p = os_process_start(&(os_process_start_t){.argv = argv});
    const char *bytes = nullptr;
    size_t len = 0;
    int64_t status = 0;
    uint64_t nanos;
    uint64_t start;

    rules_expect(e->run, "a start of a child that stalls", p != nullptr, 1);
    for (unsigned i = 0; p && i < 4; i++) {
        nanos = rules_below(e->run, SHORT_MOST);
        if (i % 2)
            rules_end_early("WaitForMultipleObjects", "poll");
        start = os_get_now();
        rules_expect(e->run, "a read that ends by its time",
            os_process_read(p, nanos, &bytes, &len), -2);
        rules_expect(e->run, "a read that ends before its time",
            os_get_now() - start < nanos, 0);
        end_early(e, i % 2, 0);
        if (i % 2)
            rules_end_early("WaitForSingleObject", END_CALL);
        start = os_get_now();
        rules_expect(e->run, "a wait that ends by its time",
            os_process_wait(p, nanos, &status), 1);
        rules_expect(e->run, "a wait that ends before its time",
            os_get_now() - start < nanos, 0);
        end_early(e, i % 2, 1);
    }
    if (p) {
        os_process_kill(p);
        rules_end_early(nullptr, "waitid");
        rules_expect(e->run, "a wait for the end that a signal ends early",
            os_process_wait(p, LEFT_MOST, &status), 0);
        rules_plan("");
    }
    os_process_free(p);
}

// A time of more than 2^32 ms does not fit the wait of Windows. The refused
// wait gives its time as the error: system_fail.toml.
#ifdef _WIN32
static void check_long(const edges_t *e)
{
    const char *argv[] = {e->self, "child", "stall", nullptr};
    os_process_t *p = os_process_start(&(os_process_start_t){.argv = argv});
    uint64_t nanos = (1 + rules_below(e->run, 4)) * WAIT_WRAP
        + rules_below(e->run, OS_SECOND);
    int64_t status = 0;
    int got = 0;
    DWORD told = 0;

    rules_expect(e->run, "a start of a child for a long wait", p != nullptr,
        1);
    if (!p)
        return;
    rules_refuse("WaitForSingleObject", 1);
    SetLastError(ERROR_SUCCESS);
    got = os_process_wait(p, nanos, &status);
    told = GetLastError();
    rules_plan("");
    rules_expect(e->run, "a long wait that the system refuses", got, -1);
    rules_expect(e->run, "the time of a long wait", told, INFINITE - 1);
    os_process_free(p);
}

// The first wait is refused, and the second one takes the set. So the error
// of the first tells the time that the event asks of the system.
static void check_event(const edges_t *e, uint64_t ms)
{
    os_event_t *set = os_event_create();
    DWORD told = 0;

    rules_expect(e->run, "an event for a wait", set != nullptr, 1);
    if (!set)
        return;
    os_event_set(set);
    rules_refuse("WaitForSingleObject", 1);
    SetLastError(ERROR_SUCCESS);
    os_event_wait(set, ms * MS - rules_below(e->run, MS));
    told = GetLastError();
    rules_plan("");
    rules_took(e->run, ms);
    rules_expect(e->run, "the time of a wait on an event",
        told, ms < INFINITE ? (int64_t)ms : INFINITE);
    os_event_free(set);
}

static void check_events(const edges_t *e)
{
    check_event(e, 1000 + rules_below(e->run, 1000));
    check_event(e, 1000 + rules_below(e->run, INFINITE - 1000));
    check_event(e, INFINITE - 1);
    check_event(e, INFINITE + rules_below(e->run, 2));
    check_event(e, INFINITE + rules_below(e->run, INFINITE));
}
#else
static void check_events(const edges_t *)
{
}

static void check_long(const edges_t *)
{
}
#endif

#ifdef _WIN32
static int copy_stream(int stream)
{
    return (_dup(stream));
}

static void move_stream(int from, int to)
{
    _dup2(from, to);
    _close(from);
}

static void drop_stream(int stream)
{
    _close(stream);
}
#else
static int copy_stream(int stream)
{
    return (dup(stream));
}

static void move_stream(int from, int to)
{
    dup2(from, to);
    close(from);
}

static void drop_stream(int stream)
{
    close(stream);
}
#endif

#ifdef _WIN32
static void check_given(const edges_t *)
{
}
#else
constexpr int FILES_MOST = 256;

// The open files that a new process would get.
static int count_given(void)
{
    int given = 0;
    int flags;

    for (int i = 0; i < FILES_MOST; i++) {
        flags = fcntl(i, F_GETFD);
        given += flags >= 0 && !(flags & FD_CLOEXEC);
    }
    return (given);
}

typedef struct {
    int before;
    int after;
    bool sealed;
    bool made;
} given_t;

// On Linux, the system then refuses each later change of the flags of a file on
// this thread, so a file must have them from its start. The numbers at the end
// of a jump are the lines that it skips.
static bool refuse_late_flags(void)
{
#ifdef __linux__
    struct sock_filter lines[] = {
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_fcntl, 0, 3),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
            offsetof(struct seccomp_data, args[1])),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, F_SETFD, 0, 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
    };
    struct sock_fprog filter = {sizeof(lines) / sizeof(lines[0]), lines};

    return (!prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)
        && !prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &filter));
#else
    return (true);
#endif
}

static void use_sockets(void *context)
{
    given_t *given = context;
    os_socket_t *listener = nullptr;
    os_socket_t *client = nullptr;
    os_socket_t *server = nullptr;
    os_address_t at = {};

    given->sealed = refuse_late_flags();
    given->before = count_given();
    listener = os_tcp_listen(&RULES_LOOPBACK, 1);
    if (listener && !os_socket_get_address(listener, &at))
        client = os_tcp_connect(&at);
    given->made = client && !os_socket_wait(listener, LEFT_MOST)
        && !os_tcp_accept(listener, &server);
    given->after = count_given();
    os_socket_close(server);
    os_socket_close(client);
    os_socket_close(listener);
}

// A different thread can start a process between 2 calls of the thread that
// makes a socket. A thread of its own takes the refusal with it.
static void check_sockets(const edges_t *e)
{
    given_t given = {};
    os_thread_t *thread = os_thread_start(use_sockets, &given, RULES_STACK);

    if (thread)
        os_thread_join(thread);
    rules_expect(e->run, "a refusal of late flags", given.sealed, 1);
    rules_expect(e->run, "a use of each kind of socket", given.made, 1);
    rules_expect(e->run, "the sockets that a new process gets", given.after,
        given.before);
}

// A child that got a socket would keep its port and its connection after the
// caller closes them.
static void check_given(const edges_t *e)
{
    const char *argv[] = {e->self, "child", "stall", nullptr};
    int before = count_given();
    os_process_t *p = os_process_start(&(os_process_start_t){.argv = argv});
    os_folder_t *folder = os_folder_open(e->folder);
    os_watch_t *watch = os_watch_start(e->folder, 1);
    os_socket_t *listener = os_tcp_listen(&RULES_LOOPBACK, 1);
    os_socket_t *client = nullptr;
    os_socket_t *server = nullptr;
    os_lock_t *lock = nullptr;
    os_address_t at = {};
    char path[RULES_PATH];

    check_sockets(e);
    rules_join(path, e->folder, "given.lock");
    if (listener && !os_socket_get_address(listener, &at))
        client = os_tcp_connect(&at);
    if (client && !os_socket_wait(listener, LEFT_MOST)
        && os_tcp_accept(listener, &server))
        server = nullptr;
    rules_expect(e->run, "a lock beside a child", os_lock(path, &lock), 0);
    rules_expect(e->run, "a use of each kind of file", p && folder && watch
        && server, 1);
    rules_expect(e->run, "the files that a new process gets", count_given(),
        before);
    os_unlock(lock);
    os_socket_close(server);
    os_socket_close(client);
    os_socket_close(listener);
    os_watch_stop(watch);
    os_folder_close(folder);
    os_process_free(p);
}
#endif

// A start works while the caller has none of its first streams, and a start
// that fails keeps the streams of the caller.
static void check_streams(const edges_t *e)
{
    const char *argv[] = {e->self, "child", "echo", nullptr};
    const char *none[] = {"mosl_none", nullptr};
    os_process_start_t with = {.argv = argv};
    int kept[STREAMS] = {-1, -1, -1};
    size_t count = 1 + rules_below(e->run, STREAMS);
    char said[SAID];
    int copy;

    fflush(stdout);
    for (size_t i = 0; i < STREAMS; i++)
        kept[i] = copy_stream((int)i);
    for (size_t i = 0; i < count; i++)
        drop_stream((int)i);
    take(&with, "back", said);
    for (size_t i = 0; i < STREAMS; i++) {
        if (kept[i] >= 0)
            move_stream(kept[i], (int)i);
    }
    rules_expect(e->run, "a child of a caller with no streams",
        strcmp(said, "back"), 0);
    with.argv = none;
    take(&with, nullptr, said);
    copy = copy_stream(0);
    rules_expect(e->run, "the input of the caller after a start that fails",
        copy >= 0, 1);
    if (copy >= 0)
        drop_stream(copy);
}

int rules_said(int argc, char **argv)
{
    for (int i = 3; i < argc; i++)
        printf("=%s", argv[i]);
    return (0);
}

int rules_shown(int argc, char **argv)
{
    const char *value;

    for (int i = 3; i < argc; i++) {
        value = getenv(argv[i]);
        printf("%s;", value ? value : "none");
    }
    return (0);
}

// A child whose parent ended with no kill ends by its own time.
int rules_stall(int argc, char **argv)
{
    os_event_t *never = os_event_create();

    if (argc > 3) {
        if (rules_start_other(argv[0]))
            return (1);
        printf("ready\n");
        fflush(stdout);
    }
    if (never)
        os_event_wait(never, LEFT_MOST);
    return (0);
}

// Reads its input late, and ends with the rest of the count of its bytes.
int rules_late(int, char **)
{
    os_event_t *pause = os_event_create();
    uint64_t count = 0;

    if (pause)
        os_event_wait(pause, BRIEF);
    while (fgetc(stdin) != EOF)
        count++;
    os_event_free(pause);
    return ((int)(count % REST));
}

// The input of the child is full while signals come, and no signal ends the
// write.
static void check_full(const edges_t *e)
{
    const char *argv[] = {e->self, "child", "late", nullptr};
    size_t len = FULL + rules_below(e->run, FULL);
    char *bytes = calloc(len, 1);
    os_process_t *p = os_process_start(&(os_process_start_t){.argv = argv});
    int64_t status = -1;

    if (rules_expect(e->run, "a start of a child that reads late", p && bytes,
        1)) {
        rules_expect(e->run, "a write to a full input", os_process_write(p,
            bytes, len), 0);
        os_process_close(p, OS_INPUT);
        rules_expect(e->run, "the wait for a child that reads late",
            os_process_wait(p, LEFT_MOST, &status), 0);
        rules_expect(e->run, "the bytes of a full input", status,
            (int64_t)(len % REST));
    }
    os_process_free(p);
    free(bytes);
}

static bool copy_self(edges_t *e)
{
    char *self = os_get_program_path();
    char *folder = os_path_whole(e->run->folder);
    char path[RULES_PATH];
    const char *end = WINDOWS ? ".exe" : "";
    bool made = false;

    if (self && folder) {
        snprintf(e->self, sizeof(e->self), "%s", self);
        snprintf(e->folder, sizeof(e->folder), "%s/bin", folder);
        snprintf(e->name, sizeof(e->name), "mosl_copy%s", end);
        rules_join(path, e->folder, e->name);
        made = rules_turn(e->run) % PARTS || (!os_folder_make(e->folder)
            && rules_copy(self, path));
    }
    free(self);
    free(folder);
    return (made);
}

static void check_kills(const edges_t *e)
{
    for (act_t act = ACT_READ; act < ACTS; act++)
        check_killed(e, act, false);
    check_killed(e, ACT_READ, true);
    check_killed(e, ACT_WRITE, true);
}

// A start of a process is slow, so each seed checks 1 part of 4.
void rules_check_starts(rules_run_t *run)
{
    static edges_t e;

    e = (edges_t){.run = run};
    // A wait with no end would hang the parts below, so its claim comes first.
    check_events(&e);
    if (run->broken || !rules_expect(run, "a second name of the program",
        copy_self(&e), 1))
        return;
    rules_ring(true);
    if (rules_turn(run) % PARTS == 0) {
        check_names(&e);
        check_case(&e);
        check_given(&e);
        rules_check_signs(run, e.self);
    } else if (rules_turn(run) % PARTS == 1)
        check_crowd(&e);
    else if (rules_turn(run) % PARTS == 2)
        check_kills(&e);
    else {
        check_short(&e);
        check_long(&e);
        check_full(&e);
    }
    rules_ring(false);
    if (rules_turn(run) % PARTS == 3)
        check_streams(&e);
}
