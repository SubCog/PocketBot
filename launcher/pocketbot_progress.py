"""Durable PocketBot campaign progress (AppData), separate from mod-folder mailbox."""
from __future__ import annotations

import json
import re
from copy import deepcopy
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

PROGRESS_NAME = 'pocketbot_campaign_progress.json'
SCHEMA = 1

_UNIT_NUM_RE = re.compile(r'Unit\s+(\d+)', re.I)

# best.* keys where lower is better / higher is better
_BEST_MIN_KEYS = ('duration_sec', 'deaths')
_BEST_MAX_KEYS = ('secrets_found', 'secrets_total', 'monster_kills', 'monsters_total', 'helpers_rescued')


def progress_path(app_data_dir) -> Path:
    """Path next to library.json / challenge_campaign.json."""
    return Path(app_data_dir) / PROGRESS_NAME


def empty_progress() -> dict:
    return {'schema': SCHEMA, 'mods': {}}


def load_progress(app_data_dir) -> dict:
    path = progress_path(app_data_dir)
    try:
        raw = json.loads(path.read_text(encoding='utf-8'))
    except (OSError, ValueError):
        return empty_progress()
    if not isinstance(raw, dict):
        return empty_progress()
    out = empty_progress()
    out['schema'] = int(raw.get('schema') or SCHEMA)
    mods = raw.get('mods')
    if isinstance(mods, dict):
        out['mods'] = mods
    return out


def save_progress(app_data_dir, progress) -> Path:
    path = progress_path(app_data_dir)
    path.parent.mkdir(parents=True, exist_ok=True)
    payload = dict(progress) if isinstance(progress, dict) else empty_progress()
    payload.setdefault('schema', SCHEMA)
    payload.setdefault('mods', {})
    tmp = path.with_suffix(path.suffix + '.tmp')
    tmp.write_text(json.dumps(payload, indent=2), encoding='utf-8')
    tmp.replace(path)
    return path


def unit_key_for_map(loadouts_doc, mapname) -> tuple[str, str]:
    """Return (unit_id, unit_title) for mapname from a LoadoutDocument."""
    key = str(mapname or '').casefold()
    units = getattr(loadouts_doc, 'units', None) or []
    for i, unit in enumerate(units):
        maps = getattr(unit, 'maps', None) or []
        for m in maps:
            if str(m).casefold() == key:
                title = str(getattr(unit, 'title', '') or '').strip() or f'Unit {i + 1}'
                match = _UNIT_NUM_RE.search(title)
                unit_id = match.group(1) if match else str(i + 1)
                return unit_id, title
    return '1', 'Unit 1'


def map_record(progress, mod, unit_id, mapname) -> dict | None:
    """Return the map progress dict, or None if missing."""
    if not isinstance(progress, dict):
        return None
    mods = progress.get('mods')
    if not isinstance(mods, dict):
        return None
    mod_rec = mods.get(str(mod or ''))
    if not isinstance(mod_rec, dict):
        return None
    units = mod_rec.get('units')
    if not isinstance(units, dict):
        return None
    unit = units.get(str(unit_id or ''))
    if not isinstance(unit, dict):
        return None
    maps = unit.get('maps')
    if not isinstance(maps, dict):
        return None
    rec = maps.get(str(mapname or '').casefold())
    if rec is None:
        # also try original casing key
        rec = maps.get(str(mapname or ''))
    return rec if isinstance(rec, dict) else None


def _now_iso() -> str:
    return datetime.now(timezone.utc).astimezone().isoformat(timespec='seconds')


def is_successful_map_clear(result) -> bool:
    if not isinstance(result, dict):
        return False
    objectives = result.get('objectives')
    if isinstance(objectives, list):
        saw_map_clear = False
        for obj in objectives:
            if not isinstance(obj, dict):
                continue
            if str(obj.get('type', '')).casefold() != 'map_clear':
                continue
            saw_map_clear = True
            status = str(obj.get('status', '')).casefold()
            if status == 'pass':
                return True
            if status == 'fail':
                return False
        if saw_map_clear:
            return False
    return str(result.get('end_reason', '')).casefold() == 'map_clear'


def _num(value, cast=float):
    try:
        return cast(value)
    except (TypeError, ValueError):
        return None


def _player_deaths(result) -> int | None:
    players = result.get('players')
    if not isinstance(players, list):
        return None
    for p in players:
        if not isinstance(p, dict):
            continue
        if p.get('bot'):
            continue
        if 'deaths' in p:
            return _num(p.get('deaths'), int)
    for p in players:
        if isinstance(p, dict) and 'deaths' in p:
            return _num(p.get('deaths'), int)
    return None


def _extract_best_snapshot(result) -> dict[str, Any]:
    extras = result.get('extras') if isinstance(result.get('extras'), dict) else {}
    best: dict[str, Any] = {}

    dur = _num(result.get('duration_sec'), float)
    if dur is None:
        dur = _num(extras.get('duration_sec'), float)
    if dur is not None:
        best['duration_sec'] = dur

    deaths = None
    for death_key in ('human_deaths', 'deaths'):
        if death_key in extras:
            deaths = _num(extras.get(death_key), int)
            if deaths is not None:
                break
    if deaths is None and 'deaths' in result:
        deaths = _num(result.get('deaths'), int)
    if deaths is None:
        deaths = _player_deaths(result)
    if deaths is not None:
        best['deaths'] = deaths

    # Canonical progress keys ← DLL extras aliases (pb_match_report.c).
    stat_aliases = (
        ('secrets_found', ('secrets_found',)),
        ('secrets_total', ('secrets_total',)),
        ('monster_kills', ('monster_kills', 'monsters_killed')),
        ('monsters_total', ('monsters_total',)),
        ('helpers_rescued', ('helpers_rescued', 'helpers_rescued_alive')),
    )
    for dest, sources in stat_aliases:
        val = None
        for src in sources:
            if src in extras:
                val = _num(extras.get(src), int)
            if val is None and src in result:
                val = _num(result.get(src), int)
            if val is not None:
                break
        if val is not None:
            best[dest] = val
    return best


