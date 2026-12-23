# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import contextlib
import importlib
import io
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
import types
from pathlib import Path

STUB = '''import os, sys, uuid
with open('%s.%s' % (os.environ['STUB_COUNT'], uuid.uuid4().hex), 'w', encoding='utf-8') as out:
    out.write(sys.argv[-1] + '\\n')
print('{"id": "0x1", "kind": "TranslationUnitDecl", "inner": []}')
'''
SOURCE = '#include "a.h"\nint one(void) { return A_VALUE; }\n'
PASTED = '#define MADE(x) x##_SUFFIX\nint made(void) { return MADE(X); }\n'
MACRO = '#define HEADER "a.h"\n#define NAME HEADER\n#include NAME\nint one(void) { return A_VALUE; }\n'
LITERAL = 'const char *glob = "/*";\n#define NAME "a.h"\n#include NAME\n/* end */\nint one(void) { return A_VALUE; }\n'
UNSET = '/*\n#define USER_H OTHER_H\n*/\n#ifdef USER_H\n#include USER_H\n#endif\nint one(void) { return 1; }\n'


def prepared(home):
    (home / 'inc').mkdir(parents=True)
    (home / 'src').mkdir()
    (home / 'inc' / 'a.h').write_text('#define A_VALUE 1\n', encoding='utf-8')
    (home / 'src' / 'a.c').write_text(SOURCE, encoding='utf-8')
    (home / 'src' / 'p.c').write_text(PASTED, encoding='utf-8')
    (home / 'src' / 'm.c').write_text(MACRO, encoding='utf-8')
    (home / 'src' / 'l.c').write_text(LITERAL, encoding='utf-8')
    (home / 'src' / 'u.c').write_text(UNSET, encoding='utf-8')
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
    if broken == 'values':
        rewrite.scan = replaced(rewrite.scan, '    return any(not set(values_of(name, path, memo)) <= own',
                                '    return False and any(not set(values_of(name, path, memo)) <= own')
    elif broken:
        kept = rewrite.kept_tree
        rewrite.kept_tree = lambda root, folder, key, line: kept(root, folder, key.removeprefix(rewrite.UNSCANNED), line)
    jobs = [('src/m.c', command(home, 'src/m.c', '-DONE'))]
    made(rewrite, home, jobs)
    return 'an include of a macro of no literal file makes its tree again in each run: %s' % (
        'yes' if made(rewrite, home, jobs) == 2 else 'no')


def literal(rewrite, home, broken):
    if broken == 'quotes':
        rewrite.scan.COMMENT = re.compile(rb'((?!))|/\*.*?\*/|//[^\n]*', re.S)
    elif broken:
        rewrite.scan.values_of = lambda name, path, memo: []
    jobs = [('src/l.c', command(home, 'src/l.c', '-DONE'))]
    made(rewrite, home, jobs)
    kept = made(rewrite, home, jobs) == 1
    (home / 'inc' / 'a.h').write_text('#define A_VALUE 2\n', encoding='utf-8')
    return 'an include of a macro of a literal file keeps its tree until the file changes: %s' % (
        'yes' if kept and made(rewrite, home, jobs) == 2 else 'no')


def unset(rewrite, home, broken):
    if broken:
        rewrite.scan.COMMENT = re.compile(rb'((?!))')
    jobs = [('src/u.c', command(home, 'src/u.c', '-DONE'))]
    made(rewrite, home, jobs)
    return 'an include of a macro that no file defines, also in a comment, keeps its tree: %s' % (
        'yes' if made(rewrite, home, jobs) == 1 else 'no')


def given(rewrite, home, broken):
    if broken:
        rewrite.scan = replaced(rewrite.scan, '    if names.keys() & {one.group()',
                                '    if False and names.keys() & {one.group()')
    return 'an include of a macro that a -D gives makes its tree again in each run: %s' % (
        'yes' if made_twice(rewrite, home, '-DUSER_H="a.h"') == 2 else 'no')


def function(rewrite, home, broken):
    if broken:
        rewrite.scan = replaced(rewrite.scan, 'given = [WORD.match(flag[2:].encode())',
                                "given = [WORD.fullmatch(flag[2:].split('=', 1)[0].encode())")
    return 'an include of a macro that a -D with parameters gives makes its tree again in each run: %s' % (
        'yes' if made_twice(rewrite, home, '-DUSER_H(x)=x') == 2 else 'no')


def made_twice(rewrite, home, define):
    jobs = [('src/u.c', command(home, 'src/u.c', define))]
    made(rewrite, home, jobs)
    return made(rewrite, home, jobs)


def twice(rewrite, home, broken):
    if broken:
        every = rewrite.scan.located_in
        rewrite.scan.located_in = lambda name, places, memo: sorted(every(name, places, memo))
    (home / 'other' / 'a.h').write_text('#define A_VALUE 3\n', encoding='utf-8')
    one = command(home, 'src/l.c', '-DONE')
    two = one[:2] + ['-I' + (home / 'other').as_posix()] + one[2:]
    three = one[:3] + ['-I' + (home / 'other').as_posix()] + one[3:]
    return 'an include of a macro of a literal file in 2 folders keeps a tree for each order of the folders: %s' % (
        'yes' if made(rewrite, home, [('src/l.c', two), ('src/l.c', three)]) == 2 else 'no')


