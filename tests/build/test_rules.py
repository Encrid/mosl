# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import contextlib
import io
import sys
from pathlib import Path

ROOT = Path(sys.argv[1]).resolve()
CASE = Path(sys.argv[2]).resolve()
sys.path.insert(0, str(ROOT / '.toolchain' / 'tools'))
import shared
import test

REFUSAL = 'usage: rules <seeds>, and each row is <folder> <rule> [cut]'
AGAIN = 'usage: rules <seeds>, and again'
SAID = 'the rows: done\n%s' % REFUSAL
LOST = 'the rows: none\n%s' % REFUSAL
CLAIMS = {'status': 0, 'line': ['the rows: done']}
NAMED = dict(CLAIMS, refused=[REFUSAL])
MATCHED = dict(CLAIMS, matches=['usage: rules <seeds>'])
ROWS = [{'name': 'row %d' % at} for at in range(6)]
CRASH = 3221225477
STATE = {'mode': 'lost', 'runs': []}


def block(number, text):
    return 'row %d:\n%s\nstatus 0\nrow %d done\n' % (number, text, number)


def raced(config, values, outputs, group, where, case, broken, count, counted, failing, order):
    mode = STATE['mode']
    STATE['runs'].append(broken)
    found = []
    for at in order:
        lost = at == 0 and (mode == 'self' or mode in ('lost', 'refuses') and 3 in broken)
        found.append((True, 'fails, as it must') if at in broken else
                     (False, 'refused, and no claim names it: ' + REFUSAL if mode == 'refuses' else 'differs') if lost
                     else (True, 'as written'))
    return found, [(0, where)], tail_of(mode, broken)


def tail_of(mode, broken):
    tail = mode in ('tail-own', 'tail-named', 'tail-two') and 3 in broken or mode == 'tail-self' \
        or mode == 'tail-none' and {1, 3} <= broken
    lines = [(REFUSAL, frozenset({3}) if mode == 'tail-named' else frozenset())] if tail else []
    return lines + ([(AGAIN, frozenset())] if mode == 'tail-two' and 5 in broken else [])


def refused(code):
    # The code runs in this process: a process of its own for each code took most of the time of the table.
    try:
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            exec(code, {'test': test})
    except (Exception, SystemExit):
        return True
    return False


def masks(config, mode):
    STATE.update(mode=mode, runs=[])
    test.raced = raced
    found, _ = test.masked(dict(config, test=dict(config['test'], masks=1)), {}, {}, 'group', 'group/0',
                           {'rows': ROWS}, 1, False, None)
    runs = STATE['runs']
    lines = ['runs of the table of 6 rows with masks of 1: %d' % len(runs),
             'worlds that ran 2 times: %d' % (len(runs) - len(set(runs)))]
    lines += ['%s: %s' % (row['name'], how if not ok else 'fails by its own false input') for row, (ok, how) in
              zip(ROWS, found)]
    lines.append('worlds of 6 rows with masks of 3: %d' % len(test.worlds_of(6, 3)))
    wrong = refused('test.masks_of({"test": {"masks": 0}})') and refused('test.masks_of({"test": {"masks": 17}})')
    lines.append('masks of 0 and of 17 refused: %s' % ('yes' if wrong else 'no'))
    return lines


def made_of(meant):
    return {test.WROTE: [], test.MEANT: meant, test.RAN: ['rules'], test.CRASHES: False}


def bound(argv):
    config = {'test': {'timeout': 1}}
    running = test.started(argv, str(ROOT), 1)
    run = [test.ended(running, '')], [{'status': 0, 'line': ['the rows: done']}], made_of([])
    ok, how, _ = test.judged(config, 'group', True, run)
    return ['%s: %s' % ('fault' if not ok else 'pass', how)]


def judged(config, broken, said, claims, meant):
    ok, how, _ = test.judged(config, 'group', broken, ([(0, said)], [claims], made_of(meant)))
    return ['%s: %s' % ('fault' if not ok else 'pass', how)]


