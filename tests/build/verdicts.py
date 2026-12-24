# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import sys
from pathlib import Path

import runs
from runs import chance, pick, reached

import guard

WORDS, FAULTS, STYLES = ('Ada', 'Bob', 'Eve'), ('disk', 'heap', 'link'), ('whole', 'part', 'late', 'long')
ENDS = ('calm',) * 20 + ('late', 'wrote', 'bad', 'crash', 'kill')
CODES = {'calm': 0, 'late': None, 'wrote': 0, 'bad': 1, 'crash': 139, 'kill': 143}
TOP = 1 << 63
OWN = "outer + named_of([rows[at]['claims']], mine) + mine[MEANT].get(at, [])"
CUTS = {'near': ('return 0 <= at <= found.end()', 'return at >= 0'),
        'early-only': ('return 0 <= at <= found.end()', 'return 0 <= at < found.end()'),
        'any-claim': ("for text in claim.get('refused', [])]",
                      "for text in claim.get('refused', []) + claim.get('has', [])]"),
        'meant-of-all': ('for at in order if flipped_of(broken, at)}', 'for at in order}'),
        'meant-of-others': (OWN, OWN.replace('mine[MEANT].get(at, [])', 'sum(mine[MEANT].values(), [])')),
        'no-row-claim': (OWN, 'outer + mine[MEANT].get(at, [])'),
        'no-tail': ("tail = unclaimed(config, '\\n'.join([head] + [text for _, text in ends[1:]]), outer)",
                    'tail = []'),
        'no-helper': ("'\\n'.join([head] + [text for _, text in ends[1:]])", 'head'),
        'refused-passes': ('if own[at] and not (flipped_of(broken, at) and held)', 'if own[at] and False'),
        'held-refused': ('if own[at] and not (flipped_of(broken, at) and held)', 'if own[at]'),
        'late-tail': ('return [(False, why)] * len(rows), [] if stop else tail',
                      'return [(False, why)] * len(rows), tail'),
        'no-order': ('if not why and numbers != list(range(1, len(numbers) + 1)):', 'if False:'),
        'no-count': ('if not why and len(numbers) > len(rows):', 'if False:'),
        'open-answer': ('count = done.index(False) if False in done else len(done)', 'count = len(done)'),
        'no-namers': ('if any(named_by(text, line, pattern.search(line)) for text in texts)))', 'if False))'),
        'case-passes': ('    if refused and not (broken and held):', '    if refused and not broken:'),
        'case-meant': ('named_of(claims, mine) + mine[MEANT])', 'named_of(claims, mine))'),
        'case-helper': ("unclaimed(config, '\\n'.join(said for _, said in ends),", 'unclaimed(config, ends[0][1],'),
        'case-unnamed': ('(ONLY if broken else UNNAMED) % refused[0], ends', 'ONLY % refused[0], ends'),
        'blank': ('isinstance(text, str) and text.strip() for text in texts',
                  'isinstance(text, str) and text for text in texts'),
        'rows-unread': ("case.get('helper', {})] + case.get('rows', [])", "case.get('helper', {})]"),
        'file-order': ("''.join('%d\\n' % seed for seed in case['seeds'])",
                       "''.join('%d\\n' % seed for seed in sorted(case['seeds']))"),
        'seed-anywhere': ("re.compile(r'^seed (\\d+): ', re.M)", "re.compile(r'seed (\\d+)')"),
        'first-seed': ("', '.join(\n        failed)", "', '.join(\n        failed[:1])"),
        'seed-bool': (' and not isinstance(one, bool)\n', '\n'),
        'seed-top': ('0 <= one < TOP', '0 <= one <= TOP'),
        'seeds-claimed': ("if '{seeds}' in str(rest):", 'if False:'),
        'seeds-unused': ("if '{seeds}' not in str(case.get('run')):", 'if False:'),
        'more-first': ("case['seeds'] + [more.randrange(TOP) for _ in range(count)]",
                       "[more.randrange(TOP) for _ in range(count)] + case['seeds']"),
        'more-all': ("if 'seeds' in case else case for case in cases]",
                     "for case in [dict(one, seeds=one.get('seeds', [])) for one in cases]]")}


def fault_of(draw):
    return pick(draw, FAULTS), chance(draw, 2)


def line_of(fault):
    return 'tool: refused:%s%s' % ('' if fault[1] else ' ', fault[0])


