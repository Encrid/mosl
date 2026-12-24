# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import collections
import concurrent.futures
import copy
import ctypes
import fnmatch
import os
import random
import re
import shutil
import socket
import stat
import subprocess
import threading
import time
import tomllib
from pathlib import Path

import branches
import build
import fail
import leaks
import locks
import rewrite
import scope
import shared
import signals
import watch
from said import checked
from shared import die, expand, expanded, files, known, located, status

if os.name == 'nt':
    from ctypes import wintypes as w

ANSWER = re.compile(r'row (\d+):')
DONE = re.compile(r'row (\d+) done')
DIGEST = re.compile(r'[0-9a-f]{8,}')
MARK = re.compile(rb'row \d+:')
SELF = -1
KILLED = (128 + 1, 128 + 2, 128 + 9, 128 + 15)
SHELL_CRASHES = tuple(128 + signal for signal in (4, 5, 6, 7, 8, 10, 11, 31))
FATAL_EXIT = 0x40000015
PANIC_EXIT = 3
PANIC = re.compile(r'thread \d+ panic: ')
NONE = 'has no result'
RUN = time.strftime('%Y%m%d-%H%M%S') + '-%d-%s' % (os.getpid(), os.urandom(4).hex())


def environment(changes, values):
    env = dict(os.environ, PYTHONUNBUFFERED='1', C23_TEST='1')
    for name, value in changes.items():
        env.pop(name, None)
        if value is not False:
            env[name] = expand(str(value), values)
    return env


def common_env(config):
    table = config.get('test', {}).get('env', {})
    if not (isinstance(table, dict) and all(isinstance(value, str) or value is False for value in table.values())):
        die('[test] env: write a table of names, each with a text or false')
    return table


def bound(kind, port):
    with socket.socket(socket.AF_INET, kind) as free:
        try:
            free.bind(('127.0.0.1', port))
        except OSError:
            return 0
        return free.getsockname()[1]


def free_port():
    port = 0
    while port == 0:
        port = bound(socket.SOCK_STREAM, bound(socket.SOCK_DGRAM, 0))
        with PORTED:
            port = 0 if port in PORTS else port
            PORTS.extend([port] if port else [])
    return port


def timed_start(argv, root, timeout, env=None, use=None):
    proc = signals.started(argv, root, env, use or {})
    late = threading.Event()

    def stop():
        late.set()
        proc.kill()
    return {'proc': proc, 'late': late, 'watch': watch.limited(timeout, stop), 'said': [],
            'again': lambda: watch.limited(timeout, stop)}


def waited(running, text):
    for line in iter(running['proc'].stdout.readline, b''):
        running['said'].append(line)
        if text.encode('utf-8') in line:
            return True
    return False


def type_text(running, text):
    try:
        running['proc'].stdin.write(text.encode('utf-8'))
        running['proc'].stdin.flush()
    except OSError:
        pass


def fed(running, text):
    type_text(running, text)
    try:
        running['proc'].stdin.close()
    except OSError:
        pass


def paced(running):
    for line in iter(running['proc'].stdout.readline, b''):
        running['said'].append(line)
        if MARK.fullmatch(line.strip()):
            running['watch'].cancel()
            running['watch'] = running['again']()


def ended(running, text, rows=False):
    feed = threading.Thread(target=fed, args=(running, text))
    with watch.starting('the input of a command'):
        feed.start()
    if rows:
        paced(running)
    if not running['proc'].stdout.closed:
        running['said'].append(running['proc'].stdout.read())
    feed.join()
    code = running['proc'].wait()
    running['watch'].cancel()
    said = b''.join(running['said']).decode('utf-8', 'replace').replace('\r', '')
    return None if running['late'].is_set() else code, said


def ordered(wanted, lines):
    rest = iter(lines)
    return all(any(line == one.strip() for one in rest) for line in wanted)


def holding(path, text):
    return path.is_file() and text in path.read_text(encoding='utf-8')


def same(path, said):
    return path.is_file() and path.read_text(encoding='utf-8') == said


def holds(claims, lacks, code, said, values):
    lines = said.split('\n')
    known(claims, 'claims', 'a case')
    return all([code == claims.get('status', code), code != claims.get('status_not', None),
                all(expand(line, values) in lines for line in claims.get('line', [])),
                all(expand(text, values) in said for text in claims.get('has', []) + claims.get('refused', [])),
                all(expand(text, values) not in said for text in claims.get('lacks', []) + lacks),
                all(re.search(expand(text, values), said, re.S) for text in claims.get('matches', [])),
                not any(re.search(expand(text, values), said, re.S) for text in claims.get('matches_not', [])),
                ordered([expand(line, values) for line in claims.get('order', [])], lines),
                'output' not in claims or same(located(claims['output'], values), said),
                all(holding(located(path, values), expand(text, values))
                    for path, text in claims.get('files', {}).items())])


def claims_hold(claims, lacks, code, answer, values):
    rest = {key: claim for key, claim in claims.items() if key != 'output'}
    return holds(rest, lacks, code, answer, values) \
        and ('output' not in claims or same(located(claims['output'], values), answer + '\n'))


REFUSAL = '[test] refusal is a regular expression that matches a line of output that names a refusal'


def refusal_of(config):
    found = config.get('test', {}).get('refusal', '')
    if not isinstance(found, str):
        die(REFUSAL)
    try:
        return re.compile(found) if found else None
    except re.error:
        return die(REFUSAL)


def named_of(claims, values):
    return [expand(text, values).strip() for claim in claims for text in claim.get('refused', [])]


def named_by(text, line, found):
    at = line.find(text) if text and found else -1
    return 0 <= at <= found.end()


def unclaimed(config, said, texts):
    pattern = refusal_of(config)
    if not pattern:
        return []
    found = [(line, pattern.search(line)) for line in said.split('\n')]
    return list(dict.fromkeys(line.strip() for line, match in found
                              if match and not any(named_by(text, line, match) for text in texts)))


def abnormal(code):
    return code is not None and (code < 0 or code > 255)


def killed_by(code):
    return code in KILLED or 128 - code in KILLED


def crashed(code, said):
    return code < 0 or code in SHELL_CRASHES or code == FATAL_EXIT or 0x80000000 <= code < 0xF0000000 \
        or code == PANIC_EXIT and bool(PANIC.search(said))


def crash_of(run):
    ends, claims, mine = run
    for at, (name, claim, (code, said)) in enumerate(zip(mine[RAN], claims, ends)):
        if at == 0 and mine[CRASHES]:
            if not crashed(code, said):
                return 'states a crash, and the program %s ended with %s' % (name, status(code))
        elif crashed_unstated(claim, code, said):
            return 'crashed: the program %s ended with %s' % (name, status(code))
    return None


def crashed_unstated(claim, code, said):
    return crashed(code, said) and claim.get('status') != code


