# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import contextlib
import io
import os
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

STUB = '''import os, sys, uuid
with open('%s.%s' % (os.environ['STUB_COUNT'], uuid.uuid4().hex), 'w', encoding='utf-8') as out:
    out.write(sys.argv[-1] + '\\n')
print('{"id": "0x1", "kind": "TranslationUnitDecl", "inner": []}')
'''
SOURCE = '#include "a.h"\nint one(void) { return A_VALUE; }\n'
PASTED = '#define MADE(x) x##_SUFFIX\nint made(void) { return MADE(X); }\n'
MACRO = '#define HEADER "a.h"\n#define NAME HEADER\n#include NAME\nint one(void) { return A_VALUE; }\n'


def prepared(home):
    (home / 'inc').mkdir(parents=True)
    (home / 'src').mkdir()
    (home / 'inc' / 'a.h').write_text('#define A_VALUE 1\n', encoding='utf-8')
    (home / 'src' / 'a.c').write_text(SOURCE, encoding='utf-8')
    (home / 'src' / 'p.c').write_text(PASTED, encoding='utf-8')
    (home / 'src' / 'm.c').write_text(MACRO, encoding='utf-8')
    (home / 'other').mkdir()
    (home / 'stub.py').write_text(STUB, encoding='utf-8')
    os.environ.update(STUB_COUNT=str(home / 'count.txt'), MC23T_LOCKS=str(home / 'locks'))
    tempfile.tempdir = str(home / 'tmp')


def command(home, source, define):
    return [sys.executable, str(home / 'stub.py'), '-I' + (home / 'inc').as_posix(), define, '-fsyntax-only',
            '-o', 'build/obj/%s.dump' % define[2:], source]


def made(rewrite, home, jobs):
    with contextlib.redirect_stdout(io.StringIO()):
        rewrite.dumps(home, jobs, 2, home / 'build' / 'trees', lambda root, path, tree: tree)
    return len(list(home.glob('count.txt.*')))


def variants(rewrite, home, broken):
    if broken:
        rewrite.scan.used = lambda flag, files, memo: True
    jobs = [('src/a.c', command(home, 'src/a.c', '-DONE_VARIANT')), ('src/a.c', command(home, 'src/a.c', '-DTWO_VARIANT'))]
    return '2 variants of 1 source make 1 tree: %s' % ('yes' if made(rewrite, home, jobs) == 1 else 'no')


def pasted(rewrite, home, broken):
    if broken:
        rewrite.scan.pastes = lambda text: (set(), set())
    jobs = [('src/p.c', command(home, 'src/p.c', '-DX_SUFFIX=1')), ('src/p.c', command(home, 'src/p.c', '-DX_SUFFIX=2'))]
    return 'a macro that ## can make keeps a tree for each value: %s' % ('yes' if made(rewrite, home, jobs) == 2 else 'no')


def header(rewrite, home, broken):
    if broken:
        rewrite.scan.reached = lambda source, dirs, memo, embeds=(): {source}
    jobs = [('src/a.c', command(home, 'src/a.c', '-DONE'))]
    made(rewrite, home, jobs)
    (home / 'inc' / 'a.h').write_text('#define A_VALUE 2\n', encoding='utf-8')
    return 'a changed header makes a new tree: %s' % ('yes' if made(rewrite, home, jobs) == 2 else 'no')


def neutral(rewrite, home, broken):
    if broken:
        rewrite.counted = lambda flag, files, memo, zig=None: True
    one = command(home, 'src/a.c', '-DONE')
    two = one[:2] + ['-I' + (home / 'other').as_posix(), '-fvisibility=hidden', '-falign-functions=64'] + one[2:]
    jobs = [('src/a.c', one), ('src/a.c', two)]
    return '2 artifacts that differ by a folder and by flags of the code make 1 tree: %s' % (
        'yes' if made(rewrite, home, jobs) == 1 else 'no')


def unscanned(rewrite, home, broken):
    if broken:
        kept = rewrite.kept_tree
        rewrite.kept_tree = lambda root, folder, key, line: kept(root, folder, key.removeprefix(rewrite.UNSCANNED), line)
    jobs = [('src/m.c', command(home, 'src/m.c', '-DONE'))]
    made(rewrite, home, jobs)
    return 'an include of a macro makes its tree again in each run: %s' % (
        'yes' if made(rewrite, home, jobs) == 2 else 'no')


def ordered(rewrite, home, broken):
    if broken:
        first = rewrite.scan.located_in
        rewrite.scan.located_in = lambda name, places, memo: first(name, places, memo)[:1]
    (home / 'other' / 'a.h').write_text('#define A_VALUE 3\n', encoding='utf-8')
    one = command(home, 'src/a.c', '-DONE')
    jobs = [('src/a.c', one[:2] + ['-isystem', (home / 'other').as_posix()] + one[2:])]
    made(rewrite, home, jobs)
    (home / 'inc' / 'a.h').write_text('#define A_VALUE 2\n', encoding='utf-8')
    return 'a changed header behind an -isystem header of its name first in the command makes a new tree: %s' % (
        'yes' if made(rewrite, home, jobs) == 2 else 'no')