def name_of(draw, faults):
    fault = pick(draw, faults) if faults and not chance(draw, 4) else fault_of(draw)
    return pick(draw, STYLES), fault, chance(draw, 3)


def text_of(name):
    style, fault, variable = name
    line = line_of(fault)
    text = {'whole': line, 'part': line[6:], 'late': fault[0], 'long': line + ': no more'}[style]
    return text.replace(fault[0], '{%s}' % fault[0]) if variable else text


def told(name, fault):
    style, mine, _ = name
    return style != 'long' and mine[0] == fault[0] and (fault[1] if style == 'late' else mine == fault)


def holds(name, faults):
    style, mine, _ = name
    return style != 'long' and any(mine[0] == fault[0] if style == 'late' else mine == fault for fault in faults)


def unnamed(faults, names):
    return list(dict.fromkeys(line_of(fault) for fault in faults if not any(told(name, fault) for name in names)))


def names_for(draw, faults, most):
    return [name_of(draw, faults) for _ in range(next(draw) % (most + 1))]


def claimed(names):
    return {'refused': [text_of(name) for name in names]} if names else {}


def settings(space, end, meant):
    mine = {space['MEANT']: meant, space['WROTE']: ['out/a', 'out/b'] if end == 'wrote' else [], 'root': '.',
            space['RAN']: ['p', 'h'], space['CRASHES']: False}
    return dict(mine, **{word: word for word in FAULTS})


def made_table(draw):
    count = 1 + next(draw) % 4
    end, given = pick(draw, ENDS), next(draw) % (count + 2) if chance(draw, 4) else count
    begun, wrong = given < count and chance(draw, 3), given > 0 and chance(draw, 8)
    answers = [{'word': pick(draw, WORDS), 'faults': [fault_of(draw) for _ in range(pick(draw, (0, 0, 1, 2)))]}
               for _ in range(given)]
    outside = [(next(draw) % (given + 1 + begun), fault_of(draw)) for _ in range(pick(draw, (0, 0, 0, 1, 2)))]
    helper = [fault_of(draw)] if chance(draw, 8) else []
    order = list(range(count)) if chance(draw, 2) else list(range(count))[::-1]
    every = [fault for answer in answers for fault in answer['faults']] + [fault for _, fault in outside] + helper
    rows = []
    for at in range(count):
        place = order.index(at)
        mine = answers[place]['faults'] if place < given else []
        rows.append({'good': not chance(draw, 2), 'claims': names_for(draw, mine, 1) if chance(draw, 2) else [],
                     'has': mine[:1] if chance(draw, 2) else [], 'meant': names_for(draw, mine or every, 2)})
    broken = False if chance(draw, 2) else frozenset(at for at in range(count) if chance(draw, 2))
    return {'end': end, 'begun': begun, 'wrong': wrong, 'answers': answers, 'outside': sorted(outside),
            'helper': helper, 'order': order, 'rows': rows, 'names': names_for(draw, every, 1) if chance(draw, 3) else [],
            'helped': names_for(draw, helper, 1) if helper else [], 'broken': broken, 'pattern': not chance(draw, 8)}


def written(table):
    def put(place):
        return [line_of(fault) for at, fault in table['outside'] if at == place]
    given, lines = len(table['answers']), []
    for at, answer in enumerate(table['answers']):
        number = at + 1 + (table['wrong'] and at == given - 1)
        lines += put(at) + ['row %d:' % number, 'got ' + answer['word']]
        lines += [line_of(fault) for fault in answer['faults']] + ['row %d done' % number]
    lines += put(given)
    return '\n'.join(lines + (['row %d:' % (given + 1), 'got'] + put(given + 1) if table['begun'] else []))


def rows_of(table):
    rows = []
    for at, row in enumerate(table['rows']):
        place = table['order'].index(at)
        word = table['answers'][place]['word'] if place < len(table['answers']) else 'Ada'
        claims = {'line': ['got ' + (word if row['good'] else 'none')], **claimed(row['claims'])}
        claims.update({'has': [line_of(fault) for fault in row['has']]} if row['has'] else {})
        rows.append({'name': 'row %d' % at, 'claims': claims, **claimed(row['meant'])})
    return rows