def end_claimed(claims, code):
    asked = {key: claims[key] for key in ('status', 'status_not') if key in claims}
    return bool(asked) and holds(asked, [], code, '', {})


def no_result(claims, code, reached, rows, order):
    if not (abnormal(code) or code in KILLED) or end_claimed(claims, code):
        return None
    last = 'at row %d of %d, %s' % (reached, len(rows), rows[order[reached - 1]]['name']) if reached else 'before row 1'
    return '%s: the command ended with %s %s' % (NONE, status(code), last)


def answers_of(said, code):
    tail, blocks, numbers, done = [], [], [], []
    for line in said.split('\n'):
        started, closed = ANSWER.fullmatch(line.strip()), DONE.fullmatch(line.strip())
        if started:
            numbers.append(int(started.group(1)))
            blocks.append([])
            done.append(False)
        elif closed and done and not done[-1] and int(closed.group(1)) == numbers[-1]:
            done[-1] = True
        else:
            (blocks[-1] if done and not done[-1] else tail).append(line)
    count = done.index(False) if False in done else len(done)
    count -= 1 if count and count == len(done) and abnormal(code) else 0
    tail += [line for lines in blocks[count:] for line in lines]
    return '\n'.join(tail), ['\n'.join(lines).rstrip('\n') for lines in blocks[:count]], numbers


def source_of(item, outputs, values):
    name = expand(item, values)
    return outputs[name] if name in outputs else Path(values['root']) / name


def cleared(folder):
    if not folder.exists():
        return
    for path in folder.rglob('*'):
        if os.name == 'nt' and path.is_file() and not os.access(path, os.W_OK):
            os.chmod(path, stat.S_IWRITE)
    shutil.rmtree(folder)


def place_file(source, target, values):
    target.unlink(missing_ok=True)
    if Path(source).resolve().is_relative_to(Path(values['build'])):
        try:
            os.link(source, target)
            return True
        except OSError:
            pass
    shutil.copy(source, target)
    return False


def stamp(path):
    try:
        found = os.stat(path)
    except OSError:
        return None
    return found.st_size, found.st_mtime_ns


def sources_of(item, outputs, values):
    name = expand(item, values)
    if '*' not in name:
        return [source_of(item, outputs, values)]
    found = sorted(path for path in Path(values['root']).glob(name) if path.is_file())
    return found or shared.die('%s: no file matches the pattern' % name)


def place_files(use, outputs, values):
    linked = {}
    for folder, held in use.get('folders', {}).items():
        located(folder, values).mkdir(parents=True, exist_ok=True)
        for item in held:
            for source in sources_of(item, outputs, values):
                if place_file(source, located(folder, values) / source.name, values):
                    linked[Path(source)] = stamp(source)
    for path, text in use.get('files', {}).items():
        located(path, values).parent.mkdir(parents=True, exist_ok=True)
        located(path, values).unlink(missing_ok=True)
        located(path, values).write_text(expand(text, values), encoding='utf-8', newline='\n')
    return linked


def renamed(source, target):
    if os.name == 'nt':
        name = os.path.abspath(target)

        class Rename(ctypes.Structure):
            _fields_ = [('flags', w.DWORD), ('root', w.HANDLE), ('length', w.DWORD), ('name',
                                                                                      w.WCHAR * (len(name) + 1))]
        k = ctypes.WinDLL('kernel32', use_last_error=True)
        k.CreateFileW.restype = w.HANDLE
        k.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, ctypes.c_void_p, w.DWORD, w.DWORD, w.HANDLE]
        k.SetFileInformationByHandle.argtypes = [w.HANDLE, ctypes.c_int, ctypes.c_void_p, w.DWORD]
        k.CloseHandle.argtypes = [w.HANDLE]
        info = Rename(3, None, 2 * len(name), name)
        handle = k.CreateFileW(os.path.abspath(source), 0x10000, 7, None, 3, 0, None)
        done = handle not in (None, w.HANDLE(-1).value) and k.SetFileInformationByHandle(
            handle, 22, ctypes.byref(info), ctypes.sizeof(info))
        if handle not in (None, w.HANDLE(-1).value):
            k.CloseHandle(handle)
        if done:
            return
    os.replace(source, target)


def script_stop(running, text):
    running['watch'].cancel()
    running['proc'].kill()
    running['proc'].wait()
    die(text)


def scripted(running, script, outputs, values):
    for step in script:
        if 'wait' in step and not waited(running, expand(step['wait'], values)):
            return
        spares = [(Path('%s.put%d' % (values['case'], number)), path, source_of(item, outputs, values))
                  for number, (path, item) in enumerate(step.get('put', {}).items())]
        for _, _, source in spares:
            if not source.exists():
                script_stop(running, 'the script puts %s, and it does not exist' % source.as_posix())
            if not source.is_file():
                script_stop(running, 'the script puts %s, and it is not a file' % source.as_posix())
        for spare, _, source in spares:
            shutil.copy(source, spare)
        for spare, path, _ in reversed(spares):
            renamed(spare, located(path, values))
        for path in step.get('remove', []):
            if not located(path, values).exists():
                script_stop(running, 'the script removes %s, and it does not exist' % located(path, values).as_posix())
            located(path, values).unlink()
        if 'type' in step:
            type_text(running, expand(step['type'], values) + '\n')
        if 'close' in step:
            running['proc'].stdout.close()
        if 'signal' in step:
            signals.sent(running['proc'], step['signal'])
        if 'pause' in step:
            time.sleep(step['pause'])


def expanded_hold(hold, values):
    return dict(hold, **{key: expand(hold[key], values) for key in ('file', 'call', 'until') if isinstance(hold[key], str)})


def hold_text(hold, values):
    return ' hold@%(file)s@%(call)s=%(at)d until@%(until)s=1 @times=%(times)d' % expanded_hold(hold,
                                                                                               values) if hold else ''


def hold_checked(hold, name, path, calls, values):
    if not isinstance(hold, dict) or set(hold) != {'file', 'call', 'at', 'until', 'times'}:
        die('%s: the case %s states hold, and a hold has exactly the keys file, call, at, until and times' % (path, name))
    hold, root = expanded_hold(hold, values), Path(values['root'])
    for key in ('call', 'until'):
        if hold[key] not in calls:
            die('%s: the case %s holds at %s %s, and [fail.calls] does not list it' % (path, name, key, hold[key]))
    if not (isinstance(hold['file'], str) and hold['file'].endswith('.c') and ' ' not in hold['file']
            and (root / hold['file']).is_file()):
        die('%s: the case %s holds in %s, and the file of a hold is a C file of the project' % (path, name, hold['file']))
    for key in ('at', 'times'):
        if not (isinstance(hold[key], int) and not isinstance(hold[key], bool) and hold[key] >= 1):
            die('%s: the case %s states the hold %s %s, and it is a count of 1 or more' % (path, name, key, hold[key]))


