# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import collections
import concurrent.futures
import contextlib
import io
import sys
import types
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / 'shared'))

import digests
import guard

MASK = (1 << 64) - 1
WORDS = ('Ada', 'Bob', 'Eve')
AGAIN = '    if broken or counted or len(forward) < 2%s or not all(ok for ok, _ in found):'
CUTS = {'serial': ('    if alone or count < 2:\n        return [task(at)', '    if True:\n        return [task(at)'),
        'no-alone': ('    if alone or count < 2:\n        return [task(at)',
                     '    if count < 2:\n        return [task(at)'),
        'no-cap': ('ThreadPoolExecutor(min(count, SLOTS[\'count\']))', 'ThreadPoolExecutor(count)'),
        'completed': ('            return list(found)',
                      '            return [one.result() for one in concurrent.futures.as_completed(\n'
                      '                [pool.submit(slotted, free, task, at) for at in range(count)])]'),
        'one-folder': ("'%s/world_%d' % (where, at)", "'%s/world' % where"),
        'no-memo': ('        if flipped not in kept:\n            kept[flipped] = run(',
                    '        if True:\n            kept[flipped] = run('),
        'no-lend': ('    if free:\n        free.release()\n', ''),
        'no-slot': ('    with free:\n        return task(at)', '    if free:\n        return task(at)'),
        'blame-all': ('else {owner} - namers', 'else flipped - namers'),
        'blame-none': ('flipped - namers if owner is None', 'flipped if owner is None'),
        'blame-one-line': ('any(one == line for one, _ in result[2])', 'bool(result[2])'),
        'self-passes': ('return [(False, UNNAMED % line) if ok else (ok, how) for ok, how in found]', 'return found'),
        'guilty-of-first': ('if guilty in (None, SELF) or not losing(at)(', 'if guilty in (None, SELF) or False and ('),
        'self-blamed': ('    if losing(at)(world(frozenset())):\n        return world(frozenset())[0][at]\n', ''),
        'ports': ('            port = 0 if port in PORTS else port', '            port = port'),
        'apart': (AGAIN % " or case.get('apart')", AGAIN % ''),
        'kept-once': (AGAIN % " or case.get('apart')",
                      AGAIN[:-1] % " or case.get('apart')" + " or len({row['in'] for row in case['rows']}) == 1:"),
        'no-crash': ('why = why or (None if early else crash)', 'why = why or None'),
        'crash-status': ('[unended(claims[0]) if early else claims[0]]', '[claims[0]]'),
        'crash-text': ("(early or 'the command ended at this row')", "'the command ended at this row'"),
        'crash-each': ('if crash and len(blocks) < len(rows) and', 'if crash and'),
        'crash-of-helper': (' and crashed_unstated(claims[0], code, said) else None', ' else None'),
        'crash-claimed': ('and crashed_unstated(claims[0], code, said) else', 'and crashed(code, said) else')}
MADE, ONLY = [], 'fails only by a refusal, not by its claim: %s'
UNNAMED = 'refused, and no claim names it: %s'
ENDS = (('calm', 0), ('calm', 1), ('calm', 3), ('panic', 3), ('crash', 139), ('fault', 0xC0000005), ('kill', 143))


def drawn(seed):
    state = seed or 1
    while True:
        state ^= (state << 13) & MASK
        state ^= state >> 7
        state ^= (state << 17) & MASK
        yield state


def pick(draw, items):
    return items[next(draw) % len(items)]


def chance(draw, count):
    return next(draw) % count == 0


def reached(reach, kind):
    reach[kind] = reach.get(kind, 0) + 1


