"""Source-verified Eraser Ultra 0.48 game-balance cvars and presets.

Reference: Knightmare KMQuake2 /ultra/aj_cvar.c, commit c5d671327544ade9b914535dfa945490ba1058ea.
Other Ultra versions may have different cvars. Requires testing against installed build.
Not a Lithium settings editor.
"""
from __future__ import annotations
from dataclasses import dataclass
from legacy_cfg import render_respawn_override

@dataclass(frozen=True)
class BalanceSetting:
    name: str
    label: str
    default: int | float
    minimum: float
    maximum: float
    group: str
    note: str = ''
    kind: str = 'int'


# Defaults match the 0.48 source tree; where unknown behavior could be risky,
# only known source-registered keys are included. A full tab override is opt-in.
SPECS = (
    BalanceSetting('sk_start_blaster', 'Start with Blaster (pistol)', 1, 0, 1, 'Starting equipment'),
    BalanceSetting('sk_start_shotgun', 'Start with Shotgun', 0, 0, 1, 'Starting equipment'),
    BalanceSetting('sk_start_machinegun', 'Start with Machinegun', 1, 0, 1, 'Starting equipment'),
    BalanceSetting('sk_start_sshotgun', 'Start with Super Shotgun', 0, 0, 1, 'Starting equipment'),
    BalanceSetting('sk_start_chaingun', 'Start with Chaingun', 0, 0, 1, 'Starting equipment'),
    BalanceSetting('sk_start_rocketlauncher', 'Start with Rocket Launcher', 0, 0, 1, 'Starting equipment'),
    BalanceSetting('sk_start_railgun', 'Start with Railgun', 0, 0, 1, 'Starting equipment'),
    BalanceSetting('sk_start_bfg', 'Start with BFG', 0, 0, 1, 'Starting equipment'),
    BalanceSetting('sk_start_grenadelauncher', 'Start with Grenade Launcher', 0, 0, 1, 'Starting equipment'),
    BalanceSetting('sk_start_hyperblaster', 'Start with Hyperblaster', 0, 0, 1, 'Starting equipment'),
    BalanceSetting('sk_start_bullets', 'Starting bullets', 50, 0, 999, 'Starting equipment'),
    BalanceSetting('sk_start_shells', 'Starting shells', 10, 0, 999, 'Starting equipment'),
    BalanceSetting('sk_start_health', 'Spawn health', 100, 1, 999, 'Health & spawn safety', 'This value does NOT automatically decay.'),
    BalanceSetting('sk_max_health', 'Normal health pickup cap', 120, 1, 999, 'Health & spawn safety', 'A cap is not a health-decay mechanic.'),
    BalanceSetting('sk_start_armor', 'Starting armor', 0, 0, 500, 'Health & spawn safety'),
    BalanceSetting('use_safety', 'Spawn safety shield (on/off)', 1, 0, 1, 'Health & spawn safety'),
    BalanceSetting('safety_time', 'Spawn safety time (seconds)', 3, 0, 60, 'Health & spawn safety', kind='float'),
    BalanceSetting('sk_machinegun_damage', 'Machinegun damage / bullet', 8, 0, 500, 'Weapon damage'),
    BalanceSetting('sk_bot_machinegun_damage', 'Bot machinegun damage / bullet', 8, 0, 500, 'Weapon damage'),
    BalanceSetting('sk_shotgun_damage', 'Shotgun damage / pellet', 6, 0, 500, 'Weapon damage'),
    BalanceSetting('sk_bot_shotgun_damage', 'Bot shotgun damage / pellet', 6, 0, 500, 'Weapon damage'),
    BalanceSetting('sk_shotgun_count', 'Shotgun pellets / blast', 12, 1, 100, 'Weapon damage'),
    BalanceSetting('sk_bot_shotgun_count', 'Bot shotgun pellets / blast', 12, 1, 100, 'Weapon damage'),
    BalanceSetting('sk_sshotgun_damage', 'Super Shotgun damage / pellet', 6, 0, 500, 'Weapon damage'),
    BalanceSetting('sk_bot_sshotgun_damage', 'Bot Super Shotgun damage / pellet', 6, 0, 500, 'Weapon damage'),
    BalanceSetting('sk_blaster_damage', 'Blaster damage', 17, 0, 500, 'Weapon damage'),
    BalanceSetting('sk_chaingun_damage', 'Chaingun damage / bullet', 8, 0, 500, 'Weapon damage'),
    BalanceSetting('sk_railgun_damage', 'Railgun damage', 120, 0, 500, 'Weapon damage'),
    BalanceSetting('sk_no_shotgun', 'Ban Shotgun map pickups', 0, 0, 1, 'Map weapons & pickups'),
    BalanceSetting('sk_no_sshotgun', 'Ban Super Shotgun map pickups', 0, 0, 1, 'Map weapons & pickups'),
    BalanceSetting('sk_no_machinegun', 'Ban Machinegun map pickups', 0, 0, 1, 'Map weapons & pickups'),
    BalanceSetting('sk_no_chaingun', 'Ban Chaingun map pickups', 0, 0, 1, 'Map weapons & pickups'),
    BalanceSetting('sk_no_grenadelauncher', 'Ban Grenade Launcher pickups', 0, 0, 1, 'Map weapons & pickups'),
    BalanceSetting('sk_no_rocketlauncher', 'Ban Rocket Launcher pickups', 0, 0, 1, 'Map weapons & pickups'),
    BalanceSetting('sk_no_hyperblaster', 'Ban Hyperblaster pickups', 0, 0, 1, 'Map weapons & pickups'),
    BalanceSetting('sk_no_railgun', 'Ban Railgun pickups', 0, 0, 1, 'Map weapons & pickups'),
    BalanceSetting('sk_no_bfg', 'Ban BFG pickups', 1, 0, 1, 'Map weapons & pickups'),
    BalanceSetting('sk_no_quad', 'Ban Quad Damage pickups', 0, 0, 1, 'Map weapons & pickups'),
    BalanceSetting('sk_no_pent', 'Ban Invulnerability pickups', 1, 0, 1, 'Map weapons & pickups'),
)
BY_NAME = {s.name: s for s in SPECS}
BALANCE_KEY_PREFIX = 'balance_'

