"""Parse and write PocketBot loadouts.cfg (per-map spawn kits + carry limits)."""
from __future__ import annotations

from dataclasses import dataclass, field
from datetime import datetime
from pathlib import Path
import re
import shutil

UNIT_RE = re.compile(r'^#\s*Unit\s+(\d+)\s*[—\-–:]?\s*(.*)$', re.I)
SECTION_RE = re.compile(r'^\[([A-Za-z0-9_.-]{1,60})\]\s*$')
MAP_OK = re.compile(r'^[A-Za-z0-9_.-]{1,60}$')
KIND_KEYS = ('weapon', 'ammo', 'item', 'armor')


@dataclass(frozen=True)
class KitSlot:
    """One checkbox row in the Campaign loadout editor."""
    kind: str  # weapon|ammo|armor
    token: str  # canonical cfg name
    label: str
    default_count: int = 1
    aliases: tuple[str, ...] = ()
    has_amount: bool = False  # ammo / armor show a count field

    def names(self) -> tuple[str, ...]:
        return (self.token, self.label, *self.aliases)


# Vanilla Quake II kit the DLL's PocketBotLoadoutResolveName understands.
LOADOUT_WEAPONS: tuple[KitSlot, ...] = (
    KitSlot('weapon', 'blaster', 'Blaster'),
    KitSlot('weapon', 'shotgun', 'Shotgun'),
    KitSlot('weapon', 'sshotgun', 'Super Shotgun',
            aliases=('supershotgun', 'super_shotgun')),
    KitSlot('weapon', 'machinegun', 'Machinegun', aliases=('mg',)),
    KitSlot('weapon', 'chaingun', 'Chaingun', aliases=('cg',)),
    KitSlot('weapon', 'gl', 'Grenade Launcher',
            aliases=('grenadelauncher', 'grenade_launcher')),
    KitSlot('weapon', 'rl', 'Rocket Launcher',
            aliases=('rocketlauncher', 'rocket_launcher')),
    KitSlot('weapon', 'hyperblaster', 'HyperBlaster', aliases=('hb',)),
    KitSlot('weapon', 'railgun', 'Railgun', aliases=('rail',)),
    KitSlot('weapon', 'bfg', 'BFG10K', aliases=('bfg10k',)),
)

LOADOUT_AMMO: tuple[KitSlot, ...] = (
    KitSlot('ammo', 'shells', 'Shells', 25, has_amount=True),
    KitSlot('ammo', 'bullets', 'Bullets', 50, has_amount=True),
    KitSlot('ammo', 'cells', 'Cells', 50, has_amount=True),
    KitSlot('ammo', 'rockets', 'Rockets', 10, has_amount=True),
    KitSlot('ammo', 'slugs', 'Slugs', 10, has_amount=True),
    KitSlot('ammo', 'grenades', 'Grenades', 5, has_amount=True),
)

LOADOUT_ARMOR: tuple[KitSlot, ...] = (
    KitSlot('armor', 'jacket', 'Jacket Armor', 50,
            aliases=('jacket_armor',), has_amount=True),
    KitSlot('armor', 'combat', 'Combat Armor', 100,
            aliases=('combat_armor',), has_amount=True),
    KitSlot('armor', 'body', 'Body Armor', 200,
            aliases=('body_armor',), has_amount=True),
)

LOADOUT_CATALOG: tuple[KitSlot, ...] = LOADOUT_WEAPONS + LOADOUT_AMMO + LOADOUT_ARMOR

# Weapon token -> ammo token (blaster needs none). Used to auto-enable ammo in the UI.
WEAPON_AMMO: dict[str, str] = {
    'shotgun': 'shells',
    'sshotgun': 'shells',
    'machinegun': 'bullets',
    'chaingun': 'bullets',
    'gl': 'grenades',
    'rl': 'rockets',
    'hyperblaster': 'cells',
    'railgun': 'slugs',
    'bfg': 'cells',
}


def _norm_name(value: str) -> str:
    return re.sub(r'[\s_]+', '', str(value or '').casefold())


