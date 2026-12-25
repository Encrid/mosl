/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #include <windows.h>
#else
    #include <fcntl.h>
    #include <signal.h>
    #include <sys/time.h>
    #include <sys/wait.h>
    #include <unistd.h>
#endif
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rows.h"
#include "rules.h"
#include "sweep.h"

#ifdef MOSL_TEST_BUILD
constexpr bool CUT_BUILD = true;
#else
constexpr bool CUT_BUILD = false;
#endif
constexpr uint64_t SETTLES = 2 * OS_SECOND;
constexpr uint64_t BASIS = 0xCBF2'9CE4'8422'2325;
constexpr uint64_t PRIME = 0x100'0000'01B3;
constexpr uint64_t GOLDEN = 0x9E37'79B9'7F4A'7C15;

static const char USAGE[] = "usage: rules <seeds>, and each row is "
    "<folder> <rule or part> [cut | cut<n>]\n";

static const char *seeds;

static const rules_rule_t RULES[] = {
    {"paths", "names", rules_check_names, true, 1,
        {"a name of 255 bytes", "a name past 255 bytes",
        "a name of UTF-8"}},
    {"paths", "flags", rules_check_flags, true, 1,
        {"the lowest bit that is no flag", "bit 31",
        "other bits", "the kind 0", "the kind after OS_FOLDER_LOCAL",
        "the kind UINT32_MAX", "other kinds"}},
    {"ranges", "sizes", rules_check_sizes, true, 1,
        {"a datagram of 0", "a datagram of 1 past the most",
        "a datagram far past the most", "the stack edge of 4096",
        "the stack edge of 16384", "the stack edge of 65536", "other stacks"}},
    {"time", "clock", rules_check_clock, false, 1, {}},
    {"time", "order", rules_check_order, true, 1, {}},
    {"scale", "scale", rules_check_scale, false, 1, {}},
    {"streams", "streams", rules_check_streams, false, 1, {}},
    {"threads", "wrap", rules_check_wrap, false, 1,
        {"the first size that wraps", "a size above it"}},
    {"variables", "environment", rules_check_environment, true, 1,
        {"a backslash before a quote",
        "a value with a space", "a removal"}},
    {"sockets", "datagrams", rules_check_datagrams, false, 1,
        {"a datagram of the most bytes", "a shorter datagram"}},
    {"sockets", "connections", rules_check_connections, false, 1,
        {"a 1-byte chunk", "a stream of STREAM_MOST"}},
    {"processes", "process", rules_check_process, true, 3,
        {"a backslash before a quote", "a quoted argument that ends in a backslash", "an empty argument",
        "a space or a tab"}},
    {"ranges", "memory", rules_check_memory, true, 1,
        {"a commit of each page", "a second commit of no page",
        "a second commit of more pages", "a first commit of 0 bytes"}},
    {"paths", "files", rules_check_files, true, 1,
        {"a write after the remove of a linked name", "a read of a file",
        "a move onto a file", "a move between 2 names of one file",
        "a remove of nothing", "a hard link", "a folder", "the info of nothing",
        "a move onto its own text", "a move onto a case of ASCII",
        "a move onto a case or a form of Unicode",
        "a move between 2 links in 2 folders",
        "a remove of a deep name that starts with a byte below a slash",
        "a move of a link onto another file",
        "a move of a folder onto itself"}},
    {"locks", "lock", rules_check_lock, true, 1,
        {"an unlock", "a held file", "a refused malloc", "a refused lock call",
        "a free file"}},
    {"refusals", "refusals", rules_check_refusals, false, 2,
        {"a refused write", "a refused read", "a refused link",
        "a refused move, remove or make", "a refused lookup of the system",
        "a refused socket", "a refused thread, mutex or event",
        "a folder past the path limit", "a refused watch",
        "a refused process", "a refused signal",
        "a refused range, library, list, output, catch or stack"}},
    {"changes", "watch", rules_check_watch, false, 4,
        {"a new file", "a changed file", "a removed file", "a renamed file",
        "a change past the depth", "a burst of changes",
        "a removed folder", "a folder moved to a name of the same length",
        "a folder moved to a longer name", "a folder moved beside"}},
    {"processes", "children", rules_check_children, false, 6,
        {"errors apart", "errors in the output", "an input past the pipe",
        "a close of the streams", "a kill", "a free of a child that runs",
        "a refused start"}},
    {"paths", "tree", rules_check_tree, false, 1,
        {"a tree past the path limit", "a write that is refused",
        "a write that changes the execute bits",
        "a make of a folder that is there",
        "a make on a file or on a link that hangs", "a remove of a link",
        "a remove of a folder", "a remove of nothing",
        "a move of a folder", "a move onto an entry",
        "a link with a target", "a link that hangs", "a read-only file",
        "a read-only folder", "a time before 1970", "a time after 1970"}},
    {"variables", "search", rules_check_search, false, 1,
        {"a program of a folder", "a program of the current folder",
        "a program after other items", "a search that finds nothing",
        "a path of a program", "a path of no program"}},
    {"variables", "system", rules_check_system, false, 1,
        {"no XDG_DATA_HOME", "an empty XDG_DATA_HOME",
        "a relative XDG_DATA_HOME", "a whole XDG_DATA_HOME", "no HOME",
        "an empty HOME", "a relative HOME", "a whole HOME"}},
    {"output", "output", rules_check_output, false, 1,
        {"a pipe", "a console", "a closed output", "no output",
        "a closed output with caught signals",
        "a closed output with a signal that waits"}},
    {"forms", "forms", rules_check_forms, false, 1,
        {"a path of a drive", "a path of a network",
        "a path with its prefix", "a path of a device",
        "the root of a drive"}},
    {"libraries", "libraries", rules_check_libraries, false, 1,
        {"a pin of an open library", "a pin of a closed library",
        "a pin of an open library again", "a pin of a closed library again"}},
    {"threads", "stacks", rules_check_stacks, false, 1, {}},
    {"replace", "replace", rules_check_replace, false, 1, {}},
    {"locks", "holders", rules_check_holders, false, 1,
        {"a free file", "a held file", "a write to a locked file",
        "the end of a process that holds a lock",
        "a lock past the path limit", "a lock on a short path"}},
    {"sockets", "rooms", rules_check_rooms, false, 1,
        {"a datagram that fits its room",
        "a datagram that is longer than its room", "a full connection",
        "a connect to a port with no listener", "a wait with an early end"}},
    {"changes", "edges", rules_check_edges, false, 1,
        {"a take with no change", "changes that do not fit"}},
    {"processes", "starts", rules_check_starts, false, 1,
        {"a read with an early end", "a wait with an early end"}},
    {"signals", "signals", rules_check_signals, false, 1,
        {"an interrupt", "a termination", "a hang-up",
        "a program that works", "a closed output", "a full output",
        "a program that hangs", "a second signal", "an ignored interrupt",
        "a program that ends at the flag", "a refused thread"}},
};

