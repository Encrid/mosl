# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import _thread
import contextlib
import os
import sys
import threading
import time

START = 60


class Limit:
    def __init__(self, seconds, stop, program):
        self.end, self.stop, self.program = time.monotonic() + seconds, stop, program

    def cancel(self):
        with WATCH.gate:
            WATCH.limits = [one for one in WATCH.limits if one is not self]


class Watcher:
    def __init__(self):
        self.gate, self.limits, self.live = threading.Condition(), [], False

    def add(self, limit):
        with self.gate:
            self.limits.append(limit)
            if not self.live:
                begun = threading.Event()
                _thread.start_new_thread(self.run, (begun,))
                self.live = begun.wait(START) or self.over(
                    'the thread of the time limits did not start in %g seconds' % START)
            self.gate.notify()
        return limit

    def run(self, begun):
        begun.set()
        try:
            while True:
                limit = self.late()
                if limit:
                    limit.stop()
                    limit.cancel()
        except BaseException as error:
            self.over('the thread of the time limits stopped: %s: %s' % (type(error).__name__, error))

    def late(self):
        with self.gate:
            now = time.monotonic()
            first = min(self.limits, key=lambda one: one.end, default=None)
            if first and first.end <= now:
                return first
            self.gate.wait(first.end - now if first else None)
            return None

    def over(self, why):
        try:
            for limit in [one for one in self.limits if one.program]:
                with contextlib.suppress(BaseException):
                    limit.stop()
            os.write(2, ('%s: %s\n' % (os.path.basename(sys.argv[0]), why)).encode('ascii', 'replace'))
        finally:
            os._exit(1)


WATCH = Watcher()


def limited(seconds, stop):
    return WATCH.add(Limit(seconds, stop, True))


@contextlib.contextmanager
def starting(what):
    limit = WATCH.add(Limit(START, lambda: WATCH.over('the thread of %s did not start in %g seconds' % (what, START)),
                            False))
    try:
        yield
    finally:
        limit.cancel()
