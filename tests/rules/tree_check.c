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
    #include <sys/stat.h>
    #include <unistd.h>
#endif
#ifdef __linux__
    #include <errno.h>
    #include <sys/xattr.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tree.h"

constexpr uint64_t KEPT = 777;
constexpr size_t NAME_PAST = 300;

#ifndef _WIN32
// An access list of Linux: its version, then for the user, the group and the
// others the kind, the rights and no name. A file system with no such lists
// refuses it.
static void set_list([[maybe_unused]] const tree_t *t)
{
    #ifdef __linux__
    uint16_t rights = (uint16_t)(rules_turn(t->run) / 4 % 4 * 2);
    uint16_t list[] = {2, 0, 1, 7, 0xffff, 0xffff, 4, 5, 0xffff, 0xffff, 32,
        rights, 0xffff, 0xffff};

    if (rules_turn(t->run) % 4 != 1)
        return;
    rules_expect(t->run, "an access list of the base", !setxattr(t->base,
        "system.posix_acl_default", list, sizeof(list), 0)
        || errno == ENOTSUP, 1);
    #endif
}

static unsigned get_shown(const tree_t *t)
{
    char path[TREE_PATH + 8];
    struct stat st = {};
    int fd;

    snprintf(path, sizeof(path), "%s/shown", t->base);
    fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0777);
    rules_expect(t->run, "a new file of the base", fd >= 0 && !fstat(fd, &st),
        1);
    if (fd >= 0)
        close(fd);
    unlink(path);
    return (~st.st_mode & 0777);
}
#endif

void tree_mask(tree_t *t, bool on)
{
#ifdef _WIN32
    (void)on;
    t->mask = 0;
#else
    constexpr unsigned MASKS[] = {022, 077, 0, 027};
    static mode_t kept;

    t->mask = MASKS[rules_turn(t->run) / 4 % 4];
    if (!on) {
        umask(kept);
        return;
    }
    kept = umask((mode_t)t->mask);
    if (t->deep)
        return;
    set_list(t);
    t->mask = get_shown(t);
#endif
}

void tree_lock(const char *path, bool locked, unsigned mode, bool folder)
{
#ifdef _WIN32
    wchar_t wide[1024];

    (void)mode;
    (void)folder;
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024))
        SetFileAttributesW(wide, locked ? FILE_ATTRIBUTE_READONLY
            : FILE_ATTRIBUTE_NORMAL);
#else
    (void)locked;
    chmod(path, folder ? mode | 0500 : mode);
#endif
}

void tree_set_time(const char *path, int64_t seconds, uint32_t nanos)
{
#ifdef _WIN32
    uint64_t ticks = (uint64_t)(seconds + 11'644'473'600) * 10'000'000
        + nanos / 100;
    FILETIME time = {(DWORD)ticks, (DWORD)(ticks >> 32)};
    wchar_t wide[1024];
    HANDLE file = INVALID_HANDLE_VALUE;

    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024))
        file = CreateFileW(wide, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    SetFileTime(file, nullptr, nullptr, &time);
    CloseHandle(file);
#else
    struct timespec times[2] = {{seconds, nanos}, {seconds, nanos}};

    utimensat(AT_FDCWD, path, times, 0);
#endif
}

static int get_entry(const tree_node_t *n)
{
#ifdef _WIN32
    constexpr int EXECUTABLE = TREE_FILE;
#else
    constexpr int EXECUTABLE = 2;
#endif

    if (!n || n->kind != TREE_FILE)
        return (n ? n->kind : TREE_NONE);
    return (n->executable ? EXECUTABLE : TREE_FILE);
}

#ifdef _WIN32
static bool is_mode_right(const char *, const tree_node_t *)
{
    return (true);
}
#else
static bool is_mode_right(const char *path, const tree_node_t *n)
{
    struct stat st = {};

    return (!stat(path, &st) && (st.st_mode & 07777) == n->mode);
}
#endif

static void check_info(tree_t *t, const char *path, const tree_node_t *n)
{
    os_file_info_t info = {.size = KEPT, .flags = KEPT};
    int got = os_get_file_info(path, &info);
    uint64_t size = KEPT;
    uint32_t flags = KEPT;

    if (n) {
        size = n->kind == TREE_FILE ? n->len : 0;
        flags = (n->kind == TREE_FOLDER ? OS_INFO_FOLDER : 0)
            | (n->read_only ? OS_INFO_READ_ONLY : 0);
    }
    rules_expect(t->run, "the info", got, n ? 0 : 1);
    rules_expect(t->run, "the size of the info", (int64_t)info.size,
        (int64_t)size);
    rules_expect(t->run, "the flags of the info", info.flags, flags);
    if (n && n->kind == TREE_FILE && !t->deep)
        rules_expect(t->run, "the mode of the file", is_mode_right(path, n),
            1);
    if (!n || !n->timed)
        return;
    rules_expect(t->run, "the seconds of the time", info.write_seconds,
        n->seconds);
    rules_expect(t->run, "the nanoseconds of the time", info.write_nanos,
        n->nanos);
}

