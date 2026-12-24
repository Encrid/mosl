# Copyright (C) 2026 Enkrid
#
# Under the GNU Affero General Public License, version 3 only: see license.
import collections
import ctypes
import os
import platform
import subprocess
import sys
import tempfile
from pathlib import Path

# The guard of a rule program. A cut can give a remove of a tool a wrong path, so the system must refuse it, and not the
# text that the cut changes. On Windows, the program takes the low integrity level. Each child has it too. Windows then
# refuses each change of a file that has no low label. The folder of a case keeps its label after the run, so a cut can
# still change the folder of another case or a store. It cannot change a worktree, a folder of the user or a tool.

LOW, LEVEL, INTEGRITY, ADJUST = 'S-1-16-4096', 25, 0x20, 0x88


class Label(ctypes.Structure):
    _fields_ = [('sid', ctypes.c_void_p), ('attributes', ctypes.c_uint32)]


def lowered():
    kernel, rights = ctypes.WinDLL('kernel32', use_last_error=True), ctypes.WinDLL('advapi32', use_last_error=True)
    kernel.GetCurrentProcess.restype = ctypes.c_void_p
    kernel.CloseHandle.argtypes = [ctypes.c_void_p]
    rights.OpenProcessToken.argtypes = [ctypes.c_void_p, ctypes.c_uint32, ctypes.POINTER(ctypes.c_void_p)]
    rights.ConvertStringSidToSidW.argtypes = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_void_p)]
    rights.GetLengthSid.argtypes = [ctypes.c_void_p]
    rights.SetTokenInformation.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_void_p, ctypes.c_uint32]
    token, sid = ctypes.c_void_p(), ctypes.c_void_p()
    if not (rights.OpenProcessToken(kernel.GetCurrentProcess(), ADJUST, ctypes.byref(token))
            and rights.ConvertStringSidToSidW(LOW, ctypes.byref(sid))):
        raise ctypes.WinError(ctypes.get_last_error())
    label = Label(sid, INTEGRITY)
    done = rights.SetTokenInformation(token, LEVEL, ctypes.byref(label), ctypes.sizeof(label) + rights.GetLengthSid(sid))
    error = ctypes.get_last_error()
    kernel.CloseHandle(token)
    if not done:
        raise ctypes.WinError(error)


def refused(path):
    # A guard that does not hold leaves no file, and gives False.
    try:
        with open(path, 'x', encoding='utf-8'):
            pass
    except PermissionError:
        return True
    os.unlink(path)
    return False


def low(folder):
    # A folder that holds this program is a worktree, and no cut may write there. Nor in a repository or in a whole disk.
    path = Path(folder).resolve()
    if Path(__file__).resolve().is_relative_to(path):
        sys.exit('guard.py: %s holds the program itself, so no cut runs' % folder)
    if path == Path(path.anchor) or (path / '.git').exists():
        sys.exit('guard.py: %s is a disk or a repository, so no cut runs' % folder)
    # The owner of a folder does not always have the right to change its label, so the owner takes that right first.
    # The files in the folder take the 2 changes from it. The option /T must not be here: it goes through a link, and then
    # gives the label to the files outside.
    for change in (['/grant', '*S-1-3-4:(OI)(CI)F'], ['/setintegritylevel', '(OI)(CI)L']):
        subprocess.run(['icacls', str(folder)] + change + ['/Q'], check=True, capture_output=True)


def second_names(folder):
    # A label belongs to the file and not to its name, so a hard link in the folder would open the file of another folder.
    # A file whose names are all in the folder is safe.
    found = collections.defaultdict(list)
    for at, _, names in os.walk(folder):
        for path in (os.path.join(at, name) for name in names):
            # A parallel world can rename or remove its file between the list and this line.
            try:
                state = os.lstat(path)
            except FileNotFoundError:
                continue
            if state.st_nlink > 1:
                found[state.st_dev, state.st_ino, state.st_nlink].append(path)
    linked = [paths[0] for (_, _, count), paths in found.items() if len(paths) < count]
    if linked:
        sys.exit('guard.py: %s is also the file of another folder, so no cut runs' % linked[0])


def guarded(case=None, *stores):
    # Call it 1 time, before the first cut. The program can then write only into the folder of its case and into its
    # stores, which it keeps for the next run. With no folder, it can write nowhere.
    if platform.system() != 'Windows':
        print('the guard: %s has none, so give the false inputs only to a machine of 1 job' % platform.system())
        return
    for store in map(Path, stores):
        store.mkdir(parents=True, exist_ok=True)
        second_names(store)
        if not (store / 'guard.txt').is_file():
            low(store)
            (store / 'guard.txt').write_text('A rule program with a guard can write into this folder.\n', encoding='utf-8')
    if case is not None:
        kept = Path(case).resolve() / 'tmp'
        kept.mkdir(parents=True, exist_ok=True)
        second_names(kept.parent)
        low(kept.parent)
        os.environ.update(TMP=str(kept), TEMP=str(kept), TMPDIR=str(kept))
        # The tools set the 3 names again when they load, so tempfile gets the folder itself.
        tempfile.tempdir = str(kept)
    lowered()
    here = Path(__file__).resolve().parent
    if not refused(here / ('guard-%d.txt' % os.getpid())):
        sys.exit('guard.py: Windows does not refuse a write into %s, so no cut runs' % here)
    print('the guard: Windows refuses each write outside of the folders of the cases and the stores')
