# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import hashlib
import re
from pathlib import Path

# The seed whose inputs run now, the inputs that seen got, and the answers of the tested code for each seed.
AT, SEEN, GAVE = [None], [], {}
# The digest of a seed that made nothing, or for which the tested code gave no answer. test.py refuses it.
# A sha256 of a text is never 0, also not for a text of zeros.
NONE = '0' * 16


def plain(one, strict=True):
    # The order of a set, and the order of a dict that comes from a set, change in each run. The name of an object does too.
    if isinstance(one, dict):
        return '{%s}' % ', '.join(sorted('%s: %s' % (plain(key, strict), plain(value, strict))
                                         for key, value in one.items()))
    if isinstance(one, (set, frozenset)):
        return 'set(%s)' % ', '.join(sorted(plain(item, strict) for item in one))
    if isinstance(one, (list, tuple)):
        return '[%s]' % ', '.join(plain(item, strict) for item in one)
    if isinstance(one, (str, bytes, int, float, bool, type(None))):
        return repr(one)
    if isinstance(one, Path):
        return repr(one.as_posix())
    if strict and hasattr(one, '__dict__'):
        return plain(vars(one))
    if strict:
        raise TypeError('no digest of %s' % type(one).__name__)
    return type(one).__name__


# The time of a step and the name that tempfile gives change in each run.
CHANGES = re.compile(r'\d+\.\d+ m?s\b|\btmp[a-z0-9_]{8}\b')


def bare(text, folder):
    # The folder of the case, and the next name in it, which often holds the seed, are no input and no answer.
    text = CHANGES.sub('', re.sub(r'\\+', '/', text))
    return re.sub(re.escape(folder.as_posix()) + r'(?:/[\w.-]+)?', '', text, flags=re.I) if folder else text


def files_of(folder):
    return [(path.relative_to(folder).as_posix(), path.read_bytes()) for path in sorted(folder.rglob('*'))
            if path.is_file()]


def at(seed):
    AT[0] = seed


def seen(*one, folder=None):
    # A rule that draws and judges in 1 step states its input here, before the judging can change it.
    SEEN.append(bare(plain(one), folder))


def gave(answer, folder=None):
    # Only the place that gets an answer of the tested code calls this. A crash of the code is no answer.
    GAVE.setdefault(AT[0], []).append(bare(plain(answer, False), folder))
    return answer


def fresh():
    AT[0] = None
    SEEN.clear()
    GAVE.clear()


def digest(text, answers, folder):
    whole = bare('\n'.join([text] + answers), folder)
    return hashlib.sha256(whole.encode('utf-8', 'surrogatepass')).hexdigest()[:16] if text and answers else NONE


def taken(folder=None):
    # The digest of 1 seed: the inputs of seen, and the answers of gave.
    text, answers = '\n'.join(SEEN), [one for found in GAVE.values() for one in found]
    fresh()
    return digest(text, answers, folder)


def by_seed(seeds, rows, folder=None):
    # A row starts with its seed. The rest of the row is what the seed drew. The folder of the case is no input.
    drawn = {seed: [row[1:] for row in rows if row[0] == seed] for seed in seeds}
    found = [digest(plain(drawn[seed]) if drawn[seed] else '', GAVE.get(seed, []), folder) for seed in seeds]
    fresh()
    return line_of(found)


def line_of(found):
    return 'inputs: ' + ' '.join(found)
