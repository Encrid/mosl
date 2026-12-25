# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import re
import subprocess
import sys
import tomllib
from pathlib import Path

CUT = re.compile(r'\bMOSL_CUT_\w+')
CALL = re.compile(r'\[\[nodiscard\]\]\s+([\w ]+?)\s*(\**)(os_\w+)\(')
GUARD = r'%s cuts a (step|check of the layer): only a test build sets it'
TARGETS = {'windows': 'x86_64-windows-gnu', 'macos': 'aarch64-macos'}


def failures(listed, header):
    calls = tomllib.loads(Path(listed).read_text(encoding='utf-8'))
    text = Path(header).read_text(encoding='utf-8')
    want = {name: 'nullptr' if star else
        '-1' if kind in ('int', 'int64_t') else '0'
        for kind, star, name in CALL.findall(text)}
    got = calls['fail']['calls']
    wrong = sorted(name for name in want.keys() | got.keys()
        if want.get(name) != got.get(name))
    print('functions with a wrong value of a failure: %d' % len(wrong))
    for name in wrong:
        print('%s: the header gives %s, the list gives %s' % (name,
            want.get(name), got.get(name)))
    return 1 if wrong or not want else 0


def is_guarded(zig, root, path, cut, more):
    system = path.relative_to(root / 'src').parts[0]
    folder = 'posix' if system in ('linux', 'macos', 'common') else system
    run = subprocess.run([zig, 'cc', '-E', '-std=c23', '-D_GNU_SOURCE',
        '-target', TARGETS.get(system, 'x86_64-linux-gnu'), '-D' + cut,
        '-I' + str(root / 'include'), '-I' + str(root / 'src' / folder),
        *more, str(path)], capture_output=True, text=True)
    return run.returncode != 0 and bool(
        re.search(GUARD % cut, run.stderr))


def guards(zig, root, *more):
    root = Path(root)
    cuts = [(path, cut) for path in sorted((root / 'src').rglob('*.[ch]'))
        for cut in sorted(set(CUT.findall(path.read_text(encoding='utf-8'))))]
    bare = ['%s in %s' % (cut, path.name) for path, cut in cuts
        if not is_guarded(zig, root, path, cut, more)]
    print('cuts with no guard: %d' % len(bare))
    for one in bare:
        print(one)
    return 1 if bare or not cuts else 0


MODES = {'failures': failures, 'guards': guards}
sys.exit(MODES[sys.argv[1]](*sys.argv[2:]))