def match_kit_slot(item: LoadoutItem) -> KitSlot | None:
    """Map a cfg item onto a catalog slot, or None if unknown/custom."""
    needle = _norm_name(item.name)
    kind = (item.kind or '').casefold()
    for slot in LOADOUT_CATALOG:
        if kind and kind != slot.kind and kind != 'item':
            continue
        for alias in slot.names():
            if _norm_name(alias) == needle:
                return slot
    return None


def kit_from_items(items: list[LoadoutItem]) -> tuple[dict[str, bool], dict[str, int], list[LoadoutItem]]:
    """Split section items into checkbox state, amounts, and unmatched extras."""
    enabled = {slot.token: False for slot in LOADOUT_CATALOG}
    amounts = {slot.token: slot.default_count for slot in LOADOUT_CATALOG}
    extras: list[LoadoutItem] = []
    for item in items:
        slot = match_kit_slot(item)
        if not slot:
            extras.append(item)
            continue
        enabled[slot.token] = True
        if slot.has_amount:
            try:
                raw = int(item.count)
            except (TypeError, ValueError):
                raw = slot.default_count
            # Ammo 0 = unlimited in-game; armor still needs a positive amount.
            if slot.kind == 'ammo':
                amounts[slot.token] = max(0, raw)
            else:
                amounts[slot.token] = max(1, raw if raw else slot.default_count)
    return enabled, amounts, extras


def items_from_kit(
    enabled: dict[str, bool],
    amounts: dict[str, int],
    extras: list[LoadoutItem] | None = None,
) -> list[LoadoutItem]:
    """Build ordered loadout items from checkbox + amount state."""
    out: list[LoadoutItem] = []
    for slot in LOADOUT_CATALOG:
        if not enabled.get(slot.token):
            continue
        if slot.has_amount:
            try:
                count = int(amounts.get(slot.token, slot.default_count))
            except (TypeError, ValueError):
                count = slot.default_count
            if slot.kind == 'ammo':
                count = max(0, count)  # 0 = unlimited
            else:
                count = max(1, count)
        else:
            count = 1
        out.append(LoadoutItem(slot.kind, slot.token, count))
    if extras:
        out.extend(extras)
    return out


@dataclass
class LoadoutItem:
    kind: str  # weapon|ammo|armor|item|''
    name: str
    count: int = 1

    def line(self) -> str:
        if self.kind:
            # Always emit ammo counts (including 0 = unlimited).
            if self.kind == 'ammo' or self.count != 1:
                return f'{self.kind} {self.name} {self.count}'
            return f'{self.kind} {self.name}'
        if self.count != 1:
            return f'{self.name} {self.count}'
        return self.name


@dataclass
class LoadoutSection:
    map: str
    health: int = 100
    carry: int | None = None  # None = omit (inherit); 0 = chapter start
    items: list[LoadoutItem] = field(default_factory=list)
    # None = this map does not define that field (use the global enemy settings).
    enemy: int | None = None
    enemy_leash: int | None = None
    enemy_lives: int | None = None
    enemy_health: int | None = None
    enemy_pickup: int | None = None  # 0/1; None = global pb_enemy_pickup
    enemy_items: list[LoadoutItem] = field(default_factory=list)

    def defines_enemy_scenario(self) -> bool:
        return (
            self.enemy is not None
            or self.enemy_leash is not None
            or self.enemy_lives is not None
            or self.enemy_health is not None
            or self.enemy_pickup is not None
            or bool(self.enemy_items)
        )

    @property
    def is_chapter_start(self) -> bool:
        return self.carry == 0


@dataclass
class UnitGroup:
    title: str
    maps: list[str] = field(default_factory=list)


