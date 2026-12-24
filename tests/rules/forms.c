/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #include "../../src/windows/os_whole.h"
#endif
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "rules.h"

#ifdef _WIN32
constexpr size_t FORM = 512;
constexpr unsigned FORMS = 64;

typedef enum {
    KIND_DRIVE,
    KIND_NETWORK,
    KIND_WHOLE,
    KIND_DEVICE,
} kind_t;

static void add_names(rules_run_t *run, char *path, uint64_t count)
{
    size_t at = strlen(path);

    for (uint64_t i = 0; i < count; i++)
        at += (size_t)snprintf(path + at, FORM - at, "\\%c%llx",
            (char)('a' + rules_below(run, 26)),
            (unsigned long long)rules_below(run, 1u << 20));
}

// The twin takes the kind and the parts of a path, and never reads its text.
// `top` is the root of the path, which ends before the separator of the first
// name.
static void make_form(rules_run_t *run, char *path, char *want, char *top)
{
    kind_t kind = (kind_t)rules_below(run, 4);
    char drive = (char)('A' + rules_below(run, 26));
    char share[FORM] = "";
    char names[FORM] = "";
    uint64_t count = rules_below(run, 4);
    bool ends = rules_below(run, 2);

    rules_reach(run, kind);
    add_names(run, share, 2);
    add_names(run, names, count);
    if (!count && kind != KIND_NETWORK)
        rules_reach(run, 4);
    if (kind == KIND_NETWORK) {
        snprintf(path, FORM, "\\%s%s%s", share, names, ends ? "\\" : "");
        snprintf(want, FORM, "\\\\?\\UNC%s%s", share, names);
        snprintf(top, FORM, "\\\\?\\UNC%s", share);
        return;
    }
    snprintf(path, FORM, "%s%c:%s%s", kind == KIND_WHOLE ? "\\\\?\\"
        : kind == KIND_DEVICE ? "\\\\.\\" : "", drive, names, ends || !count
        ? "\\" : "");
    snprintf(top, FORM, "%s%c:", kind == KIND_DEVICE ? "\\\\.\\"
        : "\\\\?\\", drive);
    snprintf(want, FORM, "%s%s", top, names);
}

void rules_check_forms(rules_run_t *run)
{
    char path[FORM];
    char want[FORM];
    char top[FORM];
    char got[FORM];
    wchar_t whole[OS_PLACE + FORM + 1];
    size_t len;

    for (unsigned i = 0; i < FORMS && !run->broken; i++) {
        make_form(run, path, want, top);
        len = strlen(path) + 1;
        for (size_t k = 0; k < len; k++)
            whole[OS_PLACE + k] = (wchar_t)(unsigned char)path[k];
        os_mark_whole(whole, len);
        for (size_t k = 0; k == 0 || whole[k - 1]; k++)
            got[k] = (char)whole[k];
        if (run->cut)
            want[rules_below(run, strlen(want))] ^= 1;
        rules_expect(run, "the form of a whole path", strcmp(got, want), 0);
        rules_expect(run, "the end of the root of a whole path",
            (int64_t)os_get_root_end(whole), (int64_t)strlen(top));
    }
}
#else
void rules_check_forms(rules_run_t *run)
{
    for (unsigned kind = 0; kind < 5; kind++)
        rules_reach(run, kind);
    rules_expect(run, "a form of a path", run->cut, 0);
}
#endif
