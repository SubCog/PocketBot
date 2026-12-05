"""Download Tastyspleen content packs into a Quake II install.

Archives are the files listed at https://tastyspleen.net/quake/downloads/.
Zip members are accepted only as <mod>/<folder>/... for that pack's folder
(env, maps, players, sound, or textures). The high-res file is one pak.
"""
from __future__ import annotations

import os
import re
import shutil
import threading
import zipfile
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path
from urllib.request import Request, urlopen

DOWNLOAD_ROOT = 'https://tastyspleen.net/quake/downloads/'
PARTIAL_DIR = '_pocketbot_downloads'
DISABLED_PAK_SUFFIX = '.disabled'
_MOD_NAME = re.compile(r'[A-Za-z0-9_][A-Za-z0-9_.-]{0,31}\Z')
_HD_PAK_NAME = re.compile(
    r'(hires|hi-res|high[-_]?res|q2max|hdtex|hd[-_]?textures)',
    re.IGNORECASE,
)
_STOCK_PAK_NAME = re.compile(r'^pak\d+\.pak$', re.IGNORECASE)
_ENGINE_PAK_NAME = re.compile(r'^kmq2_', re.IGNORECASE)
_HD_FOLDERS = ('baseq2', 'pocketbot')


class ContentPackError(Exception):
    """A pack could not be downloaded or installed."""


class InstallCancelled(Exception):
    """The user stopped the download or the install."""


@dataclass(frozen=True)
class ContentPack:
    key: str
    title: str
    filename: str
    size: int
    kind: str
    folder: str
    detail: str

    @property
    def url(self) -> str:
        return DOWNLOAD_ROOT + self.filename


@dataclass(frozen=True)
class HdTexturePak:
    """One high-res texture pak in baseq2 or pocketbot, enabled or parked."""

    folder: str
    filename: str
    title: str
    enabled: bool
    path: Path
    size: int

    @property
    def key(self) -> str:
        return f'{self.folder}:{self.filename.casefold()}'

    @property
    def label(self) -> str:
        where = 'PocketBot folder' if self.folder.casefold() == 'pocketbot' else 'baseq2'
        return f'{self.title} ({where})'


# Sizes are the Content-Length of these exact files. A different length is refused.
PACKS: tuple[ContentPack, ...] = (
    ContentPack(
        'env', 'Environments', 'all-env.zip', 215_815_335, 'zip', 'env',
        'About 4,400 files. Sky and environment images for baseq2, chaos, jump, xatrix, and other mods.',
    ),
    ContentPack(
        'maps', 'Maps', 'all-maps.zip', 1_721_065_482, 'zip', 'maps',
        'About 4,400 files. Most are baseq2 maps. The rest are xatrix, rails, and arena.',
    ),
    ContentPack(
        'players', 'Player models', 'all-players.zip', 810_106_543, 'zip', 'players',
        'About 500 models (506), all under baseq2/players. Same-named skins are replaced, including male and female.',
    ),
    ContentPack(
        'sound', 'Sounds', 'all-sound.zip', 764_679_281, 'zip', 'sound',
        'About 3,800 files for baseq2 and several other mods.',
    ),
    ContentPack(
        'textures', 'Textures', 'all-textures.zip', 425_705_755, 'zip', 'textures',
        'About 43,000 files for baseq2 and several other mods.',
    ),
    ContentPack(
        'hires', 'Q2Max high-res textures', 'q2max_hires_textures.pak', 38_894_799, 'pak', '',
        'One 37 MB pak. Quake II loads it from baseq2, or from the pocketbot folder if you choose that.',
    ),
)
PACK_BY_KEY = {pack.key: pack for pack in PACKS}


def install_root_key(quake_root: Path) -> str:
    """Stable library key for one Quake II folder."""
    try:
        text = str(Path(quake_root).resolve())
    except OSError:
        text = str(quake_root)
    return text.casefold()


