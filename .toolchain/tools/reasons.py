# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import collections
import functools
import re
import shutil
import subprocess
import tomllib

from shared import arguments, config, files, report

KINDS = ('message', 'format', 'wire', 'code', 'whole')
RULE = ('rule',)
BARE = ('whole',)
SHOWN = 5
FLAG = re.compile(r'(?:^|\s)--seeds ([1-9][0-9]*)(?=\s|$)')
STATED = re.compile(r'^[^#\n]*\bno_reason[ \t]*=[ \t]*([0-9]+)', re.M)
PLACES = ('.toolchain/project.toml', '.toolchain/config')
TOOL = '.toolchain/tools/reasons.py'


def names_seeds(given, claims):
    flag = FLAG.search(given)
    count = flag and re.compile(r'(?<![0-9])%s(?![0-9])' % flag.group(1))
    return bool(flag) and any(re.search(r'\bseeds?\b', text) and count.search(text)
                              for claim in claims for text in claim.get('line', []) + claim.get('matches', []))


def reasons_of(path, cases):
    found = []
    for case in cases:
        rows = case.get('rows', [case])
        for row in rows:
            given = ' '.join([*case['run'], row.get('in', '')])
            claims = [case.get('claims', {})] + [one['claims'] for one in rows if one.get('in') == row.get('in')]
            ruled = 'seeds' in case or names_seeds(given, claims)
            kind, text = (row.get(key, case.get(key)) for key in ('kind', 'catches'))
            bare = kind == 'whole' and not (isinstance(text, str) and text.strip())
            found.append((path, row['name'], RULE if ruled else BARE if bare else kind))
    return found


def largest(rows):
    count = collections.Counter(path for path, _, _ in rows)
    first = sorted(count.items(), key=lambda one: (-one[1], one[0]))[:SHOWN]
    return ', '.join('%s %d' % one for one in first)


def row_faults(found, stated):
    kinds = ', '.join(KINDS)
    faults = ['%s: the row %s states the kind %s, and a kind is %s' % (path, name, kind, kinds)
              for path, name, kind in found if kind not in (None, RULE, BARE, *KINDS)]
    faults += ['%s: the row %s has the kind whole and no catches: state the fault that it catches and no rule of a '
               'part can see' % (path, name) for path, name, kind in found if kind is BARE]
    left = [row for row in found if row[2] is None]
    if stated is None:
        return faults + ['%s: the row %s is written by hand with no reason: make it a rule, or state its kind: %s'
                         % (path, name, kinds) for path, name, _ in left]
    if type(stated) is not int or stated < 1:
        return faults + ['[test] no_reason is %s, and it is a whole number of 1 or more: at 0, remove the key' % stated]
    if len(left) > stated:
        faults.append('%d rows are written by hand with no reason, and [test] no_reason states %d: make the new rows '
                      'rules. The largest files: %s' % (len(left), stated, largest(left)))
    elif len(left) < stated:
        faults.append('%d rows are written by hand with no reason, and [test] no_reason states %d: %s'
                      % (len(left), stated, 'write %d. The largest files: %s' % (len(left), largest(left)) if left
                         else 'remove the key'))
    return faults


def run_git(root, *words):
    return subprocess.run(['git', '-C', str(root), *words], capture_output=True, text=True, encoding='utf-8')


@functools.cache
def number_at(root, commit):
    if run_git(root, 'cat-file', '-e', '%s:%s' % (commit, TOOL)).returncode:
        return None
    text = run_git(root, 'grep', '-h', '-E', 'no_reason', commit, '--', *PLACES).stdout
    stated = STATED.search(text)
    return int(stated.group(1)) if stated else 0


def raised(root, span):
    if not shutil.which('git'):
        return []
    faults = []
    for line in run_git(root, 'log', '--format=%h %p', span, '--', *PLACES).stdout.splitlines():
        commit, *parents = line.split()
        before, after = parents and number_at(root, parents[0]), number_at(root, commit)
        if parents and None not in (before, after) and after > before:
            faults.append('%s: [test] no_reason goes from %d to %d, and it may only fall' % (commit, before, after))
    return faults


def main():
    args = arguments('--commits')
    settings = config(args.root).get('test', {})
    found = []
    for path in files(args.root, [settings.get('cases', 'tests/cases') + '/**/*.toml']):
        cases = tomllib.loads((args.root / path).read_text(encoding='utf-8')).get('case', [])
        found += reasons_of(path, cases)
    faults = row_faults(found, settings.get('no_reason'))
    report(faults + (raised(args.root, args.commits) if args.commits else []), len(found), 'rows')


if __name__ == '__main__':
    main()