def of_the_run(space, table, tail):
    end, count, given = table['end'], len(table['rows']), len(table['answers'])
    numbers, every = given + table['begun'], [one for answer in table['answers'] for one in answer['faults']]
    if end == 'wrote':
        return 'wrote into the build output out/a, out/b'
    if end == 'late':
        return 'did not end in 60 seconds'
    if numbers > count:
        return 'is one of %d rows, and the command gave %d answers' % (count, numbers)
    if table['wrong']:
        return 'is in a run whose answers are not row 1: to row %d: in order' % numbers
    if end == 'kill':
        return 'has no result: the command ended with %s %s' % (space['status'](143), 'at row %d of %d, row %d' % (
            numbers, count, table['order'][numbers - 1]) if numbers else 'before row 1')
    if end == 'crash' and given == count:
        return 'crashed: the program p ended with ' + space['status'](139)
    outside = [fault for _, fault in table['outside']]
    if end == 'bad' or not all(holds(name, every + outside) for name in table['names']) \
            or not all(holds(name, table['helper']) for name in table['helped']):
        return 'is in a run that differs'
    names = table['names'] + table['helped']
    left = tail + [line for place, answer in enumerate(table['answers']) if table['pattern'] for line in unnamed(
        answer['faults'], names + table['rows'][table['order'][place]]['claims'] + meant_by(
            table, table['order'][place]))]
    return 'is in a run that refused, and no claim names it: ' + left[0] if left and not table['broken'] else None


def meant_by(table, at):
    return table['rows'][at]['meant'] if table['broken'] and at in table['broken'] else []


def of_the_row(table, at, answer):
    row, flipped = table['rows'][at], bool(table['broken']) and at in table['broken']
    held = row['good'] and all(holds(name, answer['faults']) for name in row['claims'])
    left = unnamed(answer['faults'], table['names'] + table['helped'] + row['claims'] + meant_by(table, at)) \
        if table['pattern'] else []
    if flipped and held:
        return False, 'still as written'
    if left:
        return False, ('fails only by a refusal, not by its claim: ' if flipped else
                       'refused, and no claim names it: ') + left[0]
    return (True, 'fails, as it must') if flipped else (held, 'as written' if held else 'differs')


def model_table(space, table):
    outside = [fault for _, fault in table['outside']] + table['helper']
    lines = unnamed(outside, table['names'] + table['helped']) if table['pattern'] else []
    faults = {line_of(fault): fault for fault in outside}
    tail = lines if table['broken'] is False else [(line, frozenset(
        at for at in range(len(table['rows'])) if any(told(name, faults[line]) for name in meant_by(table, at))))
        for line in lines]
    why, given, count = of_the_run(space, table, lines), len(table['answers']), len(table['rows'])
    if why:
        return [(False, why)] * count, [] if table['end'] in ('late', 'wrote') else tail
    found = [(False, 'has no answer')] * count
    for place, answer in enumerate(table['answers']):
        found[table['order'][place]] = of_the_row(table, table['order'][place], answer)
    if given < count:
        found[table['order'][given]] = (False, 'has no answer: ' + (
            'crashed: the program p ended with ' + space['status'](139) if table['end'] == 'crash' else
            'the command ended at this row'))
    return found, tail


def config_of(table):
    return {'test': {'timeout': 60, **({'refusal': 'refused:'} if table['pattern'] else {})}}


def tried_table(space, draw, reach):
    table = made_table(draw)
    runs.MADE.append(table)
    rows, end = rows_of(table), table['end']
    mine = settings(space, end, {})
    mine[space['MEANT']] = space['meant_of']({'rows': rows}, table['broken'], table['order'], mine)
    run = ([(CODES[end], written(table)), (0, '\n'.join(map(line_of, table['helper'])))],
           [{'status': 0, **claimed(table['names'])}, claimed(table['helped'])], mine)
    found = space['answered'](config_of(table), 'g', table['broken'], run, rows, table['order'])
    want = model_table(space, table)
    for _, how in want[0]:
        reached(reach, ' '.join(how.split(':')[0].split()[:4]))
    if table['broken'] is not False and any(namers for _, namers in want[1]):
        reached(reach, 'a named line outside the answers')
    return [] if found == want else ['the table %r gives %r, not %r' % (table, found, want)]