def remember_install(history: dict, quake_root: Path, dest: str, pack_key: str, when: str) -> None:
    """Record a finished pack install. dest is 'quake' or 'pocketbot'."""
    root = history.setdefault(install_root_key(quake_root), {})
    if not isinstance(root, dict):
        root = {}
        history[install_root_key(quake_root)] = root
    bucket = root.setdefault(dest, {})
    if not isinstance(bucket, dict):
        bucket = {}
        root[dest] = bucket
    bucket[pack_key] = when


def lookup_install(history: dict, quake_root: Path, dest: str, pack_key: str) -> str:
    """ISO time of the last install, or '' when this launcher has not installed it."""
    root = history.get(install_root_key(quake_root))
    if not isinstance(root, dict):
        return ''
    bucket = root.get(dest)
    if not isinstance(bucket, dict):
        return ''
    value = bucket.get(pack_key)
    return str(value).strip() if value else ''


# A bulk Tastyspleen extract leaves far more entries than a stock Quake II folder.
_OBSERVED_MIN = {
    'env': 100,
    'maps': 200,
    'players': 40,
    'sound': 80,
    'textures': 200,
}


def _iso_from_mtime(mtime: float) -> str:
    return datetime.fromtimestamp(mtime).astimezone().isoformat(timespec='seconds')


def disabled_pak_path(folder: Path, filename: str) -> Path:
    """Where an enabled pak is renamed when the HD toggle is off."""
    return Path(folder) / (filename + DISABLED_PAK_SUFFIX)


def _pak_title(filename: str) -> str:
    for pack in PACKS:
        if pack.kind == 'pak' and pack.filename.casefold() == filename.casefold():
            return pack.title
    stem = Path(filename).stem.replace('_', ' ').replace('-', ' ').strip()
    return stem.title() or filename


def is_hd_texture_pak_name(filename: str) -> bool:
    """True for optional high-res texture paks Quake can leave unused."""
    name = Path(filename).name
    if not name.casefold().endswith('.pak'):
        return False
    if _STOCK_PAK_NAME.match(name) or _ENGINE_PAK_NAME.match(name):
        return False
    if any(pack.kind == 'pak' and pack.filename.casefold() == name.casefold() for pack in PACKS):
        return True
    return bool(_HD_PAK_NAME.search(name))


def list_hd_texture_paks(quake_root: Path) -> list[HdTexturePak]:
    """Enabled and disabled HD texture paks under baseq2 and pocketbot."""
    root = Path(quake_root)
    found: dict[str, HdTexturePak] = {}
    for folder_name in _HD_FOLDERS:
        folder = root / folder_name
        if not folder.is_dir():
            continue
        try:
            entries = list(folder.iterdir())
        except OSError:
            continue
        for entry in entries:
            if not entry.is_file():
                continue
            name = entry.name
            enabled = True
            filename = name
            if name.casefold().endswith('.pak' + DISABLED_PAK_SUFFIX):
                enabled = False
                filename = name[: -len(DISABLED_PAK_SUFFIX)]
            elif not name.casefold().endswith('.pak'):
                continue
            if not is_hd_texture_pak_name(filename):
                continue
            try:
                size = entry.stat().st_size
            except OSError:
                continue
            slot = HdTexturePak(
                folder=folder_name,
                filename=filename,
                title=_pak_title(filename),
                enabled=enabled,
                path=entry,
                size=size,
            )
            prior = found.get(slot.key)
            # An active pak wins over a leftover disabled copy of the same name.
            if prior is None or (slot.enabled and not prior.enabled):
                found[slot.key] = slot
    return sorted(found.values(), key=lambda pak: (pak.folder.casefold(), pak.filename.casefold()))


