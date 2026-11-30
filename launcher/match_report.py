"""PocketBot match brief / result file helpers for Challenge Campaign."""
from __future__ import annotations

import json
import re
import time
from pathlib import Path
from typing import Any

RESULT_NAME = 'pb_match_result.json'
BRIEF_NAME = 'pb_challenge.json'
SCHEMA = 1


def result_path(mod_dir) -> Path:
    return Path(mod_dir) / RESULT_NAME


def brief_path(mod_dir) -> Path:
    return Path(mod_dir) / BRIEF_NAME


def make_challenge_id(index, title) -> str:
    """Stable-ish id: tile index + title slug + unix ms."""
    slug = re.sub(r'[^a-z0-9]+', '-', str(title or '').casefold()).strip('-') or 'challenge'
    return f'{int(index)}-{slug}-{int(time.time() * 1000)}'


def build_brief(*, challenge_id, kind, map, fraglimit, timelimit, bot_num, objectives) -> dict:
    return {
        'schema': SCHEMA,
        'challenge_id': str(challenge_id),
        'kind': str(kind or 'deathmatch'),
        'map': str(map or ''),
        'fraglimit': int(fraglimit or 0),
        'timelimit': int(timelimit or 0),
        'bot_num': int(bot_num or 0),
        'objectives': list(objectives or []),
    }


def write_brief(mod_dir, brief) -> Path:
    """Atomic write of pb_challenge.json into the mod folder."""
    path = brief_path(mod_dir)
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + '.tmp')
    payload = dict(brief) if isinstance(brief, dict) else {}
    payload.setdefault('schema', SCHEMA)
    tmp.write_text(json.dumps(payload, indent=2), encoding='utf-8')
    tmp.replace(path)
    return path


def clear_result(mod_dir) -> None:
    """Delete stale pb_match_result.json if present."""
    path = result_path(mod_dir)
    try:
        path.unlink()
    except FileNotFoundError:
        pass
    except OSError:
        pass


def read_result(mod_dir) -> dict | None:
    """Load result JSON; return None for missing / incomplete / invalid files."""
    path = result_path(mod_dir)
    try:
        text = path.read_text(encoding='utf-8')
    except OSError:
        return None
    if not text or not text.strip():
        return None
    try:
        data = json.loads(text)
    except ValueError:
        return None
    if not isinstance(data, dict):
        return None
    if 'challenge_id' not in data:
        return None
    return data


def result_matches(brief_or_id, result) -> bool:
    """True when result.challenge_id matches a brief dict or id string."""
    if not isinstance(result, dict):
        return False
    if isinstance(brief_or_id, dict):
        expected = brief_or_id.get('challenge_id')
    else:
        expected = brief_or_id
    if expected is None or expected == '':
        return False
    return str(result.get('challenge_id', '')) == str(expected)


def _objective_required(obj: dict) -> bool:
    if 'required' not in obj:
        return True
    return bool(obj.get('required'))


def grade_objectives(result, brief=None) -> str | None:
    """Grade required objectives from a result file.

    Returns 'Win' if every required objective is pass, 'Loss' if any required
    is fail, or None when the file is missing, the id mismatches a provided
    brief, or required objectives are only unknown/missing (caller falls back).
    Unknown top-level keys are ignored.
    """
    if not isinstance(result, dict):
        return None
    if brief is not None and not result_matches(brief, result):
        return None

    objectives = result.get('objectives')
    if not isinstance(objectives, list):
        objectives = []

    saw_pass = False
    saw_fail = False
    saw_unknown = False
    saw_required = False

    for obj in objectives:
        if not isinstance(obj, dict):
            continue
        if not _objective_required(obj):
            continue
        saw_required = True
        status = str(obj.get('status', '')).casefold()
        if status == 'pass':
            saw_pass = True
        elif status == 'fail':
            saw_fail = True
        else:
            # unknown / missing / anything else — never false-fail alone
            saw_unknown = True

    if not saw_required:
        return None
    if saw_fail:
        return 'Loss'
    if saw_unknown:
        return None
    if saw_pass:
        return 'Win'
    return None


def _as_number(value) -> float | None:
    if isinstance(value, bool) or value is None:
        return None
    if isinstance(value, (int, float)):
        return float(value)
    try:
        return float(value)
    except (TypeError, ValueError):
        return None


def summarize_match_result(result) -> str:
    """Short scoreboard for the results window. Never raises on odd payloads."""
    if not isinstance(result, dict):
        return ''
    lines: list[str] = []
    reason = str(result.get('end_reason') or '').strip()
    if reason:
        lines.append(f'Ended: {reason}')
    objectives = result.get('objectives')
    if isinstance(objectives, list):
        for obj in objectives:
            if not isinstance(obj, dict):
                continue
            kind = str(obj.get('type') or obj.get('id') or 'objective')
            status = str(obj.get('status') or 'unknown')
            progress = _as_number(obj.get('progress'))
            value = _as_number(obj.get('value'))
            if kind == 'kill' and progress is not None and value is not None:
                lines.append(f'Kills: {status} ({progress:g}/{value:g})')
            elif kind == 'death_limit' and progress is not None and value is not None:
                lines.append(f'Deaths: {status} ({progress:g}, limit {value:g})')
            elif progress is not None and value is not None:
                lines.append(f'{kind}: {status} ({progress:g}/{value:g})')
            else:
                lines.append(f'{kind}: {status}')
    players = result.get('players')
    rows: list[tuple[str, float, float]] = []
    if isinstance(players, list):
        for player in players:
            if not isinstance(player, dict):
                continue
            name = str(player.get('name') or 'player').replace('\x00', '')[:64] or 'player'
            score = _as_number(player.get('score', player.get('kills', 0)))
            deaths = _as_number(player.get('deaths', 0))
            rows.append((name, 0.0 if score is None else score, 0.0 if deaths is None else deaths))
    if rows:
        rows.sort(key=lambda row: (-row[1], row[0].casefold()))
        lines.append('')
        lines.append('Scoreboard:')
        for name, score, deaths in rows[:16]:
            lines.append(f'{name}: {score:g} frags, {deaths:g} deaths')
    return '\n'.join(lines)


def objectives_for_cz_tile(frag_target, max_deaths) -> list[dict[str, Any]]:
    """Default CZ-style spike objectives: frag target + death ceiling."""
    return [
        {'id': 'kill', 'type': 'kill', 'value': int(frag_target)},
        {'id': 'death_limit', 'type': 'death_limit', 'value': int(max_deaths)},
    ]
