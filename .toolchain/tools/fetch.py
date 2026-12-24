# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import hashlib
import http.client
import os
import random
import re
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request
import zipfile
from pathlib import Path

import shared
import take
from shared import die, expand, located

MIRRORS = 'zig-mirrors.txt'


def zig_found(zig):
    fetched = [p for p in (shared.HERE / zig['folder']).glob('*/zig*') if p.name in ('zig', 'zig.exe')]
    path = str(fetched[0]) if fetched else shutil.which('zig')
    version = path and subprocess.run([path, 'version'], capture_output=True, text=True).stdout.strip()
    return Path(path).as_posix() if version == zig['version'] else None


def archives(fetch):
    asked = ['git', 'rev-parse', '--path-format=absolute', '--show-toplevel', '--git-common-dir']
    said = subprocess.run(asked, cwd=shared.HERE, capture_output=True, text=True) if shutil.which('git') else None
    top, common = (said.stdout.split('\n') + ['', ''])[:2] if said and said.returncode == 0 else ('', '')
    own = top and Path(top).resolve() == shared.HERE.resolve()
    return (Path(common).parent if own else shared.HERE) / fetch['archives']


def fetched(url, digest, folder, fetch, mirrors=None):
    archive = kept(url, digest, archives(fetch) / digest, fetch, mirrors)
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    unpacked(archive, folder)


def kept(url, digest, folder, fetch, mirrors=None):
    path = folder / url.rsplit('/', 1)[1]
    part = path.with_name(path.name + '.part')
    folder.mkdir(parents=True, exist_ok=True)
    with open(folder / 'lock', 'a+b') as lock:
        held(lock)
        if path.is_file() and digest_of(path) != digest:
            path.unlink()
            print('%s in the archives has a different sha256: downloading it again' % path.name, file=sys.stderr,
                  flush=True)
        if mirrors and not path.is_file():
            any(mirrored(address, path, digest, fetch) for address in mirrors())
        resumed = size_of(part) > 0
        while not path.is_file():
            had = size_of(part)
            print('downloading %s from byte %d' % (path.name, had), file=sys.stderr, flush=True)
            if not downloaded(url, part, had, fetch['timeout']):
                now = size_of(part)
                if now == had:
                    die('%s stops at %d bytes: run fetch again' % (path.name, now))
                continue
            found = digest_of(part)
            if found != digest:
                part.unlink()
                if resumed:
                    resumed = False
                    continue
                die('%s is not what the maker publishes: its sha256 is %s' % (path.name, found))
            part.replace(path)
    return path


def size_of(path):
    return path.stat().st_size if path.is_file() else 0


def mirrors_of(zig, fetch, file):
    kept = archives(fetch) / MIRRORS
    if not kept.is_file() or time.time() - kept.stat().st_mtime > fetch['mirrors_age']:
        kept.parent.mkdir(parents=True, exist_ok=True)
        part = kept.with_name('%s.%d.part' % (kept.name, os.getpid()))
        try:
            if mirror_gives(zig['mirrors'], part, 0, fetch) and mirror_lines(part):
                part.replace(kept)
            part.unlink(missing_ok=True)
        except OSError as error:
            print('the list of the mirrors stays as it is: %s' % error, file=sys.stderr, flush=True)
    lines = mirror_lines(kept)
    return ['%s/%s?source=%s' % (line, file, zig['source']) for line in random.sample(lines, len(lines))]


def mirror_lines(path):
    try:
        lines = path.read_text(encoding='utf-8', errors='replace').split()
    except OSError:
        return []
    return [line for line in lines if line.startswith('https://') and line.isascii()]


def mirrored(url, path, digest, fetch):
    part = path.with_name(path.name + '.part')
    had = size_of(part)
    print('downloading %s from byte %d' % (url, had), file=sys.stderr, flush=True)
    if not mirror_gives(url, part, had, fetch):
        print('the mirror does not give %s' % path.name, file=sys.stderr, flush=True)
        return False
    if digest_of(part) == digest:
        part.replace(path)
        return True
    part.unlink()
    print('the mirror gives %s with a different sha256' % path.name, file=sys.stderr, flush=True)
    return had > 0 and mirrored(url, path, digest, fetch)


def mirror_gives(url, part, had, fetch):
    try:
        return downloaded(url, part, had, fetch['mirror_timeout'], fetch['mirror_rate'], fetch['mirror_size'])
    except (urllib.error.HTTPError, ValueError):
        return False