class Pool:
    def __init__(self, made, draw, workers):
        self.draw, self.waiting = draw, []
        made.append({'workers': workers, 'tasks': 0})
        self.mine = made[-1]

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.ran(self.waiting)

    def submit(self, task, *args):
        future = concurrent.futures.Future()
        self.waiting.append((future, task, args))
        self.mine['tasks'] += 1
        return future

    def ran(self, jobs):
        jobs = list(jobs)
        done = []
        while jobs:
            future, task, args = jobs.pop(next(self.draw) % len(jobs))
            if (future, task, args) in self.waiting:
                self.waiting.remove((future, task, args))
                future.set_result(task(*args))
            done.append(future)
        return done

    def map(self, task, items):
        futures = [self.submit(task, item) for item in items]
        self.ran([job for job in self.waiting if job[0] in futures])
        return (future.result() for future in futures)

    def completed(self, futures):
        return self.ran([job for job in self.waiting if job[0] in futures])


class Slot:
    def __init__(self):
        self.level, self.low, self.taken = 0, 0, 0

    def acquire(self):
        self.level -= 1
        self.taken += 1
        self.low = min(self.low, self.level)

    def release(self):
        self.level += 1

    def __enter__(self):
        self.acquire()

    def __exit__(self, *_):
        self.release()


def pooled(space, draw):
    made, pools, draw = [], [], drawn(next(draw))

    def executor(workers):
        pools.append(Pool(made, draw, workers))
        return pools[-1]

    def completed(futures):
        return pools[-1].completed(list(futures))
    space['concurrent'] = types.SimpleNamespace(futures=types.SimpleNamespace(
        ThreadPoolExecutor=executor, as_completed=completed, Future=concurrent.futures.Future))
    return made


def shows(cause, flipped):
    kind, by = cause
    return kind == 'self' or kind == 'any' and bool(by & flipped) or kind == 'both' and by <= flipped


def model_lost(rows, cause, refuses, guilty, flipped):
    kind, by = cause
    if kind == 'self':
        return UNNAMED % 'a row' if refuses else 'differs'
    named = [at for at in sorted(flipped) if kind == 'both' or at in by]
    named = named if kind == 'both' else [guilty] if guilty in by else named[:1]
    texts = ', '.join('"%s"' % rows[at]['name'] for at in named)
    return '%s in the world where the row%s' % ('refuses' if refuses else 'loses its true lines', (
        's %s run their false input' if kind == 'both' else ' %s runs its false input') % texts)


def model_tail(found, line, flipped):
    (kind, by), namers, text = line
    if kind == 'self':
        return [(False, UNNAMED % text) if ok else (ok, how) for ok, how in found]
    blamed = flipped - namers if kind == 'both' else {min(by & flipped)} - namers
    return [(False, ONLY % text) if ok and at in blamed else (ok, how) for at, (ok, how) in enumerate(found)]


def model_worlds(rows, causes, lines, first):
    found, shown = [(True, 'fails, as it must')] * len(rows), None
    for place, flipped in enumerate(first):
        lost = [at for at in range(len(rows)) if at not in flipped and shows(causes[at][0], flipped)]
        kind, by = causes[lost[0]][0] if lost else ('self', ())
        guilty = min(by & flipped) if kind == 'any' else None
        for at in lost:
            if found[at][0]:
                shown = place if shown is None else shown
                found[at] = (False, model_lost(rows, *causes[at], guilty, flipped))
        for line in lines:
            if shows(line[0], flipped):
                shown = place if shown is None else shown
                found = model_tail(found, line, flipped)
    return found, [(0, 'g/0/world_%d' % (shown or 0))]


def cause_of(draw, count, at):
    others = [other for other in range(count) if other != at]
    kinds = ('any', 'any', 'any', 'both', 'self') if at is None else ('none', 'none', 'any', 'any', 'both', 'self')
    kind = pick(draw, kinds if len(others) > 1 else ('none', 'none', 'self'))
    if kind == 'any':
        return kind, frozenset([pick(draw, others)] + [other for other in others if chance(draw, 6)])
    one = pick(draw, others) if kind == 'both' else 0
    return kind, frozenset([one, pick(draw, [other for other in others if other != one])] if kind == 'both' else ())


def lines_of(draw, count):
    lines = [(cause_of(draw, count, None), frozenset(at for at in range(count) if chance(draw, 3)), 'line %d' % number)
             for number in range(pick(draw, (0, 1, 2, 2)))]
    return [line for line in lines if line[0][0] != 'none']