def reversed_pair(rewrite, home, broken):
    (home / 'other' / 'a.h').write_text('#define A_VALUE 3\n', encoding='utf-8')
    one = command(home, 'src/a.c', '-DONE')
    two = one[:2] + ['-I' + (home / 'other').as_posix()] + one[2:]
    three = two if broken else one[:3] + ['-I' + (home / 'other').as_posix()] + one[3:]
    return 'a header of 1 name in 2 folders keeps a tree for each order of the folders: %s' % (
        'yes' if made(rewrite, home, [('src/a.c', two), ('src/a.c', three)]) == 2 else 'no')


def code(rewrite, home, broken):
    jobs = [('src/a.c', command(home, 'src/a.c', '-DONE'))]
    made(rewrite, home, jobs)
    if not broken:
        rewrite.OWN = b'another rewrite.py'
    return 'a change of rewrite.py makes a new tree: %s' % ('yes' if made(rewrite, home, jobs) == 2 else 'no')


def again(rewrite, home, broken):
    if broken:
        rewrite.kept_tree = lambda root, folder, key, line: rewrite.dumped(line, root)
    jobs = [('src/a.c', command(home, 'src/a.c', '-DONE'))]
    made(rewrite, home, jobs)
    return 'a second run with no change dumps nothing: %s' % ('yes' if made(rewrite, home, jobs) == 1 else 'no')


def waits(rewrite, home, broken):
    helper = subprocess.Popen([sys.executable, str(Path(rewrite.__file__).parent / 'locks.py'), str(home / 'tmp' / 'mc23t-locks'), '60',
                               'other' if broken else 'dumps.0'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    helper.stdout.readline()
    said = io.StringIO()

    def run():
        with contextlib.redirect_stdout(said):
            rewrite.dumps(home, [('src/a.c', command(home, 'src/a.c', '-DONE'))], 1, home / 'build' / 'trees',
                          lambda root, path, tree: tree)
    thread = threading.Thread(target=run)
    thread.start()
    start = time.monotonic()
    while thread.is_alive() and 'waits for' not in said.getvalue() and time.monotonic() - start < 30:
        time.sleep(0.05)
    helper.stdin.close()
    helper.wait()
    thread.join()
    return 'a second run waits with a line: %s' % ('yes' if 'the trees: waits for a use dumps' in said.getvalue() else 'no')

def keyed(rewrite, home, broken):
    line = command(home, 'src/a.c', '-DONE')
    key = rewrite.key_of(home, line, {})
    held = 'trees.' + ('zz' if broken else key[-2:])
    helper = subprocess.Popen([sys.executable, str(Path(rewrite.__file__).parent / 'locks.py'),
                               str(home / 'build' / 'trees' / 'locks'), '60', held],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    helper.stdout.readline()
    said = io.StringIO()

    def run():
        with contextlib.redirect_stdout(said):
            rewrite.dumps(home, [('src/a.c', line)], 1, home / 'build' / 'trees', lambda root, path, tree: tree)
    thread = threading.Thread(target=run)
    thread.start()
    start = time.monotonic()
    while thread.is_alive() and 'waits for' not in said.getvalue() and time.monotonic() - start < 30:
        time.sleep(0.05)
    helper.stdin.close()
    helper.wait()
    thread.join()
    return 'a run waits for the key that another run dumps: %s' % (
        'yes' if 'the trees: waits for the use %s' % held in said.getvalue() else 'no')


def shared(rewrite, home, broken):
    machine = rewrite.locks.machine
    if broken:
        rewrite.locks.machine = rewrite.locks.folder
    helper = subprocess.Popen([sys.executable, str(Path(rewrite.__file__).parent / 'locks.py'), str(home / 'tmp' / 'mc23t-locks'), '60',
                               'dumps.0'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    helper.stdout.readline()
    os.environ['MC23T_LOCKS'] = str(home / 'another')
    said = io.StringIO()

    def run():
        with contextlib.redirect_stdout(said):
            rewrite.dumps(home, [('src/a.c', command(home, 'src/a.c', '-DONE'))], 1, home / 'build' / 'trees',
                          lambda root, path, tree: tree)
    thread = threading.Thread(target=run)
    thread.start()
    start = time.monotonic()
    while thread.is_alive() and 'waits for' not in said.getvalue() and time.monotonic() - start < 30:
        time.sleep(0.05)
    helper.stdin.close()
    helper.wait()
    thread.join()
    rewrite.locks.machine = machine
    return 'a run with another folder of locks waits for the dump slot of the machine: %s' % (
        'yes' if 'the trees: waits for a use dumps' in said.getvalue() else 'no')


KINDS = {'variants': variants, 'pasted': pasted, 'header': header, 'again': again, 'waits': waits,
         'neutral': neutral, 'unscanned': unscanned, 'code': code,
         'ordered': ordered, 'reversed': reversed_pair, 'keyed': keyed, 'shared': shared}


def main():
    root, case = Path(sys.argv[1]), Path(sys.argv[2])
    sys.path.insert(0, str(root / '.toolchain' / 'tools'))
    for number, line in enumerate(sys.stdin):
        print('row %d:' % (number + 1), flush=True)
        kind, *rest = line.split()
        home = case / str(number)
        prepared(home)
        for name in ('rewrite', 'build', 'scan'):
            sys.modules.pop(name, None)
        import rewrite
        print(KINDS[kind](rewrite, home, bool(rest)), flush=True)
        print('row %d done' % (number + 1), flush=True)


if __name__ == '__main__':
    main()