def set_hd_texture_pak_enabled(quake_root: Path, folder: str, filename: str, enabled: bool) -> HdTexturePak:
    """Rename a HD pak between name.pak and name.pak.disabled."""
    if folder not in _HD_FOLDERS:
        raise ContentPackError(f'Unknown texture folder: {folder}')
    if not is_hd_texture_pak_name(filename):
        raise ContentPackError(f'{filename} is not an HD texture pak.')
    directory = Path(quake_root) / folder
    active = directory / filename
    disabled = disabled_pak_path(directory, filename)
    try:
        if enabled:
            if active.is_file():
                current = active
            elif disabled.is_file():
                disabled.replace(active)
                current = active
            else:
                raise ContentPackError(f'{filename} is not installed in {folder}.')
        else:
            if disabled.is_file() and not active.is_file():
                current = disabled
            elif active.is_file():
                if disabled.exists():
                    disabled.unlink()
                active.replace(disabled)
                current = disabled
            else:
                raise ContentPackError(f'{filename} is not installed in {folder}.')
        size = current.stat().st_size
    except OSError as exc:
        raise ContentPackError(
            f'Could not {"enable" if enabled else "disable"} {filename} in {folder}. '
            'Quit Quake II first if the game has the pak open.'
        ) from exc
    return HdTexturePak(
        folder=folder,
        filename=filename,
        title=_pak_title(filename),
        enabled=enabled,
        path=current,
        size=size,
    )


def observed_install(quake_root: Path, dest: str, pack: ContentPack) -> str:
    """ISO time inferred from files already in the game folder, or ''.

    Used when this launcher has no saved install record. The high-res pak
    matches by name and size. The zip packs match when their folder holds
    a bulk extract, and the date is that folder's last change.
    """
    base = Path(quake_root) / ('pocketbot' if dest == 'pocketbot' else 'baseq2')
    if pack.kind == 'pak':
        for path in (base / pack.filename, disabled_pak_path(base, pack.filename)):
            try:
                info = path.stat()
            except OSError:
                continue
            if path.is_file() and info.st_size == pack.size:
                return _iso_from_mtime(info.st_mtime)
        return ''
    minimum = _OBSERVED_MIN.get(pack.key)
    anchor = base / pack.folder if pack.folder else None
    if minimum is None or anchor is None or not anchor.is_dir():
        return ''
    found = 0
    try:
        with os.scandir(anchor) as scan:
            for _entry in scan:
                found += 1
                if found >= minimum:
                    break
    except OSError:
        return ''
    if found < minimum:
        return ''
    try:
        return _iso_from_mtime(anchor.stat().st_mtime)
    except OSError:
        return ''


def format_install_time(iso: str) -> str:
    """Turn a stored timestamp into a date and time for the Downloads page."""
    try:
        when = datetime.fromisoformat(iso)
    except ValueError:
        return iso
    hour = when.strftime('%I').lstrip('0') or '12'
    return f'{when.strftime("%B")} {when.day}, {when.year} at {hour}:{when.strftime("%M %p")}'


def format_bytes(size: int) -> str:
    if size >= 1024 ** 3:
        return f'{size / 1024 ** 3:.1f} GB'
    return f'{size / 1024 ** 2:.0f} MB'


def partial_path(quake_root: Path, filename: str) -> Path:
    return Path(quake_root) / PARTIAL_DIR / (filename + '.part')


def bytes_required(expected_size: int, already_downloaded: int) -> int:
    """Free space for the rest of the download plus the installed copy."""
    remaining = max(0, int(expected_size) - max(0, int(already_downloaded)))
    return remaining + int(expected_size)


def safe_member(name: str, folder: str) -> tuple[str, Path] | None:
    """(mod folder, path under that folder) or None when the name is not safe."""
    raw = (name or '').replace('\\', '/')
    if '\x00' in raw or raw.startswith('/') or (len(raw) >= 2 and raw[1] == ':'):
        return None
    parts = [part for part in raw.split('/') if part not in ('', '.')]
    if len(parts) < 3 or any(part == '..' for part in parts):
        return None
    mod, kind, *rest = parts
    if not _MOD_NAME.fullmatch(mod) or kind.casefold() != folder.casefold() or not rest:
        return None
    return mod, Path(kind, *rest)


def placed_path(quake_root: Path, mod: str, relative: Path, pocketbot_only: bool) -> Path | None:
    """Where one archive member is written. Other mods are skipped for a pocketbot install."""
    if pocketbot_only:
        if mod.casefold() != 'baseq2':
            return None
        return Path(quake_root) / 'pocketbot' / relative
    return Path(quake_root) / mod / relative


