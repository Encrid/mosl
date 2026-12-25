# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import contextlib
import hashlib
import os
import re
import tempfile
import threading
from pathlib import Path

INCLUDE = re.compile(rb'^[ \t]*(?:#|%:)[ \t]*include(?:_next)?\b[ \t]*(?:([<"])([^>"\n]+)[>"])?', re.M)
EMBED = re.compile(rb'^[ \t]*(?:#|%:)[ \t]*embed\b[ \t]*(?:([<"])([^>"\n]+)[>"])?', re.M)
SPLICE = re.compile(rb'\\\r?\n')
PROBED = re.compile(rb'\b__has_(include(?:_next)?|embed)[ \t]*\([ \t]*(?:([<"])([^>"\n]+)[>"])?')
COMMENT = re.compile(rb'("(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|\b[0-9](?:\'?[\w.])*)|/\*.*?\*/|//[^\n]*', re.S)
LITERAL = re.compile(rb'"[^"\n]+"|<[^>\n]+>')
DEFINED = re.compile(rb'^[ \t]*(?:#|%:)[ \t]*define[ \t]+([A-Za-z_][A-Za-z0-9_]*)\b[ \t]*(.*?)[ \t\r]*$', re.M)
WORD = re.compile(rb'[A-Za-z_][A-Za-z0-9_]*')
PASTE = re.compile(rb'([A-Za-z0-9_]*)[ \t]*##[ \t]*([A-Za-z0-9_]*)')
DEFINE = re.compile(rb'[ \t]*#[ \t]*define[ \t]+[A-Za-z0-9_]+\(([^)]*)\)')
FORCED = ('-include', '-imacros')
FORCED_LONG = ('--include', '--imacros')
PRECOMPILED = ('-include-pch', '-include-pth')
FOLDERS = ('-isystem', '-iquote', '-idirafter')
VALUED = ('-I', '-D', '-U') + FORCED + FORCED_LONG + FOLDERS + ('--embed-dir',)
SYSTEM_READ = ('NDEBUG',)
OWN = hashlib.sha256(Path(__file__).read_bytes()).digest()
NAMES = {}
NAMED = threading.Lock()


def full(path):
    return Path(os.path.normpath(os.path.abspath(path)))


def joined(flags, at):
    one = flags[at]
    if one in VALUED and at + 1 < len(flags):
        return one + ('' if one in ('-I', '-D', '-U') else '=') + flags[at + 1], at + 1
    return one, at


def forced_in(root, dirs, value):
    near = list(dict.fromkeys(full(folder / value) for folder in [root] + dirs))
    return [path for path in near if path.is_file()] or near[:1]


def split(root, flags):
    dirs, kept, forced, embeds, at = [], [], [], [], 0
    while at < len(flags):
        one, at = joined(flags, at)
        long = next((name for name in FORCED_LONG + ('--embed-dir',) if one.startswith(name + '=')), None)
        short = next((name for name in FORCED + FOLDERS if one.startswith(name)), None) \
            if not long and not one.startswith(PRECOMPILED) else None
        value = one[len(long) + 1:] if long else one[len(short):].removeprefix('=') if short else None
        if one.startswith('-I'):
            dirs.append(full(root / one[2:]))
        elif short in FOLDERS:
            dirs.append(full(root / value))
        elif long == '--embed-dir':
            embeds.append(full(root / value))
        elif short or long:
            forced.append(value)
            one = (short or long).lstrip('-').join(('-', ' ')) + value
        if long != '--embed-dir':
            kept.append(one)
        at += 1
    return dirs, kept, [path for value in forced for path in forced_in(root, dirs, value)], embeds


def pastes(text):
    starts, ends = set(), set()
    for line in text.replace(b'\\\n', b' ').splitlines():
        if b'##' not in line:
            continue
        head = DEFINE.match(line)
        names = {one.strip() for one in head.group(1).split(b',')} | {b'__VA_ARGS__'} if head else set()
        for left, right in PASTE.findall(line):
            if not left or not right or (left in names and right in names):
                return None
            starts |= {left} - names
            ends |= {right} - names
    return starts, ends


def facts(path, memo):
    if path not in memo:
        text = path.read_bytes()
        memo[path] = text, hashlib.sha256(text).digest(), set(WORD.findall(text)), pastes(text)
    return memo[path]


def reached(source, dirs, memo, embeds=()):
    known = ('reached', source, tuple(dirs), tuple(embeds))
    if known not in memo:
        memo[known] = scanned(source, dirs, memo, embeds)
    return memo[known]