uint64_t rules_next(rules_run_t *run)
{
    uint64_t z = run->state + GOLDEN;

    run->state = z;
    z = (z ^ (z >> 30)) * 0xBF58'476D'1CE4'E5B9;
    z = (z ^ (z >> 27)) * 0x94D0'49BB'1331'11EB;
    z ^= z >> 31;
    return (z);
}

// The seed as a number that selects a part or an edge of a rule. No other code
// of a rule reads the seed.
uint64_t rules_turn(const rules_run_t *run)
{
    return (run->seed);
}

uint64_t rules_start(uint64_t seed)
{
    rules_run_t run = {.state = seed};

    return (rules_next(&run));
}

void rules_check_streams(rules_run_t *run)
{
    uint64_t next = run->seed + 1;
    rules_run_t a = {.state = run->cut ? run->seed * GOLDEN + 1
        : rules_start(run->seed)};
    rules_run_t b = {.state = run->cut ? next * GOLDEN + 1
        : rules_start(next)};
    uint64_t first[4];
    uint64_t one = 0;
    int64_t shared = 0;

    for (int i = 0; i < 4; i++)
        first[i] = rules_next(&a);
    for (int i = 0; i < 4; i++)
        rules_took(run, first[i]);
    for (int i = 0; i < 4; i++) {
        one = rules_next(&b);
        for (int j = 0; j < 4; j++)
            shared += one == first[j];
    }
    rules_expect(run, "a first draw that the next seed shares", shared, 0);
}

