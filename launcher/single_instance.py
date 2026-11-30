"""Ensure only one PocketBot launcher process owns the shared AppData files."""
from __future__ import annotations

import sys
from typing import Any

MUTEX_NAME = 'Local\\EraserUltraLauncher_SingleInstance'
WINDOW_TITLE_PREFIX = 'PocketBot'
_mutex_handle: Any = None


def allow_multiple_requested(argv: list[str] | None = None) -> bool:
    args = argv if argv is not None else sys.argv[1:]
    return '--allow-multiple' in args


def _focus_existing_windows() -> bool:
    """Raise any visible launcher window. Returns True if at least one was found."""
    if sys.platform != 'win32':
        return False
    import ctypes
    from ctypes import wintypes

    user32 = ctypes.windll.user32
    found = ctypes.c_int(0)

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def enum_proc(hwnd, _lparam):
        if not user32.IsWindowVisible(hwnd):
            return True
        length = user32.GetWindowTextLengthW(hwnd)
        if length <= 0:
            return True
        buf = ctypes.create_unicode_buffer(length + 1)
        user32.GetWindowTextW(hwnd, buf, length + 1)
        if not buf.value.startswith(WINDOW_TITLE_PREFIX):
            return True
        # SW_RESTORE = 9 — un-minimize then foreground.
        user32.ShowWindow(hwnd, 9)
        user32.SetForegroundWindow(hwnd)
        found.value = 1
        return True

    user32.EnumWindows(enum_proc, 0)
    return bool(found.value)


def acquire_or_focus_existing(*, allow_multiple: bool = False) -> bool:
    """Return True if this process should continue and create the UI.

    On Windows, a named mutex prevents a second instance. When another copy is
    already running, focus its window and return False. Pass allow_multiple=True
    (or --allow-multiple) to skip the lock for debugging.
    """
    global _mutex_handle
    if allow_multiple or allow_multiple_requested():
        return True
    if sys.platform != 'win32':
        # Best-effort: non-Windows can still run; multi-instance risk is lower
        # outside the primary Windows AppData workflow.
        return True

    import ctypes
    from ctypes import wintypes

    kernel32 = ctypes.windll.kernel32
    kernel32.CreateMutexW.argtypes = [
        wintypes.LPVOID, wintypes.BOOL, wintypes.LPCWSTR]
    kernel32.CreateMutexW.restype = wintypes.HANDLE
    kernel32.GetLastError.restype = wintypes.DWORD

    handle = kernel32.CreateMutexW(None, False, MUTEX_NAME)
    if not handle:
        # If the mutex API fails, prefer starting over blocking the user.
        return True
    _mutex_handle = handle
    ERROR_ALREADY_EXISTS = 183
    if kernel32.GetLastError() == ERROR_ALREADY_EXISTS:
        _focus_existing_windows()
        return False
    return True