def made_false(case):
    false = case.get('false', {})
    merged = dict(case, **false)
    for key in ('files', 'folders'):
        merged[key] = dict(case.get(key, {}), **false.get(key, {}))
    return merged


def run_of(case, broken):
    if broken:
        return made_false(case)
    rows = [{key: value for key, value in row.items() if key != 'false'} for row in case.get('rows', [])]
    return dict({key: value for key, value in case.items() if key != 'false'}, **{'rows': rows} if rows else {})


def listed(use, name, path):
    wrong = [one for one in use if not isinstance(one, dict) or not isinstance(one.get('name'), str) or len(one) < 2]
    if wrong or not use or len({one['name'] for one in use}) < len(use):
        die('%s: the case %s states a list of faults, and each fault is a table with a name of its own and a change'
            % (path, name))
    return use


def faulted(case, path):
    if not isinstance(case.get('false'), list):
        return [case]
    return [dict(case, name='%s, by the fault %s' % (case['name'], one['name']),
                 false={key: value for key, value in one.items() if key not in ('name', 'systems')},
                 **{key: one[key] for key in ('systems',) if key in one})
            for one in listed(case['false'], case['name'], path)]


def rows_faulted(case, path):
    rows = []
    for row in case.get('rows', []):
        words = row.get('false') if isinstance(row.get('false'), list) else None
        if words is not None and (not words or not all(isinstance(one, str) for one in words)
                                  or len(set(words)) < len(words)):
            die('%s: the row %s states a list of faults, and each fault is an input of its own' % (path, row.get('name')))
        rows += [row] if words is None else [dict(row, name='%s, by the fault %s' % (row.get('name'), one), false=one)
                                             for one in words]
    return dict(case, rows=rows) if 'rows' in case else case


def loaded(root, path, broken):
    cases = tomllib.loads((root / path).read_text(encoding='utf-8')).get('case', [])
    split = [[rows_faulted(one, path) for one in faulted(case, path)] for case in cases]
    if broken:
        return [one for ones in split for one in ones]
    return [dict(case, false=ones[0]['false']) if isinstance(case.get('false'), list) else case
            for case, ones in zip(cases, split)]


def flipped_of(broken, at):
    return at in broken if isinstance(broken, frozenset) else bool(broken)


def typed_rows(use, broken, order, values):
    return ''.join(expand(use['rows'][at]['false' if flipped_of(broken, at) else 'in'], values) + '\n'
                   for at in order)


def meant_of(use, broken, order, values):
    if order is None:
        return [expand(text, values).strip() for text in use.get('refused', [])] if broken else []
    return {at: [expand(text, values).strip() for text in use['rows'][at].get('refused', [])]
            for at in order if flipped_of(broken, at)}


def tried(config, values, outputs, where, case, broken, counted=False, failing=None, part=False, order=None):
    use, seeds = made_false(case) if broken else case, values.get('seeds')
    values, outputs = failing if failing and (use.get('fail') or use.get('sweep') or use.get('hold')) else (values,
                                                                                                            outputs)
    folder = Path(values['out']) / 'cases' / where
    cleared(folder)
    folder.mkdir(parents=True, exist_ok=True)
    mine = dict(values, case=folder.as_posix())
    mine[MEANT] = meant_of(use, broken, order, mine)
    if seeds:
        mine['seeds'] = seeds
    if '{port}' in str(use):
        mine['port'] = free_port()
    counting = {'C23_LEAKS': folder.as_posix() + '.leaks'} if counted else {}
    plan = ''.join(' %s=%s' % pair for pair in use.get('fail', {}).items()) + hold_text(use.get('hold'), mine) or False
    part = ''.join(' %s ' % name for name in use['fail_parts']) if 'fail_parts' in use else part
    mine[CRASHES] = use.get('crash', False)
    mine[RAN] = [Path(expanded(one['run'], mine)[0]).name for one in (use, use.get('helper')) if one]
    linked = place_files(use, outputs, mine)
    root, timeout, helper = values['root'], config['test']['timeout'], use.get('helper')
    common = common_env(config)
    beside = timed_start(expanded(helper['run'], mine), root, timeout, environment({**common, **counting}, mine)) \
        if helper else None
    if helper:
        waited(beside, expand(helper['wait'], mine))
    running = timed_start(expanded(use['run'], mine), root, timeout,
                      environment({**common, **counting, 'C23_FAIL': plan,
                                   'C23_FAIL_PART': bool(plan or use.get('sweep')) and part,
                                   **use.get('env', {})},
                                  mine), use)
    scripted(running, use.get('script', []), outputs, mine)
    typing = expand(use.get('stdin', ''), mine) if order is None else typed_rows(use, broken, order, mine)
    ends = [ended(running, typing, order is not None)]
    if helper:
        ends.append(ended(beside, expand(helper.get('stdin', ''), mine)))
    mine[WROTE] = sorted(path.as_posix() for path, was in linked.items() if stamp(path) != was)
    return ends, [use.get('claims', {})] + ([helper.get('claims', {})] if helper else []), mine


def lacks_of(config, group):
    return [rule['lacks'] for rule in config['test'].get('rule', []) if group not in rule.get('exempt', [])]


def run_refusal(config, run):
    ends, _, mine = run
    if mine[WROTE]:
        return 'wrote into the build output %s' % ', '.join(mine[WROTE])
    if any(code is None for code, _ in ends):
        return 'did not end in %d seconds' % config['test']['timeout']
    return None


def graded(held, broken):
    if broken:
        return not held, 'still as written' if held else 'fails, as it must'
    return held, 'as written' if held else 'differs'


def digests_differ(said, seeds=None):
    count = len(Path(seeds).read_text(encoding='utf-8').split()) if seeds else None
    lines = [line.split()[1:] for line in said.split('\n') if line.startswith('inputs: ')]
    return bool(lines) and all(len(set(line)) > 1 and count in (None, len(line)) and all(map(DIGEST.fullmatch, line))
                               for line in lines)


def varied(held, broken, claims, said, seeds=None):
    if held and not broken and any(claim.get('inputs') for claim in claims) and not digests_differ(said, seeds):
        return False, 'differs: its line inputs: must give a digest of the inputs of each seed, and 2 must differ'
    return graded(held, broken)


def judged(config, group, broken, run):
    ends, claims, mine = run
    why = run_refusal(config, run)
    if why:
        return False, why, ends
    code = ends[0][0]
    if killed_by(code) and not end_claimed(claims[0], code):
        return False, '%s: the command ended with %s' % (NONE, status(code)), ends
    crash = crash_of(run)
    if crash:
        return False, crash, ends
    lacks = lacks_of(config, group)
    held = all(holds(claim, lacks, code, said, mine) for claim, (code, said) in zip(claims, ends))
    refused = unclaimed(config, '\n'.join(said for _, said in ends), named_of(claims, mine) + mine[MEANT])
    if refused and not (broken and held):
        return False, (ONLY if broken else UNNAMED) % refused[0], ends
    return varied(held, broken, claims[:1], ends[0][1], mine.get('seeds')) + (ends,)


