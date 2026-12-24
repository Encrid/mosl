# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import hashlib
import random
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

# The rule of the key of a compile: for a drawn project of sources, headers, macros and -D flags, and a drawn copy
# of it in a tree with a changed source, and in half of the seeds a changed header too, the command that shaped of build.py gives each source preprocesses to the
# same text as the whole command: each -D of the artifact, and the path and the folders of the tree.
# A source of the tree that compiles from the project names its file in the project, as by __FILE__. So the rule
# reads each path of the tree as its path in the project.
# Each line of the input names a mode. kept runs build.py as it is. Each other mode cuts one part of shaped:
# named drops each -D that the scan finds, tree takes no file of the tree as changed, and system keeps no -D for the
# headers of the system. The rule counts its reach: the -D flags that it drops, the sources that leave the tree, and
# the -D flags that system_read keeps. It also counts the seeds that fail: since each seed changes a source that it
# compiles, the cut tree fails in every seed.
# The headers of zig name MA to MD, so system_read keeps them: the macros of the project have names that they lack.
MACROS = ('SHAPE_A', 'SHAPE_B', 'SHAPE_C', 'SHAPE_D')
DEFINES = ('SHAPE_A=1', 'SHAPE_B=2', 'SHAPE_C', 'SHAPE_D=4', 'MK_TAIL=1', 'NDEBUG')
COUNT = 4
WORKERS = 8


def drawn_file(draw, name, others):
    lines = ['#pragma once'] if name.endswith('.h') else []
    for at in range(draw.randint(1, 5)):
        pick = draw.randrange(7)
        tag = '%s_%d' % (name.replace('.', '_'), at)
        if pick == 0 and others:
            lines.append('#include "%s"' % draw.choice(others))
        elif pick == 1:
            lines += ['#ifdef %s' % draw.choice(MACROS), 'int v_%s = 1;' % tag, '#endif']
        elif pick == 2:
            lines.append('int w_%s = %s;' % (tag, draw.choice(MACROS)))
        elif pick == 3:
            lines += ['#define MAKE_%s(x) x##_TAIL' % tag, '#if MAKE_%s(MK)' % tag, 'int p_%s = 1;' % tag, '#endif']
        elif pick == 4 and draw.random() < 0.3 and others:
            lines += ['#define NAMED_%s "%s"' % (tag, draw.choice(others)), '#include NAMED_%s' % tag]
        elif pick == 5:
            lines += ['#include <assert.h>', 'static inline void a_%s(int x) { assert(x); }' % tag]
        else:
            lines.append('int plain_%s;' % tag)
    return '\n'.join(lines) + '\n'


def drawn(seed, home):
    draw = random.Random(seed)
    shutil.rmtree(home, ignore_errors=True)
    headers = ['h%d.h' % n for n in range(COUNT)]
    for top in ('src', 'include'):
        (home / top).mkdir(parents=True)
    for name in headers:
        (home / 'include' / name).write_text(drawn_file(draw, name, [one for one in headers if one != name]),
                                            encoding='utf-8')
    for n in range(COUNT):
        (home / 'src' / ('c%d.c' % n)).write_text(drawn_file(draw, 'c%d.c' % n, headers), encoding='utf-8')
    defines = ['-D' + one for one in DEFINES if draw.random() < 0.6]
    tree = home / 'build' / 'fail' / 'tree'
    for top in ('src', 'include'):
        shutil.copytree(home / top, tree / top)
    sources, headers = sorted((tree / 'src').glob('*.c')), sorted((tree / 'include').glob('*.h'))
    for changed in [draw.choice(sources)] + ([draw.choice(headers)] if draw.random() < 0.5 else []):
        changed.write_text(changed.read_text(encoding='utf-8') + 'int changed_%d;\n' % seed, encoding='utf-8')
    return defines, tree


def digest_of(home, defines):
    whole = hashlib.sha256(' '.join(defines).encode())
    for path in sorted([*(home / 'src').iterdir(), *(home / 'include').iterdir()]):
        whole.update(path.name.encode() + b'\0' + path.read_bytes() + b'\0')
    return whole.hexdigest()[:16]


