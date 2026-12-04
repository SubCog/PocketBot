"""Lithium rune and grapple cvars written into launcher configs.

Defaults match the PocketBot game DLL (aj_cvar.c / g_save.c), except use_runes,
which the launcher has always started off.
"""
from __future__ import annotations

HOOK_OFF = 'Off'
HOOK_LASER = 'Lithium laser'
HOOK_ROPE = 'CTF rope'
HOOK_MODES = (HOOK_OFF, HOOK_LASER, HOOK_ROPE)
GRENADE_MDL = 'models/objects/grenade2/tris.md2'
ROPE_MDL = 'models/weapons/grapple/hook/tris.md2'

# key, label, default 0/1, rune_flags bit
RUNE_BITS = (
    ('rune_on_resist', 'Resist', 1, 1),
    ('rune_on_strength', 'Strength', 1, 2),
    ('rune_on_haste', 'Haste', 1, 4),
    ('rune_on_regen', 'Regen', 1, 8),
    ('rune_on_vampire', 'Vampire', 1, 16),
    ('rune_on_ammogen', 'AmmoGen', 0, 32),
)

# key, label, default, kind ('bool' or 'num'), low, high
HOOK_TOGGLES = (
    ('sk_hook_offhand', 'Off-hand grapple (USE key, no weapon switch)', 1),
    ('sk_new_hand_hook', 'New hand-grapple sounds', 0),
    ('sk_hook_sky', 'Allow hooking the sky', 0),
)
HOOK_NUMBERS = (
    ('sk_hook_speed', 'Fire speed', 900, 0, 10000),
    ('sk_hook_pullspeed', 'Pull speed', 700, 0, 10000),
    ('sk_hook_maxtime', 'Max time hooked (seconds)', 5, 0, 120),
    ('sk_hook_damage', 'Damage', 2, 0, 500),
)
SWING_TOGGLES = (
    ('sk_hook_is_homing', 'Homing hook', 1),
    ('sk_hook_players', 'Hook can grab players', 1),
    ('sk_hook_messages', 'Hook messages', 1),
)
SWING_NUMBERS = (
    ('sk_hook_homing_radius', 'Homing radius', 200, 0, 5000),
    ('sk_hook_homing_factor', 'Homing strength', 5, 0, 100),
    ('sk_hook_min_length', 'Minimum chain length', 20, 0, 10000),
    ('sk_hook_max_length', 'Maximum chain length', 2000, 0, 10000),
    ('sk_hook_pull_speed', 'Chain grow / shrink speed', 80, 0, 10000),
    ('sk_hook_fire_speed', 'Swing-hook fire speed', 2000, 0, 10000),
    ('sk_hook_vampirism', 'Hook vampirism damage', 0, 0, 500),
    ('sk_hook_vampire_ratio', 'Vampirism ratio', 0.5, 0, 10),
)
RUNE_TOGGLES = (
    ('use_runes', 'Enable runes', 0),
    ('use_lithiumrunes', 'Lithium runes (off = CTF techs)', 1),
    ('rune_spawn_dmstart', 'Spawn runes at match start', 0),
    ('allow_runedrop', 'Players can drop runes', 1),
    ('allow_pickuprune', 'Players can pick up runes', 1),
    ('rune_regen_armor', 'Regen restores armor', 1),
    ('rune_regen_armor_always', 'Regen armor even when none is held', 0),
)
RUNE_NUMBERS = (
    ('rune_spawn', 'Spawn chance from item respawn', 0.10, 0, 1),
    ('rune_perplayer', 'Runes per player', 0.7, 0, 32),
    ('rune_life', 'Seconds before a rune disappears', 20, 0, 600),
    ('rune_min', 'Minimum runes on the map', 2, 0, 64),
    ('rune_max', 'Maximum runes on the map', 10, 0, 64),
    ('rune_resist', 'Resist damage divisor', 2.0, 0.1, 20),
    ('rune_strength', 'Strength damage multiplier', 2.0, 0.1, 20),
    ('rune_regen', 'Regen health per tick', 0.25, 0, 50),
    ('rune_regen_health_max', 'Regen health cap', 150, 1, 9999),
    ('rune_regen_armor_max', 'Regen armor cap', 150, 0, 9999),
    ('rune_vampire', 'Vampire fraction of damage', 0.5, 0, 5),
    ('rune_vampiremax', 'Vampire health cap', 200, 1, 9999),
)
OTHER_TOGGLES = (
    ('use_packs', 'Enable item packs', 1),
    ('use_vwep', 'Visible weapon models', 1),
    ('use_hitfactor', 'Accuracy affects damage', 0),
    ('mega_gibs', 'Extra gibs', 0),
)
OTHER_NUMBERS = (
    ('fast_respawn', 'Faster respawn as players join', 0.75, 0, 10),
    ('rast_pbound', 'Fast-respawn player cap', 16, 0, 64),
)