# Historical Error Ultra configs/Paul.cfg confirms both exact cvar names.
# Opt in to overrides to avoid altering existing installations unexpectedly.
# The user-tested classic Error Ultra uses unprefixed values in configs/Paul.cfg.
# KMQuake2 Ultra 0.48 uses sk_* for most balancing entries. These profiles
# only translate cvar names; game-side support remains installation-dependent.
PROFILE_CLASSIC = 'Error Ultra / classic (Paul.cfg)'
PROFILE_048 = 'KMQuake2 Ultra 0.48 (sk_ names)'
PROFILES = (PROFILE_CLASSIC, PROFILE_048)
START_WEAPONS = (
    ('0', 'Game default'), ('1', 'Blaster'), ('2', 'Shotgun'),
    ('3', 'Super Shotgun'), ('4', 'Machinegun'), ('5', 'Chaingun'),
    ('6', 'Grenade Launcher'), ('7', 'Rocket Launcher'),
    ('8', 'Hyperblaster'), ('9', 'Railgun'), ('10', 'BFG'),
)

def profile_cvar(spec: BalanceSetting, profile: str) -> str | None:
    if profile == PROFILE_048:
        if spec.name in ('sk_start_grenadelauncher', 'sk_start_hyperblaster'):
            return None  # Present in Paul.cfg; not verified in 0.48.
        return spec.name
    if profile == PROFILE_CLASSIC:
        if spec.name == 'sk_start_armor':
            # Not evidenced by Paul.cfg; avoid pretending it exists.
            return None
        if spec.name.startswith('sk_'):
            return spec.name[3:]
        return spec.name
    raise ValueError('Select a supported Eraser Ultra config profile.')

