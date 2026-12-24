# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import os
import re
import shutil
import sys
import threading
import time
import tomllib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

LIMIT = 110
MARK = re.compile(r'row \d+:|row \d+ done')


def moved(item, case, own):
    if isinstance(item, str):
        return own + item[len(case):] if item == case or item.startswith(case + '/') else item
    if isinstance(item, list):
        return [moved(one, case, own) for one in item]
    if isinstance(item, dict):
        return {moved(key, case, own): moved(value, case, own) for key, value in item.items()}
    return item


def plan_of(row):
    plan = ''.join(' %s=%s' % pair for pair in row.get('fail', {}).items())
    hold = row.get('hold')
    if hold:
        plan += ' hold@%(file)s@%(call)s=%(at)d until@%(until)s=1 @times=%(times)d' % hold
    return plan


def env_of(row, helper):
    env = dict(os.environ, PYTHONUNBUFFERED='1')
    env.pop('C23_FAIL', None)
    if helper:
        env.pop('C23_LEAKS', None)
    if plan_of(row):
        env['C23_FAIL'] = plan_of(row)
    for name, value in row.get('env', {}).items():
        env.pop(name, None)
        if value is not False:
            env[name] = value
    return env


def placed(row):
    for folder, programs in row.get('folders', {}).items():
        Path(folder).mkdir(parents=True, exist_ok=True)
        for program in programs:
            shutil.copy2(program, Path(folder) / Path(program).name)
    for path, text in row.get('files', {}).items():
        Path(path).parent.mkdir(parents=True, exist_ok=True)
        Path(path).write_text(text, encoding='utf-8', newline='\n')


def started(signals, row, use, helper=False):
    proc = signals.started(row['run'], os.getcwd(), env_of(row, helper), use)
    late = threading.Event()

    def stop():
        late.set()
        proc.kill()
    watch = threading.Timer(LIMIT, stop)
    watch.start()
    return {'proc': proc, 'watch': watch, 'late': late, 'said': []}


def waited(running, text):
    for line in iter(running['proc'].stdout.readline, b''):
        running['said'].append(line)
        if text.encode('utf-8') in line:
            return True
    return False


def scripted(signals, running, script):
    for step in script:
        if 'wait' in step and not waited(running, step['wait']):
            return
        if 'close' in step:
            running['proc'].stdout.close()
        if 'signal' in step:
            signals.sent(running['proc'], step['signal'])
        if 'pause' in step:
            time.sleep(step['pause'])


def fed(running, text):
    pipe = running['proc'].stdin
    try:
        pipe.write(text.encode('utf-8'))
        pipe.flush()
    except OSError:
        pass
    try:
        pipe.close()
    except OSError:
        pass


def ended(running, text):
    feed = threading.Thread(target=fed, args=(running, text))
    feed.start()
    if not running['proc'].stdout.closed:
        running['said'].append(running['proc'].stdout.read())
    feed.join()
    code = running['proc'].wait()
    running['watch'].cancel()
    said = b''.join(running['said']).decode('utf-8', 'replace').replace('\r', '')
    return None if running['late'].is_set() else code, said


def prepared(case, number, text):
    if not text.strip():
        return None
    row = moved(tomllib.loads('row = ' + text)['row'], case, '%s/%d' % (case, number))
    Path(case, str(number)).mkdir(parents=True, exist_ok=True)
    placed(row)
    return row


def answer(signals, case, number, row):
    if row is None:
        return 'row %d:\ncase_rows.py: the row %d is empty\nrow %d done' % (number, number, number)
    own = '%s/%d' % (case, number)
    helper, lacked = row.get('helper'), []
    beside = started(signals, helper, {}, True) if helper else None
    if helper:
        waited(beside, helper['wait'])
    running = started(signals, row, row)
    scripted(signals, running, row.get('script', []))
    code, out = ended(running, row.get('stdin', ''))
    if helper:
        end, said = ended(beside, helper.get('stdin', ''))
        lacked = ['case_rows.py: the helper lacks ' + line
                  for line in helper.get('claims', {}).get('line', []) if line not in said.split('\n')]
        lacked += ['case_rows.py: the helper lacks its end'] if end is None else []
        lacked += ['case_rows.py: the helper claims %s, not only line' % key
                   for key in helper.get('claims', {}) if key != 'line']
    lines = [one.replace(own, case) for one in out.split('\n')
             if one.strip() and not MARK.fullmatch(one.strip())] + lacked
    return '\n'.join(['row %d:' % number, 'status %s' % code] + lines + ['row %d done' % number])


def main():
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    sys.unraisablehook = lambda unraisable: None
    sys.path.insert(0, sys.argv[2])
    import signals
    rows = [line.rstrip('\n') for line in sys.stdin]
    with ThreadPoolExecutor(max(1, len(rows))) as pool:
        # Each copy of a program ends before the first start. On POSIX, a start in 1 thread takes the open file of a copy
        # in another thread into its child, and the system then refuses to start that program: ETXTBSY.
        ready = list(pool.map(lambda one: prepared(sys.argv[1], *one), enumerate(rows, 1)))
        texts = [pool.submit(answer, signals, sys.argv[1], number, row) for number, row in enumerate(ready, 1)]
        for text in texts:
            print(text.result(), flush=True)


if __name__ == '__main__':
    main()