def digest_of(path):
    with open(path, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def downloaded(url, part, had, timeout, rate=0, most=0):
    asked = urllib.request.Request(url, headers={'Range': 'bytes=%d-' % had} if had else {})
    try:
        with urllib.request.urlopen(asked, timeout=timeout) as got, open(part,
                                                                         'ab' if got.getcode() == 206 else 'wb') as f:
            return copied(got, f, timeout, rate, most)
    except urllib.error.HTTPError as error:
        if error.code != 416 or not had:
            raise
        return True
    except (OSError, http.client.HTTPException):
        return False


def copied(got, out, grace, rate, most):
    start, size = time.monotonic(), 0
    while block := got.read1(1 << 16):
        out.write(block)
        size, spent = size + len(block), time.monotonic() - start
        if getattr(got, 'length', None) == 0:
            return True
        if (most and size > most) or (spent > grace and size < rate * spent):
            return False
    return not getattr(got, 'length', 0)


def held(lock):
    if os.name != 'nt':
        import fcntl
        return fcntl.flock(lock, fcntl.LOCK_EX)
    import msvcrt
    lock.seek(0)
    while True:
        try:
            return msvcrt.locking(lock.fileno(), msvcrt.LK_LOCK, 1)
        except OSError:
            pass


def unpacked(path, folder):
    if path.suffix != '.zip':
        return shutil.unpack_archive(path, folder)
    with zipfile.ZipFile(path) as zipped:
        for member in zipped.infolist():
            made = Path(zipped.extract(member, folder))
            if member.external_attr >> 16 & 0o111:
                made.chmod(made.stat().st_mode | member.external_attr >> 16 & 0o111)


def fetch_zig(config, home):
    zig = config['zig']
    archive = zig['archives'].get(home) or die('zig is fetched on a machine that runs a target')
    url = zig['url'].format(version=zig['version'], host=archive['host'], format=archive['format'])
    fetched(url, archive['sha256'], shared.HERE / zig['folder'], config['fetch'],
            lambda: mirrors_of(zig, config['fetch'], url.rsplit('/', 1)[1]))
    return zig_found(zig) or die('the archive holds no zig %s' % zig['version'])


def hunks(part):
    lines = part.split('\n')
    for at, line in enumerate(lines):
        m = re.match(r'@@ -(\d+)(?:,(\d+))? \+\d+(?:,(\d+))? @@', line)
        old, new = [], []
        for body in lines[at + 1:] if m else []:
            if len(old) == int(m.group(2) or 1) and len(new) == int(m.group(3) or 1):
                break
            if not body.startswith('\\'):
                old += [body[1:]] if body[:1] in ('', ' ', '-') else []
                new += [body[1:]] if body[:1] in ('', ' ', '+') else []
        if m:
            yield int(m.group(1)) - 1, old, new


def patched(tree, patch):
    for part in re.split(r'(?m)^diff --git ', patch.read_text(encoding='utf-8').replace('\r\n', '\n'))[1:]:
        name = re.search(r'(?m)^\+\+\+ b/(.+)$', part).group(1)
        lines, shift = (tree / name).read_bytes().decode('utf-8').split('\n'), 0
        for at, old, new in hunks(part):
            if lines[at + shift:at + shift + len(old)] != old:
                die('%s does not apply to %s' % (patch.as_posix(), name))
            lines[at + shift:at + shift + len(old)] = new
            shift += len(new) - len(old)
        (tree / name).write_bytes('\n'.join(lines).encode('utf-8'))


def sources(config, values, fetching):
    for source in config.get('source', []):
        shared.known(source, 'source', 'a source')
        into, patches = located(source['into'], values), [located(p, values) for p in source.get('patches', [])]
        tree, stamp = into / expand(source.get('top', ''), values), expand(source['sha256'], values)
        values[source['name']] = tree.as_posix()
        stamp = ' '.join([stamp] + [shared.sha256(patch.read_bytes()) for patch in patches]
                         + [expand(source.get('top', ''), values)] * bool(patches and '{' in source.get('top', '')))
        if (into / 'fetched.txt').is_file() and (into / 'fetched.txt').read_text(encoding='utf-8') == stamp:
            continue
        if not fetching:
            die('%s is not fetched as project.toml states: run fetch' % source['name'])
        url = expand(source['url'], values)
        fetched(url if '://' in url else located(url, values).as_uri(), stamp.split(' ')[0], into, config['fetch'])
        if 'top' in source and not tree.is_dir():
            die('%s: the archive has no folder %s' % (source['name'], expand(source['top'], values)))
        for patch in patches:
            patched(tree, patch)
        (into / 'fetched.txt').write_text(stamp, encoding='utf-8')


def main():
    args = shared.arguments(toolchain='--toolchain')
    config = shared.config(args.root, args.toolchain)
    home = shared.this_target(config['targets']) or die('fetch runs on a machine of a target')
    zig = zig_found(config['zig']) or fetch_zig(config, home)
    print(zig)
    target = args.target or home
    if target not in config['targets']:
        die('no target %s; the targets: %s' % (target, ' '.join(config['targets'])))
    values = shared.variables(config, args, target, zig)
    sources(config, values, True)
    take.take(config, values)


if __name__ == '__main__':
    main()
