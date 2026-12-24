# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import re

from shared import arguments, config, ours, report

WORKFLOW = re.compile(r'\.github/workflows/[^/]+\.yml')
TARGET = re.compile(r'^\s*- target: (\S+)\s*$', re.M)
TOOLCHAIN = '.github/workflows/toolchain.yml'
DOC = 'docs/contributing/tests.md'
SECTION = 'The full gate'
COMMAND = re.compile(r'python ((?:project\.py (?:check|test|pack)|\.toolchain/tools/analyze\.py)\b[^\n]*)')
JOB = re.compile(r'^\s*- target: (\S+)\s*\n(?:(?!\s*- ).*\n)*?\s*gates: (.+)$', re.M)
STEP = re.compile(r"contains\(steps\.scope\.outputs\.gates, '([^']+)'\)")
SPAN = re.compile(r'`python ([^`\n]+)`')


def faults(root, paths, targets, every):
    found = []
    for path in paths:
        named = TARGET.findall((root / path).read_text(encoding='utf-8'))
        mine, whose = (every, 'toolchain') if path == TOOLCHAIN else (targets, 'project')
        if named:
            found += ['%s: the matrix does not build %s' % (path, target) for target in sorted(mine)
                      if target not in named]
            found += ['%s: %s is not a target of the %s' % (path, name, whose) for name in named if name not in mine]
    return found


def job_faults(path, text):
    steps = list(dict.fromkeys(STEP.findall(text)))
    jobs = {target: [] for target in TARGET.findall(text)} if steps else {}
    for target, gates in JOB.findall(text):
        jobs.setdefault(target, []).extend(gates.split())
    found = ['%s: no step runs the gate %s of %s' % (path, gate, target) for target, gates in jobs.items()
             for gate in dict.fromkeys(gates) if gate not in steps]
    for target, gates in jobs.items():
        found += ['%s: no job of %s runs the gate %s' % (path, target, gate) for gate in steps if gate not in gates]
        found += ['%s: %s runs the gate %s %d times' % (path, target, gate, gates.count(gate)) for gate in steps
                  if gates.count(gate) > 1]
    return found


def command_of(text):
    words = []
    for word in text.split():
        if any(char in word for char in '$"<`'):
            break
        words.append(word)
    return ' '.join(words)


def words_of(command):
    return tuple(sorted(command.split()))


def commands_of(text):
    return [command_of(one) for one in COMMAND.findall(text)]


def section_of(text):
    _, mark, rest = text.partition('\n## %s\n' % SECTION)
    return rest.split('\n## ')[0] if mark else ''


def gate_faults(texts, doc):
    listed = {words_of(command_of(one)) for one in SPAN.findall(section_of(doc))}
    wanted = {words_of(one): one for text in texts for one in commands_of(text)}
    return ['%s: %s does not name python %s' % (DOC, SECTION, one) for one in sorted(set(wanted.values()))
            if words_of(one) not in listed]


def main():
    root = arguments().root
    paths = sorted(path for path in ours(root) if WORKFLOW.fullmatch(path))
    doc = (root / DOC).read_text(encoding='utf-8') if (root / DOC).is_file() else ''
    texts = [(root / path).read_text(encoding='utf-8') for path in paths]
    report(faults(root, paths, set(config(root)['targets']), set(config(root, True)['targets']))
           + [fault for path, text in zip(paths, texts) for fault in job_faults(path, text)]
           + gate_faults(texts, doc), len(paths), 'workflows')


if __name__ == '__main__':
    main()