def preprocessed(zig, home, command):
    done = subprocess.run([zig, 'cc', '-E', '-P'] + command, cwd=home, capture_output=True, text=True)
    return done.stdout if done.returncode == 0 else 'error: ' + done.stderr


def filled(zig, needed, memo):
    # Each command is a process of its own, so the pool runs them at the same time. The memo keeps each text for the
    # later modes, since a seed draws the same files in each mode.
    new = [one for one in dict.fromkeys(needed) if one not in memo]
    with ThreadPoolExecutor(WORKERS) as pool:
        memo.update(zip(new, pool.map(lambda one: preprocessed(zig, one[0], list(one[1:])), new)))


def planned(build, scan, zig, home, seed, counts):
    defines, tree = drawn(seed, home)
    counts['inputs'].append(digest_of(home, defines))
    plain = ['src/c%d.c' % n for n in range(COUNT)]
    clean = {'root': home.as_posix(), 'sources': plain, 'plain': plain, 'include': ['-Iinclude'],
             'plain_include': ['-Iinclude'], 'flags': [], 'defines': defines, 'inputs': [], 'zig': zig}
    copied = dict(clean, sources=[(tree / one).as_posix() for one in plain], include=['-I' + (tree / 'include').as_posix()],
                  tree=tree.as_posix())
    shape = {}
    pairs = []
    for mine in (clean, copied):
        for number in range(COUNT):
            source, include, kept = build.shaped(mine, number, shape)
            counts['drops'] += len(defines) - len(kept)
            counts['moves'] += source != mine['sources'][number]
            reached = build.reach(scan.full(home), source, include, shape)
            counts['system'] += sum(1 for one in kept if scan.system_read(one, zig) and reached is not None
                                    and not scan.used(one, reached, shape))
            told = 'seed %d: %s in %s: the command with %s gives another text than the whole command' % (
                seed, plain[number], 'the tree' if 'tree' in mine else 'the project', ' '.join([source] + include + kept))
            pairs.append(((str(home), *include, *kept, source),
                          (str(home), *mine['include'], *defines, mine['sources'][number]), tree.as_posix() + '/', told))
    return pairs


def failures(pairs, memo):
    return [told for given, whole, tree, told in pairs if memo[given].replace(tree, '') != memo[whole].replace(tree, '')]


def cut(build, scan, mode):
    if mode == 'named':
        scan.used = lambda flag, files, memo: False
    if mode == 'tree':
        build.changed_in = lambda root, tree, memo: set()
    if mode == 'system':
        scan.system_read = lambda flag, zig: False


def main():
    root, zig, work = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[4])
    given = Path(sys.argv[3]).read_text(encoding='utf-8') if Path(sys.argv[3]).is_file() else sys.argv[3]
    seeds = [int(one) for one in given.replace(',', ' ').split()]
    sys.path.insert(0, str(root / '.toolchain' / 'tools'))
    import build
    import scan
    kept = (scan.used, build.changed_in, scan.system_read)
    memo = {}
    for number, line in enumerate(sys.stdin):
        mode = line.strip()
        print('row %d:' % (number + 1), flush=True)
        scan.used, build.changed_in, scan.system_read = kept
        cut(build, scan, mode)
        counts, failed, failing = {'drops': 0, 'moves': 0, 'system': 0, 'inputs': []}, [], 0
        plans = [planned(build, scan, zig, work / 'shape' / str(seed), seed, counts) for seed in seeds]
        filled(zig, [command for pairs in plans for pair in pairs for command in pair[:2]], memo)
        for pairs in plans:
            found = failures(pairs, memo)
            failed, failing = failed + found, failing + bool(found)
        for one in failed[:3]:
            print(one)
        print('inputs: ' + ' '.join(counts['inputs']))
        print('the shape rule, %s: %d seeds, %d fail in %d seeds, reach: %d drops, %d moves, %d system keeps' % (
            mode, len(seeds), len(failed), failing, counts['drops'], counts['moves'], counts['system']))
        print('the shape rule, %s: fails in every seed: %s' % (mode, 'yes' if failing == len(seeds) else 'no'))
        print('the shape rule, %s: fails in at least 1 seed: %s' % (mode, 'yes' if failing else 'no'))
        print('row %d done' % (number + 1))
        print('', flush=True)


if __name__ == '__main__':
    main()