def table(config, said, broken, count, claims=None, code=0, meant=None):
    rows = [{'name': 'row %d' % at, 'claims': claims or CLAIMS} for at in range(count)]
    run = [(code, said)], [{'status': code}], made_of(meant or {})
    found, tail = test.answered(config, 'group', broken, run, rows, list(range(count)))
    named = sorted(at for _, namers in tail if isinstance(namers, frozenset) for at in namers)
    return ['%s: %s' % (row['name'], how) for row, (_, how) in zip(rows, found)] + ['tail: %d' % len(tail), (
        'tail named by rows: %s' % (', '.join(str(at) for at in named) or 'none'))]


def answers(said, code):
    head, blocks, numbers = test.answers_of(said, code)
    return ['answers %d of %d rows started; outside: %s' % (len(blocks), len(numbers), ' / '.join(
        line for line in head.split('\n') if line))]


def seeds_file():
    values, path = test.seeds_file({'build': CASE.as_posix()}, 'group', 0, {'seeds': [3, 5]})
    if path is None:
        return ['no file']
    at = CASE / 'tmp' / 'seeds' / test.RUN / 'group' / '0.txt'
    return ['lines %s; at <build>/tmp/seeds/<run>/group/0.txt: %s; in the variable seeds: %s' % (
        ', '.join(path.read_text(encoding='utf-8').split()), 'yes' if path == at else 'no',
        'yes' if values['seeds'] == at.as_posix() else 'no')]


def seeds_plain():
    _, path = test.seeds_file({'build': CASE.as_posix()}, 'group', 1, {'name': 'plain'})
    return ['no file' if path is None else 'a file']


def seeded(said):
    path = CASE / 'kept.txt'
    path.write_text('7\n9\n', encoding='utf-8')
    named = test.seeded(path, [('c', False, 'differs')], [(1, said)], False)
    return [named[0][2].replace(path.as_posix(), '<path>'), 'file kept: %s' % ('yes' if path.is_file() else 'no')]


def seeds_checked():
    cases = ['{"name": "c", "seeds": [1], "run": ["x"]}',
             '{"name": "c", "seeds": [1], "run": ["x", "{seeds}"], "env": {"A": "{seeds}"}}',
             '{"name": "c", "seeds": [], "run": ["x", "{seeds}"]}',
             '{"name": "c", "seeds": [-1], "run": ["x", "{seeds}"]}',
             '{"name": "c", "seeds": [True], "run": ["x", "{seeds}"]}']
    wrong = sum(refused('test.seeds_checked(%s, "p")' % case) for case in cases)
    right = not refused('test.seeds_checked({"name": "c", "seeds": [1], "run": ["x", "{seeds}"], '
                        '"false": {"run": ["y", "{seeds}"]}}, "p")')
    return ['refused %d of %d wrong cases; a right case passes: %s' % (wrong, len(cases), 'yes' if right else 'no')]


def seeds_added():
    none = refused('test.seeds_added([("g", [{"name": "c"}])], 2)')
    groups = test.seeds_added([('g', [{'name': 'c', 'seeds': [5]}, {'name': 'd'}])], 2)
    rule, plain = groups[0][1]
    grown = len(rule['seeds']) == 3 and rule['seeds'][0] == 5
    return ['a run with no rule case refused: %s; the rule case gets 2 seeds after 5: %s; a plain case gets none: %s'
            % ('yes' if none else 'no', 'yes' if grown else 'no', 'yes' if 'seeds' not in plain else 'no')]


def refusals_checked(texts):
    code = 'test.refusals_checked({"name": "c", "rows": [{"refused": %s}]}, "p")'
    return ['a refused text of %s refused: %s' % (texts, 'yes' if refused(code % texts) else 'no')]


def asserted(config, lines):
    return ['refusals %d' % len(test.unclaimed(config, '\n'.join(lines), []))]


