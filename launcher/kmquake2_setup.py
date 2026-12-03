"""Find or install Knightmare's latest KMQuake2 test build.

The downloads page lists newest first. PocketBot uses the first win32/64 zip.
"""
from __future__ import annotations

import os
import re
import shutil
import stat
import threading
import zipfile
from pathlib import Path
from urllib.parse import urlparse
from urllib.request import Request, urlopen

BUILD_PAGE = 'http://kmq2.toastednet.org/download_testbuilds.htm'
FALLBACK_URL = (
    'http://kmq2.toastednet.org/downloads/test_builds/'
    'kmquake2_020_update8_nightly_2023-05-27_win32_64.zip'
)
FALLBACK_DATE = '2023-05-27'
ENGINE_NAMES = ('kmquake2_x64.exe', 'kmquake2.exe')
OBSOLETE_PK3 = ('kmquake2.pk3', 'kmquake2_extras.pk3')
_BUILD_HREF = re.compile(
    r'href="(http://kmq2\.toastednet\.org/downloads/test_builds/'
    r'kmquake2_020_update8_nightly_(\d{4}-\d{2}-\d{2})_win32_64\.zip)"',
    re.I,
)
_NAME = re.compile(r'[A-Za-z0-9_ .!+-]{1,80}\Z')


class KMQuake2Error(Exception):
    """The test build could not be found or installed."""


def find_kmquake2(folder: Path) -> Path | None:
    """Prefer the 64-bit engine when both builds are in the folder."""
    folder = Path(folder)
    for name in ENGINE_NAMES:
        candidate = folder / name
        if candidate.is_file():
            return candidate
    return None


def latest_build(html: str) -> tuple[str, str]:
    """(url, date) of the first win32/64 test build on the downloads page."""
    match = _BUILD_HREF.search(html or '')
    if not match:
        raise KMQuake2Error('The KMQuake2 downloads page has no win32/64 build.')
    return match.group(1), match.group(2)


def _host_ok(url: str) -> bool:
    return (urlparse(url).hostname or '').casefold() == 'kmq2.toastednet.org'


def fetch_latest_build(opener=None) -> tuple[str, str]:
    """Read the downloads page. Fall back to the 2023-05-27 build if it is unreachable."""
    open_url = opener or urlopen
    if not _host_ok(BUILD_PAGE):
        raise KMQuake2Error('The KMQuake2 downloads page is not on kmq2.toastednet.org.')
    try:
        request = Request(BUILD_PAGE, headers={'User-Agent': 'PocketBotLauncher/0.7 (kmquake2 setup)'})
        with open_url(request, timeout=20) as response:
            final = getattr(response, 'geturl', lambda: BUILD_PAGE)()
            if not _host_ok(final):
                raise KMQuake2Error('The downloads page left kmq2.toastednet.org.')
            html = response.read(500_000).decode('latin1', 'replace')
        return latest_build(html)
    except KMQuake2Error:
        raise
    except (OSError, ValueError):
        return FALLBACK_URL, FALLBACK_DATE


def content_length(url: str, opener=None) -> int:
    if not _host_ok(url):
        raise KMQuake2Error('Refused a KMQuake2 download hosted outside kmq2.toastednet.org.')
    open_url = opener or urlopen
    request = Request(url, method='HEAD', headers={'User-Agent': 'PocketBotLauncher/0.7 (kmquake2 setup)'})
    with open_url(request, timeout=30) as response:
        final = getattr(response, 'geturl', lambda: url)()
        if not _host_ok(final):
            raise KMQuake2Error('The download left kmq2.toastednet.org.')
        length = int(response.headers.get('Content-Length') or 0)
    if length <= 0:
        raise KMQuake2Error('KMQuake2 did not report a download size.')
    return length


def safe_member(name: str) -> Path | None:
    """Relative path inside the Quake II folder, or None when the name is unsafe."""
    raw = (name or '').replace('\\', '/')
    if '\x00' in raw or raw.startswith('/') or (len(raw) >= 2 and raw[1] == ':'):
        return None
    if raw.endswith('/'):
        return None
    parts = [part for part in raw.split('/') if part not in ('', '.')]
    if not parts or any(part == '..' or not _NAME.fullmatch(part) for part in parts):
        return None
    return Path(*parts)


def _clear_readonly(path: Path) -> None:
    try:
        os.chmod(path, stat.S_IWRITE | stat.S_IREAD)
    except OSError:
        pass


def _write_member(archive: zipfile.ZipFile, info: zipfile.ZipInfo, target: Path) -> None:
    """Write one zip member, clearing a read-only leftover before a second try."""
    def copy() -> None:
        with archive.open(info, 'r') as src, target.open('wb') as out:
            shutil.copyfileobj(src, out, length=256 * 1024)

    try:
        copy()
    except PermissionError:
        _clear_readonly(target)
        copy()


def remove_obsolete_pk3(quake_root: Path, skipped: list[str] | None = None) -> list[str]:
    """Remove the pk3 names this test build's readme says to delete.

    A read-only leftover is made writable and tried again. A file that is
    still locked is left in place and named in skipped.
    """
    removed = []
    base = Path(quake_root) / 'baseq2'
    for name in OBSOLETE_PK3:
        path = base / name
        if not path.is_file():
            continue
        try:
            path.unlink()
        except PermissionError:
            _clear_readonly(path)
            try:
                path.unlink()
            except OSError:
                if skipped is not None:
                    skipped.append(f'baseq2/{name}')
                continue
        removed.append(name)
    return removed


def extract_engine(
    zip_path: Path,
    quake_root: Path,
    *,
    cancel: threading.Event,
    progress,
    skipped: list[str] | None = None,
) -> Path:
    """Install the zip into the Quake II folder and return the engine to launch.

    One leftover that cannot be replaced, such as a locked gnu.txt, does not
    stop the rest of the install. skipped receives those relative paths.
    """
    quake_root = Path(quake_root).resolve()
    if not (quake_root / 'baseq2').is_dir():
        raise KMQuake2Error('Choose the Quake II folder that contains baseq2.')
    held = skipped if skipped is not None else []
    installed = 0
    try:
        archive = zipfile.ZipFile(zip_path)
    except zipfile.BadZipFile as exc:
        raise KMQuake2Error('The download is not a KMQuake2 zip.') from exc
    with archive:
        members = [info for info in archive.infolist() if not info.is_dir()]
        total = len(members) or 1
        for index, info in enumerate(members, start=1):
            if cancel.is_set():
                from content_packs import InstallCancelled
                raise InstallCancelled()
            relative = safe_member(info.filename)
            if relative is None or (info.external_attr >> 16) & 0o170000 == 0o120000:
                progress(index, total)
                continue
            target = (quake_root / relative).resolve()
            if quake_root != target and quake_root not in target.parents:
                progress(index, total)
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            try:
                _write_member(archive, info, target)
            except (PermissionError, IsADirectoryError):
                held.append(relative.as_posix())
                progress(index, total)
                continue
            installed += 1
            progress(index, total)
    if installed == 0:
        raise KMQuake2Error('The zip did not contain a KMQuake2 install.')
    found = find_kmquake2(quake_root)
    if found is None:
        extra = ''
        if held:
            extra = ' Could not replace ' + ', '.join(held[:5]) + '.'
        raise KMQuake2Error('The zip did not contain kmquake2.exe or kmquake2_x64.exe.' + extra)
    return found
