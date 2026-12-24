# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import hashlib
import random
import sys
import tomllib
from pathlib import Path

# The rule of the pattern of a refusal: a drawn output with 1 line that names a refusal matches [test] refusal, and
# the same output with only lines that look like it does not. cut drops each part of the pattern in turn.
# A text of REFUSED belongs to the part of the pattern with the same place. {w} is a drawn word.
REFUSED = ('Traceback (most recent call last):', '=={w}==ERROR: AddressSanitizer: {w}', '{w} ERROR: LeakSanitizer: {w}',
           '{w}.c:7: runtime error: {w}', 'Assertion failed: {w}, file {w}.c', "{w}: Assertion `{w}' failed.",
           'usage: {w} <{w}>', 'setup: a call failed', 'FAIL: {w}', '{w}: no mode {w}', '{w}: no start',
           'a row is too long')
ALIKE = ('{w} Traceback (most recent call last):', 'the text of AddressSanitizer {w}', 'a runtime {w}', '{w} usage: {w}',
         'setup: a call failed {w}', 'a FAIL: {w}', '{w}: no {w} mode', '{w}: no start {w}', 'a row is too long {w}',
         'an assertion of {w}')
LINES = 6


def drawn(draw, text):
    while '{w}' in text:
        text = text.replace('{w}', ''.join(draw.choice('abcdefgh') for _ in range(draw.randint(1, 9))), 1)
    return text


def outputs(draw):
    made = []
    for text in REFUSED:
        lines = [drawn(draw, draw.choice(ALIKE)) for _ in range(draw.randint(0, LINES))]
        made.append(('\n'.join(lines), False))
        lines.insert(draw.randint(0, len(lines)), drawn(draw, text))
        made.append(('\n'.join(lines), True))
    return made


def faults(find, made):
    return ['the output %d of a seed must be %s' % (at, 'a refusal' if want else 'no refusal')
            for at, (text, want) in enumerate(made) if bool(find(text)) != want]


def main():
    root, seeds_file = Path(sys.argv[1]), Path(sys.argv[2])
    sys.path.insert(0, str(root / '.toolchain' / 'tools'))
    import test
    pattern = tomllib.loads((root / '.toolchain' / 'project.toml').read_text(encoding='utf-8'))['test']['refusal']
    parts = pattern.split('|')
    made = {int(one): outputs(random.Random(int(one))) for one in seeds_file.read_text(encoding='utf-8').split()}
    for number, line in enumerate(sys.stdin, 1):
        print('row %d:' % number)
        cuts = range(len(parts)) if line.strip() == 'cut' else [None]
        broken, found = 0, []
        for cut in cuts:
            kept = '|'.join(one for at, one in enumerate(parts) if at != cut)
            config = {'test': {'refusal': kept}}
            new = [fault for texts in made.values()
                   for fault in faults(lambda said: test.unclaimed(config, said, []), texts)]
            broken, found = broken + bool(new), found + new[:1]
        for one in found:
            print(one)
        print('inputs: ' + ' '.join(hashlib.sha256(repr(texts).encode()).hexdigest()[:16] for texts in made.values()))
        print('the refusals: %d seeds, %d parts, %s' % (
            len(made), len(parts), 'broken in %d of %d patterns' % (broken, len(cuts)) if broken else 'holds'))
        print('row %d done' % number, flush=True)


if __name__ == '__main__':
    main()