@dataclass
class LoadoutDocument:
    header: list[str] = field(default_factory=list)
    units: list[UnitGroup] = field(default_factory=list)
    sections: dict[str, LoadoutSection] = field(default_factory=dict)
    order: list[str] = field(default_factory=list)  # section map keys in file order

    def section(self, name: str) -> LoadoutSection | None:
        return self.sections.get(name.casefold())

    def ensure_section(self, name: str) -> LoadoutSection:
        key = name.casefold()
        if key not in self.sections:
            sec = LoadoutSection(map=name)
            self.sections[key] = sec
            self.order.append(key)
            if self.units and key not in ('default', 'enemy'):
                self.units[-1].maps.append(name)
            else:
                self.units.append(UnitGroup('Campaign', [name]))
        return self.sections[key]

    def all_maps(self) -> list[str]:
        # [default] is the player fallback kit. [enemy] is the enemy fallback kit.
        skip = {'default', 'enemy'}
        return [self.sections[k].map for k in self.order if k not in skip]


def parse_loadouts(text: str) -> LoadoutDocument:
    doc = LoadoutDocument()
    current: LoadoutSection | None = None
    current_unit: UnitGroup | None = None
    pending_header = True

    for raw in text.splitlines():
        line = raw.rstrip()
        stripped = line.strip()

        unit_match = UNIT_RE.match(stripped)
        if unit_match:
            pending_header = False
            title = f"Unit {unit_match.group(1)}"
            rest = unit_match.group(2).strip()
            if rest:
                title = f'{title} — {rest}'
            current_unit = UnitGroup(title)
            doc.units.append(current_unit)
            current = None
            continue

        if pending_header and (stripped.startswith('#') or not stripped):
            doc.header.append(line)
            continue

        sec = SECTION_RE.match(stripped)
        if sec:
            pending_header = False
            name = sec.group(1)
            key = name.casefold()
            current = LoadoutSection(map=name)
            doc.sections[key] = current
            doc.order.append(key)
            if key not in ('default', 'enemy'):
                if current_unit is None:
                    current_unit = UnitGroup('Campaign')
                    doc.units.append(current_unit)
                current_unit.maps.append(name)
            continue

        if not current or not stripped or stripped.startswith('#') or stripped.startswith(';'):
            continue

        parts = stripped.split()
        if not parts:
            continue
        key = parts[0].casefold()
        if key == 'health' and len(parts) >= 2:
            try:
                current.health = int(parts[1])
            except ValueError:
                pass
            continue
        if key in ('carry', 'max_bots', 'bots') and len(parts) >= 2:
            try:
                current.carry = max(0, int(parts[1]))
            except ValueError:
                pass
            continue
        if key == 'enemy' and len(parts) >= 2:
            try:
                current.enemy = max(0, min(24, int(parts[1])))
            except ValueError:
                pass
            continue
        if key == 'enemy_leash' and len(parts) >= 2:
            try:
                current.enemy_leash = max(1, min(10, int(parts[1])))
            except ValueError:
                pass
            continue
        if key == 'enemy_lives' and len(parts) >= 2:
            try:
                current.enemy_lives = max(0, min(99, int(parts[1])))
            except ValueError:
                pass
            continue
        if key == 'enemy_health' and len(parts) >= 2:
            try:
                current.enemy_health = max(0, min(9999, int(parts[1])))
            except ValueError:
                pass
            continue
        if key == 'enemy_pickup' and len(parts) >= 2:
            try:
                current.enemy_pickup = 1 if int(parts[1]) else 0
            except ValueError:
                pass
            continue
        if key in ('enemy_weapon', 'enemy_ammo', 'enemy_armor', 'enemy_item') and len(parts) >= 2:
            kind = key.split('_', 1)[1]
            count = 1
            if len(parts) >= 3:
                try:
                    count = int(parts[2])
                except ValueError:
                    count = 1
            if kind == 'weapon' and count < 1:
                count = 1
            if kind == 'ammo':
                count = max(0, count)
            current.enemy_items.append(LoadoutItem(kind, parts[1], count))
            continue
        if key in KIND_KEYS and len(parts) >= 2:
            count = 1
            if len(parts) >= 3:
                try:
                    count = int(parts[2])
                except ValueError:
                    count = 1
            if key == 'weapon' and count < 1:
                count = 1
            current.items.append(LoadoutItem(key, parts[1], count))
            continue
        # Shorthand: blaster / shells 25
        count = 1
        if len(parts) >= 2:
            try:
                count = int(parts[1])
            except ValueError:
                count = 1
        if count < 1:
            count = 1
        current.items.append(LoadoutItem('', parts[0], count))

    if not doc.units and doc.order:
        maps = [doc.sections[k].map for k in doc.order if k != 'default']
        if maps:
            doc.units.append(UnitGroup('Campaign', maps))
    return doc