# Confirmed in the user's historical ErrorUltra/configs/Paul.cfg.
# These extra damage knobs are optional and exported only for classic builds.
# Leaving them blank preserves the game's current tuning.
CLASSIC_EXTRA_DAMAGE = {
    'bot_blaster_damage', 'bot_chaingun_damage',
    'rocket_damage', 'bot_rocket_damage',
    'hyperblaster_damage', 'bot_hyperblaster_damage',
    'bot_railgun_damage', 'bfg_damage', 'bot_bfg_damage',
}
# Pairs which can be explicitly kept synchronized in the generated configuration.
# The game engine still receives absolute numbers; this only changes how values
# are resolved at export. Additional classic-only bot cvars are not available in
# the verified 0.48 surface and must not be fabricated for that profile.
BOT_DAMAGE_PAIRS = {
    'blaster': ('sk_blaster_damage', 'bot_blaster_damage'),
    'shotgun': ('sk_shotgun_damage', 'sk_bot_shotgun_damage'),
    'sshotgun': ('sk_sshotgun_damage', 'sk_bot_sshotgun_damage'),
    'machinegun': ('sk_machinegun_damage', 'sk_bot_machinegun_damage'),
    'chaingun': ('sk_chaingun_damage', 'bot_chaingun_damage'),
    'rocketlauncher': ('rocket_damage', 'bot_rocket_damage'),
    'hyperblaster': ('hyperblaster_damage', 'bot_hyperblaster_damage'),
    'railgun': ('sk_railgun_damage', 'bot_railgun_damage'),
    'bfg': ('bfg_damage', 'bot_bfg_damage'),
}

def player_bot_config_key(name: str) -> str:
    return ('balance_' if name in BY_NAME else 'extra_damage_') + name


def mirror_bot_damage(settings: dict) -> dict:
    """Apply checked 'same as player' without destroying saved bot-only tuning.

    For a player value with a real numeric field, bot damage is emitted with
    that same absolute value. If player damage is pass-through (Game), the bot
    is also pass-through; we cannot know/force a hidden game default.
    """
    result = dict(settings)
    for weapon, (player, bot) in BOT_DAMAGE_PAIRS.items():
        if str(settings.get('bot_same_' + weapon, '0')).lower() not in ('1','true','yes'):
            continue
        if bot not in BY_NAME and result.get('balance_profile', PROFILE_CLASSIC) != PROFILE_CLASSIC:
            continue
        pkey = player_bot_config_key(player)
        bkey = player_bot_config_key(bot)
        player_is_extra = player not in BY_NAME
        if player_is_extra:
            raw = str(result.get(pkey, '')).strip()
            use_game = str(result.get('extra_damage_use_game_' + player, 0 if raw else 1)).lower() in ('1','true','yes')
            if use_game or not raw:
                # No verified game-side value is known: avoid inventing a value.
                if bot not in BY_NAME:
                    result['extra_damage_use_game_' + bot] = 1
                continue
            actual = raw
        else:
            actual = str(result.get(pkey, BY_NAME[player].default))
        result[bkey] = actual
        if bot not in BY_NAME:
            result['extra_damage_use_game_' + bot] = 0
    if str(settings.get('bot_same_shotgun', '0')).lower() in ('1','true','yes'):
        result['balance_sk_bot_shotgun_count'] = result.get('balance_sk_shotgun_count', BY_NAME['sk_shotgun_count'].default)
    return result


EXTRA_DAMAGE_DEFAULTS = {'extra_damage_' + name: '' for name in CLASSIC_EXTRA_DAMAGE}


RESPAWN_DEFAULTS = {
    'respawn_weapon_enabled': 0,
    'respawn_weapon_cvar': 'weapon_respawn',
    'respawn_weapon_seconds': '7',
    'respawn_item_enabled': 0,
    'respawn_item_cvar': 'item_respawn',
    'respawn_item_seconds': '6',
    'respawn_item_use_defaults': 1,
    'respawn_imported_from': '',
}
RESPAWN_PRESET = {
    **RESPAWN_DEFAULTS,
    'respawn_weapon_enabled': 1,
    'respawn_item_enabled': 1,
    'respawn_item_use_defaults': 0,
}


# These remaining values are design-intent only and need a game DLL modification.
WISH_DEFAULTS = {
    'wish_shotgun_fire_rate_percent': '115',
    'wish_health_decay_floor': '100',
    'wish_health_decay_hp_per_second': '1',
}


