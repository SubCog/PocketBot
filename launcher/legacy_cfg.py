"""Import and safely export historical Error Ultra respawn timer cvars.

Old .cfg files are *never executed*. The importer reads simple numeric cvar
assignments only, and exporters whitelist key syntax and numeric ranges.
"""
from __future__ import annotations
import math
import re
from dataclasses import dataclass
from pathlib import Path

IDENT = re.compile(r'^[A-Za-z_][A-Za-z0-9_]{0,63}$')
ASSIGNMENT = re.compile(
    r'^\s*(?:set(?:a|s|u)?\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*(?:=\s*)?(?:"([^"]*)"|(\S+))\s*$',
    re.I,
)
NUMBER = re.compile(r'^[+]?(?:\d+(?:\.\d*)?|\.\d+)$')

@dataclass(frozen=True)
class CfgEntry:
    name: str
    value: str
    line: int
    context: str


def read_cfg_entries(text: str) -> list[CfgEntry]:
    """Extract numeric assignments, never evaluating console commands."""
    entries: list[CfgEntry] = []
    last_comment = ''
    for number, raw in enumerate(text.splitlines(), 1):
        stripped = raw.strip()
        if not stripped:
            continue
        if stripped.startswith(('//', '#', ';')):
            last_comment = stripped.lstrip('/#; ').strip()[:180]
            continue
        # A command chain (including inside a quoted string) is never imported.
        if ';' in stripped or '\\' in stripped:
            continue
        main, _, comment = stripped.partition('//')
        match = ASSIGNMENT.fullmatch(main.strip())
        if not match:
            continue
        name = match.group(1)
        value = match.group(2) if match.group(2) is not None else match.group(3)
        if not IDENT.fullmatch(name) or not NUMBER.fullmatch(value):
            continue
        if not math.isfinite(float(value)):
            continue
        entries.append(CfgEntry(name, value, number, comment.strip()[:180] or last_comment))
        last_comment = ''
    return entries


def _score(entry: CfgEntry, category: str) -> int:
    name = entry.name.lower()
    ctx = entry.context.lower()
    combined = name + ' ' + ctx
    name_is_category = (category in name or (category == 'weapon' and 'weap' in name))
    context_is_category = category in ctx or (category == 'weapon' and 'weap' in ctx)
    if not (name_is_category or context_is_category):
        return 0
    timing = ('respawn', 'spawn', 'repop', 'replace', 'time', 'delay', 'interval', 'wait')
    # Some older configs may only identify a cvar through the comment above it.
    if not any(token in combined for token in timing):
        return 0
    score = (10 if name_is_category else 3) + (10 if any(x in name for x in timing) else 2)
    if 'respawn' in name:
        score += 10
    if 'spawn' in name:
        score += 4
    if 'seconds' in combined or 'secs' in combined:
        score += 2
    if category == 'item' and 'weapon' in name:
        score -= 20
    if category == 'weapon' and 'item' in name:
        score -= 20
    return max(0, score)


def timing_candidates(entries: list[CfgEntry], category: str | None = None) -> list[CfgEntry]:
    if category in ('weapon', 'item'):
        return sorted((e for e in entries if _score(e, category) > 0),
                      key=lambda e: (-_score(e, category), e.line))
    return [e for e in entries if max(_score(e, 'weapon'), _score(e, 'item')) > 0]


def detect_respawn_cvars(entries: list[CfgEntry]) -> dict[str, CfgEntry]:
    """Return unambiguous candidate cvars; never invent missing assignments."""
    result: dict[str, CfgEntry] = {}
    for category in ('weapon', 'item'):
        candidates = timing_candidates(entries, category)
        if candidates:
            result[category] = candidates[0]
    # Do not let one generic key stand in for both independent controls.
    if result.get('weapon') and result.get('item') and result['weapon'].name == result['item'].name:
        result.pop('item')
    return result


def read_cfg_file(path: Path) -> list[CfgEntry]:
    path = Path(path)
    if not path.is_file() or path.stat().st_size > 2_000_000:
        raise ValueError('Choose a .cfg file smaller than 2 MB.')
    if path.suffix.lower() != '.cfg':
        raise ValueError('Choose a .cfg file.')
    return read_cfg_entries(path.read_text(encoding='latin1', errors='replace'))


def render_respawn_override(settings: dict) -> list[str]:
    """Only enabled, explicitly named numeric cvars can enter generated cfg."""
    lines: list[str] = []
    enabled = []
    for category, title in (('weapon', 'Weapon'), ('item', 'Item')):
        is_enabled = str(settings.get(f'respawn_{category}_enabled', 0)).lower() in ('1', 'true', 'yes')
        if not is_enabled:
            continue
        # Stock Quake II items have different pickup-specific delays. In this
        # mode no single item_respawn override is emitted.
        if category == 'item' and str(settings.get('respawn_item_use_defaults', '0')).lower() in ('1', 'true', 'yes'):
            continue
        name = str(settings.get(f'respawn_{category}_cvar', '')).strip()
        raw = str(settings.get(f'respawn_{category}_seconds', '')).strip()
        if name.lower() != f'{category}_respawn':
            raise ValueError(f'{title} respawn: expected cvar {category}_respawn.')
        if not NUMBER.fullmatch(raw):
            raise ValueError(f'{title} respawn time must be a positive number of seconds.')
        seconds = float(raw)
        if not (0.1 <= seconds <= 600) or not math.isfinite(seconds):
            raise ValueError(f'{title} respawn time must be between 0.1 and 600 seconds.')
        enabled.append((title, name, f'{seconds:g}'))
    if len(enabled) == 2 and enabled[0][1].lower() == enabled[1][1].lower():
        raise ValueError('Weapon and item respawn need two distinct cvar names.')
    if enabled:
        lines.append('// Weapon/item respawn seconds.' )
        for title, name, seconds in enabled:
            lines.append(f'set {name} "{seconds}" // {title.lower()} respawn seconds')
    return lines