static void check_bytes(tree_t *t, os_folder_t *f, const char *name,
    const tree_node_t *n)
{
    uint64_t size = KEPT;
    size_t len = 0;
    bool file = n && n->kind == TREE_FILE;
    int got = os_folder_entry_size(f, name, &size);
    const char *bytes = os_folder_read_file(f, name, &len);
    char *want = file ? malloc(n->len + 1) : nullptr;

    rules_expect(t->run, "the size of the entry", got, file ? 0 : -1);
    rules_expect(t->run, "the bytes of the entry", (int64_t)size,
        file ? (int64_t)n->len : (int64_t)KEPT);
    rules_expect(t->run, "a read of the file", bytes != nullptr, file);
    if (want && bytes) {
        tree_fill(want, n->len, n->mark);
        rules_expect(t->run, "the bytes read", len == n->len && !bytes[len]
            && !memcmp(bytes, want, len), 1);
    }
    free(want);
}

static void check_list(tree_t *t, os_folder_t *f, int folder)
{
    int64_t want = 0;
    int64_t count = 0;
    bool is_folder = false;
    const char *name = os_folder_read_entry(f, &is_folder);

    for (int i = 0; i < (int)TREE_NAMES; i++) {
        if (tree_child(folder, i) >= 0
            && t->nodes[tree_child(folder, i)].kind != TREE_NONE)
            want++;
    }
    while (name) {
        count++;
        for (int i = 0; i < (int)TREE_NAMES; i++) {
            int slot = tree_child(folder, i);

            if (slot >= 0 && !strcmp(name, tree_name(slot))
                && t->nodes[slot].kind != TREE_LINK)
                rules_expect(t->run, "the kind of a listed entry", is_folder,
                    t->nodes[slot].kind == TREE_FOLDER);
        }
        name = os_folder_read_entry(f, &is_folder);
    }
    rules_expect(t->run, "the entries of the folder", count, want);
}

static void check_folder(tree_t *t, int slot, const tree_node_t *n)
{
    char path[TREE_PATH];
    int parent = tree_parent(slot);
    int folder = parent == TREE_ROOT ? TREE_ROOT
        : tree_follow(t, tree_place(t, parent));
    size_t len;
    os_folder_t *f;

    tree_path(t, path, parent);
    len = strlen(path);
    if (rules_below(t->run, 2))
        snprintf(path + len, sizeof(path) - len, "/");
    f = os_folder_open(path);
    rules_expect(t->run, "an open of the folder", f != nullptr,
        folder >= TREE_ROOT && tree_kind(t, folder) == TREE_FOLDER);
    if (!f)
        return;
    check_bytes(t, f, tree_name(slot), n);
    check_list(t, f, folder);
    os_folder_close(f);
}

// Another text of the same path: a dot or more separators before the name.
static void respell(tree_t *t, char *path)
{
    static const char *const BEFORE[] = {"", "/", "/.", "/./."};
    const char *text = BEFORE[rules_below(t->run, 4)];
    size_t len = strlen(text);
    char *last = strrchr(path, '/');

    memmove(last + len, last, strlen(last) + 1);
    memcpy(last, text, len);
}

void tree_check(tree_t *t, int slot)
{
    char path[TREE_PATH];
    int to = tree_follow(t, tree_place(t, slot));
    const tree_node_t *n = to >= 0 ? &t->nodes[to] : nullptr;

    if (to == TREE_UNKNOWN || t->run->broken)
        return;
    if (n && n->kind == TREE_NONE)
        n = nullptr;
    tree_path(t, path, slot);
    respell(t, path);
    rules_expect(t->run, "the entry", os_path_entry(path), get_entry(n));
    check_info(t, path, n);
    check_folder(t, slot, n);
}

#ifdef _WIN32
// The numbers that Windows gives to SeBackupPrivilege and SeRestorePrivilege. A
// lookup of their names would keep files of the system open.
constexpr DWORD BACKUP = 17;
constexpr DWORD RESTORE = 18;

// An administrator can have a privilege on that opens each folder, whatever its
// rights are. An account with no such privilege has nothing to put off.
static void drop_privilege(DWORD number)
{
    TOKEN_PRIVILEGES off = {.PrivilegeCount = 1,
        .Privileges[0].Luid.LowPart = number};
    HANDLE token = nullptr;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES,
        &token))
        return;
    AdjustTokenPrivileges(token, FALSE, &off, 0, nullptr, nullptr);
    CloseHandle(token);
}

static bool is_denied(const wchar_t *wide)
{
    HANDLE folder = CreateFileW(wide, 0, FILE_SHARE_READ | FILE_SHARE_WRITE
        | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS, nullptr);

    if (folder == INVALID_HANDLE_VALUE)
        return (GetLastError() == ERROR_ACCESS_DENIED);
    CloseHandle(folder);
    return (false);
}

