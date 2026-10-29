"""Read-only Windows process-tree memory samples for isolated validation runs."""
import ctypes
from ctypes import wintypes


class Entry(ctypes.Structure):
    _fields_ = [('dwSize', wintypes.DWORD), ('cntUsage', wintypes.DWORD),
                ('pid', wintypes.DWORD), ('heap', ctypes.c_size_t),
                ('module', wintypes.DWORD), ('threads', wintypes.DWORD),
                ('parent', wintypes.DWORD), ('priority', wintypes.LONG),
                ('flags', wintypes.DWORD), ('executable', wintypes.WCHAR * 260)]


class Counters(ctypes.Structure):
    _fields_ = [('cb', wintypes.DWORD), ('pageFaults', wintypes.DWORD)] + [
        (key, ctypes.c_size_t) for key in ('peakWorkingSet', 'workingSet',
        'peakPagedPool', 'pagedPool', 'peakNonPagedPool', 'nonPagedPool',
        'commit', 'peakCommit', 'private')]


kernel = ctypes.WinDLL('kernel32', use_last_error=True)
psapi = ctypes.WinDLL('psapi', use_last_error=True)
kernel.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
kernel.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
kernel.Process32FirstW.argtypes = [wintypes.HANDLE, ctypes.POINTER(Entry)]
kernel.Process32NextW.argtypes = kernel.Process32FirstW.argtypes
kernel.CloseHandle.argtypes = [wintypes.HANDLE]
kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
kernel.OpenProcess.restype = wintypes.HANDLE
psapi.GetProcessMemoryInfo.argtypes = [wintypes.HANDLE, ctypes.POINTER(Counters), wintypes.DWORD]
kernel.GetProcessTimes.argtypes = [wintypes.HANDLE] + [ctypes.POINTER(wintypes.FILETIME)] * 4


def created_epoch(handle):
    values = [wintypes.FILETIME() for _ in range(4)]
    if not kernel.GetProcessTimes(handle, *(ctypes.byref(value) for value in values)):
        return None
    value = values[0]
    return ((value.dwHighDateTime << 32) | value.dwLowDateTime) / 10000 - 11644473600000


def processes():
    snapshot = kernel.CreateToolhelp32Snapshot(2, 0)
    if snapshot == ctypes.c_void_p(-1).value:
        raise ctypes.WinError(ctypes.get_last_error())
    result = {}
    try:
        entry = Entry()
        entry.dwSize = ctypes.sizeof(entry)
        valid = kernel.Process32FirstW(snapshot, ctypes.byref(entry))
        while valid:
            result[entry.pid] = (entry.parent, entry.executable)
            valid = kernel.Process32NextW(snapshot, ctypes.byref(entry))
    finally:
        kernel.CloseHandle(snapshot)
    return result


def sample(root_pid, wrapper=False):
    entries = processes()
    if wrapper:
        roots = {pid for pid, (parent, name) in entries.items()
                 if parent == root_pid and name == 'PrismPhotoStudio.exe'}
    else:
        roots = {root_pid}
    selected = set(roots)
    while True:
        children = {pid for pid, (parent, _) in entries.items() if parent in selected}
        if children <= selected:
            break
        selected.update(children)
    rows = []
    for pid in sorted(selected):
        handle = kernel.OpenProcess(0x410, False, pid)
        if not handle:
            continue
        try:
            value = Counters()
            value.cb = ctypes.sizeof(value)
            if psapi.GetProcessMemoryInfo(handle, ctypes.byref(value), value.cb):
                rows.append({'pid': pid, 'createdEpochMs': created_epoch(handle), 'parent': entries.get(pid, (None,))[0],
                             'executable': entries.get(pid, (None, ''))[1],
                             **{key: getattr(value, key) for key in
                                ('workingSet', 'peakWorkingSet', 'private', 'commit', 'peakCommit')}})
        finally:
            kernel.CloseHandle(handle)
    return {'rootPids': sorted(roots), 'processes': rows, 'workingSet': sum(row['workingSet'] for row in rows),
            'private': sum(row['private'] for row in rows),
            'commit': sum(row['commit'] for row in rows)}
