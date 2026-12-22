# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import subprocess
import sys
from pathlib import Path

ROOT = Path(sys.argv[1]).resolve()
sys.path.insert(0, str(ROOT / '.toolchain' / 'tools'))
import shared
import test

REFUSAL = 'usage: rules <folder> <rule> <seed> <count> [cut]'
SAID = 'the rows: done\n%s\n' % REFUSAL
LOST = 'the rows: none\n%s\n' % REFUSAL
CLAIMS = {'status': 0, 'line': ['the rows: done']}
NAMED = dict(CLAIMS, refused=[REFUSAL])
MATCHED = dict(CLAIMS, matches=['usage: rules <folder> <rule>'])
ROWS = [{'name': 'row %d' % at} for at in range(6)]
STATE = {'apart': False}


def raced(config, values, outputs, group, where, case, broken, count, counted, failing, order):
    found = []
    for at in order:
        lost = at == 0 and 3 in broken and not STATE['apart']
        found.append((True, 'fails, as it must') if at in broken else
                     (False, 'differs') if lost else (True, 'as written'))
    return found, [(0, where)]


def refused(key, value):
    code = 'import sys; sys.path.insert(0, %r); import test; test.%s_of({"test": {"%s": %r}})' % (
        str(ROOT / '.toolchain' / 'tools'), key, key, value)
    return subprocess.run([sys.executable, '-I', '-c', code], capture_output=True).returncode != 0


def masks(config, apart):
    STATE['apart'] = apart
    test.raced = raced
    found, ends = test.masked(dict(config, test=dict(config['test'], masks=1)), {}, {}, 'group', 'group/0',
                              {'rows': ROWS}, 1, False, None)
    lines = ['runs of the table of 6 rows with masks of 1: %d' % len(ends)]
    lines += ['%s: %s' % (row['name'], how if not ok else 'fails by its own false input') for row, (ok, how) in
              zip(ROWS, found)]
    lines.append('worlds of 6 rows with masks of 3: %d' % len(test.worlds_of(6, 3)))
    lines.append('masks of 0 and of 17 refused: %s' % ('yes' if refused('masks', 0) and refused('masks', 17) else 'no'))
    return lines


def bound(argv):
    config = {'test': {'timeout': 1}}
    running = test.started(argv, str(ROOT), 1)
    run = [test.ended(running, '')], [{'status': 0, 'line': ['the rows: done']}], {test.WROTE: []}
    ok, how, _ = test.judged(config, 'group', True, run)
    return ['%s: %s' % ('fault' if not ok else 'pass', how)]


def judged(config, broken, said, claims, meant):
    ok, how, _ = test.judged(config, 'group', broken, ([(0, said)], [claims], {test.WROTE: [], test.MEANT: meant}))
    return ['%s: %s' % ('fault' if not ok else 'pass', how)]


def tabled(config, claims):
    rows = [{'name': 'the rows', 'claims': claims}]
    found = test.answered(config, 'group', False, ([(0, SAID + '\n')], [{'status': 0}], {test.WROTE: []}), rows, [0])
    return ['%s: %s' % ('fault' if not found[0][0] else 'pass', found[0][1])]


def attributed(config, refusing):
    rows = [{'name': 'row %d' % at, 'claims': CLAIMS} for at in range(2)]
    said = LOST.replace(REFUSAL, REFUSAL if refusing else 'the rows: none') + '\nthe rows: none\n\n'
    found = test.answered(config, 'group', True, ([(0, said)], [{'status': 0}], {test.WROTE: []}), rows, [0, 1])
    return ['%s: %s' % (row['name'], how) for row, (_, how) in zip(rows, found)]


def worlded(config, said, flipped):
    rows = [{'name': 'row %d' % at, 'claims': CLAIMS} for at in range(2)]
    found = test.answered(config, 'group', frozenset(flipped), ([(0, said)], [{'status': 0}], {test.WROTE: []}),
                          rows, [0, 1])
    return ['%s: %s' % (row['name'], how) for row, (_, how) in zip(rows, found)]


def answer(config, kind):
    kinds = {
        'unnamed': lambda: judged(config, False, SAID, CLAIMS, []),
        'named': lambda: judged(config, False, SAID, NAMED, []),
        'matched': lambda: judged(config, False, SAID, MATCHED, []),
        'table': lambda: tabled(config, CLAIMS),
        'table-named': lambda: tabled(config, NAMED),
        'attributed': lambda: attributed(config, True),
        'clean': lambda: attributed(config, False),
        'true-refused': lambda: worlded(config, SAID + '\nthe rows: none\n\n', [1]),
        'true-clean': lambda: worlded(config, 'the rows: done\n\nthe rows: none\n\n', [1]),
        'stopped': lambda: worlded(config, 'the rows: none\n\n%s\n' % REFUSAL, [0, 1]),
        'unstopped': lambda: worlded(config, 'the rows: none\n\nthe rows: none\n\n%s\n' % REFUSAL, [0, 1]),
        'broken': lambda: judged(config, True, LOST, CLAIMS, []),
        'meant': lambda: judged(config, True, LOST, CLAIMS, [REFUSAL]),
        'lost': lambda: masks(config, False),
        'apart': lambda: masks(config, True),
        'bound': lambda: bound([sys.executable, '-I', '-c', 'import time; time.sleep(30)']),
        'ends': lambda: bound([sys.executable, '-I', '-c', 'print("the rows: none")']),
    }
    return kinds[kind]()


def main():
    config = shared.config(ROOT)
    for line in sys.stdin:
        kind = line.strip()
        print('\n'.join('%s: %s' % (kind, text) for text in answer(config, kind)))
        print('refusal of 1 refused: %s' % ('yes' if refused('refusal', 1) else 'no'))
        print('', flush=True)


if __name__ == '__main__':
    main()
