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
RULE, SEEDED, BARE = ('rule',), ('seeded',), ('whole',)
SHOWN = 5
FLAG = re.compile(r'(?:^|\s)--seeds ([1-9][0-9]*)(?=\s|$)')
STEPS = ('order', 'output')
TOOL, OWN = '.toolchain/tools/reasons.py', '.toolchain/tests/settings.toml'
PLACES = ('.toolchain/project.toml', '.toolchain/config')
LEFT = {'no_reason': (None, 'are written by hand with no reason', 'make the new rows rules',
                      'is written by hand with no reason: make it a rule, or state its kind: ' + ', '.join(KINDS)),
        'no_inputs': (SEEDED, 'are rules that do not claim their inputs', 'claim the inputs of the new rows',
                      'is a rule that does not claim its inputs: write inputs = true in its claims')}
STATED = re.compile(r'[^#]*\b(%s)[ \t]*=[ \t]*([0-9]+)' % '|'.join(LEFT))


def names_seeds(given, claims):
    flag = FLAG.search(given)
    count = flag and re.compile(r'(?<![0-9])%s(?![0-9])' % flag.group(1))
    return bool(flag) and any(re.search(r'\bseeds?\b', text) and count.search(text)
                              for claim in claims for text in claim.get('line', []) + claim.get('matches', []))


def reason_of(case, row, rows):
    mine = [case.get('claims', {}), row.get('claims', {})]
    shown = any(claim.get('inputs') is True for claim in mine)
    if 'sweep' in case and shown and not any(key in claim for claim in mine for key in STEPS):
        return RULE
    given = ' '.join([*case['run'], row.get('in', '')])
    twins = [one.get('claims', {}) for one in rows if one.get('in') == row.get('in')]
    if 'seeds' in case or names_seeds(given, mine + twins):
        return RULE if shown else SEEDED
    kind, text = (row.get(key, case.get(key)) for key in ('kind', 'catches'))
    return BARE if kind == 'whole' and not (isinstance(text, str) and text.strip()) else kind


def largest(rows):
    count = collections.Counter(path for path, _, _ in rows)
    first = sorted(count.items(), key=lambda one: (-one[1], one[0]))[:SHOWN]
    return ', '.join('%s %d' % one for one in first)


def number_faults(rows, key, stated, mark):
    _, many, more, one = LEFT[key]
    if stated is None:
        return ['%s: the row %s %s' % (path, name, one) for path, name, _ in rows]
    if type(stated) is not int or stated < 1:
        return ['%s[test] %s is %s, and it is a whole number of 1 or more: at 0, remove the key' % (mark, key, stated)]
    if len(rows) == stated:
        return []
    step = more if len(rows) > stated else 'write %d' % len(rows) if rows else 'remove the key'
    return ['%d rows %s, and %s[test] %s states %d: %s' % (len(rows), many, mark, key, stated, step)
            + ('. The largest files: %s' % largest(rows) if rows else '')]


def row_faults(found, stated, mark):
    faults = ['%s: the row %s states the kind %s, and a kind is %s' % (path, name, kind, ', '.join(KINDS))
              for path, name, kind in found if kind not in (None, RULE, SEEDED, BARE, *KINDS)]
    faults += ['%s: the row %s has the kind whole and no catches: state the fault that it catches and no rule of a '
               'part can see' % (path, name) for path, name, kind in found if kind is BARE]
    for key, (left, *_) in LEFT.items():
        faults += number_faults([row for row in found if row[2] is left], key, stated.get(key), mark)
    return faults


def run_git(root, *words):
    return subprocess.run(['git', '-C', str(root), *words], capture_output=True, text=True, encoding='utf-8')


@functools.cache
def numbers_at(root, commit):
    words = '|'.join([*LEFT, OWN.replace('.', r'\.')])
    tool, numbers = '', {}
    for line in run_git(root, 'grep', '-E', words, commit, '--', TOOL, OWN, *PLACES).stdout.splitlines():
        path, text = line.split(':', 2)[1:]
        stated = STATED.match(text)
        if path == TOOL:
            tool += text
        elif stated:
            numbers[OWN + ': ' if path == OWN else '', stated.group(1)] = int(stated.group(2))
    return {(mark, key): numbers.get((mark, key), 0) for mark in ('', OWN + ': ') for key in LEFT
            if key in tool and (not mark or OWN in tool)}


def raised(root, span):
    if not shutil.which('git'):
        return []
    faults = []
    for line in run_git(root, 'log', '--format=%h %p', span, '--', OWN, *PLACES).stdout.splitlines():
        commit, *parents = line.split()
        before, after = numbers_at(root, parents[0]) if parents else {}, numbers_at(root, commit)
        faults += ['%s: %s[test] %s goes from %d to %d, and it may only fall' % (commit, *name, before[name], number)
                   for name, number in after.items() if number > before.get(name, number)]
    return faults


def main():
    args = arguments('--commits')
    settings, own = config(args.root).get('test', {}), args.root / OWN
    sets = [('', settings.get('cases', 'tests/cases'), settings)]
    if own.parent.is_dir():
        text = own.read_text(encoding='utf-8') if own.is_file() else ''
        sets.append((OWN + ': ', '.toolchain/tests/cases', tomllib.loads(text).get('test', {})))
    faults, count = [], 0
    for mark, folder, stated in sets:
        found = [(path, row['name'], reason_of(case, row, case.get('rows', [case])))
                 for path in files(args.root, [folder + '/**/*.toml'])
                 for case in tomllib.loads((args.root / path).read_text(encoding='utf-8')).get('case', [])
                 for row in case.get('rows', [case])]
        faults, count = faults + row_faults(found, stated, mark), count + len(found)
    report(faults + (raised(args.root, args.commits) if args.commits else []), count, 'rows')


if __name__ == '__main__':
    main()