def kinds_of(config):
    short = dict(config, test=dict(config['test'], timeout=1))
    one, two = frozenset({0}), frozenset({1})
    return {
        'unnamed': lambda: judged(config, False, SAID, CLAIMS, []) + [
            'refusal of 1 refused: %s' % ('yes' if refused('test.refusal_of({"test": {"refusal": 1}})') else 'no')],
        'named': lambda: judged(config, False, SAID, NAMED, []),
        'matched': lambda: judged(config, False, SAID, MATCHED, []),
        'table': lambda: table(config, block(1, SAID), False, 1),
        'table-named': lambda: table(config, block(1, SAID), False, 1, NAMED),
        'attributed': lambda: table(config, block(1, LOST) + block(2, 'the rows: none'), True, 2),
        'clean': lambda: table(config, block(1, 'the rows: none') + block(2, 'the rows: none'), True, 2),
        'true-refused': lambda: table(config, block(1, SAID) + block(2, 'the rows: none'), two, 2),
        'true-clean': lambda: table(config, block(1, 'the rows: done') + block(2, 'the rows: none'), two, 2),
        'meant-other': lambda: table(config, block(1, SAID) + block(2, 'the rows: none'), two, 2,
                                     meant={1: [REFUSAL]}),
        'meant-own': lambda: table(config, block(1, 'the rows: done') + block(2, LOST), two, 2, meant={1: [REFUSAL]}),
        'stopped': lambda: table(config, block(1, 'the rows: none') + REFUSAL + '\n', True, 2),
        'stopped-named': lambda: table(config, block(1, 'the rows: none') + REFUSAL + '\n', True, 2,
                                       meant={1: [REFUSAL]}),
        'timed-out': lambda: table(short, block(1, 'the rows: none') + REFUSAL + '\n', True, 2, code=None),
        'crash-silent': lambda: table(config, 'row 1:\n', one, 1, code=CRASH),
        'crash-last': lambda: table(config, block(1, 'the rows: none'), one, 1, code=CRASH),
        'crash-claimed': lambda: table(config, block(1, 'the rows: none'), one, 1),
        'unordered': lambda: table(config, block(2, 'the rows: done') + block(1, 'the rows: done'), False, 2),
        'ordered': lambda: table(config, block(1, 'the rows: done') + block(2, 'the rows: done'), False, 2),
        'marked': lambda: answers(' row 1: \nthe rows: done\nstatus 0\nrow 1 done \nrow 2:\nthe rows: none\n', 0),
        'unmarked': lambda: answers('the rows: done\nstatus 0\n\nthe rows: none\nstatus 0\n\n', 0),
        'broken': lambda: judged(config, True, LOST, CLAIMS, []),
        'meant': lambda: judged(config, True, LOST, CLAIMS, [REFUSAL]),
        'lost': lambda: masks(config, 'lost'),
        'apart': lambda: masks(config, 'apart'),
        'self': lambda: masks(config, 'self'),
        'refuses': lambda: masks(config, 'refuses'),
        'tail-named': lambda: masks(config, 'tail-named'),
        'tail-two': lambda: masks(config, 'tail-two'),
        'refused-empty': lambda: refusals_checked('[""]') + refusals_checked('[" "]'),
        'refused-text': lambda: refusals_checked('["x"]'),
        'tail-own': lambda: masks(config, 'tail-own'),
        'tail-self': lambda: masks(config, 'tail-self'),
        'tail-none': lambda: masks(config, 'tail-none'),
        'seeds-file': seeds_file,
        'seeds-plain': seeds_plain,
        'seeded': lambda: seeded('seed 7: names: a\nseed 9: names: b\nseed 7: names: c'),
        'seeded-silent': lambda: seeded('names: broken in 2 of 2 seeds'),
        'seeds-checked': seeds_checked,
        'seeds-added': seeds_added,
        'assert': lambda: asserted(config, ['Assertion failed: x, file a.c, line 3',
                                            "main: a.c:3: main: Assertion `x' failed."]),
        'no-assert': lambda: asserted(config, ['an assertion of x holds', 'main: a.c:3: main: x failed']),
        'bound': lambda: bound([sys.executable, '-I', '-c', 'import time; time.sleep(30)']),
        'ends': lambda: bound([sys.executable, '-I', '-c', 'print("the rows: none")']),
    }


def main():
    config = shared.config(ROOT)
    kinds = kinds_of(config)
    for number, line in enumerate(sys.stdin, 1):
        kind = line.strip()
        print('row %d:' % number, flush=True)
        print('\n'.join(kinds[kind]()))
        print('row %d done' % number, flush=True)


if __name__ == '__main__':
    main()