void rules_reach(rules_run_t *run, unsigned kind)
{
    run->hits |= 1U << kind;
}

uint64_t rules_below(rules_run_t *run, uint64_t bound)
{
    return (rules_next(run) % bound);
}

static uint64_t hash_of(uint64_t hash, int64_t value)
{
    uint64_t bits = (uint64_t)value;

    for (int i = 0; i < 8; i++) {
        hash = (hash ^ (bits & 0xFF)) * PRIME;
        bits >>= 8;
    }
    return (hash);
}

void rules_mix(rules_run_t *run, int64_t value)
{
    run->digest = hash_of(run->digest, value);
    run->inputs = hash_of(run->inputs, value);
}

// The tested code took this input. The digest of the inputs holds no seed, no
// path and no time.
void rules_took(rules_run_t *run, uint64_t value)
{
    run->inputs = hash_of(run->inputs, (int64_t)value);
}

bool rules_expect(rules_run_t *run, const char *what, int64_t got,
    int64_t want)
{
    rules_mix(run, got);
    for (const char *at = what; *at; at++)
        run->inputs = (run->inputs ^ (unsigned char)*at) * PRIME;
    if (got == want)
        return (true);
    run->broken++;
    if (run->broken <= RULES_TOLD)
        printf("seed %" PRIu64 ": %s: %s: %" PRId64 ", and the rule gives %"
            PRId64 "\n", run->seed, run->rule, what, got, want);
    return (false);
}

void rules_join(char *path, const char *folder, const char *name)
{
    snprintf(path, RULES_PATH, "%s/%s", folder, name);
}

void rules_fill(rules_run_t *run, char *bytes, size_t len)
{
    for (size_t i = 0; i < len; i++)
        bytes[i] = (char)rules_next(run);
}

#ifdef _WIN32
void rules_ring(bool)
{
}
#else
static void do_nothing(int)
{
}

// A signal that the caller catches comes each 1 ms, and ends no call of the
// layer.
void rules_ring(bool on)
{
    struct sigaction act = {.sa_handler = do_nothing};
    struct itimerval every = {{0, on ? 1000 : 0}, {0, on ? 1000 : 0}};

    sigemptyset(&act.sa_mask);
    sigaction(SIGALRM, &act, nullptr);
    setitimer(ITIMER_REAL, &every, nullptr);
}
#endif

// What a seed can leave in the process: a file that is open, a child that did
// not end or that nobody waited for, and a signal that is held back.
typedef struct {
    int files;
    int child;
    int held;
} left_t;

#ifdef _WIN32
static left_t get_left(void)
{
    return ((left_t){});
}
#else
constexpr int FILES_MOST = 256;

static left_t get_left(void)
{
    left_t left = {};
    sigset_t held;

    for (int i = 0; i < FILES_MOST; i++)
        left.files += fcntl(i, F_GETFD) >= 0;
    left.child = waitpid(-1, nullptr, WNOHANG) >= 0;
    sigemptyset(&held);
    pthread_sigmask(SIG_BLOCK, nullptr, &held);
    for (int i = 1; i < 32; i++)
        left.held += sigismember(&held, i) == 1;
    return (left);
}
#endif

// macOS closes the files of a watch some time after the stop of the watch.
static left_t settle(left_t before)
{
    os_event_t *pause = os_event_create();
    uint64_t end = os_get_now() + SETTLES;
    left_t now = get_left();

    while (pause && now.files != before.files && os_get_now() < end) {
        os_event_wait(pause, OS_SECOND / 1000);
        now = get_left();
    }
    os_event_free(pause);
    return (now);
}

