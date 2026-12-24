# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import contextlib
import errno
import os
import sys
import threading
import time
from pathlib import Path

if os.name == 'nt':
    import msvcrt
    import winreg
else:
    import fcntl

WAIT, SYSTEM = 0.2, r'SYSTEM\CurrentControlSet\Control\Session Manager\Environment'
BUSY = (errno.EACCES, errno.EDEADLOCK) if os.name == 'nt' else (errno.EACCES, errno.EAGAIN, errno.EWOULDBLOCK)


def folder():
    return Path(os.environ.get('MC23T_LOCKS') or machine())


def stated_temp():
    if os.name != 'nt':
        return '/tmp'
    with contextlib.suppress(OSError), winreg.OpenKey(winreg.HKEY_CURRENT_USER, 'Environment') as key:
        stated = os.path.expandvars(winreg.QueryValueEx(key, 'TEMP')[0])
        if stated:
            return stated
    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, SYSTEM) as key:
        return os.path.expandvars(winreg.QueryValueEx(key, 'TEMP')[0])


def machine():
    return Path(os.environ.get('MC23T_MACHINE') or stated_temp()) / 'mc23t-locks'


def took(handle):
    try:
        if os.name == 'nt':
            os.lseek(handle, 0, os.SEEK_SET)
            msvcrt.locking(handle, msvcrt.LK_NBLCK, 1)
        else:
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError as error:
        if error.errno in BUSY:
            return False
        raise
    return True


def gave(handle):
    if os.name == 'nt':
        os.lseek(handle, 0, os.SEEK_SET)
        msvcrt.locking(handle, msvcrt.LK_UNLCK, 1)
    os.close(handle)


def opened(name, place=None):
    place = place or folder()
    shared_place = place in (folder(), machine())
    place.mkdir(parents=True, exist_ok=True)
    if shared_place:
        with contextlib.suppress(PermissionError):
            place.chmod(0o1777)
    path = place / (name + '.lock')
    try:
        handle = os.open(path, os.O_RDWR)
    except FileNotFoundError:
        handle = os.open(path, os.O_RDWR | os.O_CREAT, 0o666)
    if shared_place:
        with contextlib.suppress(PermissionError):
            path.chmod(0o666)
    return handle


MINE, GUARD, WAITED = {}, threading.Lock(), [0.0]


def run_lock(name):
    with GUARD:
        return MINE.setdefault(name, threading.Lock())


@contextlib.contextmanager
def uses_locked(names, group, place=None):
    taken = []
    try:
        for name in sorted(names):
            inner = run_lock(name if place is None else str(Path(place) / name))
            inner.acquire()
            taken.append((inner, None))
            handle = opened(name, place)
            try:
                if not took(handle):
                    print('%s: waits for the use %s, which another run holds' % (group, name), flush=True)
                    start = time.monotonic()
                    while not took(handle):
                        time.sleep(WAIT)
                    add_wait(time.monotonic() - start)
            except BaseException:
                os.close(handle)
                raise
            taken[-1] = (inner, handle)
        yield
    finally:
        for inner, handle in reversed(taken):
            if handle is not None:
                gave(handle)
            inner.release()


def add_wait(seconds):
    with GUARD:
        WAITED[0] += seconds


def free_one(name, count):
    for at in range(count):
        inner = run_lock('%s.%d' % (name, at))
        if not inner.acquire(blocking=False):
            continue
        handle = opened('%s.%d' % (name, at), machine())
        try:
            if took(handle):
                return inner, handle
        except BaseException:
            os.close(handle)
            inner.release()
            raise
        os.close(handle)
        inner.release()
    return None


@contextlib.contextmanager
def one_of(name, count, group):
    found, start = free_one(name, count), time.monotonic()
    if not found:
        print('%s: waits for a use %s, which other runs hold' % (group, name), flush=True)
    while not found:
        time.sleep(WAIT)
        found = free_one(name, count)
    if time.monotonic() - start > WAIT:
        add_wait(time.monotonic() - start)
    try:
        yield
    finally:
        gave(found[1])
        found[0].release()


def main():
    if len(sys.argv) < 4:
        sys.exit('usage: python locks.py <folder> <seconds> <use> ...')
    os.environ['MC23T_LOCKS'] = sys.argv[1]
    names = sys.argv[3:]
    with uses_locked(names, 'locks'):
        print('held ' + ' '.join(sorted(names)), flush=True)
        done = threading.Event()
        threading.Thread(target=lambda: (sys.stdin.readline(), done.set()), daemon=True).start()
        done.wait(float(sys.argv[2]))


if __name__ == '__main__':
    main()
