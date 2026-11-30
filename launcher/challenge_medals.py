"""Star ratings and best times for Challenge Campaign missions.

Each star has its own rules. Gold states them. Silver and bronze copy the next
star up until a rule is changed. Best time is kept per difficulty, beside the
stars, and does not change them.
"""
from __future__ import annotations

def star_glyphs(count, gap: str = '') -> str:
    try:
        n = int(count or 0)
    except (TypeError, ValueError):
        n = 0
    n = max(0, min(3, n))
    marks = ['★'] * n + ['☆'] * (3 - n)
    return gap.join(marks)


def format_time(seconds) -> str:
    if seconds is None:
        return '—'
    try:
        value = float(seconds)
    except (TypeError, ValueError):
        return '—'
    if value < 0:
        return '—'
    minutes = int(value // 60)
    rest = value - minutes * 60
    return f'{minutes}:{rest:04.1f}'


def star_places(challenge) -> tuple[int, int, int]:
    """Max finish for 1, 2, and 3 stars. Lower place number is better."""
    raw = challenge.get('star_place') if isinstance(challenge, dict) else None
    defaults = (3, 2, 1)
    if not isinstance(raw, (list, tuple)) or len(raw) != 3:
        return defaults
    places = []
    for value, default in zip(raw, defaults):
        try:
            number = int(value)
        except (TypeError, ValueError):
            number = default
        places.append(min(32, max(1, number)))
    one, two, three = places
    two = min(two, one)
    three = min(three, two)
    return (one, two, three)


def star_death_caps(challenge) -> tuple[int, int, int]:
    """Death ceilings for 1, 2, and 3 stars.

    Objectives: the 1-star cap is the mission's max deaths.
    PocketBot coop: 1 star is simply clearing the map, so its cap is open.
    """
    kind = str((challenge or {}).get('kind') or '')
    if kind == 'pocketbot':
        two = _nonneg(challenge.get('star2_deaths'), 3)
        three = _nonneg(challenge.get('star3_deaths'), 0)
        three = min(three, two)
        return (10**6, two, three)
    one = _nonneg(challenge.get('max_deaths'), 5)
    two = challenge.get('star2_deaths')
    three = challenge.get('star3_deaths')
    two = _nonneg(two, max(0, one // 2)) if two is not None else max(0, one // 2)
    three = _nonneg(three, 0) if three is not None else 0
    two = min(one, two)
    three = min(two, three)
    return (one, two, three)


DIFFICULTIES = (
    ('easy', 'Easy', 0),
    ('normal', 'Normal', 1),
    ('hard', 'Hard', 2),
    ('nightmare', 'Nightmare', 3),
)

_LEVEL_NAME = {1: 'Bronze', 2: 'Silver', 3: 'Gold'}
_CRITERIA = {
    'pocketbot': (
        ('clear', 'Clear the map'),
        ('time', 'Time (seconds)'),
        ('monsters', 'Monsters killed %'),
        ('rescued', 'Bots rescued'),
        ('deaths', 'Deaths'),
    ),
    'deathmatch': (
        ('place', 'Finish place'),
        ('kills', 'Kills'),
        ('deaths', 'Deaths'),
        ('time', 'Time (seconds)'),
    ),
    'objectives': (
        ('kills', 'Kills'),
        ('deaths', 'Deaths'),
        ('time', 'Time (seconds)'),
        ('place', 'Finish place'),
    ),
}
_SENSE = {
    'place': 'max',
    'deaths': 'max',
    'time': 'max',
    'kills': 'min',
    'monsters': 'min',
    'rescued': 'min',
    'clear': 'flag',
}
_MISSING = object()


def difficulty_key(value) -> str:
    text = str(value or '').strip().casefold()
    for key, label, _skill in DIFFICULTIES:
        if text in (key, label.casefold()):
            return key
    return 'normal'


def difficulty_label(value) -> str:
    key = difficulty_key(value)
    for candidate, label, _skill in DIFFICULTIES:
        if candidate == key:
            return label
    return 'Normal'


def skill_for_difficulty(value) -> int:
    key = difficulty_key(value)
    for candidate, _label, skill in DIFFICULTIES:
        if candidate == key:
            return skill
    return 1


def criteria_for(kind) -> tuple[tuple[str, str], ...]:
    return _CRITERIA.get(kind) or _CRITERIA['objectives']


def default_raw_rules(kind, target=10) -> dict:
    """Gold carries the bar. Silver and bronze inherit it until edited."""
    if kind == 'pocketbot':
        return {3: {'clear': True}, 2: {}, 1: {}}
    if kind == 'deathmatch':
        return {3: {'place': 1}, 2: {}, 1: {}}
    try:
        kills = int(target)
    except (TypeError, ValueError):
        kills = 10
    kills = min(9999, max(1, kills))
    return {3: {'kills': kills, 'deaths': 5}, 2: {}, 1: {}}


def raw_rules(challenge) -> dict:
    """Per-star rules before inherit is applied. Keys are 1, 2, and 3."""
    if not isinstance(challenge, dict):
        return {1: {}, 2: {}, 3: {}}
    stored = challenge.get('star_rules')
    if isinstance(stored, dict):
        return _parse_stored_rules(stored, challenge.get('kind'))
    return _legacy_rules(challenge)


def resolve_rules(raw) -> dict:
    """Concrete rules for each star. Lower stars copy the next star up."""
    resolved = {}
    concrete = {}
    for level in (3, 2, 1):
        if level == 3:
            concrete = {}
            for key, value in (raw.get(3) or {}).items():
                if _is_requirement(value):
                    concrete[key] = value
        else:
            nxt = dict(concrete)
            for key, value in (raw.get(level) or {}).items():
                if value == 'inherit':
                    continue
                if not _is_requirement(value):
                    nxt.pop(key, None)
                else:
                    nxt[key] = value
            concrete = nxt
        resolved[level] = dict(concrete)
    return resolved


def cell_text(level, key, raw_level) -> str:
    """Editor text for one cell. Blank gold means unused. Blank lower means inherit."""
    if not isinstance(raw_level, dict) or key not in raw_level:
        return '' if level == 3 else 'Inherit'
    value = raw_level[key]
    if value == 'inherit':
        return 'Inherit'
    if not _is_requirement(value):
        return '' if level == 3 else 'Off'
    if key == 'clear':
        return 'Yes'
    if isinstance(value, float) and value.is_integer():
        return str(int(value))
    return str(value)


def parse_rules(kind, texts) -> dict:
    """Read editor cells. Silver and bronze may be Inherit, Off, or a number."""
    known = {key for key, _label in criteria_for(kind)}
    raw = {1: {}, 2: {}, 3: {}}
    for level in (3, 2, 1):
        for key in known:
            text = ''
            if isinstance(texts, dict):
                text = str(texts.get((level, key), '') or '')
            parsed = _parse_cell(level, key, text)
            if parsed == 'inherit' or (parsed is None and level == 3):
                continue
            raw[level][key] = parsed
    _ensure_not_stricter(raw)
    return raw


def star_rules_document(raw) -> dict:
    """JSON shape. A missing key inherits. Null turns that rule off."""
    document = {}
    for level in (3, 2, 1):
        row = {}
        for key, value in (raw.get(level) or {}).items():
            if value == 'inherit':
                continue
            row[key] = value
        document[str(level)] = row
    return document


def loosest_death_cap(challenge):
    """Widest death ceiling among stars that all require one.

    None means at least one star ignores deaths, so the match should not
    fail on a death limit.
    """
    resolved = resolve_rules(raw_rules(challenge))
    caps = []
    for level in (1, 2, 3):
        if 'deaths' not in resolved[level]:
            return None
        caps.append(int(resolved[level]['deaths']))
    return max(caps) if caps else None


def describe_stars(challenge) -> list[str]:
    """Three short lines for the mission briefing, after inherit is applied."""
    if not isinstance(challenge, dict):
        return []
    resolved = resolve_rules(raw_rules(challenge))
    lines = []
    for level, mark in ((1, '★'), (2, '★★'), (3, '★★★')):
        lines.append(f'{mark}  {_phrase(resolved[level])}')
    return lines


def stars_earned(challenge, *, label, stats) -> int:
    """Highest star whose resolved rules all pass. An abort earns none."""
    if str(label or '') == 'Aborted' or not isinstance(challenge, dict):
        return 0
    resolved = resolve_rules(raw_rules(challenge))
    earned = 0
    for level in (1, 2, 3):
        if _criteria_met(resolved[level], stats or {}, label):
            earned = level
    return earned


def evaluate_run(challenge, *, label, match_result, scores, human) -> tuple[int, float | None]:
    """Stars and duration for a run. Duration is None when the result has none."""
    if str(label or '') == 'Aborted':
        return 0, None
    stats = collect_stats(label, match_result, scores, human)
    stars = stars_earned(challenge, label=label, stats=stats)
    return stars, stats.get('time')


def collect_stats(label, match_result, scores, human) -> dict:
    """Numbers a star rule can look at. Missing numbers stay None."""
    player = human_player(match_result, human)
    place = player_place(match_result, player)
    if place is None:
        place = place_from_scores(scores, human)
    extras = {}
    if isinstance(match_result, dict) and isinstance(match_result.get('extras'), dict):
        extras = match_result['extras']
    deaths = player_deaths(player)
    if deaths is None and 'human_deaths' in extras:
        try:
            deaths = int(extras.get('human_deaths'))
        except (TypeError, ValueError):
            deaths = None
    rescued = None
    if 'helpers_rescued_alive' in extras:
        try:
            rescued = max(0, int(extras.get('helpers_rescued_alive')))
        except (TypeError, ValueError):
            rescued = None
    return {
        'place': place,
        'deaths': deaths,
        'kills': _player_kills(player, scores, human),
        'time': duration_of(match_result),
        'monsters': _monster_percent(extras),
        'rescued': rescued,
        'clear': str(label or '') == 'Win',
    }


def record_best(progress, challenge_id, *, stars, duration_sec, difficulty='normal') -> dict:
    """Keep the best stars and time for one difficulty. A failed run keeps the old best."""
    store = dict(progress or {})
    cid = str(challenge_id or '').strip()
    if not cid:
        return store
    key = difficulty_key(difficulty)
    row = store.get(cid)
    buckets = _copy_buckets(row if isinstance(row, dict) else {})
    bucket = dict(buckets.get(key) or {})
    try:
        runs = int(bucket.get('runs') or 0)
    except (TypeError, ValueError):
        runs = 0
    bucket['runs'] = runs + 1
    try:
        best = int(bucket.get('stars') or 0)
    except (TypeError, ValueError):
        best = 0
    try:
        earned = int(stars or 0)
    except (TypeError, ValueError):
        earned = 0
    earned = max(0, min(3, earned))
    bucket['stars'] = max(best, earned)
    if earned >= 1 and duration_sec is not None:
        try:
            fresh = float(duration_sec)
        except (TypeError, ValueError):
            fresh = None
        if fresh is not None and fresh >= 0:
            previous = bucket.get('best_time_sec')
            try:
                previous_f = None if previous is None else float(previous)
            except (TypeError, ValueError):
                previous_f = None
            if previous_f is None or fresh < previous_f:
                bucket['best_time_sec'] = round(fresh, 2)
    buckets[key] = bucket
    store[cid] = {'by_difficulty': buckets}
    return store


def best_record(progress, challenge_id, difficulty='normal') -> tuple[int, float | None]:
    """Stars and best time saved for this difficulty. Older saves count as Normal."""
    row = (progress or {}).get(str(challenge_id or ''))
    bucket = _bucket_for(row if isinstance(row, dict) else {}, difficulty)
    try:
        stars = max(0, min(3, int(bucket.get('stars') or 0)))
    except (TypeError, ValueError):
        stars = 0
    raw_time = bucket.get('best_time_sec')
    if raw_time is None:
        return stars, None
    try:
        return stars, float(raw_time)
    except (TypeError, ValueError):
        return stars, None


def _copy_buckets(row) -> dict:
    existing = row.get('by_difficulty') if isinstance(row, dict) else None
    buckets = {}
    if isinstance(existing, dict):
        for name, bucket in existing.items():
            if isinstance(bucket, dict):
                buckets[difficulty_key(name)] = dict(bucket)
        return buckets
    if isinstance(row, dict) and any(name in row for name in ('stars', 'best_time_sec', 'runs')):
        buckets['normal'] = {
            'stars': row.get('stars') or 0,
            'best_time_sec': row.get('best_time_sec'),
            'runs': row.get('runs') or 0,
        }
    return buckets


def _bucket_for(row, difficulty) -> dict:
    key = difficulty_key(difficulty)
    existing = row.get('by_difficulty') if isinstance(row, dict) else None
    if isinstance(existing, dict):
        bucket = existing.get(key)
        return bucket if isinstance(bucket, dict) else {}
    if key == 'normal' and isinstance(row, dict):
        return row
    return {}


def _legacy_rules(challenge) -> dict:
    kind = challenge.get('kind')
    if kind == 'deathmatch':
        one, two, three = star_places(challenge)
        return {
            3: {'place': three},
            2: {'place': 'inherit' if two == three else two},
            1: {'place': 'inherit' if one == two else one},
        }
    if kind == 'pocketbot':
        _open, two, three = star_death_caps(challenge)
        return {
            3: {'clear': True, 'deaths': three},
            2: {'deaths': 'inherit' if two == three else two},
            1: {'deaths': None},
        }
    try:
        kills = int(challenge.get('target', 10))
    except (TypeError, ValueError):
        kills = 10
    one, two, three = star_death_caps(challenge)
    return {
        3: {'kills': kills, 'deaths': three},
        2: {'deaths': 'inherit' if two == three else two},
        1: {'deaths': 'inherit' if one == two else one},
    }


def _parse_stored_rules(stored, kind) -> dict:
    known = {key for key, _label in criteria_for(kind)}
    raw = {1: {}, 2: {}, 3: {}}
    for level in (1, 2, 3):
        row = stored.get(level, stored.get(str(level)))
        if not isinstance(row, dict):
            continue
        for key, value in row.items():
            if key not in known:
                continue
            coerced = _coerce_stored(key, value)
            if coerced == 'omit':
                continue
            raw[level][key] = coerced
    return raw


def _coerce_stored(key, value):
    if isinstance(value, str):
        text = value.strip().lower()
        if text in ('', 'off', 'none'):
            return None
        if text == 'inherit':
            return 'inherit'
        if key == 'clear':
            return True if text in ('yes', 'true', '1') else None
        try:
            number = float(value) if key == 'time' else int(float(value))
        except (TypeError, ValueError):
            return 'inherit'
        return _clamp_rule(key, number)
    if key == 'clear':
        return True if value else None
    if isinstance(value, bool) or value is None:
        return None
    if isinstance(value, (int, float)):
        number = float(value) if key == 'time' else int(value)
        return _clamp_rule(key, number)
    return 'omit'


def _parse_cell(level, key, text):
    raw = str(text or '').strip()
    low = raw.lower()
    if level != 3 and low in ('', 'inherit'):
        return 'inherit'
    if low in ('', 'off', 'no', 'none'):
        return None
    if key == 'clear':
        if low == 'yes':
            return True
        raise ValueError('Clear the map is Yes, Off, or Inherit.')
    try:
        number = float(raw) if key == 'time' else int(raw)
    except (TypeError, ValueError):
        raise ValueError(f'{_LEVEL_NAME[level]} {_field_name(key)} needs a number, Inherit, or Off.') from None
    if isinstance(number, float) and not number.is_integer() and key != 'time':
        raise ValueError(f'{_LEVEL_NAME[level]} {_field_name(key)} needs a whole number.')
    if key != 'time':
        number = int(number)
    limit = _rule_limit(key)
    if number < limit[0] or number > limit[1]:
        raise ValueError(
            f'{_LEVEL_NAME[level]} {_field_name(key)} must be between {limit[0]} and {limit[1]}.'
        )
    return number


def _ensure_not_stricter(raw):
    resolved = resolve_rules(raw)
    for lower, higher in ((1, 2), (2, 3)):
        for key in set(resolved[lower]) | set(resolved[higher]):
            left = resolved[lower].get(key, _MISSING)
            right = resolved[higher].get(key, _MISSING)
            if left is _MISSING:
                continue
            if right is _MISSING or _is_stricter(key, left, right):
                raise ValueError(
                    f'{_LEVEL_NAME[lower]} {_field_name(key)} is stricter than '
                    f'{_LEVEL_NAME[higher].lower()}. A lower star has to match the star above it or be easier.'
                )


def _is_stricter(key, lower, higher) -> bool:
    sense = _SENSE.get(key, 'min')
    if sense == 'flag':
        return bool(lower) and not bool(higher)
    if sense == 'max':
        return float(lower) < float(higher)
    return float(lower) > float(higher)


def _criteria_met(criteria, stats, label) -> bool:
    if not criteria:
        return False
    for key, need in criteria.items():
        if not _rule_met(key, need, stats, label):
            return False
    return True


def _rule_met(key, need, stats, label) -> bool:
    if key == 'clear':
        return bool(stats.get('clear'))
    actual = stats.get(key)
    won = str(label or '') == 'Win'
    if actual is None and won and key in ('kills', 'place'):
        return True
    if actual is None:
        return False
    if _SENSE.get(key) == 'max':
        return float(actual) <= float(need)
    return float(actual) >= float(need)


def _phrase(criteria) -> str:
    if not criteria:
        return 'No rule set'
    parts = []
    for key in ('clear', 'place', 'kills', 'deaths', 'time', 'monsters', 'rescued'):
        if key not in criteria:
            continue
        value = criteria[key]
        if key == 'clear':
            parts.append('Clear the map')
        elif key == 'place':
            parts.append(f'Finish {_place_phrase(int(value))}')
        elif key == 'kills':
            parts.append(f'{int(value)} kills')
        elif key == 'deaths':
            parts.append(f'at most {int(value)} deaths')
        elif key == 'time':
            parts.append(f'within {format_time(value)}')
        elif key == 'monsters':
            parts.append(f'at least {int(value)}% of monsters')
        elif key == 'rescued':
            noun = 'bot' if int(value) == 1 else 'bots'
            parts.append(f'rescue {int(value)} {noun}')
    return ', '.join(parts) if parts else 'No rule set'


def _player_kills(player, scores, human):
    if isinstance(player, dict):
        source = player.get('kills', player.get('score'))
        value = _as_float(source)
        if value is not None:
            return int(value)
    if isinstance(scores, dict):
        named = str(human or '').strip().casefold()
        for name, score in scores.items():
            if str(name).casefold() == named:
                value = _as_float(score)
                if value is not None:
                    return int(value)
    return None


def _monster_percent(extras):
    if not isinstance(extras, dict):
        return None
    if 'monsters_total' not in extras and 'monsters_killed' not in extras:
        return None
    total = _as_float(extras.get('monsters_total'))
    killed = _as_float(extras.get('monsters_killed'))
    if total is None or killed is None:
        return None
    if total <= 0:
        return 100.0
    return (killed / total) * 100.0


def _is_requirement(value) -> bool:
    # 0 is a real ceiling. Identity checks keep it from matching False.
    if value is None or value is False:
        return False
    if value == '' or value == 'inherit':
        return False
    return True


def _field_name(key) -> str:
    for rows in _CRITERIA.values():
        for candidate, label in rows:
            if candidate == key:
                return label.lower()
    return key


def _rule_limit(key) -> tuple[float, float]:
    if key == 'place':
        return (1, 32)
    if key == 'time':
        return (0, 86400)
    if key == 'monsters':
        return (0, 100)
    if key == 'rescued':
        return (0, 64)
    if key == 'kills':
        return (0, 9999)
    return (0, 999)


def _clamp_rule(key, number):
    low, high = _rule_limit(key)
    if key == 'time':
        return max(low, min(high, float(number)))
    return int(max(low, min(high, int(number))))


def human_player(result, human_name) -> dict | None:
    if not isinstance(result, dict):
        return None
    players = result.get('players')
    if not isinstance(players, list):
        return None
    named = str(human_name or '').strip().casefold()
    if named:
        for player in players:
            if isinstance(player, dict) and str(player.get('name') or '').casefold() == named:
                return player
    for player in players:
        if isinstance(player, dict) and player.get('bot') is False:
            return player
    return None


def player_place(result, human: dict | None) -> int | None:
    if human is None or not isinstance(result, dict):
        return None
    players = result.get('players')
    if not isinstance(players, list):
        return None
    ranked: list[tuple[float, dict]] = []
    for player in players:
        if not isinstance(player, dict):
            continue
        score = _as_float(player.get('score', player.get('kills', 0)))
        if score is None:
            continue
        ranked.append((score, player))
    ranked.sort(key=lambda row: -row[0])
    place = 1
    seen = 0
    last = None
    for score, player in ranked:
        seen += 1
        if last is None or score < last:
            place = seen
            last = score
        if player is human:
            return place
    return None


def place_from_scores(scores, human_name) -> int | None:
    if not isinstance(scores, dict):
        return None
    named = str(human_name or '').strip().casefold()
    if not named:
        return None
    mine = None
    for name, value in scores.items():
        if str(name).casefold() == named:
            mine = _as_float(value)
            break
    if mine is None:
        return None
    better = 0
    for value in scores.values():
        score = _as_float(value)
        if score is not None and score > mine:
            better += 1
    return better + 1


def player_deaths(player) -> int | None:
    if not isinstance(player, dict) or 'deaths' not in player:
        return None
    try:
        return int(player.get('deaths'))
    except (TypeError, ValueError):
        return None


def duration_of(result) -> float | None:
    if not isinstance(result, dict) or 'duration_sec' not in result:
        return None
    value = _as_float(result.get('duration_sec'))
    if value is None or value < 0:
        return None
    return value


def _nonneg(value, default: int) -> int:
    try:
        number = int(value)
    except (TypeError, ValueError):
        number = default
    return max(0, min(999, number))


def _as_float(value) -> float | None:
    if isinstance(value, bool) or value is None:
        return None
    try:
        return float(value)
    except (TypeError, ValueError):
        return None


def _place_phrase(place: int) -> str:
    if place <= 1:
        return '1st'
    if place == 2:
        return '2nd or better'
    if place == 3:
        return '3rd or better'
    return f'{place}th or better'