def balanced_starters_preset() -> dict[str, str | int]:
    """Preferred values for supported cvars only (unlisted use source defaults)."""
    overrides = {
        'sk_start_blaster': 0, 'sk_start_shotgun': 1, 'sk_start_machinegun': 1,
        'sk_start_bullets': 60, 'sk_start_shells': 15,
        'sk_start_health': 150, 'sk_max_health': 150,
        'sk_machinegun_damage': 7, 'sk_bot_machinegun_damage': 7,
        'sk_shotgun_damage': 9, 'sk_bot_shotgun_damage': 9,
        'sk_no_bfg': 0, 'sk_no_pent': 0,
        'use_safety': 1, 'safety_time': 3,
    }
    return {'balance_enabled': 1, 'balance_profile': PROFILE_CLASSIC, 'start_weapon': '4',
            **{BALANCE_KEY_PREFIX + s.name: overrides.get(s.name, s.default) for s in SPECS},
            **RESPAWN_PRESET, **EXTRA_DAMAGE_DEFAULTS, **WISH_DEFAULTS}


def default_balanced_settings() -> dict[str, str | int | float]:
    return {'balance_enabled': 0, 'balance_profile': PROFILE_CLASSIC, 'start_weapon': '4', **{BALANCE_KEY_PREFIX + s.name: s.default for s in SPECS}, **RESPAWN_DEFAULTS, **EXTRA_DAMAGE_DEFAULTS, **WISH_DEFAULTS}


def _strict_value(s: BalanceSetting, raw: object) -> str:
    if isinstance(raw, bool):
        raw = int(raw)
    try:
        if s.kind == 'float':
            parsed = float(raw)
            if not (s.minimum <= parsed <= s.maximum):
                raise ValueError()
            # Avoid inf/nan and scientific notation if possible.
            return format(parsed, '.4f').rstrip('0').rstrip('.') if parsed != 0 else '0'
        # Reject accidental integer truncation of floats like 7.8.
        if not isinstance(raw, int) and not str(raw).strip().lstrip('+-').isdigit():
            raise ValueError()
        n = int(raw)
        if not (s.minimum <= n <= s.maximum):
            raise ValueError()
        return str(n)
    except (ValueError, TypeError, OverflowError):
        raise ValueError(f'{s.label}: enter a number from {s.minimum:g} to {s.maximum:g}.') from None


# Weapon IDs are the numeric values in the original Paul.cfg start_weapon selector.
# This is independent of start_* toggles and must point to a granted weapon.
WEAPON_ID_TO_KEY = {
    '1': 'blaster', '2': 'shotgun', '3': 'sshotgun', '4': 'machinegun',
    '5': 'chaingun', '6': 'grenadelauncher', '7': 'rocketlauncher',
    '8': 'hyperblaster', '9': 'railgun', '10': 'bfg',
}
# Favor practical base-game starters when correcting an incompatible selection.
PREFERRED_START_ORDER = ('machinegun', 'shotgun', 'blaster', 'sshotgun',
                         'chaingun', 'rocketlauncher', 'railgun',
                         'grenadelauncher', 'hyperblaster', 'bfg')


def resolved_start_weapon(settings: dict) -> str:
    """Resolve a held weapon that is actually granted by the starting kit.

    A stale start_weapon code (e.g. 4 / machinegun while start_machinegun=0)
    previously led to a defenseless spawn. Never issue that combination.
    """
    available = {
        weapon for weapon in WEAPON_ID_TO_KEY.values()
        if str(settings.get('balance_sk_start_'+weapon,
                            BY_NAME['sk_start_'+weapon].default)) in ('1', 'True', 'true')
    }
    if not available:
        raise ValueError('No starting weapons are selected. In Weapon Roster, enable "Start with" for at least one weapon, or click "Restore safe weapons".')
    requested = str(settings.get('start_weapon', '4'))
    if requested not in {'0', *WEAPON_ID_TO_KEY}:
        raise ValueError('Invalid starting weapon selection.')
    if requested in WEAPON_ID_TO_KEY and WEAPON_ID_TO_KEY[requested] in available:
        return requested
    preferred = next((key for key in PREFERRED_START_ORDER if key in available), None)
    return next(code for code, key in WEAPON_ID_TO_KEY.items() if key == preferred)


