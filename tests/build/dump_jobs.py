# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import sys
from pathlib import Path

import runs
from runs import chance, pick, reached

import guard

EACH = "if 'each' in kind"
KINDS, FILES = ('program', 'library', 'archive', 'file', 'file'), ('src/a.c', 'src/b.c', 'src/c.c', 'src/d.h', 'tests/e.c')
PROJECT = ('[project]\nname = "drawn"\ntargets = ["x86_64-linux-gnu", "aarch64-linux-gnu", "aarch64-macos", '
           '"x86_64-windows-gnu", "aarch64-windows-gnu"]\n\n[[artifact]]\nname = "noted.txt"\n'
           'kind = "file"\nsources = ["src/a.c"]\n')
KEPT = {}


def made(case):
    project = case / 'project'
    for name in FILES:
        (project / name).parent.mkdir(parents=True, exist_ok=True)
        (project / name).write_text('int one(void) { return 1; }\n', encoding='utf-8')
    (project / '.toolchain').mkdir(exist_ok=True)
    (project / '.toolchain' / 'project.toml').write_text(PROJECT, encoding='utf-8')
    return project


def ready(space):
    if not KEPT:
        saved, sys.argv = sys.argv, ['test.py', '--root', str(made(Path(sys.argv[3])))]
        try:
            KEPT['project'] = space['build'].ready(__import__('shared').arguments(), True)
        finally:
            sys.argv = saved
    return KEPT['project']


def tried_jobs(space, draw, reach):
    config, values = ready(space)
    artifacts = [{'name': 'made_%d' % at, 'kind': pick(draw, KINDS), 'flags': ['a note'] if chance(draw, 2) else [],
                  'sources': [name for name in FILES if chance(draw, 2)] or [pick(draw, FILES)]}
                 for at in range(1 + next(draw) % 4)]
    runs.MADE.append(artifacts)
    compiled = [one for one in artifacts if one['kind'] != 'file']
    want = sorted({name for one in compiled for name in one['sources'] if name in FILES[:3]})
    found = sorted({source for source, _ in space['sources'](dict(config, artifact=artifacts), values)})
    reached(reach, 'compiled and other artifacts' if 0 < len(compiled) < len(artifacts) else
            'only other artifacts' if not compiled else 'only compiled artifacts')
    return [] if found == want else ['%r gives the jobs %r, not %r' % (artifacts, found, want)]


def main():
    root = Path(sys.argv[1])
    seeds = [int(one) for one in Path(sys.argv[2]).read_text(encoding='utf-8').split()]
    tools = (root / '.toolchain' / 'tools').resolve()
    sys.path.insert(0, str(tools))
    path = tools / 'rewrite.py'
    __import__('rewrite')
    for number, line in enumerate(sys.stdin, 1):
        cut = {'no-each': (EACH, 'if True'), 'no-kind': (EACH, 'if False')}.get(line.strip())
        print('row %d:' % number)
        print(runs.answer(path.read_text(encoding='utf-8'), str(path), cut, seeds, {'the dump jobs': tried_jobs}), end='')
        print('row %d done' % number, flush=True)


if __name__ == '__main__':
    guard.guarded(sys.argv[3])
    main()
