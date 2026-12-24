# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

WORKERS = 8


def main():
    program, nanos, back, runs, extra = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5:]
    argv = [program, nanos, back, '1'] + extra
    with ThreadPoolExecutor(WORKERS) as pool:
        said = pool.map(lambda _: subprocess.run(argv, stdout=subprocess.PIPE, text=True).stdout, range(runs))
        short = sum(int(one.split()[0]) for one in said)
    print('%d of %d first waits of a process took less than %s ns' % (short, runs, nanos))


if __name__ == '__main__':
    main()