def unended(claims):
    return {key: claim for key, claim in claims.items() if key not in ('status', 'status_not')}


def answered(config, group, broken, run, rows, order):
    ends, claims, mine = run
    code, said = ends[0]
    head, blocks, numbers = answers_of(said, code)
    why = stop = run_refusal(config, run)
    if not why and len(numbers) > len(rows):
        why = 'is one of %d rows, and the command gave %d answers' % (len(rows), len(numbers))
    if not why and numbers != list(range(1, len(numbers) + 1)):
        why = 'is in a run whose answers are not row 1: to row %d: in order' % len(numbers)
    lacks = lacks_of(config, group)
    why = why or no_result(claims[0], code, len(numbers), rows, order)
    crash = None if why else crash_of(run)
    early = crash if crash and len(blocks) < len(rows) and crashed_unstated(claims[0], code, said) else None
    why = why or (None if early else crash)
    of_run = [unended(claims[0]) if early else claims[0]] + claims[1:]
    if not why and not all(holds(claim, lacks, end, text, mine) for claim, (end, text) in zip(of_run, ends)):
        why = 'is in a run that differs'
    outer = named_of(claims, mine)
    tail = unclaimed(config, '\n'.join([head] + [text for _, text in ends[1:]]), outer)
    own = {at: unclaimed(config, blocks[place], outer + named_of([rows[at]['claims']], mine) + mine[MEANT].get(at, []))
           for place, at in enumerate(order[:len(blocks)])}
    refused = tail + [line for lines in own.values() for line in lines]
    if not why and refused and not broken:
        why = 'is in a run that refused, and no claim names it: %s' % refused[0]
    pattern = refusal_of(config)
    tail = [(line, frozenset(at for at, texts in mine[MEANT].items()
                             if any(named_by(text, line, pattern.search(line)) for text in texts)))
            for line in tail] if broken is not False else tail
    if why:
        return [(False, why)] * len(rows), [] if stop else tail
    found = [(False, 'has no answer')] * len(rows)
    for place, at in enumerate(order[:len(blocks) + 1]):
        if place == len(blocks):
            found[at] = (False, 'has no answer: ' + (early or 'the command ended at this row'))
            continue
        held = claims_hold(rows[at]['claims'], lacks, code, blocks[place], mine)
        found[at] = (False, (ONLY if flipped_of(broken, at) else UNNAMED) % own[at][0]) \
            if own[at] and not (flipped_of(broken, at) and held) \
            else varied(held, flipped_of(broken, at), [claims[0], rows[at]['claims']], blocks[place], mine.get('seeds'))
    return found, tail


def owned(found, tail, owner, flipped):
    line, namers = tail
    if owner in namers:
        return found
    if owner == SELF:
        return [(False, UNNAMED % line) if ok else (ok, how) for ok, how in found]
    blamed = flipped - namers if owner is None else {owner} - namers
    return [(False, ONLY % line) if at in blamed and one == (True, 'fails, as it must') else one
            for at, one in enumerate(found)]


def table_verdicts(founds, count):
    rows = []
    for verdicts in zip(*founds):
        bad = [one for one in verdicts if not one[0]]
        bad = [one for one in bad if not one[1].startswith(NONE)] or bad
        several = bad and count > 1
        rows.append((False, '%s in %d of %d copies' % (bad[0][1], len(bad),
                                                       count)) if several else (bad or verdicts)[0])
    return rows


def run_copies(config, values, outputs, group, where, case, broken, count, counted, failing, order=None):
    wheres = [where] if count == 1 else ['%s/%d' % (where, one_copy) for one_copy in range(count)]
    with concurrent.futures.ThreadPoolExecutor(count) as pool:
        with watch.starting('a copy of a case'):
            runs = pool.map(lambda place: tried(config, values, outputs, place, case, broken, counted, failing,
                                                part_of_group(config, group), order), wheres)
        return list(runs)


def raced(config, values, outputs, group, where, case, broken, count, counted, failing, order):
    runs = run_copies(config, values, outputs, group, where, case, broken, count, counted, failing, order)
    founds = [answered(config, group, broken, run, case['rows'], order) for run in runs]
    failed = [run for run, (found, _) in zip(runs, founds) if not all(ok for ok, _ in found)]
    tail = next((tail for _, tail in founds if tail), [])
    return table_verdicts([found for found, _ in founds], count), (failed or runs)[0][0], tail


def worlds_of(count, masks):
    bits = min(masks, (count - 1).bit_length())
    return [frozenset(at for at in range(count) if (at >> bit) & 1 == side)
            for bit in range(bits) for side in (0, 1)] or [frozenset(range(count))]