def tried_worlds(space, draw, reach):
    count, masks, cap, alone = 1 + next(draw) % 12, 1 + next(draw) % 16, 1 + next(draw) % 6, chance(draw, 5)
    rows = [{'name': 'row %d' % at} for at in range(count)]
    causes, lines = [(cause_of(draw, count, at), chance(draw, 3)) for at in range(count)], lines_of(draw, count)
    runs, made, slot = [], pooled(space, draw), Slot()

    def raced(config, values, outputs, group, where, case, broken, copies, counted, failing, order):
        runs.append((broken, where))
        return [(True, 'fails, as it must') if at in broken else
                (False, UNNAMED % 'a row' if causes[at][1] else 'differs') if shows(causes[at][0], broken) else
                (True, 'as written') for at in order], [(0, where)], [
                    (text, namers & broken) for cause, namers, text in lines if shows(cause, broken)]
    space['raced'], space['SLOTS'] = raced, {'free': slot, 'count': cap}
    case = {'name': 't', 'rows': rows, 'alone': alone}
    MADE.append((case, [(kind, sorted(by), refuses) for (kind, by), refuses in causes],
                 [(kind, sorted(by), sorted(namers)) for (kind, by), namers, _ in lines], masks, cap))
    got = space['masked']({'test': {'masks': masks}}, {}, {}, 'g', 'g/0', case, 1, False, None)
    first = list(dict.fromkeys(space['worlds_of'](count, masks)))
    want, faults, many = model_worlds(rows, causes, lines, first), [], len(first) > 1 and not alone
    seen = collections.Counter(broken for broken, _ in runs)
    if got != want:
        faults.append('%d rows with %d masks give %r, not %r' % (count, masks, got, want))
    if any(number > 1 for number in seen.values()) or not set(first) <= set(seen):
        faults.append('%d rows with %d masks run the worlds %r' % (count, masks, sorted(map(sorted, seen.elements()))))
    if len({where for _, where in runs}) != len(runs):
        faults.append('%d worlds share %d folders' % (len(runs), len({where for _, where in runs})))
    pools = [(one['workers'], one['tasks']) for one in made]
    if pools != ([(min(len(first), cap), len(first))] if many else []):
        faults.append('%d worlds with %d slots, alone %s, make the pools %r' % (len(first), cap, alone, pools))
    if slot.low < 0 or slot.level != 0 or slot.taken != (len(first) + 1 if many else 0):
        faults.append('%d worlds leave the slots at %d, at least %d, taken %d times' % (
            len(first), slot.level, slot.low, slot.taken))
    reached(reach, 'alone' if alone else 'capped' if len(first) > cap else 'parallel' if many else 'one-world')
    for _, how in want[0]:
        reached(reach, 'a row that ' + ' '.join(how.split(',')[0].split()[:3]))
    return faults


def program(kind, lines):
    seen, said = set(), []
    for number, line in enumerate(lines, 1):
        word = 'first' if kind == 'counting' and number == 1 else line
        word += ' again' if kind == 'memo' and line in seen else ''
        seen.add(line)
        said += ['row %d:' % number, 'got %s' % word, 'row %d done' % number]
    return '\n'.join(said)


