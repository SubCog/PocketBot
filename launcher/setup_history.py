"""Launch snapshots and named setup presets for the Arena launcher."""
from __future__ import annotations

import copy
import hashlib
import json

HISTORY_LIMIT = 50


def plain(value):
    """JSON-safe copy. Tuples become lists so the library file can be saved."""
    if isinstance(value, dict):
        return {str(key): plain(item) for key, item in value.items()}
    if isinstance(value, (list, tuple)):
        return [plain(item) for item in value]
    if isinstance(value, bool) or value is None or isinstance(value, (int, float, str)):
        return value
    return str(value)


def fingerprint(snapshot: dict) -> str:
    payload = json.dumps(plain(snapshot), sort_keys=True, separators=(',', ':'))
    return hashlib.sha256(payload.encode('utf-8')).hexdigest()


def _with_snapshot(entries) -> list[dict]:
    if not isinstance(entries, list):
        return []
    return [item for item in entries if isinstance(item, dict) and isinstance(item.get('snapshot'), dict)]


def record_launch(entries, snapshot: dict, when: str) -> list[dict]:
    """Keep one row per setup. A repeat moves that row to the front and counts it.

    Consecutive repeats therefore stay one row. An older setup launched again
    does not create a second copy. The list holds the newest 50 unique setups.
    """
    snap = plain(snapshot)
    fp = fingerprint(snap)
    match = None
    rest = []
    for entry in _with_snapshot(entries):
        if entry.get('fingerprint') == fp:
            if match is None:
                match = entry
            continue
        rest.append(entry)
    if match is None:
        current = {
            'fingerprint': fp,
            'snapshot': snap,
            'started': when,
            'last_used': when,
            'launches': 1,
        }
    else:
        current = dict(match)
        current['snapshot'] = snap
        current['fingerprint'] = fp
        current['last_used'] = when
        current['launches'] = int(match.get('launches') or 0) + 1
        if not current.get('started'):
            current['started'] = when
    return [current, *rest][:HISTORY_LIMIT]


def save_preset(presets, name: str, snapshot: dict, when: str) -> list[dict]:
    label = str(name or '').strip()
    if not label:
        raise ValueError('Preset name is empty')
    snap = plain(snapshot)
    kept = []
    if isinstance(presets, list):
        for item in presets:
            if isinstance(item, dict) and str(item.get('name', '')).casefold() != label.casefold():
                kept.append(item)
    entry = {
        'name': label,
        'saved': when,
        'fingerprint': fingerprint(snap),
        'snapshot': snap,
    }
    return [entry, *kept]


def delete_preset(presets, name: str) -> list[dict]:
    label = str(name or '').strip().casefold()
    if not isinstance(presets, list):
        return []
    return [
        item for item in presets
        if isinstance(item, dict) and str(item.get('name', '')).strip().casefold() != label
    ]


def describe_snapshot(snapshot: dict) -> tuple[str, str, str]:
    settings = snapshot.get('settings') if isinstance(snapshot, dict) else {}
    if not isinstance(settings, dict):
        settings = {}
    queue = snapshot.get('queue') if isinstance(snapshot, dict) else []
    if not isinstance(queue, list):
        queue = []
    bots = snapshot.get('bots') if isinstance(snapshot, dict) else {}
    if not isinstance(bots, dict):
        bots = {}
    game = str(settings.get('game_type') or 'Automatic')
    names = [str(item) for item in queue if str(item).strip()]
    if not names:
        maps = 'No maps'
    elif len(names) == 1:
        maps = names[0]
    else:
        maps = f'{names[0]} +{len(names) - 1}'
    scope = str(bots.get('match_scope') or '')
    if scope == 'Select by model':
        count = len(bots.get('match_skins') or [])
        bot_label = f'{count} skin{"s" if count != 1 else ""}'
    else:
        roster = bots.get('match_bots') or []
        enabled = sum(1 for bot in roster if isinstance(bot, dict) and bot.get('enabled', True))
        bot_label = f'{enabled} bot{"s" if enabled != 1 else ""}'
    return game, maps, bot_label