def render_loadouts(doc: LoadoutDocument) -> str:
    lines: list[str] = []
    if doc.header:
        lines.extend(doc.header)
        if doc.header and doc.header[-1].strip():
            lines.append('')
    else:
        lines.extend([
            '# PocketBot per-map spawn loadouts',
            '# Sections: [mapname] or [default]',
            '# Keys: health, carry/max_bots, weapon, ammo, armor',
            '# Per map (omit to use Enemy-tab globals): enemy N, enemy_leash, enemy_lives,',
            '# enemy_health, enemy_pickup 0|1, enemy_weapon, enemy_ammo, enemy_armor',
            '# [enemy] is the fallback kit when a map does not list enemy_weapon lines',
            '',
        ])

    emitted: set[str] = set()

    def emit_section(key: str) -> None:
        if key in emitted or key not in doc.sections:
            return
        sec = doc.sections[key]
        emitted.add(key)
        lines.append(f'[{sec.map}]')
        lines.append(f'health {sec.health}')
        if sec.carry is not None:
            lines.append(f'carry {sec.carry}')
        if sec.enemy is not None:
            lines.append(f'enemy {sec.enemy}')
        if sec.enemy_leash is not None:
            lines.append(f'enemy_leash {sec.enemy_leash}')
        if sec.enemy_lives is not None:
            lines.append(f'enemy_lives {sec.enemy_lives}')
        if sec.enemy_health is not None:
            lines.append(f'enemy_health {sec.enemy_health}')
        if sec.enemy_pickup is not None:
            lines.append(f'enemy_pickup {sec.enemy_pickup}')
        for item in sec.items:
            lines.append(item.line())
        for item in sec.enemy_items:
            if item.kind:
                lines.append(f'enemy_{item.line()}')
            else:
                lines.append(f'enemy_item {item.name}' + (f' {item.count}' if item.count != 1 else ''))
        lines.append('')

    if 'default' in doc.sections:
        emit_section('default')
    if 'enemy' in doc.sections:
        emit_section('enemy')

    for unit in doc.units:
        lines.append(f'# {unit.title}')
        for name in unit.maps:
            emit_section(name.casefold())
        lines.append('')

    for key in doc.order:
        emit_section(key)

    return '\n'.join(lines).rstrip() + '\n'


def write_loadouts(mod_dir: Path, doc: LoadoutDocument) -> tuple[Path, Path | None]:
    mod_dir = Path(mod_dir)
    if not mod_dir.is_dir():
        raise FileNotFoundError(f'Mod directory missing: {mod_dir}')
    target = mod_dir / 'loadouts.cfg'
    content = render_loadouts(doc)
    if target.is_file() and target.read_text(encoding='utf-8', errors='replace') == content:
        return target, None
    backup = None
    if target.is_file():
        backup = mod_dir / f'loadouts.cfg.backup-{datetime.now():%Y%m%d-%H%M%S-%f}'
        shutil.copy2(target, backup)
    tmp = mod_dir / 'loadouts.cfg.eu.tmp'
    try:
        tmp.write_text(content, encoding='utf-8', newline='\n')
        tmp.replace(target)
    finally:
        if tmp.exists():
            tmp.unlink()
    return target, backup


def safe_map_token(value: str) -> str:
    name = str(value).strip()
    if not MAP_OK.fullmatch(name):
        raise ValueError('Map must be a simple name (letters, numbers, underscore, dash or period).')
    return name