def _defaults() -> dict:
    data: dict = {
        'hook_mode': HOOK_LASER,
        'grapple_mdl': GRENADE_MDL,
    }
    for key, _label, default, _bit in RUNE_BITS:
        data[key] = default
    for group in (HOOK_TOGGLES, SWING_TOGGLES, RUNE_TOGGLES, OTHER_TOGGLES):
        for key, _label, default in group:
            data[key] = default
    for group in (HOOK_NUMBERS, SWING_NUMBERS, RUNE_NUMBERS, OTHER_NUMBERS):
        for key, _label, default, _low, _high in group:
            data[key] = default
    return data


LITHIUM_DEFAULTS = _defaults()
BOOL_KEYS = {key for key, _label, _default in (
    *HOOK_TOGGLES, *SWING_TOGGLES, *RUNE_TOGGLES, *OTHER_TOGGLES,
)} | {key for key, _label, _default, _bit in RUNE_BITS}


def _flag(settings: dict, key: str) -> str:
    default = LITHIUM_DEFAULTS.get(key, 0)
    raw = settings.get(key, default)
    return '1' if str(raw).strip().lower() in ('1', 'true', 'yes') else '0'


def _num(settings: dict, key: str, default, low, high) -> str:
    try:
        n = float(settings.get(key, default))
    except (TypeError, ValueError):
        n = float(default)
    n = max(float(low), min(float(high), n))
    if abs(n - round(n)) < 1e-6:
        return str(int(round(n)))
    text = f'{n:.4f}'.rstrip('0').rstrip('.')
    return text or '0'


def _quote(value: str) -> str:
    first = str(value).splitlines()
    clean = ''.join(c for c in (first[0] if first else '') if c not in '\x00"\\;')
    return '"' + (clean[:110] or GRENADE_MDL) + '"'


def lithium_config_lines(settings: dict | None) -> list[str]:
    """Cvar lines for eu_launcher.cfg and eu_pocketbot.cfg."""
    settings = settings or {}
    mode = str(settings.get('hook_mode', HOOK_LASER)).strip()
    if mode == HOOK_OFF:
        use_hook, style, grapple = '0', '1', '0'
    elif mode == HOOK_ROPE:
        use_hook, style, grapple = '1', '0', '1'
    else:
        use_hook, style, grapple = '1', '1', '1'
        mode = HOOK_LASER

    flags = 0
    for key, _label, _default, bit in RUNE_BITS:
        if _flag(settings, key) == '1':
            flags |= bit

    lines = [
        '',
        '// Lithium runes and grappling hook.',
        f'set use_hook "{use_hook}"',
        f'set sk_hook_style "{style}"',
        f'set grapple "{grapple}"',
        f'set sk_hook_offhand "{"0" if mode == HOOK_OFF else _flag(settings, "sk_hook_offhand")}"',
        f'set sk_new_hand_hook "{_flag(settings, "sk_new_hand_hook")}"',
        f'set sk_hook_sky "{_flag(settings, "sk_hook_sky")}"',
    ]
    for key, _label, default, low, high in HOOK_NUMBERS:
        lines.append(f'set {key} "{_num(settings, key, default, low, high)}"')
    model = str(settings.get('grapple_mdl', LITHIUM_DEFAULTS['grapple_mdl']) or '').strip()
    # The grenade is the baseq2 stand-in. CTF rope should fire the hook mesh
    # unless the player typed a different model on purpose.
    if mode == HOOK_ROPE and model in ('', GRENADE_MDL):
        model = ROPE_MDL
    lines.append('set grapple_mdl ' + _quote(model))
    for key, _label, default in SWING_TOGGLES:
        lines.append(f'set {key} "{_flag(settings, key)}"')
    for key, _label, default, low, high in SWING_NUMBERS:
        lines.append(f'set {key} "{_num(settings, key, default, low, high)}"')
    lines.append(f'set use_runes "{_flag(settings, "use_runes")}"')
    lines.append(f'set use_lithiumrunes "{_flag(settings, "use_lithiumrunes")}"')
    lines.append(f'set rune_flags "{flags}"')
    for key, _label, default in RUNE_TOGGLES:
        if key in ('use_runes', 'use_lithiumrunes'):
            continue
        lines.append(f'set {key} "{_flag(settings, key)}"')
    for key, _label, default, low, high in RUNE_NUMBERS:
        lines.append(f'set {key} "{_num(settings, key, default, low, high)}"')
    for key, _label, default in OTHER_TOGGLES:
        lines.append(f'set {key} "{_flag(settings, key)}"')
    for key, _label, default, low, high in OTHER_NUMBERS:
        lines.append(f'set {key} "{_num(settings, key, default, low, high)}"')
    return lines