def precompiled_again(rewrite, home, broken):
    if broken:
        rewrite.scan = replaced(rewrite.scan, '    if any(flag.startswith(PRECOMPILED) for flag in flags):',
                                '    if False:')
    line = command(home, 'src/a.c', '-DONE')
    jobs = [('src/a.c', line[:2] + ['-include-pch', 'a.pch'] + line[2:])]
    made(rewrite, home, jobs)
    return 'a flag -include-pch makes its tree again in each run: %s' % (
        'yes' if made(rewrite, home, jobs) == 2 else 'no')


def names(rewrite, home, broken):
    scan = rewrite.scan
    if broken:
        scan = replaced(scan, 'with contextlib.suppress(OSError):\n            return kept.read_bytes()',
                        'if True:\n            return kept.read_bytes()')
    lib = home / 'zig' / 'lib'
    (lib / 'include').mkdir(parents=True)
    (lib / 'include' / 'x.h').write_text('#define NAME_OF_ZIG 1\n', encoding='utf-8')
    kept = lib.parent / ('mc23t-names-%s.txt' % scan.OWN.hex()[:16])
    read, scanned = Path.read_bytes, 0
    # Another run holds the file (PermissionError on Windows), or a run of another scan.py removes it.
    for error in (PermissionError, FileNotFoundError):
        kept.write_bytes(b'\nSTALE\n')
        Path.read_bytes = lambda path: (_ for _ in ()).throw(error(path)) if path == kept else read(path)
        try:
            scanned += b'\nNAME_OF_ZIG\n' in scan.names_kept(lib)
        except OSError:
            pass
        finally:
            Path.read_bytes = read
    return 'a names file that another run holds or removes is scanned again: %s' % ('yes' if scanned == 2 else 'no')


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


def replaced(module, old, new):
    # A cut: the module again, from its text with 1 exact replace. A text that is not there gives a line.
    path = Path(module.__file__)
    text = path.read_text(encoding='utf-8')
    if old not in text:
        print('the cut text is not in %s: %s' % (path.name, old), flush=True)
        return module
    fresh = types.ModuleType(module.__name__)
    fresh.__file__ = str(path)
    sys.modules[module.__name__] = fresh
    exec(compile(text.replace(old, new), str(path), 'exec'), fresh.__dict__)
    return fresh


EACHLESS = ('[project]\nname = "eachless"\ntargets = ["x86_64-linux-gnu", "aarch64-linux-gnu", "aarch64-macos", '
            '"x86_64-macos", "x86_64-windows-gnu", "aarch64-windows-gnu"]\n\n[[artifact]]\nname = "noted.txt"\n'
            'kind = "file"\nsources = ["src/a.c"]\nflags = ["a note that is no flag"]\n')


def eachless(rewrite, home, broken):
    project = home / 'eachless'
    (project / '.toolchain').mkdir(parents=True)
    (project / 'src').mkdir()
    (project / '.toolchain' / 'project.toml').write_text(EACHLESS, encoding='utf-8')
    (project / 'src' / 'a.c').write_text('int one(void) { return 1; }\n', encoding='utf-8')
    tools = importlib.import_module('shared')
    build = rewrite.build
    planned = build.planned
    if broken:
        build.planned = lambda config, values, artifact: (lambda kind, mine: (dict(kind, each={}), mine))(
            *planned(config, values, artifact))
    saved = sys.argv
    sys.argv = ['test.py', '--root', str(project)]
    try:
        config, values = build.ready(tools.arguments(), True)
        jobs = rewrite.sources(config, values)
    except (Exception, SystemExit) as error:
        jobs = {('error', str(error)): None}
    finally:
        sys.argv, build.planned = saved, planned
    return 'a kind with no step each gives no dump job: %s' % ('yes' if not jobs else 'no')


def said_by(rewrite, home, jobs):
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        rewrite.dumps(home, jobs, 1, home / 'build' / 'trees', lambda root, path, tree: tree)
    return said.getvalue()


def aged(path, days):
    old = time.time() - days * 86400
    os.utime(path, (old, old))


def removed(rewrite, home, broken):
    if broken:
        rewrite.pruned = lambda folder, keys: 0
    trees, jobs = home / 'build' / 'trees', [('src/a.c', command(home, 'src/a.c', '-DONE'))]
    made(rewrite, home, jobs)
    used = next(trees.glob('*.json'))
    for name in ('old', 'new'):
        (trees / (name + '.json')).write_text('{}', encoding='utf-8')
    aged(trees / 'old.json', rewrite.UNREAD_DAYS + 1)
    aged(used, rewrite.UNREAD_DAYS + 1)
    made(rewrite, home, jobs)
    right = used.is_file() and (trees / 'new.json').is_file() and not (trees / 'old.json').is_file()
    return 'a run removes the trees that no run read for %d days, and keeps the others: %s' % (
        rewrite.UNREAD_DAYS, 'yes' if right else 'no')