def safe_weapon_roster() -> dict[str, str | int]:
    """Recover a proven classic shotgun+machinegun loadout and re-enable all pickups."""
    changes: dict[str, str | int] = {'balance_enabled': 1, 'start_weapon': '4',
                                     'balance_sk_start_bullets': 60,
                                     'balance_sk_start_shells': 20}
    for weapon in WEAPON_ID_TO_KEY.values():
        changes['balance_sk_start_'+weapon] = int(weapon in ('shotgun', 'machinegun'))
    for spec in SPECS:
        if spec.name.startswith('sk_no_'):
            changes[BALANCE_KEY_PREFIX+spec.name] = 0
    return changes


WEAPON_MODE_DEFAULT = 'Default Arsenal'
WEAPON_MODE_CUSTOM = 'Customize Arsenal'
WEAPON_MODE_SINGLE = 'Single-weapon'

_CUSTOM_MODE_NAMES = {
    'customize arsenal', 'custom arsenal', 'custom', 'balanced', 'balanced arsenal',
}
_LEGACY_NORMAL_MODES = {'normal arsenal', 'normal', 'default'}


def _mode_text(value: object) -> str:
    return ' '.join(str(value or '').strip().casefold().replace('_', ' ').replace('-', ' ').split())


def _truthy_setting(value: object) -> bool:
    return str(value).strip().lower() in ('1', 'true', 'yes')


def is_single_weapon_mode(value: object) -> bool:
    """True for Single-weapon and older one-gun labels."""
    folded = _mode_text(value)
    compact = folded.replace(' ', '')
    return folded in {'single weapon', 'one gun challenge', 'one gun', 'onegun'} or compact in {
        'singleweapon', 'onegun', 'onegunchallenge',
    }


def migrate_weapon_mode(value: object, balance_enabled: object = 0) -> str:
    """Map a saved arsenal label onto the three current choices.

    One-gun labels become Single-weapon. Normal arsenal with the old custom
    gameplay gate on becomes Customize Arsenal. Normal arsenal with that gate
    off, plus missing and unknown labels, becomes Default Arsenal.
    """
    folded = _mode_text(value)
    if not folded:
        return WEAPON_MODE_DEFAULT
    if is_single_weapon_mode(value):
        return WEAPON_MODE_SINGLE
    if folded in _CUSTOM_MODE_NAMES:
        return WEAPON_MODE_CUSTOM
    if folded == 'default arsenal':
        return WEAPON_MODE_DEFAULT
    if folded in _LEGACY_NORMAL_MODES and _truthy_setting(balance_enabled):
        return WEAPON_MODE_CUSTOM
    return WEAPON_MODE_DEFAULT


def custom_balance_enabled(settings: dict) -> bool:
    """Whether this match writes the custom weapon and pickup balance.

    Customize Arsenal always writes it. Default Arsenal does not.
    Single-weapon keeps the saved gate for the non-roster balance lines.
    A missing mode, or the old Normal arsenal label, still follows that gate.
    """
    if 'weapon_mode' not in settings or str(settings.get('weapon_mode') or '').strip() == '':
        return _truthy_setting(settings.get('balance_enabled', 0))
    raw = settings.get('weapon_mode')
    folded = _mode_text(raw)
    if folded in _CUSTOM_MODE_NAMES:
        return True
    if folded == 'default arsenal':
        return False
    if is_single_weapon_mode(raw) or folded in _LEGACY_NORMAL_MODES:
        return _truthy_setting(settings.get('balance_enabled', 0))
    return False


