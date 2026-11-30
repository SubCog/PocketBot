"""Detect campaign maps that contain PocketBot-rescuable prisoners."""
from __future__ import annotations

from pathlib import Path
import struct
import zipfile

from core import bsp_has_rescues, _map_from_filename


def _check_bsp_file(path: Path) -> bool:
    try:
        if path.stat().st_size > 100_000_000:
            return False
        return bsp_has_rescues(path.read_bytes())
    except OSError:
        return False


def _pak_entity_has_rescues(f, item_at: int, item_len: int) -> bool:
    """Read only the BSP entity lump from a PAK entry (entities may sit past 2MB)."""
    if item_len < 160:
        return False
    f.seek(item_at)
    hdr = f.read(160)
    if len(hdr) < 160 or hdr[:4] != b'IBSP':
        return False
    try:
        version, = struct.unpack_from('<i', hdr, 4)
        ent_at, ent_len = struct.unpack_from('<ii', hdr, 8)
    except struct.error:
        return False
    if (version != 38 or ent_at < 160 or ent_len < 0 or ent_len > 2_000_000
            or ent_at + ent_len > item_len):
        return False
    f.seek(item_at + ent_at)
    entities = f.read(ent_len).lower()
    return b'"classname" "misc_insane"' in entities or b'"classname" "misc_actor"' in entities


def _pak_rescue_maps(path: Path, wanted: set[str]) -> set[str]:
    found: set[str] = set()
    if not wanted:
        return found
    try:
        with open(path, 'rb') as f:
            hdr = f.read(12)
            if len(hdr) != 12:
                return found
            magic, offset, size = struct.unpack('<4sii', hdr)
            total = path.stat().st_size
            if magic != b'PACK' or offset < 12 or size < 0 or size % 64 or offset + size > total:
                return found
            f.seek(offset)
            entries = []
            for _ in range(size // 64):
                raw = f.read(64)
                if len(raw) != 64:
                    break
                name = _map_from_filename(raw[:56].split(b'\0', 1)[0].decode('latin1', 'replace'))
                item_at, item_len = struct.unpack_from('<ii', raw, 56)
                if name and name in wanted and item_at >= 0 and item_len >= 160 and item_at + item_len <= total:
                    entries.append((name, item_at, item_len))
            for name, item_at, item_len in entries:
                if name in found:
                    continue
                if _pak_entity_has_rescues(f, item_at, item_len):
                    found.add(name)
    except OSError:
        pass
    return found


def find_rescue_maps(game_root: Path, mod: str, map_names: list[str]) -> set[str]:
    """Return map names (casefolded keys resolved to original) that have rescues.

    Scans loose maps and PAK/PK3 under baseq2 and the PocketBot mod folder.
    """
    wanted = {n.casefold(): n for n in map_names if n}
    if not wanted or not game_root.is_dir():
        return set()
    hits: set[str] = set()
    remaining = set(wanted.keys())

    for folder_name in (mod, 'baseq2'):
        folder = game_root / folder_name
        if not folder.is_dir():
            continue
        maps_dir = folder / 'maps'
        if maps_dir.is_dir():
            for key in list(remaining):
                for candidate in maps_dir.glob(wanted[key] + '.bsp'):
                    if _check_bsp_file(candidate):
                        hits.add(wanted[key])
                        remaining.discard(key)
                    break
        for pak in folder.glob('*.pak'):
            for name in _pak_rescue_maps(pak, remaining):
                hits.add(wanted[name])
                remaining.discard(name.casefold())
        for archive in list(folder.glob('*.pk3')) + list(folder.glob('*.pkz')):
            try:
                with zipfile.ZipFile(archive) as z:
                    for entry in z.namelist():
                        map_name = _map_from_filename(entry)
                        if not map_name or map_name.casefold() not in remaining:
                            continue
                        try:
                            if bsp_has_rescues(z.read(entry)):
                                hits.add(wanted[map_name.casefold()])
                                remaining.discard(map_name.casefold())
                        except (OSError, KeyError):
                            continue
            except (OSError, zipfile.BadZipFile):
                continue
        if not remaining:
            break
    return hits