def _merge_best(existing: dict, incoming: dict) -> dict:
    out = dict(existing) if isinstance(existing, dict) else {}
    for key in _BEST_MIN_KEYS:
        if key not in incoming:
            continue
        new_v = incoming[key]
        if key not in out:
            out[key] = new_v
        else:
            try:
                out[key] = min(out[key], new_v)
            except TypeError:
                out[key] = new_v
    for key in _BEST_MAX_KEYS:
        if key not in incoming:
            continue
        new_v = incoming[key]
        if key not in out:
            out[key] = new_v
        else:
            try:
                out[key] = max(out[key], new_v)
            except TypeError:
                out[key] = new_v
    # Preserve any other best keys from either side (tolerant).
    for key, val in incoming.items():
        if key in _BEST_MIN_KEYS or key in _BEST_MAX_KEYS:
            continue
        out[key] = val
    return out


def _continue_from_result(result) -> Any | None:
    extras = result.get('extras') if isinstance(result.get('extras'), dict) else {}
    if 'continue' in extras:
        return deepcopy(extras.get('continue'))
    if 'continue' in result:
        return deepcopy(result.get('continue'))
    return None


def merge_map_clear(progress, *, mod, unit_id, unit_title, mapname, result) -> dict:
    """Merge a successful map_clear result into durable progress. Tolerant of missing keys."""
    base = deepcopy(progress) if isinstance(progress, dict) else empty_progress()
    base.setdefault('schema', SCHEMA)
    base.setdefault('mods', {})
    if not isinstance(result, dict) or not is_successful_map_clear(result):
        return base

    mod_key = str(mod or 'PocketBot') or 'PocketBot'
    uid = str(unit_id or '1')
    map_key = str(mapname or result.get('map') or '').casefold()
    if not map_key:
        return base

    mods = base['mods']
    if not isinstance(mods, dict):
        mods = {}
        base['mods'] = mods
    mod_rec = mods.get(mod_key)
    if not isinstance(mod_rec, dict):
        mod_rec = {'units': {}}
        mods[mod_key] = mod_rec
    units = mod_rec.get('units')
    if not isinstance(units, dict):
        units = {}
        mod_rec['units'] = units
    unit = units.get(uid)
    if not isinstance(unit, dict):
        unit = {'title': str(unit_title or f'Unit {uid}'), 'maps': {}}
        units[uid] = unit
    if unit_title:
        unit['title'] = str(unit_title)
    maps = unit.get('maps')
    if not isinstance(maps, dict):
        maps = {}
        unit['maps'] = maps

    rec = maps.get(map_key)
    if not isinstance(rec, dict):
        rec = {
            'cleared': False,
            'plays': 0,
            'clears': 0,
            'best': {},
            'continue': {},
            'achievements': {},
        }
        maps[map_key] = rec

    rec['cleared'] = True
    rec['plays'] = int(rec.get('plays') or 0) + 1
    rec['clears'] = int(rec.get('clears') or 0) + 1
    rec['last_clear'] = _now_iso()
    snapshot = _extract_best_snapshot(result)
    rec['best'] = _merge_best(rec.get('best') if isinstance(rec.get('best'), dict) else {}, snapshot)

    cont = _continue_from_result(result)
    if cont is not None:
        rec['continue'] = cont

    return base


def format_best_stats(rec) -> str:
    """Short readable stats suffix for the campaign tree, e.g. '  1:42  †0  S1/2'."""
    if not isinstance(rec, dict):
        return ''
    best = rec.get('best')
    if not isinstance(best, dict) or not best:
        return ''
    parts: list[str] = []
    if 'duration_sec' in best:
        dur = _num(best.get('duration_sec'), float)
        if dur is not None:
            secs = max(0, int(round(dur)))
            parts.append(f'{secs // 60}:{secs % 60:02d}')
    if 'deaths' in best:
        deaths = _num(best.get('deaths'), int)
        if deaths is not None:
            parts.append(f'†{deaths}')
    sf = _num(best.get('secrets_found'), int) if 'secrets_found' in best else None
    st = _num(best.get('secrets_total'), int) if 'secrets_total' in best else None
    if sf is not None and st is not None:
        parts.append(f'S{sf}/{st}')
    elif sf is not None:
        parts.append(f'S{sf}')
    if not parts:
        return ''
    return '  ' + '  '.join(parts)


def unit_cleared_counts(progress, mod, unit_id, map_names) -> tuple[int, int]:
    """Return (cleared, total) for maps listed under a unit."""
    names = list(map_names or [])
    total = len(names)
    cleared = 0
    for name in names:
        rec = map_record(progress, mod, unit_id, name)
        if rec and rec.get('cleared'):
            cleared += 1
    return cleared, total
