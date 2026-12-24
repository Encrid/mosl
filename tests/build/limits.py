# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import sys
import threading
import types
from pathlib import Path

import runs
from runs import chance, pick, reached

import guard

COMPILED = 'return re.compile(found) if found else None'
CUTS = {'late-code': ("return None if running['late'].is_set() else code, said", 'return code, said'),
        'late-lost': ("return None if running['late'].is_set() else code, said",
                      "return (None, '') if running['late'].is_set() else (code, said)"),
        'masks-low': ('not 1 <= masks <= 16', 'not 0 <= masks <= 16'),
        'masks-high': ('not 1 <= masks <= 16', 'not 1 <= masks <= 17'),
        'refusal-any': ('    if not isinstance(found, str):\n        die(REFUSAL)\n', '    found = str(found)\n'),
        'no-mingw': (COMPILED, "return re.compile(found.replace('Assertion failed:', 'no line'))"),
        'no-glibc': (COMPILED, "return re.compile(found.replace('Assertion .+ failed', 'no line'))"),
        'each-assertion': (COMPILED, "return re.compile(found + '|(?i:assertion)')")}
NAMES = ('a', 'main', 'os_page', 'value of x')
SAID = {'mingw': 'Assertion failed: {x}, file {f}.c, line {n}',
        'glibc': "{p}: {f}.c:{n}: {p}: Assertion `{x}' failed.",
        'holds': 'an assertion of {x} holds in {f}.c at line {n}',
        'no name': '{p}: {f}.c:{n}: {p}: {x} failed',
        'passed': "{p}: {f}.c:{n}: {p}: Assertion `{x}' passed."}
KEPT = {}
MASKS = '[test] masks and --masks are a count from 1 to 16, or all'


class Program:
    # A command with no process: it writes its lines, and then it ends, or it waits until the limit stops it.
    def __init__(self, lines, code, waits):
        self.lines, self.code, self.stopped = lines, code, threading.Event()
        self.stdin = types.SimpleNamespace(write=len, flush=int, close=int)
        self.stdout = types.SimpleNamespace(read=self.read, closed=False)
        if not waits:
            self.stopped.set()

    def read(self):
        self.stopped.wait()
        return ''.join(line + '\n' for line in self.lines).encode('utf-8')

    def kill(self):
        self.code = 1
        self.stopped.set()

    def wait(self):
        self.stopped.wait()
        return self.code


def tried_limit(space, draw, reach):
    lines, code, waits = [pick(draw, NAMES) for _ in range(next(draw) % 4)], next(draw) % 3, chance(draw, 8)
    broken = chance(draw, 2)
    runs.MADE.append((lines, code, waits, broken))
    space['signals'] = types.SimpleNamespace(started=lambda *_: Program(lines, code, waits))
    end = space['ended'](space['timed_start'](['p'], '.', 0.001 if waits else 60), 'x')
    reached(reach, 'a command past its limit' if waits else 'a command in time')
    want = None if waits else code, ''.join(line + '\n' for line in lines)
    mine = {space['MEANT']: [], space['WROTE']: [], space['RAN']: ['p'], space['CRASHES']: False, 'root': '.'}
    ok, how, _ = space['judged']({'test': {'timeout': 1}}, 'g', broken, ([end], [{'status': 0}], mine))
    told = (False, 'did not end in 1 seconds') if waits else (
        (False, 'still as written') if broken else (True, 'as written')) if code == 0 else (
            (True, 'fails, as it must') if broken else (False, 'differs'))
    return [] if (end, (ok, how)) == (want, told) else ['%r gives %r, not %r' % (
        runs.MADE[-1], (end, ok, how), (want, told))]


def stop_of(task, given):
    try:
        return task(given), None
    except SystemExit as stop:
        return None, str(stop).split(': ', 1)[1]


def tried_settings(space, draw, reach):
    masks = pick(draw, ('all', True, 0, 17, -1, 1.0, None, '3', '17', 'x', 1 + next(draw) % 16))
    refusal = pick(draw, (1, True, ['x'], '(', '[a', 'x', '', 'a|b'))
    runs.MADE.append((masks, refusal))
    space['GIVEN'] = {'masks': None, 'seeds': None}
    found = stop_of(space['masks_of'], {'test': {'masks': masks}}), stop_of(space['refusal_of'], {
        'test': {'refusal': refusal}})
    count = 16 if masks == 'all' else 3 if masks == '3' else masks if type(masks) is int and 1 <= masks <= 16 else None
    right = refusal in ('x', '', 'a|b')
    reached(reach, 'right masks' if count else 'wrong masks')
    reached(reach, 'a right refusal' if right else 'a wrong refusal')
    kept = found[1][0].pattern if found[1][0] else ''
    want = (count, None if count else MASKS), (refusal if right else '', None if right else space['REFUSAL'])
    given = found[0], (kept, found[1][1])
    return [] if given == want else ['%r gives %r, not %r' % (runs.MADE[-1], given, want)]


def tried_assertions(space, draw, reach):
    kinds = [pick(draw, sorted(SAID)) for _ in range(1 + next(draw) % 4)]
    lines = [SAID[kind].format(x=pick(draw, NAMES), f=pick(draw, NAMES), p=pick(draw, NAMES), n=1 + next(draw) % 900)
             for kind in kinds]
    runs.MADE.append(lines)
    for kind in kinds:
        reached(reach, 'an assertion: %s' % kind)
    want = list(dict.fromkeys(line for kind, line in zip(kinds, lines) if kind in ('mingw', 'glibc')))
    KEPT['config'] = KEPT.get('config') or space['shared'].config(Path(sys.argv[1]))
    found = space['unclaimed'](KEPT['config'], '\n'.join(lines), [])
    # With the word of a failed assertion in this text, the row would fail by a refusal, and not by its claim.
    return [] if found == want else [('the lines %r give %r, not %r' % (lines, found, want)).replace('ssertion', 'ssert')]


RULES = {'the limits': tried_limit, 'the settings': tried_settings, 'the assertions': tried_assertions}


if __name__ == '__main__':
    guard.guarded()
    runs.main(CUTS, RULES)