// Takes each right on a folder from each user, or gives all of them back. The
// owner can always do it.
static bool deny(const char *path, bool denied)
{
    ACL none = {};
    SECURITY_DESCRIPTOR rights = {};
    wchar_t wide[TREE_PATH];

    drop_privilege(BACKUP);
    drop_privilege(RESTORE);
    return (InitializeAcl(&none, sizeof(none), ACL_REVISION)
        && InitializeSecurityDescriptor(&rights, SECURITY_DESCRIPTOR_REVISION)
        && SetSecurityDescriptorDacl(&rights, TRUE, denied ? &none : nullptr,
            FALSE)
        && MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, TREE_PATH)
        && SetFileSecurityW(wide, DACL_SECURITY_INFORMATION, &rights)
        && is_denied(wide) == denied);
}
#else
static bool deny(const char *path, bool denied)
{
    return (!chmod(path, denied ? 0 : 0700));
}
#endif

// A make through a link to a folder works while the target is there, also when
// the user has no right on it. When the target is gone, the link hangs, and no
// folder is there.
static void check_hanging(const tree_t *t)
{
    static char target[TREE_PATH];
    static char link[TREE_PATH + 8];
    unsigned number = (unsigned)rules_below(t->run, 1000);
    char name[16];

    snprintf(name, sizeof(name), "t%u", number);
    snprintf(target, sizeof(target), "%.8000s/%s", t->base, name);
    snprintf(link, sizeof(link), "%.8000s/hangs", t->base);
    rules_expect(t->run, "a make of a target", os_folder_make(target), 0);
    rules_expect(t->run, "a link to a folder", os_link_make(link, name), 0);
    rules_expect(t->run, "a make on a link", os_folder_make(link), 0);
    if (!t->deep) {
        rules_expect(t->run, "a target with no right", deny(target, true), 1);
        rules_expect(t->run, "a make on a link to a target with no right",
            os_folder_make(link), 0);
        rules_expect(t->run, "a target with all rights", deny(target, false),
            1);
    }
    rules_expect(t->run, "a remove of the target", os_path_remove(target), 0);
    rules_expect(t->run, "a make on a link that hangs", os_folder_make(link),
        -1);
    rules_expect(t->run, "the entry of the link", os_path_entry(link), 0);
    snprintf(link + strlen(link), 8, "/in");
    rules_expect(t->run, "a make below a link that hangs",
        os_folder_make(link), -1);
    *strrchr(link, '/') = '\0';
    rules_expect(t->run, "a remove of the link", os_path_remove(link), 0);
}

// The root of the drive of the tree, or `/`, opens and has an entry.
static void check_root(const tree_t *t)
{
    char root[4] = "/";
    bool is_folder = false;
    os_folder_t *f;

    if (t->base[1] == ':')
        snprintf(root, sizeof(root), "%c:/", t->base[0]);
    f = os_folder_open(root);
    if (!rules_expect(t->run, "an open of the root", f != nullptr, 1))
        return;
    rules_expect(t->run, "an entry of the root", os_folder_read_entry(f,
        &is_folder) != nullptr, 1);
    os_folder_close(f);
}

// The name past the limit of the system, the name that Windows refuses, and a
// path of separators that is longer than each limit.
void tree_check_edges(tree_t *t)
{
    static char path[TREE_PATH];
    size_t at = (size_t)snprintf(path, sizeof(path), "%s/", t->base);
    os_file_info_t info = {.size = KEPT};
#ifdef _WIN32
    constexpr int REFUSED = -1;
    constexpr int SEPARATORS = -1;
#else
    constexpr int REFUSED = 0;
    constexpr int SEPARATORS = TREE_FOLDER;
#endif

    check_root(t);
    tree_check_here(t);
    tree_check_null(t);
    if (!t->run->broken)
        tree_check_names(t);
    if (t->run->broken)
        return;
    check_hanging(t);
    memset(path + at, 'n', NAME_PAST);
    path[at + NAME_PAST] = '\0';
    rules_expect(t->run, "the entry of a long name", os_path_entry(path), -1);
    rules_expect(t->run, "a remove of a long name", os_path_remove(path), -1);
    rules_expect(t->run, "the info of a long name",
        os_get_file_info(path, &info), -1);
    rules_expect(t->run, "the size of no info", (int64_t)info.size, KEPT);
    snprintf(path + at, sizeof(path) - at, "a<b");
    rules_expect(t->run, "the entry of a name that Windows refuses",
        os_path_entry(path), REFUSED);
    rules_expect(t->run, "a link with no target", os_link_make(path, ""), -1);
    memset(path, '/', sizeof(path) - 1);
    path[sizeof(path) - 1] = '\0';
    path[4096 + rules_below(t->run, 1000)] = '\0';
    rules_expect(t->run, "the entry of a path of separators",
        os_path_entry(path), SEPARATORS);
}