def model_case(space, case):
    end, broken = case['end'], case['broken']
    if end in ('wrote', 'late'):
        return False, 'did not end in 60 seconds' if end == 'late' else 'wrote into the build output out/a, out/b'
    if end in ('kill', 'crash'):
        return False, ('has no result: the command' if end == 'kill' else 'crashed: the program p') \
            + ' ended with ' + space['status'](CODES[end])
    held = end == 'calm' and case['good'] and all(holds(name, case['faults']) for name in case['names']) \
        and all(holds(name, case['helper']) for name in case['helped'])
    left = unnamed(case['faults'] + case['helper'], case['names'] + case['helped'] + case['meant'] * broken) \
        if case['pattern'] else []
    if broken and held:
        return False, 'still as written'
    if left:
        return False, ('fails only by a refusal, not by its claim: ' if broken else
                       'refused, and no claim names it: ') + left[0]
    return broken or held, 'fails, as it must' if broken else 'as written' if held else 'differs'


def tried_case(space, draw, reach):
    faults = [fault_of(draw) for _ in range(next(draw) % 3)]
    helper = [fault_of(draw)] if chance(draw, 5) else []
    case = {'end': pick(draw, ENDS), 'good': not chance(draw, 2), 'faults': faults, 'helper': helper,
            'names': names_for(draw, faults, 1), 'helped': names_for(draw, helper, 1) if helper else [],
            'meant': names_for(draw, faults + helper, 2), 'broken': chance(draw, 2), 'pattern': not chance(draw, 8)}
    runs.MADE.append(case)
    mine = settings(space, case['end'], {})
    mine[space['MEANT']] = space['meant_of'](claimed(case['meant']), case['broken'], None, mine)
    claims = {'status': 0, 'line': ['got Ada' if case['good'] else 'got none'], **claimed(case['names'])}
    ends = [(CODES[case['end']], '\n'.join(['got Ada', *map(line_of, faults)])), (0, '\n'.join(map(line_of, helper)))]
    found = space['judged'](config_of(case), 'g', case['broken'], (ends, [claims, claimed(case['helped'])], mine))
    want = (*model_case(space, case), ends)
    reached(reach, 'a case that ' + ' '.join(want[1].split(':')[0].split()[:3]))
    return [] if found == want else ['the case %r gives %r, not %r' % (case, found[:2], want[:2])]


def stop_of(task, *given):
    try:
        task(*given)
    except SystemExit as stop:
        return str(stop).split(': ', 1)[1]
    return None


