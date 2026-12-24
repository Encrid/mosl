# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import re
import shutil
import subprocess
from pathlib import Path

import build
import scan
from shared import die, expanded, files

KEPT = ('src', 'include')
C = ('.c', '.h')
UNPROBED = 'unprobed'
ELSEWHERE = 'elsewhere'
SAYS = 'this file has a condition and no probe'
STATIC = re.compile(rb'\bstatic_assert\s*\(.*?\)\s*;', re.S)
INCLUDED = re.compile(rb'^[ \t]*#[ \t]*include[ \t]*["<]([^">\n]+)[">]', re.M)
LINES = re.compile(rb'^[ \t]*#.*$', re.M)
CONDITION = re.compile(rb'\b(?:if|while|for|switch)\s*\(|\(if\b|\bbr_(?:if|table)\b|&&|\|\||\?')


def has_condition(text):
    bare = scan.COMMENT.sub(b' ', scan.SPLICE.sub(b'', text))
    return bool(CONDITION.search(STATIC.sub(b' ', LINES.sub(b'', bare))))


def kept_files(root):
    found = files(root, [top + '/**/*' for top in KEPT])
    if not found or not (root / '.git').exists() or not shutil.which('git'):
        return found
    asked = ['git', '-C', str(root), 'ls-files', '-z', '-o', '-i', '--exclude-standard', '--', *KEPT]
    done = subprocess.run(asked, capture_output=True)
    if done.returncode:
        die('git did not tell the files that it ignores: %s' % done.stderr.decode('utf-8', 'replace').strip())
    left_out = set(done.stdout.decode().split('\0'))
    return [path for path in found if path not in left_out and '.git' not in path.split('/')]


def conditioned(root):
    return {path for path in kept_files(root) if has_condition((root / path).read_bytes())}


def read_by(root, start, folders, memo):
    top, first = scan.full(root), scan.full(root / start)
    return {path.relative_to(top).as_posix() for path in scan.reached(first, folders, memo) or [first]
            if path.is_relative_to(top)}


def compiled(config, values, row, memo):
    root, given, found = Path(values['root']), {**values, 'macos_sdk': '', **row}, set()
    for artifact in build.artifacts(config):
        if 'target' in artifact or 'each' not in config['kinds'][artifact['kind']]:
            continue
        mine = build.output_of(config, given, artifact)[0]
        folders = [scan.full(root / folder) for folder in expanded(artifact.get('include', []), mine)]
        for source in files(root, expanded(artifact['sources'], mine)):
            found |= read_by(root, source, folders, memo)
    return found


def elsewhere(config, values):
    memo, here = {}, values['target']
    there = [compiled(config, values, dict(row, target=name), memo) for name, row in config['targets'].items()
             if name != here]
    return set().union(*there) - compiled(config, values, {}, memo)


def reads(root, command, headers, memo):
    dirs, _, forced, embeds = scan.split(root, command[:command.index('-o')])
    wanted = {scan.full(root / path) for path in headers}
    found = [scan.reached(one, dirs, memo, embeds) for one in [scan.full(root / command[-1])] + forced if one.is_file()]
    return any(one is None or not one.isdisjoint(wanted) for one in found)


def tests_reading(root, headers):
    memo = {}
    return lambda source, command: source.startswith('tests/') and reads(root, command, headers, memo)


def foreign(root, missing):
    every = kept_files(root)
    todo, left = [path for path in every if not path.endswith(C)], {path for path in every if path.endswith('.h')}
    found = set(todo)
    while todo:
        named = {one.decode('utf-8', 'replace') for one in INCLUDED.findall((root / todo.pop()).read_bytes())}
        more = {path for path in left if any(('/' + path).endswith('/' + name) for name in named)}
        found, left, todo = found | more, left - more, todo + sorted(more)
    return found & missing


def rows_of(config, values, missing):
    other, strange = missing and missing & elsewhere(config, values), missing and foreign(Path(values['root']), missing)
    return {path: [{'kind': ELSEWHERE if path in other else UNPROBED, 'line': 0, 'col': 0, 'foreign': path in strange}]
            for path in sorted(missing)}


def tell(gaps):
    other = sorted(path for path, rows in gaps.items() if any(row['kind'] == ELSEWHERE for row in rows))
    if other:
        print('branches: files that only a different target compiles, and this run does not measure: %s'
              % ', '.join(other))
    strange = sum(row['kind'] == UNPROBED and row['foreign'] for rows in gaps.values() for row in rows)
    if strange:
        print('branches: files of a different language, whose branches this run does not count: %d' % strange)