static void check_left(rules_run_t *run, left_t before)
{
    left_t now = settle(before);

    if (now.files != before.files)
        rules_expect(run, "the files that stay open", now.files,
            before.files);
    if (now.child != before.child)
        rules_expect(run, "a child that stays", now.child, before.child);
    if (now.held != before.held)
        rules_expect(run, "the signals that stay held back", now.held,
            before.held);
}

static uint64_t check_once(const rules_rule_t *rule, rules_run_t *run,
    const char *base, const char *mark)
{
    left_t before = get_left();
    char folder[RULES_PATH];

    // A cut that breaks a rule leaves files. So each cut has its own folder.
    snprintf(folder, sizeof(folder), "%s/%s%u_%" PRIu64 "%s", base,
        rule->name, run->cut, run->seed, mark);
    run->folder = folder;
    run->state = rules_start(run->seed);
    run->digest = BASIS;
    run->inputs = BASIS;
    run->hits = 0;
    if (os_folder_make(folder))
        rules_expect(run, "a folder of the seed", -1, 0);
    else
        rule->check(run);
    check_left(run, before);
    run->folder = nullptr;
    return (run->digest);
}

static bool check_seed(const rules_rule_t *rule, rules_run_t *run,
    const char *base)
{
    uint64_t first;
    unsigned hits = 0;

    run->broken = 0;
    first = check_once(rule, run, base, "");
    hits = run->hits;
    if (rule->digest && !run->broken
        && check_once(rule, run, base, "_again") != first)
        rules_expect(run, "a second run of the seed gives its digest", 0, 1);
    run->hits = hits;
    return (run->broken == 0);
}

static uint64_t told_reach(const rules_rule_t *rule, const uint64_t *reached,
    uint64_t count)
{
    uint64_t none = 0;

    for (unsigned k = 0; k < RULES_REACH && rule->reach[k]; k++) {
        printf("%s: reach of %s in %" PRIu64 " of %" PRIu64 " seeds\n",
            rule->name, rule->reach[k], reached[k], count);
        none += !reached[k];
    }
    return (none);
}

static void tell_counts(const rules_rule_t *rule, const uint64_t *counts,
    uint64_t total, uint64_t none)
{
    if (none && !counts[1])
        printf("%s: broken in its reach, %" PRIu64 " kinds in no seed\n",
            rule->name, none);
    else if (counts[1])
        printf("%s: broken in %" PRIu64 " of %" PRIu64 " seeds\n",
            rule->name, counts[1], counts[0]);
    else if (rule->digest)
        printf("%s: holds for %" PRIu64 " seeds, digest %016" PRIx64 "\n",
            rule->name, counts[0], total);
    else
        printf("%s: holds for %" PRIu64 " seeds\n", rule->name, counts[0]);
}

// 1 digest for each seed, over each input that the tested code took and each
// answer that it gave.
static void tell_inputs(const uint64_t *inputs, uint64_t count)
{
    printf("inputs:");
    for (uint64_t i = 0; i < count && i < RULES_SEEDS; i++)
        printf(" %016" PRIx64, inputs[i]);
    printf("\n");
}

// Tells how many calls the system refused where the rule accepts it. More than
// 2 and a quarter of these calls break the rule.
static bool told_refused(const rules_run_t *run)
{
    if (run->can_refuse)
        printf("%s: the system refused %u of %u moves that it can refuse\n",
            run->rule, run->refused, run->can_refuse);
    return (run->refused <= 2 + run->can_refuse / 4);
}