def scanned(source, dirs, memo, embeds=()):
    seen, todo, looked, embedded, macros = set(), [source], set(), set(), {}
    dirs_key = (source, tuple(dirs), tuple(embeds))
    while todo:
        one = todo.pop()
        if one in seen:
            continue
        seen.add(one)
        text = SPLICE.sub(b'', facts(one, memo)[0])
        found = [(hit, 'read', 1) for hit in INCLUDE.finditer(text)] + \
            [(hit, 'embed', 1) for hit in EMBED.finditer(text)]
        for match, how, at in found + [(hit, 'probe', 2) for hit in PROBED.finditer(text)]:
            spelled = [match.group(at, at + 1)] if match.group(at) else macro_files(one, text, match, how, macros, memo)
            if spelled is None:
                return None
            embed = how == 'embed' or how == 'probe' and match.group(1) == b'embed'
            for mark, raw in spelled:
                name = raw.decode('utf-8', 'replace')
                places = ([one.parent] if mark == b'"' else []) + (list(embeds) if embed else []) + dirs
                files = located_in(name, places, memo)
                looked.add((name, tuple(files)))
                if how == 'read':
                    todo += files
                elif embed:
                    embedded.update(files)
    memo[('looked',) + dirs_key] = looked
    memo[('macros',) + dirs_key] = macros
    memo[('read',) + dirs_key] = seen
    return seen | embedded


def macro_files(one, text, match, how, macros, memo):
    name = WORD.match(text, match.end()) if how == 'read' else None
    if name is None:
        return None
    values = {value for value in values_of(name.group(), one, memo) if LITERAL.fullmatch(value)}
    macros.setdefault(name.group(), set()).add(frozenset(values))
    return [(value[:1], value[1:-1]) for value in sorted(values)]


def values_of(name, path, memo):
    known = ('defines', path)
    if known not in memo:
        bare = COMMENT.sub(lambda match: match.group(1) or b' ', SPLICE.sub(b'', facts(path, memo)[0]))
        found = {}
        for match in DEFINED.finditer(bare):
            found.setdefault(match.group(1), []).append(match.group(2))
        memo[known] = found
    return memo[known].get(name, [])


def unscannable(starts, dirs, flags, memo, embeds=()):
    known = ('unscannable', tuple(starts), tuple(dirs), tuple(flags), tuple(embeds))
    if known not in memo:
        memo[known] = unscannable_now(starts, dirs, flags, memo, embeds)
    return memo[known]


def unscannable_now(starts, dirs, flags, memo, embeds=()):
    if any(flag.startswith(PRECOMPILED) for flag in flags):
        return True
    names = {}
    for one in starts:
        for name, owns in memo.get(('macros', one, tuple(dirs), tuple(embeds)), {}).items():
            names.setdefault(name, set()).update(owns)
    given = [WORD.match(flag[2:].encode()) for flag in flags if flag.startswith('-D')]
    if names.keys() & {one.group() for one in given if one}:
        return True
    files = read_files(starts, dirs, memo, embeds)
    return any(not set(values_of(name, path, memo)) <= own
               for name, owns in names.items() for own in owns for path in files)


def read_files(starts, dirs, memo, embeds=()):
    return tuple(sorted({path for one in starts for path in memo.get(('read', one, tuple(dirs), tuple(embeds)), ())}))


def digest(path, memo):
    if path in memo:
        return memo[path][1]
    known = ('digest', path)
    if known not in memo:
        memo[known] = hashlib.sha256(path.read_bytes()).digest()
    return memo[known]


def located_in(name, places, memo):
    hits = []
    for place in places:
        known = ('file', place, name)
        if known not in memo:
            memo[known] = full(place / name) if (place / name).is_file() else None
        if memo[known]:
            hits.append(memo[known])
    return hits


def macro_used(flag, files, memo):
    known = ('used', flag, files)
    if known not in memo:
        memo[known] = macro_named(flag, files, memo)
    return memo[known]


def macro_named(flag, files, memo):
    name = flag[2:].split('=', 1)[0].encode()
    for path in files:
        _, _, words, made = facts(path, memo)
        if name in words or made is None or any(name.startswith(one) for one in made[0]) \
                or any(name.endswith(one) for one in made[1]):
            return True
    return False


def system_names(zig):
    lib = Path(zig).parent / 'lib' if zig and Path(zig).stem == 'zig' else None
    if lib is None or not (lib / 'include').is_dir():
        return None
    with NAMED:
        if lib not in NAMES:
            NAMES[lib] = names_kept(lib)
    return NAMES[lib]


def names_kept(lib):
    kept = lib.parent / ('mc23t-names-%s.txt' % OWN.hex()[:16])
    if kept.is_file():
        with contextlib.suppress(OSError):
            return kept.read_bytes()

    words = set()
    for top in (lib / 'include', lib / 'libc' / 'include'):
        for path in top.rglob('*') if top.is_dir() else []:
            if path.is_file():
                words.update(WORD.findall(path.read_bytes()))
    names = b'\n' + b'\n'.join(sorted(words)) + b'\n'
    part = None
    try:
        with tempfile.NamedTemporaryFile('wb', dir=lib.parent, suffix='.part', delete=False) as out:
            part = out.name
            out.write(names)
        os.replace(part, kept)
    except OSError:
        if part:
            with contextlib.suppress(OSError):
                os.unlink(part)
        return names
    for old in lib.parent.glob('mc23t-names-*.txt'):
        if old != kept:
            with contextlib.suppress(OSError):
                old.unlink()
    return names


def system_read(flag, zig):
    name = flag[2:].split('=', 1)[0]
    if name.startswith('_'):
        return True
    names = system_names(zig)
    if names is None:
        return name in SYSTEM_READ
    known = (zig, name)
    if known not in NAMES:
        NAMES[known] = b'\n' + name.encode() + b'\n' in names
    return NAMES[known]