def tried_texts(space, draw, reach):
    case = {'name': 'c', 'claims': {}, 'false': {'claims': {}}, 'helper': {'claims': {}},
            'rows': [{'claims': {}}, {'claims': {}}]}
    uses = [case, case['false'], case['helper'], *case['rows']]
    given = [(pick(draw, range(10)), pick(draw, ('refused: x', 'x', 'y z', '', ' ', '\t', 7)))
             for _ in range(next(draw) % 4)]
    if chance(draw, 3):
        given = [(place, text) for place, text in given if text in ('refused: x', 'x', 'y z')]
    runs.MADE.append(given)
    for place, text in given:
        use = uses[place // 2]
        (use['claims'] if place % 2 else use).setdefault('refused', []).append(text)
    blank = any(text in ('', ' ', '\t', 7) for _, text in given)
    want = 'f: the case c has a refused text that is empty, and an empty text names each line' if blank else None
    found = stop_of(space['refusals_checked'], case, 'f')
    reached(reach, 'a blank text' if blank else 'texts with words' if given else 'no text')
    return [] if found == want else ['the refused texts %r give %r, not %r' % (given, found, want)]


def seeds_of(draw):
    return [pick(draw, (0, 1, TOP - 1, next(draw) % TOP, next(draw) % 100)) for _ in range(1 + next(draw) % 5)]


def tried_checks(space, draw, reach):
    seeds, bad = seeds_of(draw), chance(draw, 2)
    if bad:
        wrong = pick(draw, (-1, TOP, True, '3', 1.0, None))
        seeds = pick(draw, ([], '3', 3)) if chance(draw, 4) else seeds + [wrong]
    ran, place = not chance(draw, 4), pick(draw, ('none', 'none', 'false', 'claims', 'stdin', 'of false'))
    case = {'name': 'c', 'seeds': seeds, 'run': ['p', '{seeds}' if ran else 'x'], 'claims': {'has': ['x']}, 'false': {}}
    if place == 'false':
        case['false']['run'] = ['p', '{seeds}']
    elif place != 'none':
        text = {'claims': {'claims': {'has': ['{seeds}']}}, 'stdin': {'stdin': 'a {seeds}'}}
        case.update(text.get(place, {'false': {'stdin': '{seeds}'}}))
    runs.MADE.append(case)
    want = 'f: the case c states seeds, and seeds is a list of 1 or more whole numbers from 0 to 2^63 - 1' if bad else \
        'f: the case c states seeds, and its run does not hold {seeds}' if not ran else \
        'f: the case c holds {seeds} outside its run and the run of its false variant' \
        if place not in ('none', 'false') else None
    found = stop_of(space['seeds_checked'], case, 'f')
    reached(reach, 'wrong seeds' if want else 'right seeds')
    return [] if found == want else ['the case %r gives %r, not %r' % (case, found, want)]


def tried_more(space, draw, reach):
    groups = [('g%d' % at, [{'name': 'c', 'seeds': seeds_of(draw)} if chance(draw, 3) else {'name': 'd'}
                            for _ in range(next(draw) % 3)]) for at in range(1 + next(draw) % 3)]
    count, faults, found = pick(draw, (None, 1, 5)), [], []
    runs.MADE.append((groups, count))
    seeded = any('seeds' in case for _, cases in groups for case in cases)
    stop = stop_of(lambda: found.extend(space['seeds_added'](groups, count)))
    if (stop is not None) != bool(count and not seeded):
        return ['--seeds %s of %r stops with %r' % (count, groups, stop)]
    for (name, cases), (group, more) in zip(groups, found):
        for case, one in zip(cases, more):
            added = one.get('seeds', [])[len(case.get('seeds', [])):]
            right = len(added) == (count or 0) * ('seeds' in case) and all(0 <= seed < TOP for seed in added)
            if not right or name != group or dict(one, seeds=0) != dict(case, seeds=0) and 'seeds' in case \
                    or one.get('seeds', [])[:len(case.get('seeds', []))] != case.get('seeds', []) \
                    or ('seeds' in one) != ('seeds' in case):
                faults.append('--seeds %s of %r gives %r' % (count, case, one))
    reached(reach, 'added seeds' if count and seeded else 'no rule case' if count else 'the fixed seeds')
    return faults


def tried_seeds(space, draw, reach):
    build, index, ruled = Path(sys.argv[3]).as_posix(), next(draw) % 9, not chance(draw, 5)
    seeds, right, broken = seeds_of(draw), chance(draw, 4), chance(draw, 3)
    case = {'name': 'c', **({'seeds': seeds} if ruled else {})}
    failed = [pick(draw, seeds) for _ in range(next(draw) % 4)]
    notes = pick(draw, ([], [' seed 11: x'], ['the seed 12: x'], ['seed 13']))
    runs.MADE.append((case, failed, notes, right, broken, index))
    values, path = space['seeds_file']({'build': build}, 'g', index, case)
    want = '%s/tmp/seeds/%s/g/%d.txt' % (build, space['RUN'], index)
    if not ruled:
        return [] if path is None and values == {'build': build} else ['a case with no seeds gets %r' % (values,)]
    said = Path(want).read_text(encoding='utf-8') if Path(want).is_file() else None
    faults = [] if said == ''.join('%d\n' % seed for seed in seeds) and values == {'build': build, 'seeds': want} else [
        'the seeds %r give the file %r with %r' % (seeds, values, said)]
    lines = '\n'.join(notes + ['seed %d: a fault' % seed for seed in failed])
    named = [('a', True, 'as written'), ('b', right, 'as written' if right else 'differs')]
    names = ', '.join(str(seed) for seed in dict.fromkeys(failed))
    tail = '' if broken else ': the seeds that fail are %s: write them in the seeds of the case' % names if failed \
        else ', and no line seed <n>: names the seed of the fault'
    told_ = named if right else [named[0], ('b', False, 'differs' + tail + '; the seeds of the run are in ' + want)]
    found = space['seeded'](path, named, [(1, lines), (0, '')], broken)
    reached(reach, 'a rule case that passes' if right else 'failed seeds' if failed else 'a fault with no seed')
    return faults + ([] if found == told_ else ['the lines %r give %r, not %r' % (lines, found, told_)])


def tried_all_seeds(space, draw, reach):
    return [line for tried in (tried_checks, tried_more, tried_seeds) for line in tried(space, draw, reach)]


def often(tried):
    return lambda space, draw, reach: [line for _ in range(8) for line in tried(space, draw, reach)]


RULES = {'the verdicts of a table': often(tried_table), 'the verdict of a case': often(tried_case),
         'the refused texts': tried_texts, 'the seeds': tried_all_seeds}


if __name__ == '__main__':
    guard.guarded(sys.argv[3])
    runs.main(CUTS, RULES)