def tried_reverse(space, draw, reach):
    count, kind = 2 + next(draw) % 4, pick(draw, ('fresh', 'counting', 'memo'))
    kept, apart = chance(draw, 2), chance(draw, 3)
    ins = [WORDS[0]] * count if kept else [pick(draw, WORDS) for _ in range(count)]
    answers = program(kind, ins).split('\n')[1::3]
    rows = [{'name': 'row %d' % at, 'in': ins[at], 'false': 'x', 'claims': {'line': [answers[at]]}}
            for at in range(count)]
    starts = []
    MADE.append((kind, apart, rows))

    def run_copies(config, values, outputs, group, where, case, broken, count, counted, failing, order):
        starts.append(list(order))
        mine = {'root': '.', space['MEANT']: {}, space['WROTE']: [], space['RAN']: ['program'], space['CRASHES']: False}
        return [([(0, program(kind, [case['rows'][at]['in'] for at in order]))], [case['claims']], mine)] * count
    space['run_copies'] = run_copies
    back = program(kind, ins[::-1]).split('\n')[1::3][::-1]
    want = [(True, 'as written')] * count if back == answers or apart else [
        (True, 'as written') if back[at] == answers[at] else (False, 'differs in the reverse order')
        for at in range(count)]
    case = {'name': 't', 'rows': rows, 'claims': {'status': 0}} | ({'apart': True} if apart else {})
    found, _ = space['tabled']({'test': {'timeout': 60}}, {}, {}, 'g', 0, case, False, 1)
    faults = [] if found == want else ['%s rows %r of a %s program give %r, not %r' % (count, ins, kind, found, want)]
    if starts != [list(range(count))] + ([] if apart else [list(range(count))[::-1]]):
        faults.append('%d rows start the command in the orders %r' % (count, starts))
    reached(reach, 'apart' if apart else '%s-%s' % ('kept' if kept else 'mixed',
                                                  'shared' if back != answers else 'fresh'))
    return faults


def tried_ports(space, draw, reach):
    count, size, given = 2 + next(draw) % 12, 3 + next(draw) % 6, []
    draw = drawn(next(draw))
    MADE.append((count, size))

    def bound(kind, port):
        given.extend([] if port else [40000 + next(draw) % (count + size)])
        return port or given[-1]
    space['bound'], space['PORTS'] = bound, collections.deque(maxlen=256)
    ports = [space['free_port']() for _ in range(count)]
    if len(set(given)) < len(given):
        reached(reach, 'repeat')
    return [] if len(set(ports)) == count else ['%d calls give the ports %r' % (count, ports)]


def end_of(draw, count, claimed):
    if claimed:
        return 'crash', 139, next(draw) % count, False, {'status': 139}, True
    kind, code = pick(draw, ENDS)
    given = pick(draw, (count, next(draw) % (count + 1)))
    claim = pick(draw, ({'status': 0}, {'status': 0}, {'status': code}, {'status_not': 0}, {'has': ['row 1:']}))
    helped = chance(draw, 4)
    return kind, code, given, given < count and chance(draw, 2), claim, helped


def written_by(kind, inputs, given, begun):
    lines = [line for at in range(given)
             for line in ('row %d:' % (at + 1), 'got ' + inputs[at], 'row %d done' % (at + 1))]
    panic = ['thread 7 panic: division by zero'] * (kind == 'panic')
    return '\n'.join(lines + ['row %d:' % (given + 1)] * begun + panic)


def model_ends(space, end, good, broken):
    kind, code, given, begun, claim, helped = end
    count, told, stated = len(good), space['status'](code), claim.get('status') == code
    claimed = stated or 'status_not' in claim and code != 0
    if kind in ('kill', 'fault') and not claimed:
        reached = given + begun
        return [(False, 'has no result: the command ended with %s %s' % (
            told, 'at row %d of %d, row %d' % (reached, count, reached - 1) if reached else 'before row 1'))] * count
    crash = 'crashed: the program p ended with ' + told if kind in ('panic', 'crash', 'fault') and not stated else None
    given -= kind == 'fault' and given > 0 and not begun
    if helped and not crash or crash and given == count:
        return [(False, crash or 'crashed: the program h ended with ' + space['status'](139))] * count
    true = given + begun > 0 if 'has' in claim else claimed or crash or code == claim.get('status')
    if not true:
        return [(False, 'is in a run that differs')] * count
    last = [(False, 'has no answer: ' + (crash or 'the command ended at this row'))] if given < count else []
    return [(not one, 'still as written' if one else 'fails, as it must') if broken else (
        one, 'as written' if one else 'differs') for one in good[:given]] + last + [
            (False, 'has no answer')] * (count - given - 1)