def culprit(world, shows, flipped):
    if shows(world(frozenset())):
        return SELF
    while len(flipped) > 1:
        half = frozenset(sorted(flipped)[:len(flipped) // 2])
        flipped = half if shows(world(half)) else flipped - half
    return min(flipped) if shows(world(flipped)) else None


def losing(at):
    return lambda result: not result[0][at][0]


def carrying(line):
    return lambda result: any(one == line for one, _ in result[2])


LOST = ('differs', 'has no answer', 'refused, and no claim names it')


def slotted(free, task, at):
    if not free:
        return task(at)
    with free:
        return task(at)


def spread(task, count, alone=False):
    if alone or count < 2:
        return [task(at) for at in range(count)]
    free = SLOTS['free']
    if free:
        free.release()
    try:
        with concurrent.futures.ThreadPoolExecutor(min(count, SLOTS['count'])) as pool:
            with watch.starting('a world of a table'):
                found = pool.map(lambda at: slotted(free, task, at), range(count))
            return list(found)
    finally:
        if free:
            free.acquire()


def with_killed(found, shown, kept):
    killed = [(how, ends) for verdicts, ends, _ in kept.values() for _, how in verdicts if how.startswith(NONE)]
    if not killed:
        return found, shown or next(iter(kept.values()))[1]
    return [(False, killed[0][0]) if ok else (ok, how) for ok, how in found], shown or killed[0][1]


def masked(config, values, outputs, group, where, case, copies, counted, failing):
    rows, forward, kept = case['rows'], list(range(len(case['rows']))), {}
    count = 1 if case.get('alone') else copies
    first = list(dict.fromkeys(worlds_of(len(rows), masks_of(config))))

    def run(flipped, at):
        return raced(config, values, outputs, group, '%s/world_%d' % (where, at), case, flipped, count, counted,
                     failing, forward)

    def world(flipped):
        if flipped not in kept:
            kept[flipped] = run(flipped, len(kept))
        return kept[flipped]

    kept.update(zip(first, spread(lambda at: run(first[at], at), len(first), case.get('alone'))))
    found, shown = [(True, 'fails, as it must')] * len(rows), None
    for flipped in first:
        verdicts, ends, tail = world(flipped)
        lost = [at for at, (ok, how) in enumerate(verdicts) if not ok and at not in flipped and how.startswith(LOST)]
        guilty = culprit(world, losing(lost[0]), flipped) if lost else None
        for at, (ok, how) in enumerate(verdicts):
            if found[at][0] and not ok and not how.startswith(NONE):
                shown = shown or ends
                found[at] = (ok, how) if at not in lost else lost_of(rows, (at, how), guilty, flipped, world)
        for one in tail:
            shown = shown or ends
            found = owned(found, one, culprit(world, carrying(one[0]), flipped), flipped)
    return with_killed(found, shown, kept)


def lost_of(rows, row, guilty, flipped, world):
    at, how = row
    if losing(at)(world(frozenset())):
        return world(frozenset())[0][at]
    if guilty in (None, SELF) or not losing(at)(world(frozenset([guilty]))):
        guilty = culprit(world, losing(at), flipped)
    return False, '%s in the world where %s' % ('refuses' if how.startswith(LOST[2]) else 'loses its true lines',
        'the row "%s" runs its false input' % rows[guilty]['name'] if guilty is not None else
        'the rows %s run their false input' % ', '.join('"%s"' % rows[one]['name'] for one in sorted(flipped)))


def tabled(config, values, outputs, group, index, case, broken, copies, counted=False, failing=None):
    where, forward = '%s/%d' % (group, index), list(range(len(case['rows'])))
    count = 1 if case.get('alone') else copies
    if broken:
        return masked(config, values, outputs, group, where, case, copies, counted, failing)
    found, ends, _ = raced(config, values, outputs, group, where, case, broken, count, counted, failing, forward)
    if broken or counted or len(forward) < 2 or case.get('apart') or not all(ok for ok, _ in found):
        return found, ends
    back, again, _ = raced(config, values, outputs, group, where + '/reverse', case, broken, 1, counted, failing,
                        forward[::-1])
    if all(ok for ok, _ in back):
        return found, ends
    return [(ok, how if ok else how + ' in the reverse order') for ok, how in back], again


def verdict(config, values, outputs, group, index, case, broken, copies, counted=False, failing=None):
    count = 1 if case.get('alone') else copies
    runs = run_copies(config, values, outputs, group, '%s/%d' % (group, index), case, broken, count, counted, failing)
    verdicts = [judged(config, group, broken, run) for run in runs]
    bad = [one for one in verdicts if not one[0]]
    if not bad:
        return verdicts[0]
    ok, how, ends = bad[0]
    return ok, how + (' in %d of %d copies' % (len(bad), count) if count > 1 else ''), ends


WROTE = 'the outputs that a case wrote'
MEANT = 'the refusals that the false inputs of a run cause'
RAN = 'the programs of a run'
CRASHES = 'if the false variant of a run states a crash'
ONLY = 'fails only by a refusal, not by its claim: %s'
UNNAMED = 'refused, and no claim names it: %s'
USE = re.compile(r'[A-Za-z0-9_-]+')
GIVEN = {'masks': None, 'seeds': None, 'broken': False}
SLOTS = {'free': None, 'count': os.cpu_count() or 1}
PORTS, PORTED = collections.deque(maxlen=256), threading.Lock()
TOP = 1 << 63
SEED = re.compile(r'^seed (\d+): ', re.M)


def uses_of(config, values, running):
    table = config.get('test', {}).get('uses', {})
    if not table:
        return {}
    if not isinstance(table, dict):
        die('[test] uses: write a table of the uses')
    root = Path(values['root'])
    paths = files(root, [top + '**/*' for top in scope.CODE + scope.BUILT]) + files(root, list(scope.FILES))
    found, named = scope.groups(config, root), {}
    run = [group for group in found if group['name'] in running]
    for name, patterns in sorted(table.items()):
        if not USE.fullmatch(name):
            die('[test] uses: %s is not a name of letters, digits, _ and -' % name)
        if not (isinstance(patterns, list) and all(isinstance(pattern, str) for pattern in patterns)):
            die('[test] uses: %s is a list of patterns' % name)
        if not patterns:
            die('[test] uses: %s has no pattern' % name)
        for pattern in patterns:
            if not any(fnmatch.fnmatch(path, pattern) for path in paths):
                die('[test] uses: %s matches no file' % pattern)
        mine = [path for path in paths if any(fnmatch.fnmatch(path, pattern) for pattern in patterns)]
        for group in run:
            whole = group['whole'] and group['code'] is None
            if whole or any(scope.tests(config, root, found, group, path) for path in mine):
                named.setdefault(group['name'], []).append(name)
    return named


def group_results(group, mine, broken, lists):
    took, texts, wrong = lists
    right, count, spent = 0, 0, 0.0
    for _, _, case, future in mine:
        (named, ends), seconds = future.result()
        took.append((seconds, group, case['name']))
        spent += seconds
        texts += [said for _, said in ends]
        told(named, ends, broken)
        right += sum(ok for _, ok, _ in named)
        count += len(named)
        wrong += [name for name, ok, _ in named if not ok]
    print('%s: %d claims made false: %d cases failed' % (group, count, right) if broken else
          '%s: %d cases: %d as written' % (group, count, right))
    print('%s: its cases took %.1f s' % (group, spent), flush=True)


def test(config, values, outputs, groups, broken, said, copies, counted=False, failing=None, workers=1):
    wrong, texts, uses = [], [], uses_of(config, values, {group for group, _ in groups})
    jobs = [[(group, index, case, concurrent.futures.Future()) for index, case in enumerate(cases)]
            for group, cases in groups]
    lanes, stop, room = lanes_of(jobs, uses), threading.Event(), shared.Room(shared.floor_of(config))
    slot = threading.BoundedSemaphore(workers)
    SLOTS.update(free=slot, count=workers)

    def ran(lane):
        for group, index, case, future in lane:
            if stop.is_set():
                return
            try:
                with room, locks.uses_locked(uses.get(group, []), group), slot:
                    start = time.monotonic()
                    found = run_one(config, values, outputs, group, index, case, broken, copies, counted, failing)
                    future.set_result((found, time.monotonic() - start))
            except BaseException as error:
                future.set_exception(error)

    watch.START = start_of(config)
    slow, begun, took = slow_of(config), time.monotonic(), []
    common_env(config)
    with concurrent.futures.ThreadPoolExecutor(workers) as pool:
        with watch.starting('a worker'):
            for lane in lanes:
                pool.submit(ran, lane)
        try:
            for (group, _), mine in zip(groups, jobs):
                group_results(group, mine, broken, (took, texts, wrong))
        except BaseException:
            stop.set()
            raise
    timed(slow, took, time.monotonic() - begun)
    if said:
        (Path(values['out']) / 'said.txt').write_text('\n'.join(texts), encoding='utf-8', newline='\n')
    return wrong


def start_of(config):
    seconds = config.get('test', {}).get('thread_start', watch.START)
    if isinstance(seconds, bool) or not isinstance(seconds, (int, float)) or seconds <= 0:
        die('[test] thread_start is a count of seconds above 0')
    return seconds


def masks_of(config):
    masks = GIVEN['masks'] or config.get('test', {}).get('masks', 1)
    if masks == 'all':
        return 16
    if isinstance(masks, str) and masks.isdigit():
        masks = int(masks)
    if isinstance(masks, bool) or not isinstance(masks, int) or not 1 <= masks <= 16:
        die('[test] masks and --masks are a count from 1 to 16, or all')
    return masks


def seeds_checked(case, path):
    seeds = case['seeds']
    if not (isinstance(seeds, list) and seeds and all(isinstance(one, int) and not isinstance(one, bool)
                                                       and 0 <= one < TOP for one in seeds)):
        die('%s: the case %s states seeds, and seeds is a list of 1 or more whole numbers from 0 to 2^63 - 1'
            % (path, case['name']))
    if '{seeds}' not in str(case.get('run')):
        die('%s: the case %s states seeds, and its run does not hold {seeds}' % (path, case['name']))
    rest = {key: value for key, value in case.items() if key not in ('seeds', 'run', 'false')}
    rest['false'] = {key: value for key, value in case.get('false', {}).items() if key != 'run'}
    if '{seeds}' in str(rest):
        die('%s: the case %s holds {seeds} outside its run and the run of its false variant' % (path, case['name']))


def seeds_added(groups, count):
    if not count:
        return groups
    if not any('seeds' in case for _, cases in groups for case in cases):
        die('--seeds adds seeds to the rule cases, and no case of the run states seeds')
    more = random.SystemRandom()
    return [(group, [dict(case, seeds=case['seeds'] + [more.randrange(TOP) for _ in range(count)])
                     if 'seeds' in case else case for case in cases]) for group, cases in groups]


def seeds_file(values, group, index, case):
    if 'seeds' not in case:
        return values, None
    path = Path(values['build']) / 'tmp' / 'seeds' / RUN / group / ('%d.txt' % index)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(''.join('%d\n' % seed for seed in case['seeds']), encoding='utf-8', newline='\n')
    return dict(values, seeds=path.as_posix()), path


def seeded(path, named, ends, broken):
    if path is None or all(ok for _, ok, _ in named):
        return named
    failed = list(dict.fromkeys(SEED.findall('\n'.join(said for _, said in ends))))
    tail = '' if broken else ': the seeds that fail are %s: write them in the seeds of the case' % ', '.join(
        failed) if failed else ', and no line seed <n>: names the seed of the fault'
    tail += '; the seeds of the run are in %s' % path.as_posix()
    return [(name, ok, how if ok else how + tail) for name, ok, how in named]


def swept(values, wrong):
    if not wrong:
        shutil.rmtree(Path(values['build']) / 'tmp' / 'seeds' / RUN, ignore_errors=True)


def slow_of(config):
    slow = config.get('test', {}).get('slow', 10)
    if isinstance(slow, bool) or not isinstance(slow, (int, float)) or slow < 0:
        die('[test] slow is a count of seconds, 0 or more')
    return slow


def timed(slow, took, seconds):
    took = sorted(took, key=lambda one: -one[0])
    print('the %d slowest cases:' % min(10, len(took)))
    for spent, group, name in took[:10]:
        print('  %.1f s %s: %s' % (spent, group, name))
    for spent, group, name in took:
        if spent > slow:
            print('a slow case: %s: %s took %.1f s, above [test] slow of %s s' % (group, name, spent, slow))
    print('the run of the cases took %.1f s' % seconds)


def lanes_of(jobs, uses):
    shared, free = {}, []
    for job in (job for mine in jobs for job in mine):
        key = tuple(sorted(uses.get(job[0], [])))
        if key:
            shared.setdefault(key, []).append(job)
        else:
            free.append([job])
    return list(shared.values()) + free


def run_one(config, values, outputs, group, index, case, broken, copies, counted, failing):
    values, path = seeds_file(values, group, index, case)
    if 'rows' in case:
        found, ends = tabled(config, values, outputs, group, index, case, broken, copies, counted, failing)
        named = [(row['name'], ok, how) for row, (ok, how) in zip(case['rows'], found)]
        killed = [how for _, _, how in named if how.startswith(NONE)]
        named = [(case['name'], False, killed[0])] + [one for one in named if not one[2].startswith(NONE)] \
            if killed else named
    else:
        ok, how, ends = verdict(config, values, outputs, group, index, case, broken, copies, counted, failing)
        named = [(case['name'], ok, how)]
    return seeded(path, named, ends, broken), ends


def told(named, ends, broken):
    for name, ok, how in named:
        print('%s%s: %s' % (name, ', made false' if broken else '', how))
    if not all(ok for _, ok, _ in named):
        for whose, (code, said) in zip(('', 'the helper '), ends):
            print('  %sended with %s, and printed:\n%s' % (whose, 'no status' if code is None else status(code),
                                                          said.rstrip()))


def rowed(case, path):
    for key in ('false', 'stdin', 'script'):
        if key in case:
            die('%s: the table %s has rows, and a table has no key %s' % (path, case['name'], key))
    if not case['rows']:
        die('%s: the table %s has no row' % (path, case['name']))
    for row in case['rows']:
        known(row, 'row', path)
        missing = [key for key in ('name', 'in', 'claims', 'false') if key not in row]
        if missing:
            die('%s: a row of the table %s has no key %s' % (path, case['name'], missing[0]))
        if not known(row['claims'], 'claim of a row', path):
            die('%s: the row %s claims nothing' % (path, row['name']))


def refusals_checked(case, path):
    uses = [case, case.get('false', {}), case.get('helper', {})] + case.get('rows', [])
    texts = [text for use in uses for claims in (use, use.get('claims', {})) for text in claims.get('refused', [])]
    if not all(isinstance(text, str) and text.strip() for text in texts):
        die('%s: the case %s has a refused text that is empty, and an empty text names each line'
            % (path, case['name']))


PROCESS = ('status', 'signal', 'helper', 'command', 'state', 'script')


def ruled(path, cases):
    by_hand = {}
    for case in cases:
        if 'rows' in case and 'process' in case:
            die('%s: the table %s states process, and only a case with no rows has its own process'
                % (path, case['name']))
        if 'rows' not in case and 'process' not in case:
            die('%s: the case %s has its own process and states no reason: write process, or make it a row of a table'
                % (path, case['name']))
        if len(case.get('fail', {})) == 1:
            by_hand.setdefault((tuple(case['run']), *case['fail']), []).append(case['name'])
    for (_, call), names in by_hand.items():
        if len(names) > 2:
            die('%s: %d cases refuse the calls of %s one after the other, from the case %s: write a sweep'
                % (path, len(names), call, names[0]))


def groups_of(config, values, folder):
    root, found, calls = Path(values['root']), [], fail.listed(config, values)
    systems = {target.get('system') for target in config['targets'].values()}
    for path in files(root, [folder + '/**/*.toml']):
        cases = loaded(root, path, GIVEN['broken'])
        for case in cases:
            known(case, 'case', path)
            known(case.get('false', {}), 'false', path)
            known(case.get('helper', {}), 'helper', path)
            for use in (case, case.get('false', {})):
                known(use.get('helper', {}).get('claims', {}), 'claim of a helper', path)
            signals.allowed(case, path)
            signals.allowed(made_false(case), path)
            if not case.get('claims'):
                die('%s: the case %s claims nothing' % (path, case['name']))
            for key in ('alone', 'apart'):
                if not isinstance(case.get(key, False), bool):
                    die('%s: the case %s states %s %r, and it must be true or false' % (path, case['name'], key, case[key]))
            if 'apart' in case and 'rows' not in case:
                die('%s: the case %s states apart, and it has no rows' % (path, case['name']))
            if not isinstance(case.get('false', {}).get('crash', False), bool):
                die('%s: the false variant of the case %s states crash, and it must be true or false'
                    % (path, case['name']))
            if 'rows' in case:
                rowed(case, path)
            elif 'false' not in case:
                die('%s: the case %s has no false variant' % (path, case['name']))
            if 'seeds' in case:
                seeds_checked(case, path)
            refusals_checked(case, path)
            if case.get('process', PROCESS[0]) not in PROCESS:
                die('%s: the case %s states the process %s, and a process is %s'
                    % (path, case['name'], case['process'], ', '.join(PROCESS)))
            if case.get('process') == 'script' and 'script' not in case and 'stdin' not in case:
                die('%s: the case %s states the process script, and it has no script and no stdin' % (path, case['name']))
            for named in (case.get('fail_parts'), case.get('false', {}).get('fail_parts')):
                if named is not None and (not named or any(name not in config.get('parts', {}) for name in named)):
                    die('%s: the case %s states fail_parts %s, and each must name a part of the project'
                        % (path, case['name'], ' '.join(named) or 'with no part'))
            for call in [*case.get('fail', {}), *case.get('false', {}).get('fail', {}), *case.get('sweep', [])]:
                if call not in calls:
                    die('%s: the case %s makes %s fail, and [fail.calls] does not list it' % (path, case['name'], call))
                if calls[call] == '':
                    die('%s: the case %s makes %s fail, and %s gives no result, so no case can make it fail'
                        % (path, case['name'], call, call))
            for hold in (case.get('hold'), case.get('false', {}).get('hold')):
                if hold is not None:
                    hold_checked(hold, case['name'], path, calls, values)
            if 'systems' in case and not (isinstance(case['systems'], list) and case['systems']
                                          and all(system in systems for system in case['systems'])):
                die('%s: the case %s states systems %s, and each must be the system of a target: %s'
                    % (path, case['name'], case['systems'], ' '.join(sorted(systems))))
        if config.get('test', {}).get('tables'):
            ruled(path, loaded(root, path, False))
        group = Path(path).relative_to(folder).with_suffix('').as_posix()
        mine = [case for case in cases if values.get('system') in case.get('systems', [values.get('system')])]
        if len(mine) < len(cases):
            print('%s: %d cases for another system: %s' % (group, len(cases) - len(mine),
                                                           ', '.join(case['name'] for case in cases if case not in mine)))
        found.append((group, mine))
    return [(group, cases) for group, cases in found if cases]


def narrowed(case, texts):
    if any(text in case['name'] for text in texts):
        return case
    rows = [row for row in case.get('rows', []) if any(text in row['name'] for text in texts)]
    return dict(case, rows=rows) if rows else None


def chosen(groups, texts):
    for text in texts:
        if not any(narrowed(case, [text]) for _, cases in groups for case in cases):
            die('no case has %s in its name' % text)
    found = [(group, [one for one in (narrowed(case, texts) for case in cases) if one]) for group, cases in groups]
    return [(group, cases) for group, cases in found if cases]


def part_of_group(config, group):
    found = shared.part_of(config, group)
    return ' %s ' % found if found else False


def picked(config, groups, args):
    if args.part:
        folders = [config['parts'][part]['folder'] for part in args.part]
        groups = [(group, cases) for group, cases in groups if any(shared.held(group, folder) for folder in folders)] \
            or die('no case group is in the parts %s' % ' '.join(args.part))
    if args.group:
        missing = [name for name in args.group if name not in dict(groups)]
        if missing:
            die('no case group %s' % missing[0])
        groups = [(group, cases) for group, cases in groups if group in args.group]
    return chosen(groups, args.k) if args.k else groups


def strings(item):
    if isinstance(item, str):
        return [item]
    if isinstance(item, dict):
        return [text for value in item.values() for text in strings(value)]
    return [text for value in item for text in strings(value)] if isinstance(item, list) else []


def stem(text):
    name = text.replace('\\', '/').rsplit('/', 1)[-1].replace('{exe}', '')
    return name[:-4] if name.endswith('.exe') else name


def stems(text):
    parts = [one for one in re.split(r"[\s'\",\[\]]+", text) if one] if '{out}/' in text else []
    return list(dict.fromkeys([stem(text)] + [stem(one) for one in parts]))


def needed_only(config, values, uses, shipped=False):
    named, order = {}, []
    for artifact in build.artifacts(config):
        mine, output = build.output_of(config, values, artifact)
        for name in dict.fromkeys([stem(output.name), mine['name']]):
            named.setdefault(name, []).append(artifact)
        program = config['kinds'][artifact['kind']].get('output', '').endswith('{exe}')
        order.append((artifact, program and (artifact.get('test') or not shipped)))
    kept, seen, waiting = set(), set(), [name for text in strings(uses) for name in stems(text)]
    todo = [artifact for artifact, droppable in order if not droppable]
    while todo or waiting:
        if waiting:
            name = waiting.pop()
            todo += [] if name in seen else named.get(name, [])
            seen.add(name)
            continue
        artifact = todo.pop()
        if id(artifact) not in kept:
            kept.add(id(artifact))
            waiting += [name for text in strings({key: value for key, value in artifact.items() if key != 'name'})
                        for name in stems(text)]
    return dict(config, module={}, modules=[],
                artifact=[dict(artifact, variants=[]) for artifact, _ in order if id(artifact) in kept])


def cases_of(config, values, args):
    groups = groups_of(config, values, config.get('test', {}).get('cases', 'tests/cases'))
    return [run_of(case, args.broken) for _, cases in (picked(config, groups, args) if groups else []) for case in cases]


def changed(args, run, write, prepared=None, uses=None):
    config, values = prepared or build.ready(args, True)
    values = dict(values, out=(Path(values['build']) / run / values['target']).as_posix())
    scoped = build.kept(config, set(args.part)) if args.part else config
    written = write(dict(scoped, dumped=needed_only(scoped, values, uses)) if uses else scoped, values)
    rewrite.settled(values, run)
    made = build.made(needed_only(config, values, uses) if uses else config, values, rewrite.tree(values, run))
    unlinked = [name for name, paths in made if not paths]
    if unlinked:
        die('the cases need what is linked: ' + ' '.join(unlinked))
    groups = groups_of(config, values, config.get('test', {}).get('cases', 'tests/cases'))
    groups = picked(config, groups, args) if groups else groups
    return config, values, written, {name: paths[0] for name, paths in made}, groups


def scoped(args, entries, key, names):
    if not (args.part or args.group):
        return entries
    return [entry for entry in entries if any(fnmatch.fnmatch(name, entry.get(key, '')) for name in names)]


def measured(args):
    if args.broken or args.toolchain or args.copies or args.rounds:
        die('--branches runs each case one time: it takes no --break, --toolchain, --copies or --rounds')
    named = args.part or []
    config, values, (probes, gaps), outputs, groups = changed(
        args, 'branches', lambda config, values: branches.probed(
            config, values, named, args.group and scope.claimed(config, Path(values['root']), args.group)))
    hits = Path(values['out']) / 'hits.bin'
    hits.write_bytes(bytes(branches.parts(probes)[1]))
    os.environ['C23_BRANCHES'] = str(hits)
    swept(values, test(config, values, outputs, groups, False, False, 1, workers=workers_of(args, config)))
    excepted = scoped(args, config.get('branches', {}).get('exception', []), 'path',
                      [*probes, *gaps])
    if args.group:
        print('branches: measured the code of the groups %s' % ', '.join(args.group))
    branches.reported(probes, gaps, hits, excepted, values['system'], named)


def workers_of(args, config):
    count = args.workers if args.workers is not None else config.get('test', {}).get('workers', os.cpu_count() or 1)
    if not (isinstance(count, int) and not isinstance(count, bool) and count > 0):
        die('[test] workers and --workers are a count of 1 or more')
    return count


def tallied(args):
    if args.broken or args.toolchain or args.copies or args.rounds or args.branches:
        die('--leaks runs each case one time: it takes no --break, --toolchain, --copies, --rounds or --branches')
    config, values, (files, kinds), outputs, groups = changed(args, 'leaks', leaks.counted)
    folder = Path(values['out']) / 'cases'
    cleared(folder)
    swept(values, test(config, values, outputs, groups, False, False, 1, True, workers=workers_of(args, config)))
    cases = [(case['name'], folder / group / ('%d.leaks' % index)) for group, listed in groups
             for index, case in enumerate(listed)]
    excepted = scoped(args, config.get('leaks', {}).get('exception', []), 'case', [name for name, _ in cases])
    leaks.reported(files, kinds, cases, excepted, values['system'])


def given(args):
    if args.masks is not None and not args.broken:
        die('--masks sets the worlds of the tables of --break: give --break too')
    if args.seeds is not None and (args.broken or args.branches or args.leaks or args.built):
        die('--seeds adds seeds to a run of the cases: it takes no --break, --branches, --leaks or --build')
    if args.seeds is not None and not 1 <= args.seeds <= 100000:
        die('--seeds is a count of seeds from 1 to 100000')
    GIVEN.update(masks=args.masks, seeds=args.seeds, broken=args.broken)


def main():
    args = shared.arguments(('-k', str, 'append'), ('--copies', int), ('--rounds', int), ('--workers', int), ('--masks', str),
                            ('--seeds', int), broken='--break', toolchain='--toolchain',
                            branches='--branches', leaks='--leaks', built='--build')
    given(args)
    if args.built and (args.toolchain or args.branches or args.leaks or args.broken):
        die('--build builds each artifact and runs no case: it takes no --toolchain, --branches, --leaks or --break')
    if args.leaks:
        return tallied(args)
    if args.branches:
        return measured(args)
    if args.toolchain:
        config, values = build.prepared(args, True)
        made = []
    else:
        start = time.monotonic()
        config, values = build.ready(args, not args.built)
        made = build.made(config if args.built else needed_only(config, values, cases_of(config, values, args), True), values)
        print('the build took %.1f s' % (time.monotonic() - start))
    unlinked = [name for name, paths in made if not paths]
    if unlinked:
        die('the cases need what is linked: ' + ' '.join(unlinked))
    masks_of(config)
    refusal_of(config)
    if args.built:
        return print('built %d artifacts' % len(made))
    folder = '.toolchain/tests/cases' if args.toolchain else config.get('test', {}).get('cases', 'tests/cases')
    groups = groups_of(config, values, folder)
    if not groups:
        return print('no case: %s holds no case' % folder)
    groups = seeds_added(picked(config, groups, args), args.seeds)
    copies = args.copies or config['test'].get('copies') or die('.toolchain/project.toml: write [test] copies')
    own = not (args.broken or args.toolchain or args.k or args.part or args.group)
    rounds = args.rounds or 1
    failing = None
    if any(use.get('fail') or use.get('sweep') or use.get('hold') for use in ((made_false(case) if args.broken else case)
                                                            for _, cases in groups for case in cases)):
        wider = copy.copy(args)
        if args.part:
            wider.part = sorted(set(args.part) | {name for _, cases in groups for case in cases
                                                  for use in (case, made_false(case)) for name in use.get('fail_parts', [])})
        sweeps = [use for _, cases in groups for case in cases for use in (run_of(case, args.broken),)
                  if use.get('fail') or use.get('sweep') or use.get('hold')]
        _, mine, _, outputs, _ = changed(wider, 'fail', fail.failed, (config, values), sweeps)
        failing = mine, outputs
    for done in range(rounds):
        if rounds > 1:
            print('round %d of %d' % (done + 1, rounds))
        wrong = test(config, values, {name: paths[0] for name, paths in made}, groups, args.broken, own, copies,
                     failing=failing, workers=workers_of(args, config))
        if wrong:
            die(('still as written with their claims made false: ' if args.broken else 'not as written: ')
                + ', '.join(wrong))
    swept(values, [])
    if own:
        checked(Path(values['root']), Path(values['out']))


if __name__ == '__main__':
    main()