// A cut must break the rule. So a run with a cut, or of a build with a cut,
// stops at the first seed that breaks it: the later seeds would tell no more.
static int check_rule(const rules_rule_t *rule, char *folder, unsigned cut,
    unsigned *held)
{
    FILE *file = fopen(seeds, "r");
    rules_run_t run = {.rule = rule->name, .cut = cut};
    uint64_t inputs[RULES_SEEDS] = {};
    uint64_t total = BASIS;
    uint64_t counts[2] = {0, 0};
    uint64_t reached[RULES_REACH] = {};
    uint64_t none = 0;
    bool stops = cut || CUT_BUILD;

    if (!file)
        return (printf("%s", USAGE), 2);
    while (!(stops && counts[1]) && fscanf(file, "%" SCNu64, &run.seed) == 1) {
        counts[1] += !check_seed(rule, &run, folder);
        if (counts[0] < RULES_SEEDS)
            inputs[counts[0]] = run.inputs;
        counts[0]++;
        total = (total ^ run.digest) * PRIME;
        for (unsigned k = 0; k < RULES_REACH; k++)
            reached[k] += (run.hits >> k) & 1;
    }
    if (!(stops && counts[1]) && !feof(file))
        counts[0] = 0;
    fclose(file);
    if (!counts[0])
        return (printf("%s", USAGE), 2);
    tell_inputs(inputs, counts[0]);
    counts[1] += !told_refused(&run);
    none = told_reach(rule, reached, counts[0]);
    none = stops ? 0 : none;
    tell_counts(rule, counts, total, none);
    *held += !counts[1] && !none;
    return (0);
}

// `cut` runs each cut of the rule. A cut that the rule does not find gives the
// line of a rule that holds.
static int check_cuts(const rules_rule_t *rule, char *folder, unsigned *held)
{
    int status = 0;

    for (unsigned cut = 1; !status && cut <= rule->cuts; cut++) {
        printf("%s: the cut %u\n", rule->name, cut);
        status = check_rule(rule, folder, cut, held);
    }
    return (status);
}

// Gives the number of the cut of a word `cut<n>`, or 0 for a different word.
static unsigned cut_of(const char *word, unsigned cuts)
{
    char *end = nullptr;
    unsigned long number = 0;

    if (strncmp(word, "cut", 3) || !word[3])
        return (0);
    number = strtoul(word + 3, &end, 10);
    return (*end || number < 1 || number > cuts ? 0 : (unsigned)number);
}

static int check_part(const rules_rule_t *rule, int argc, char **argv,
    unsigned *held)
{
    unsigned cut = argc == 4 ? cut_of(argv[3], rule->cuts) : 0;

    if (argc == 4 && !strcmp(argv[3], "cut"))
        return (check_cuts(rule, argv[1], held));
    if (argc == 3 || cut)
        return (check_rule(rule, argv[1], cut, held));
    return (printf("%s", USAGE), 2);
}

// The word is the name of a rule, which takes each of its parts, or of 1 part.
// The last line tells the rule. A run with a cut tells a rule that holds if 1
// cut or more broke no part.
static int run(int argc, char **argv)
{
    const char *rule = nullptr;
    unsigned held = 0;
    unsigned parts = 0;
    int status = 0;

    for (size_t i = 0; argc > 2 && !status
        && i < sizeof(RULES) / sizeof(RULES[0]); i++) {
        if (strcmp(argv[2], RULES[i].rule) && strcmp(argv[2], RULES[i].name))
            continue;
        rule = RULES[i].rule;
        parts++;
        status = check_part(&RULES[i], argc, argv, &held);
    }
    if (!rule)
        return (printf("%s", USAGE), 2);
    if (!status)
        printf("the rule %s %s\n", rule,
            (argc == 4 ? held > 0 : held == parts) ? "holds" : "is broken");
    return (status);
}

int main(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "child"))
        return (rules_child(argc, argv));
    if (argc != 2)
        return (printf("%s", USAGE), 2);
    seeds = argv[1];
    return (rows_run(run));
}

void rules_refuse(const char *call, unsigned at)
{
    sweep_refuse(call, at);
}

void rules_plan(const char *calls)
{
    sweep_plan(calls);
}

// The next call ends at once: on Windows as a wait that ends before its time,
// and on Linux and macOS as a call that a signal ends. A null name ends none. A
// plan with no calls ends this.
void rules_end_early([[maybe_unused]] const char *windows,
    [[maybe_unused]] const char *posix)
{
#ifdef _WIN32
    if (windows)
        rules_refuse(windows, 1);
    SetLastError(WAIT_TIMEOUT);
#else
    if (posix)
        rules_refuse(posix, 1);
    errno = EINTR;
#endif
}

bool rules_is_refused(void)
{
    return (sweep_is_refused());
}