def balance_config_lines(settings: dict) -> list[str]:
    """Return whitelisted gameplay commands when global customization is enabled."""
    if not custom_balance_enabled(settings):
        return []
    profile = settings.get('balance_profile', PROFILE_CLASSIC)
    if profile not in PROFILES:
        raise ValueError('Invalid gameplay config profile.')
    settings = mirror_bot_damage(settings)
    # In single-weapon mode the normal weapon roster is saved but inactive.
    onegun = is_single_weapon_mode(settings.get('weapon_mode'))
    actual_weapon = None if onegun else resolved_start_weapon(settings)
    lines = ['// PocketBot gameplay balance, powered by Eraser Ultra, '+ profile + '.',
             '// Shotgun fire rate and spawn HP decay may require a custom game DLL.']
    for spec in SPECS:
        if onegun and (spec.name.startswith('sk_start_') or spec.name.startswith('sk_no_')):
            continue
        key = BALANCE_KEY_PREFIX + spec.name
        value = _strict_value(spec, settings.get(key, spec.default))
        name = profile_cvar(spec, profile)
        if name is not None:
            lines.append(f'set {name} "{value}"')
    if profile == PROFILE_CLASSIC and not onegun:
        # Keep the selected held weapon in sync with starting inventory.
        lines.append(f'set start_weapon "{actual_weapon}"')
    if profile == PROFILE_CLASSIC:
        for name in sorted(CLASSIC_EXTRA_DAMAGE):
            raw = str(settings.get('extra_damage_' + name, '')).strip()
            # Existing saved configs without the switch retain their old behavior.
            default_use_game = 0 if raw else 1
            use_game = str(settings.get('extra_damage_use_game_' + name, default_use_game)) in ('1','true','True')
            if use_game:
                continue
            if not raw:
                raise ValueError(f'{name}: enter a custom damage value, or select Use game setting.')
            if not raw.isascii() or not raw.isdigit() or len(raw) > 4 or not 0 <= int(raw) <= 2000:
                raise ValueError(f'{name}: enter whole-number damage 0–2000, or leave blank.')
            lines.append(f'set {name} "{int(raw)}"')
    lines.extend(render_respawn_override(settings))
    return lines

# Ammo amounts for a one-gun start. Classic configs use unprefixed names.
# The PocketBot DLL reads the sk_ names, which the 0.48 profile writes.
ONEGUN_AMMO = {
    'blaster': None, 'shotgun': ('shells', 30), 'sshotgun': ('shells', 40),
    'machinegun': ('bullets', 160), 'chaingun': ('bullets', 200),
    'grenadelauncher': ('grenades', 35), 'rocketlauncher': ('rockets', 35),
    'hyperblaster': ('cells', 160), 'railgun': ('slugs', 35),
    'bfg': ('cells', 200),
}

# Player and bot cvars the PocketBot DLL actually reads. One hit is 1000,
# which still kills through armor and a megahealth.
INSTAGIB_HIT = '1000'
INSTAGIB_DAMAGE = {
    'blaster': ('sk_blaster_damage', 'sk_bot_blaster_damage'),
    'shotgun': ('sk_shotgun_damage', 'sk_bot_shotgun_damage'),
    'sshotgun': ('sk_sshotgun_damage', 'sk_bot_sshotgun_damage'),
    'machinegun': ('sk_machinegun_damage', 'sk_bot_machinegun_damage'),
    'chaingun': ('sk_chaingun_damage', 'sk_bot_chaingun_damage'),
    'grenadelauncher': ('sk_grenade_damage', 'sk_bot_grenade_damage'),
    'rocketlauncher': (
        'sk_rocket_damage', 'sk_rocket_damage2', 'sk_rocket_rdamage',
        'sk_bot_rocket_damage', 'sk_bot_rocket_damage2', 'sk_bot_rocket_rdamage',
    ),
    'hyperblaster': ('sk_hyperblaster_damage', 'sk_bot_hyperblaster_damage'),
    'railgun': ('sk_railgun_damage', 'sk_bot_railgun_damage'),
    'bfg': ('sk_bfg_damage', 'sk_bot_bfg_damage'),
}