def _status(response) -> int:
    status = getattr(response, 'status', None)
    if status is None and hasattr(response, 'getcode'):
        status = response.getcode()
    return int(status or 0)


def download_file(
    url: str,
    dest: Path,
    *,
    expected_size: int,
    cancel: threading.Event,
    progress,
    opener=None,
) -> None:
    """Download url to dest. An existing partial file resumes with a range request."""
    dest = Path(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    have = dest.stat().st_size if dest.is_file() else 0
    if have > expected_size:
        dest.unlink()
        have = 0
    if have == expected_size:
        progress(have, expected_size)
        return
    headers = {'User-Agent': 'PocketBotLauncher/0.7 (tastyspleen downloads)'}
    if have:
        headers['Range'] = f'bytes={have}-'
    request = Request(url, headers=headers)
    open_url = opener or urlopen
    with open_url(request, timeout=60) as response:
        status = _status(response)
        if have and status != 206:
            have = 0
        if not have and status not in (200, 206):
            raise ContentPackError(f'Tastyspleen returned HTTP {status}.')
        if not have and dest.exists():
            dest.unlink()
        written = have
        progress(written, expected_size)
        with dest.open('ab' if have else 'wb') as out:
            while True:
                if cancel.is_set():
                    raise InstallCancelled()
                chunk = response.read(256 * 1024)
                if not chunk:
                    break
                out.write(chunk)
                written += len(chunk)
                progress(written, expected_size)
    final = dest.stat().st_size if dest.is_file() else 0
    if final != expected_size:
        raise ContentPackError(
            f'The download is {final} bytes. PocketBot expected {expected_size} and did not install it.'
        )


def _is_symlink(info: zipfile.ZipInfo) -> bool:
    return (info.external_attr >> 16) & 0o170000 == 0o120000


def extract_zip(
    zip_path: Path,
    quake_root: Path,
    *,
    folder: str,
    pocketbot_only: bool,
    cancel: threading.Event,
    progress,
) -> int:
    """Install safe members. A pocketbot install keeps only the baseq2 tree."""
    quake_root = Path(quake_root).resolve()
    installed = 0
    try:
        archive = zipfile.ZipFile(zip_path)
    except zipfile.BadZipFile as exc:
        raise ContentPackError('The download is not a zip archive.') from exc
    with archive:
        members = archive.infolist()
        total = len(members) or 1
        for index, info in enumerate(members, start=1):
            if cancel.is_set():
                raise InstallCancelled()
            parsed = None if info.is_dir() or _is_symlink(info) else safe_member(info.filename, folder)
            target = None
            if parsed is not None:
                mod, relative = parsed
                candidate = placed_path(quake_root, mod, relative, pocketbot_only)
                if candidate is not None:
                    anchor_name = 'pocketbot' if pocketbot_only else mod
                    anchor = (quake_root / anchor_name).resolve()
                    target = candidate.resolve()
                    if anchor != target and anchor not in target.parents:
                        target = None
            if target is not None:
                target.parent.mkdir(parents=True, exist_ok=True)
                with archive.open(info, 'r') as src, target.open('wb') as out:
                    shutil.copyfileobj(src, out, length=256 * 1024)
                installed += 1
            if index == total or index % 40 == 0:
                progress(index, total)
    if installed == 0:
        raise ContentPackError(f'The archive has no {folder} files to install.')
    return installed


def install_pak(pak_path: Path, quake_root: Path, *, pocketbot_only: bool) -> Path:
    """Move a verified pak into baseq2 or pocketbot."""
    pak_path = Path(pak_path)
    with pak_path.open('rb') as handle:
        magic = handle.read(4)
    if magic != b'PACK':
        raise ContentPackError('The download is not a Quake II pak file.')
    folder = Path(quake_root) / ('pocketbot' if pocketbot_only else 'baseq2')
    folder.mkdir(parents=True, exist_ok=True)
    dest = folder / 'q2max_hires_textures.pak'
    os.replace(pak_path, dest)
    return dest