def touched(rewrite, home, broken):
    if broken:
        rewrite = replaced(rewrite, 'os.utime(path)', 'None')
    jobs = [('src/a.c', command(home, 'src/a.c', '-DONE'))]
    made(rewrite, home, jobs)
    used = next((home / 'build' / 'trees').glob('*.json'))
    aged(used, rewrite.UNREAD_DAYS + 1)
    made(rewrite, home, jobs)
    return 'a run that reads a kept tree marks it as read: %s' % (
        'yes' if used.stat().st_mtime > time.time() - 86400 else 'no')


class Heard(io.StringIO):
    # Sets the event when the output holds the text.
    def __init__(self, text):
        super().__init__()
        self.text, self.event = text, threading.Event()

    def write(self, given):
        done = super().write(given)
        if self.text in self.getvalue():
            self.event.set()
        return done


def ticks(rewrite, home, broken):
    if broken:
        rewrite = replaced(rewrite, 'while not self.stop.wait(WHEN):', 'while False:')
    rewrite.WHEN = 0.05
    said = Heard('the trees: 0 of 1 made')
    dumped = rewrite.dumped
    # The dump lasts until the phase writes its count, or 3 s: 60 ticks. A cut waits the whole 3 s.
    rewrite.dumped = lambda line, root: (said.event.wait(3), dumped(line, root))[1]
    with contextlib.redirect_stdout(said):
        rewrite.dumps(home, [('src/a.c', command(home, 'src/a.c', '-DONE'))], 1, home / 'build' / 'trees',
                      lambda root, path, tree: tree)
    return 'a long dump phase writes its count: %s' % ('yes' if said.event.is_set() else 'no')


def precompiled(rewrite, home, broken):
    if broken:
        rewrite.scan = replaced(rewrite.scan, 'if not long and not one.startswith(PRECOMPILED) else None',
                                'if not long else None')
    line = command(home, 'src/a.c', '-DONE')
    try:
        made(rewrite, home, [('src/a.c', line[:2] + ['-include-pch', 'none.pch'] + line[2:])])
        said = 'made'
    except SystemExit as stop:
        said = str(stop)
    return 'a flag -include-pch names no forced header: %s' % ('yes' if said == 'made' else 'no')


def unkept(rewrite, home, broken):
    if broken:
        rewrite = replaced(rewrite, ' for key in first if not key.startswith(UNSCANNED))', ' for key in first)')
    jobs = [('src/m.c', command(home, 'src/m.c', '-DONE'))]
    made(rewrite, home, jobs)
    said = said_by(rewrite, home, jobs)
    return 'a run counts no tree of an include of a macro as kept: %s' % (
        'yes' if '1 jobs need 1 trees, 0 of them kept' in said else 'no')


def missing(rewrite, home, broken):
    if broken:
        rewrite = replaced(rewrite, 'missing = [one for one in starts if not one.is_file()]', 'missing = []')
    try:
        made(rewrite, home, [('src/none.c', command(home, 'src/none.c', '-DONE'))])
        said = 'no stop'
    except SystemExit as stop:
        said = str(stop)
    except Exception as error:
        said = type(error).__name__
    return 'a missing source stops the run with a line: %s' % (
        'yes' if 'the dump of src/none.c needs' in said else 'no')


def modes(rewrite, home, broken):
    locks, chmod, changed = rewrite.locks, Path.chmod, []
    if broken:
        rewrite.locks = replaced(locks, 'shared_place = place in (folder(), machine())', 'shared_place = True')
    Path.chmod = lambda path, mode, **given: changed.append(Path(path)) or chmod(path, mode, **given)
    try:
        made(rewrite, home, [('src/a.c', command(home, 'src/a.c', '-DONE'))])
    finally:
        Path.chmod, rewrite.locks, sys.modules['locks'] = chmod, locks, locks
    inside = [path for path in changed if path.is_relative_to(home / 'build')]
    return 'a run changes the mode of no file of its build folder: %s' % ('no' if inside else 'yes')


KINDS = {'variants': variants, 'pasted': pasted, 'header': header, 'again': again, 'waits': waits,
         'neutral': neutral, 'unscanned': unscanned, 'literal': literal, 'unset': unset, 'given': given,
         'function': function, 'twice': twice, 'pchagain': precompiled_again, 'names': names, 'code': code,
         'ordered': ordered, 'reversed': reversed_pair, 'keyed': keyed, 'shared': shared, 'eachless': eachless,
         'removed': removed, 'touched': touched, 'ticks': ticks, 'unkept': unkept, 'missing': missing,
         'modes': modes, 'precompiled': precompiled}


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
        print(KINDS[kind](rewrite, home, rest[0] if rest else ''), flush=True)
        print('row %d done' % (number + 1), flush=True)


if __name__ == '__main__':
    main()