def instagib_config_lines(settings: dict) -> list[str]:
    """One-hit damage for the weapons already selected. Written last so it wins."""
    onegun = is_single_weapon_mode(settings.get('weapon_mode'))
    if onegun:
        code = onegun_weapon_code(settings)
        chosen = WEAPON_ID_TO_KEY[code]
        weapons = (chosen,)
    else:
        code = '0'
        chosen = ''
        weapons = tuple(INSTAGIB_DAMAGE)
    lines = [
        '// Instagib: the selected weapons kill in one hit. Runes are off so a resist rune cannot soak the shot.',
        'set use_runes "0"',
    ]
    if onegun:
        # use_onegun 1 is the DLL's random-gun code. The chosen id keeps that gun.
        lines.append(f'set use_onegun "{code}"')
        lines.append(f'set sk_start_weapon "{code}"')
        for weapon in WEAPON_ID_TO_KEY.values():
            lines.append(f'set sk_start_{weapon} "{1 if weapon == chosen else 0}"')
        for weapon in WEAPON_ID_TO_KEY.values():
            if 'sk_no_' + weapon in BY_NAME:
                lines.append(f'set sk_no_{weapon} "{0 if weapon == chosen else 1}"')
        ammo = ONEGUN_AMMO[chosen]
        if ammo:
            ammo_key, amount = ammo
            lines.append(f'set sk_start_{ammo_key} "{amount}"')
    for weapon in weapons:
        for cvar in INSTAGIB_DAMAGE[weapon]:
            lines.append(f'set {cvar} "{INSTAGIB_HIT}"')
    return lines


def throwable_grenade_config_lines(settings: dict) -> list[str]:
    """Hand-grenade throw. Single-weapon always suppresses it.

    The arena checkbox does the same for Default and Customize. Grenade
    launcher ammo stays when that gun is a starting weapon.
    """
    single = is_single_weapon_mode(settings.get('weapon_mode'))
    option = _truthy_setting(settings.get('no_throw_grenades', 0))
    if not single and not option:
        return ['set pb_no_handgrenade "0"']
    lines = ['set pb_no_handgrenade "1"']
    keep_ammo = False
    if single:
        code = str(settings.get('onegun_weapon', '4'))
        keep_ammo = WEAPON_ID_TO_KEY.get(code) == 'grenadelauncher'
        if keep_ammo:
            amount = ONEGUN_AMMO['grenadelauncher'][1]
            lines.append(f'set start_grenades "{amount}"')
            lines.append(f'set sk_start_grenades "{amount}"')
    elif custom_balance_enabled(settings) and _truthy_setting(
            settings.get('balance_sk_start_grenadelauncher', 0)):
        keep_ammo = True
    if not keep_ammo:
        lines.append('set start_grenades "0"')
        lines.append('set sk_start_grenades "0"')
    return lines


def onegun_weapon_code(settings: dict) -> str:
    code = str(settings.get('onegun_weapon', '4'))
    if code not in WEAPON_ID_TO_KEY:
        raise ValueError('Choose a supported weapon for Single-weapon.')
    return code


def onegun_config_lines(settings: dict) -> list[str]:
    """Single-weapon kit. 0.48 writes sk_ names; classic writes the Paul.cfg names."""
    profile = settings.get('balance_profile', PROFILE_CLASSIC)
    if profile not in PROFILES:
        raise ValueError('Invalid gameplay config profile.')
    code = onegun_weapon_code(settings)
    chosen = WEAPON_ID_TO_KEY[code]
    prefix = 'sk_' if profile == PROFILE_048 else ''
    lines = [f'// Single-weapon: {chosen}. The saved weapon roster is left unchanged.',
             f'set {prefix}start_weapon "{code}"']
    for weapon in WEAPON_ID_TO_KEY.values():
        lines.append(f'set {prefix}start_{weapon} "{1 if weapon == chosen else 0}"')
    # Ban other world weapon pickups. Blaster has no no_blaster cvar.
    for weapon in WEAPON_ID_TO_KEY.values():
        if 'sk_no_'+weapon in BY_NAME:
            lines.append(f'set {prefix}no_{weapon} "{0 if weapon == chosen else 1}"')
    ammo = ONEGUN_AMMO[chosen]
    if ammo:
        ammo_key, amount = ammo
        lines.append(f'set {prefix}start_{ammo_key} "{amount}"')
    return lines