def tried_end(space, draw, reach, claimed=False):
    inputs = [pick(draw, WORDS) for _ in range(1 + next(draw) % 4)]
    good = [not chance(draw, 3) for _ in inputs]
    rows = [{'name': 'row %d' % at, 'claims': {'line': ['got ' + (word if good[at] else 'none')]}}
            for at, word in enumerate(inputs)]
    end, broken = end_of(draw, len(rows), claimed), chance(draw, 3)
    kind, code, given, begun, claim, helped = end
    MADE.append((rows, end, broken))
    mine = {'root': '.', space['MEANT']: {}, space['WROTE']: [], space['RAN']: ['p', 'h'], space['CRASHES']: False}
    run = ([(code, written_by(kind, inputs, given, begun)), (139 if helped else 0, '')], [claim, {}], mine)
    found, _ = space['answered']({'test': {'timeout': 60}}, 'g', broken, run, rows, list(range(len(rows))))
    want = model_ends(space, end, good, broken)
    word = 'before the last answer' if given < len(rows) else 'after the last answer'
    reached(reach, 'a crash of the helper' if helped else 'a %s %s' % (kind, word))
    return [] if found == want else ['the end %s of %r gives %r, not %r' % (end, inputs, found, want)]


def tried_ends(space, draw, reach):
    return [line for at in range(5) for line in tried_end(space, draw, reach, at == 4)]


RULES = {'the worlds': tried_worlds, 'the reverse order': tried_reverse, 'the ports': tried_ports,
         'the ends': tried_ends}
FORCED = range(301, 311)


def safe(tried, space, draw, reach):
    kept = dict(space)
    try:
        return digests.gave(tried(space, draw, reach))
    except Exception as error:
        return ['a stop by %s: %s' % (type(error).__name__, error)]
    finally:
        space.update(kept)


def checked(space, seeds, rules):
    reach, failed, given = {}, dict.fromkeys(rules, 0), []
    digests.fresh()
    for seed in seeds:
        draw = drawn(seed)
        MADE.clear()
        for rule, tried in rules.items():
            lines = [line for _ in range(16) for line in safe(tried, space, draw, reach)]
            failed[rule] += 1 if lines else 0
            for line in lines:
                print('seed %d: %s: %s' % (seed, rule, line))
        digests.seen(MADE)
        given.append(digests.taken())
    lines = [line for tried in rules.values() for seed in FORCED for line in safe(tried, space, drawn(seed), {})]
    for line in lines:
        print('the forced tables: %s' % line)
    for kind in sorted(reach):
        print('the reach of %s: %d' % (kind, reach[kind]))
    print(digests.line_of(given))
    print('the forced tables: %d, %d fail' % (len(FORCED) * len(rules), len(lines)))
    for rule, count in failed.items():
        print('%s: %d seeds, %d fail' % (rule, len(seeds), count))


def answer(source, path, cut, seeds, rules):
    text, said = source, io.StringIO()
    with contextlib.redirect_stdout(said):
        if cut:
            if cut[0] not in text:
                print('the cut finds no text of test.py to change')
            text = text.replace(*cut)
        space = {'__name__': 'test', '__file__': path}
        exec(compile(text, path, 'exec'), space)
        checked(space, seeds, rules)
    return said.getvalue()


def main(cuts=CUTS, rules=RULES):
    root = Path(sys.argv[1])
    seeds = [int(one) for one in Path(sys.argv[2]).read_text(encoding='utf-8').split()]
    tools = (root / '.toolchain' / 'tools').resolve()
    sys.path.insert(0, str(tools))
    sys.argv[0] = 'test.py'
    __import__('test')
    path, kept = str(tools / 'test.py'), {}
    source = Path(path).read_text(encoding='utf-8')
    for number, line in enumerate(sys.stdin, 1):
        mode = line.strip()
        print('row %d:' % number)
        if mode not in kept:
            kept[mode] = answer(source, path, cuts.get(mode), seeds, rules)
        print(kept[mode], end='')
        print('row %d done' % number, flush=True)


if __name__ == '__main__':
    guard.guarded()
    main()
