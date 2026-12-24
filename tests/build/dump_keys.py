# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import importlib
import sys
from pathlib import Path

EACHLESS = ('[project]\nname = "eachless"\ntargets = ["x86_64-linux-gnu", "aarch64-linux-gnu", "aarch64-macos", '
            '"x86_64-windows-gnu", "aarch64-windows-gnu"]\n\n[[artifact]]\nname = "noted.txt"\n'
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


def main():
    root, case = Path(sys.argv[1]), Path(sys.argv[2])
    sys.path.insert(0, str(root / '.toolchain' / 'tools'))
    for number, line in enumerate(sys.stdin):
        print('row %d:' % (number + 1), flush=True)
        _, *rest = line.split()
        for name in ('rewrite', 'build', 'scan'):
            sys.modules.pop(name, None)
        import rewrite
        print(eachless(rewrite, case / str(number), rest[0] if rest else ''), flush=True)
        print('row %d done' % (number + 1), flush=True)


if __name__ == '__main__':
    main()
