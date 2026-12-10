"""PocketBot campaign launch: isolated cfg + args (config files only)."""
from __future__ import annotations

from datetime import datetime
from pathlib import Path
import json
import random
import re
import shutil

from loadouts_cfg import safe_map_token
from bot_roster import Bot, name_from_skin

CONFIG_NAME = 'eu_pocketbot.cfg'
_TOKEN = re.compile(r'[A-Za-z0-9_][A-Za-z0-9_.-]{0,59}\Z')
_MOD = re.compile(r'[A-Za-z0-9_][A-Za-z0-9_ .-]{0,79}\Z')
_SKIN = re.compile(r'^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$')

OFFICIAL_Q2_SKINS = (
    'male/grunt', 'male/cipher', 'male/flak', 'male/pointman', 'male/major', 'male/recon',
    'female/athena', 'female/venus', 'female/brianna', 'female/stiletto', 'female/jezebel',
    'cyborg/oni911', 'cyborg/ps9000', 'cyborg/tyr574',
)

DF_NO_FALLING = 8
DF_INSTANT_ITEMS = 16
DF_NO_FRIENDLY_FIRE = 256
DF_ALLOW_EXIT = 4096  # required: hybrid DM blocks changelevel without this bit

DIFFICULTY_LABELS = (
    '0 — Easy',
    '1 — Medium',
    '2 — Hard',
    '3 — Nightmare',
)

DEFAULT_PREFS = {
    'pocketbot_mod': 'pocketbot',
    'map': 'base1',
    'skill': 1,  # campaign / Strogg difficulty (vanilla Quake II skill)
    'pb_squad_skill': 1,  # Eraser companions
    'pb_rescue_skill': 1,  # freed prisoners
    'pb_enemy_skill': 0,  # hostile bots start on Easy
    'pb_enemy_num': 10,  # beelzabubs per level
    'pb_enemy_leash': 2,  # tether level 1–10 (same scale as squad; ×200 units)
    'pb_enemy_lives': 3,  # each enemy spawns this many times (0 = unlimited)
    'pb_enemy_health': 50,  # absolute HP; 0 = invulnerable
    'pb_enemy_pickup': 0,  # 1 = enemies may pick up weapons and items
    'bot_num': 3,
    'maxclients': 32,  # hard client-slot ceiling (humans + all bots)
    'bot_free_clients': 1,  # seats reserved for human players
    'pb_max_deployed_squad': 0,  # 0 = unlimited companions out of pocket
    'pb_max_deployed_rescue': 10,  # max rescues out at once; extras auto-stow
    'friendly_fire': 0,  # 0 = off (DF_NO_FRIENDLY_FIRE); PocketBot allies use OnSameTeam
    'no_falling_damage': 0,
    'pb_no_handgrenade': 0,  # 1 = cannot throw grenades; launcher ammo stays
    'pb_leash_level': 3,
    'pb_tether_breach_time': 7,
    'pb_rescue': 1,  # 0 = squad only; map actors stay as the campaign placed them
    'pb_bot_rescue': 0,  # 1 = companions / freed rescues can free prisoners
    'pb_rescue_lives': 1,
    'pb_rescue_health': 100,  # absolute HP; 0 = invulnerable
    'pb_rescue_inject_min': 3,  # 0 = off; ensure at least N prisoners per map
    'pb_rescue_mode': 'soldier',  # derived: soldier (Quake2 defaults) | fun (custom pool)
    'pb_rescue_skins': 'male/grunt',
    'pb_rescue_names': '',  # empty = DLL built-in callsign pool
    'pb_human_items': 1,  # bots yield weapons/ammo near living humans
    'pb_carry_default': 16,
    'companion_scope': 'Q2_Official_bots.cfg',  # SCOPE_BY_MODEL or preset *.cfg name
    'companion_models': [],  # selected model names
    'companion_skins': [],  # selected model/skin paths
    'rescue_scope': 'Quake2 defaults',  # Quake2 defaults | Select by model | *.cfg
    'rescue_models': [],
    'rescue_skins': [],  # custom appearance pool when not Quake2 defaults
    'enemy_scope': 'Select by model',
    'enemy_models': ['beelzabub'],
    'enemy_skins': ['beelzabub/beelzabub'],
    'companion_list_expanded': 0,
    'rescue_list_expanded': 0,
    'enemy_list_expanded': 0,
    'include_ctf_by_default': 0,  # auto-check ctf_* skins when a model is selected
    'apply_companions': 1,
    'apply_loadouts': 1,
    # Campaign key names written into eu_pocketbot.cfg. Empty leaves that action unbound.
    'bind_leash_down': '-',
    'bind_leash_up': '+',
    'bind_all_one': 'o',
    'bind_all_toggle': 'p',
    'bind_rescue_one': 'k',
    'bind_rescue_toggle': 'l',
    'bind_squad_one': 'n',
    'bind_squad_toggle': 'm',
    'bind_keys_retired': [],
}


# pref key, default key, console command, section title, field label
BIND_ACTIONS = (
    ('bind_leash_down', '-', 'pb_leash_down', 'Tether length', 'Shorten'),
    ('bind_leash_up', '+', 'pb_leash_up', 'Tether length', 'Lengthen'),
    ('bind_all_one', 'o', 'pb_deploy', 'All Pocketbots', 'Deploy 1 bot'),
    ('bind_all_toggle', 'p', 'pb_pokeball', 'All Pocketbots', 'Deploy/Recall all'),
    ('bind_rescue_one', 'k', 'pb_deploy_rescue', 'Rescued Bots', 'Deploy 1 bot'),
    ('bind_rescue_toggle', 'l', 'pb_rescues', 'Rescued Bots', 'Deploy/Recall all'),
    ('bind_squad_one', 'n', 'pb_deploy_companion', 'Squad Companions', 'Deploy 1 bot'),
    ('bind_squad_toggle', 'm', 'pb_companions', 'Squad Companions', 'Deploy/Recall all'),
)

_BIND_KEY = re.compile(r"^[A-Za-z0-9_+\-=\[\]\\,./'`]{1,32}\Z")

_TK_KEY_NAMES = {
    'minus': '-',
    'plus': '+',
    'equal': '=',
    'space': 'SPACE',
    'Return': 'ENTER',
    'BackSpace': 'BACKSPACE',
    'Tab': 'TAB',
    'Up': 'UPARROW',
    'Down': 'DOWNARROW',
    'Left': 'LEFTARROW',
    'Right': 'RIGHTARROW',
    'Insert': 'INS',
    'Delete': 'DEL',
    'Prior': 'PGUP',
    'Next': 'PGDN',
    'Home': 'HOME',
    'End': 'END',
    'Caps_Lock': 'CAPSLOCK',
    'Num_Lock': 'NUMLOCK',
    'Scroll_Lock': 'SCROLLOCK',
    'Pause': 'PAUSE',
    'semicolon': 'SEMICOLON',
    'comma': ',',
    'period': '.',
    'slash': '/',
    'backslash': '\\',
    'bracketleft': '[',
    'bracketright': ']',
    'quoteright': "'",
    'quoteleft': '`',
    'KP_Add': 'KP_PLUS',
    'KP_Subtract': 'KP_MINUS',
    'KP_Multiply': 'KP_MULT',
    'KP_Divide': 'KP_SLASH',
    'KP_Enter': 'KP_ENTER',
    'KP_Decimal': 'KP_DEL',
    'KP_Insert': 'KP_INS',
    'KP_Delete': 'KP_DEL',
    'KP_Home': 'KP_HOME',
    'KP_End': 'KP_END',
    'KP_Prior': 'KP_PGUP',
    'KP_Next': 'KP_PGDN',
    'KP_Up': 'KP_UPARROW',
    'KP_Down': 'KP_DOWNARROW',
    'KP_Left': 'KP_LEFTARROW',
    'KP_Right': 'KP_RIGHTARROW',
    'KP_Begin': 'KP_5',
    'KP_0': 'KP_INS',
    'KP_1': 'KP_END',
    'KP_2': 'KP_DOWNARROW',
    'KP_3': 'KP_PGDN',
    'KP_4': 'KP_LEFTARROW',
    'KP_5': 'KP_5',
    'KP_6': 'KP_RIGHTARROW',
    'KP_7': 'KP_HOME',
    'KP_8': 'KP_UPARROW',
    'KP_9': 'KP_PGUP',
}


def normalize_bind_key(value, default: str = '') -> str:
    """A Quake II bind token. Blank stays blank. Anything else falls back."""
    text = str(value or '').strip()
    if not text:
        return ''
    if len(text) == 1 and text.isalpha():
        text = text.lower()
    if _BIND_KEY.fullmatch(text):
        return text
    return default


def quake_key_from_event(event) -> str:
    """Map a tk key or mouse event to a Quake II bind name. Empty means ignore."""
    keysym = getattr(event, 'keysym', '') or ''
    if keysym in ('Shift_L', 'Shift_R', 'Control_L', 'Control_R', 'Alt_L', 'Alt_R', 'Escape'):
        return ''
    if keysym in _TK_KEY_NAMES:
        return _TK_KEY_NAMES[keysym]
    if len(keysym) >= 2 and keysym[0] == 'F' and keysym[1:].isdigit():
        number = int(keysym[1:])
        if 1 <= number <= 12:
            return f'F{number}'
    if len(keysym) == 1:
        return normalize_bind_key(keysym.lower(), '')
    num = getattr(event, 'num', None)
    if num == 2:
        return 'MOUSE2'
    if num == 3:
        return 'MOUSE3'
    if num == 4:
        return 'MWHEELUP'
    if num == 5:
        return 'MWHEELDOWN'
    delta = getattr(event, 'delta', 0) or 0
    if delta > 0:
        return 'MWHEELUP'
    if delta < 0:
        return 'MWHEELDOWN'
    return ''


def control_bind_lines(prefs: dict | None) -> list[str]:
    """Binds for the campaign controls. Keys no longer used are unbound first."""
    prefs = prefs or {}
    assigned: list[tuple[str, str]] = []
    used: set[str] = set()
    for pref_key, default, command, _section, _label in BIND_ACTIONS:
        key = normalize_bind_key(prefs.get(pref_key, default), default)
        if not key or key in used:
            continue
        used.add(key)
        assigned.append((key, command))
    lengthen = next((key for key, command in assigned if command == 'pb_leash_up'), '')
    if lengthen == '+':
        used.add('=')
    owned = {default for _pref, default, _command, _section, _label in BIND_ACTIONS}
    owned.add('=')
    retired = prefs.get('bind_keys_retired') or []
    if isinstance(retired, (list, tuple)):
        for item in retired:
            token = normalize_bind_key(item, '')
            if token:
                owned.add(token)
    lines = [f'unbind {key}' for key in sorted(owned - used)]
    lines.extend(f'bind {key} "{command}"' for key, command in assigned)
    if lengthen == '+':
        lines.append('bind = "pb_leash_up"')
    lines.append('bind F11 "status"')
    hint = ' '.join(f'{key} {command}' for key, command in assigned)
    lines.append(f'echo "PocketBot controls: {hint}"')
    return lines


def skill_from_label(label: str) -> int:
    try:
        return max(0, min(3, int(str(label).strip()[0])))
    except (ValueError, IndexError):
        return 1


def clamp_skill(value, default: int = 1) -> int:
    try:
        return max(0, min(3, int(value)))
    except (TypeError, ValueError):
        return default


def clamp_int(value, lo: int, hi: int, default: int) -> int:
    try:
        return max(lo, min(hi, int(value)))
    except (TypeError, ValueError):
        return default


def migrate_bot_skill_prefs(prefs: dict) -> dict:
    """Copy legacy single skill into role skills when upgrading prefs."""
    legacy = clamp_skill(prefs.get('skill', 1))
    for key in ('pb_squad_skill', 'pb_rescue_skill', 'pb_enemy_skill'):
        if key not in prefs:
            prefs[key] = legacy
        else:
            prefs[key] = clamp_skill(prefs.get(key), legacy)
    prefs['skill'] = clamp_skill(prefs.get('skill', 1))
    return prefs


def dmflags_for_prefs(prefs: dict) -> int:
    """Build campaign dmflags.

    Always includes DF_ALLOW_EXIT so level exits work under deathmatch+pocketbots.
    Friendly fire is off by default (DF_NO_FRIENDLY_FIRE). Instant items match
    typical Q2 SP pickup feel. Optional no-falling-damage bit.
    """
    flags = DF_ALLOW_EXIT | DF_INSTANT_ITEMS
    if not int(prefs.get('friendly_fire', 0)):
        flags |= DF_NO_FRIENDLY_FIRE
    if int(prefs.get('no_falling_damage', 0)):
        flags |= DF_NO_FALLING
    return flags


def build_spawn_roster(pool: list[Bot], bot_num: int, *, limit: int = 32) -> list[Bot]:
    """Build the bots.cfg list for a launch.

    Enabled bots are the selection pool. The DLL picks randomly up to
    bot_num; we also shuffle the written order each launch so consecutive
    starts don't look identical if the RNG were biased. When bot_num exceeds
    the pool we append uniquely named clones (same skin/attrs).
    PocketBot stays capped at 32. Eraser matches pass a higher limit.
    """
    enabled = [b for b in pool if b.enabled]
    cap = max(0, int(limit))
    want = max(0, min(cap, int(bot_num)))
    if want < 1:
        return []
    roster = [Bot(b.name, b.skin, b.attrs, True, b.ping) for b in enabled]
    random.shuffle(roster)
    if not roster or want <= len(roster):
        return roster

    used = {b.name.casefold() for b in roster}
    i = 0
    while len(roster) < want:
        src = enabled[i % len(enabled)]
        i += 1
        name = name_from_skin(src.skin, used)
        used.add(name.casefold())
        roster.append(Bot(name, src.skin, src.attrs, True, src.ping))
    return roster


def probe_token(value: str, what: str) -> str:
    candidate = str(value).strip()
    if not _TOKEN.fullmatch(candidate):
        raise ValueError(f'{what} must be a simple name (letters, numbers, underscore, dash or period).')
    return candidate


def probe_mod(mod: str) -> str:
    name = str(mod).strip()
    if not _MOD.fullmatch(name) or name in ('.', '..'):
        raise ValueError('Mod must be one folder inside the Quake II game directory.')
    return name


def sanitize_skin_list(raw: str) -> str:
    parts = []
    for piece in re.split(r'[;,]', str(raw)):
        skin = piece.strip()
        if not skin:
            continue
        if not _SKIN.fullmatch(skin):
            raise ValueError(f'Invalid rescue skin: {skin!r}')
        parts.append(skin)
    if not parts:
        return 'male/grunt'
    return ';'.join(parts[:32])


def detect_pocketbot_mods(game_root: Path) -> list[str]:
    """Prefer folders that look like PocketBot (name or loadouts.cfg)."""
    root = Path(game_root)
    if not root.is_dir():
        return []
    named = []
    with_loadouts = []
    other = []
    for path in sorted(root.iterdir(), key=lambda p: p.name.casefold()):
        if not path.is_dir():
            continue
        name = path.name
        if Path(name).name != name:
            continue
        has_loadouts = (path / 'loadouts.cfg').is_file()
        looks_named = 'pocket' in name.casefold()
        if looks_named:
            named.append(name)
        elif has_loadouts:
            with_loadouts.append(name)
        else:
            other.append(name)
    # Named first, then loadouts-bearing, then everything (for combobox completeness).
    ordered = list(dict.fromkeys(named + with_loadouts + other))
    return ordered


def lithium_off_lines(*, include_runes: bool = True) -> list[str]:
    """Lithium extras stay off until the launcher grows controls for them.

    Capture the Flag still receives the grapple weapon in the game DLL.
    """
    lines = [
        '// Lithium extras off. CTF still gets the grapple weapon.',
        'set use_hook "0"',
        'set sk_hook_offhand "0"',
        'set grapple "0"',
        'set use_lithiumrunes "0"',
        'set use_packs "0"',
        'set use_lasers "0"',
    ]
    if include_runes:
        lines.insert(1, 'set use_runes "0"')
    return lines


def pocketbot_config(prefs: dict, bot_num: int, lithium: dict | None = None) -> str:
    leash = max(1, min(10, int(prefs.get('pb_leash_level', 3))))
    breach = max(0, int(prefs.get('pb_tether_breach_time', 7)))
    rescue_on = 1 if int(prefs.get('pb_rescue', 1) or 0) else 0
    bot_rescue = 1 if int(prefs.get('pb_bot_rescue', 0) or 0) else 0
    lives = max(0, int(prefs.get('pb_rescue_lives', 1)))
    health = max(0, min(9999, int(prefs.get('pb_rescue_health', 100))))
    inject_min = max(0, min(16, int(prefs.get('pb_rescue_inject_min', 3))))
    carry = max(0, int(prefs.get('pb_carry_default', 16)))
    skill = clamp_skill(prefs.get('skill', 1))
    squad_skill = clamp_skill(prefs.get('pb_squad_skill', skill))
    rescue_skill = clamp_skill(prefs.get('pb_rescue_skill', skill))
    enemy_skill = clamp_skill(prefs.get('pb_enemy_skill', 0), 0)
    enemy_num = clamp_int(prefs.get('pb_enemy_num', 10), 0, 16, 10)
    enemy_leash = clamp_int(prefs.get('pb_enemy_leash', 2), 1, 10, 2)
    enemy_lives = clamp_int(prefs.get('pb_enemy_lives', 3), 0, 99, 3)
    enemy_health = max(0, min(9999, int(prefs.get('pb_enemy_health', 50))))
    enemy_pickup = 1 if int(prefs.get('pb_enemy_pickup', 0) or 0) else 0
    dmflags = dmflags_for_prefs(prefs)
    rescue_scope = str(prefs.get('rescue_scope', 'Quake2 defaults')).strip()
    mode = str(prefs.get('pb_rescue_mode', 'soldier')).casefold()
    # Quake2 defaults → stock. Select by model / *.cfg (or fun mode) → custom pool.
    # Prefer scope over a stale soldier mode so a selected preset is not ignored.
    use_custom = (
        rescue_scope != 'Quake2 defaults'
        and (mode == 'fun' or rescue_scope == 'Select by model' or rescue_scope.endswith('_bots.cfg')
             or rescue_scope.endswith('.cfg'))
    )
    if use_custom:
        skins = sanitize_skin_list(prefs.get('pb_rescue_skins', 'male/grunt'))
    else:
        skins = 'male/grunt'
    bot_num = max(0, min(32, int(bot_num)))
    free_clients = clamp_int(prefs.get('bot_free_clients', 1), 1, 16, 1)
    max_squad = clamp_int(prefs.get('pb_max_deployed_squad', 0), 0, 32, 0)
    max_rescue = clamp_int(prefs.get('pb_max_deployed_rescue', 10), 0, 32, 10)
    rescue_names = str(prefs.get('pb_rescue_names', '')).replace('"', '').replace('\n', ' ').strip()
    human_items = 1 if int(prefs.get('pb_human_items', 1)) else 0
    use_loadouts = 1 if int(prefs.get('apply_loadouts', 1)) else 0
    no_handgrenade = 1 if int(prefs.get('pb_no_handgrenade', 0) or 0) else 0
    body = [
        '// PocketBot campaign launch (launcher-owned; not a DLL patch).',
        'set pocketbots 1',
        f'set bot_num {bot_num}',
        f'set bot_free_clients {free_clients}',
        f'set pb_max_deployed_squad {max_squad}',
        f'set pb_max_deployed_rescue {max_rescue}',
        'set use_mapqueue 0',
        f'set skill {skill}',
        f'set pb_squad_skill {squad_skill}',
        f'set pb_rescue_skill {rescue_skill}',
        f'set pb_enemy_skill {enemy_skill}',
        f'set pb_enemy_num {enemy_num}',
        f'set pb_enemy_leash {enemy_leash}',
        f'set pb_enemy_lives {enemy_lives}',
        f'set pb_enemy_health {enemy_health}',
        f'set pb_enemy_pickup {enemy_pickup}',
        f'set dmflags {dmflags}',
        f'set pb_leash_level {leash}',
        f'set pb_tether_breach_time {breach}',
        f'set pb_rescue {rescue_on}',
        f'set pb_bot_rescue {bot_rescue}',
        f'set pb_rescue_lives {lives}',
        f'set pb_rescue_health {health}',
        f'set pb_rescue_inject_min {inject_min}',
        f'set pb_rescue_skins "{skins}"',
        f'set pb_rescue_names "{rescue_names}"',
        f'set pb_human_items {human_items}',
        f'set pb_carry_default {carry}',
        f'set pb_loadout {use_loadouts}',
        f'set pb_no_handgrenade {no_handgrenade}',
    ]
    if lithium is None:
        body.extend(lithium_off_lines())
    else:
        from lithium import lithium_config_lines
        body.extend(lithium_config_lines(lithium))
    body.extend(control_bind_lines(prefs))
    from core import client_config_lines
    body.extend(client_config_lines(prefs))
    body.append('')
    return '\n'.join(body)


def looks_like_kmquake2(exe: Path) -> bool:
    """PocketBot ships as a KMQuake2 game DLL; Yamagi/other engines often crash."""
    name = Path(exe).name.casefold()
    return 'kmquake' in name or name in ('quake2.exe',)


def pocketbot_args(exe: Path, mod: str, map_name: str, *, skill: int = 1,
                   bot_num: int = 0, maxclients: int | None = None, dmflags: int | None = None,
                   prefs: dict | None = None) -> list[str]:
    """Match the known-good Launch-PocketBot bat: KMQuake2 + hybrid DM flags."""
    prefs = prefs or {}
    map_name = safe_map_token(map_name)
    mod_name = probe_mod(mod)
    skill = max(0, min(3, int(skill)))
    bot_num = max(0, min(32, int(bot_num)))
    free_clients = clamp_int(prefs.get('bot_free_clients', 1), 1, 16, 1)
    bot_rescue = 1 if int(prefs.get('pb_bot_rescue', 0) or 0) else 0
    no_handgrenade = 1 if int(prefs.get('pb_no_handgrenade', 0) or 0) else 0
    if dmflags is None:
        dmflags = dmflags_for_prefs(prefs)
    # Prefer explicit pref; keep headroom for reserved humans + squad.
    if maxclients is None:
        maxclients = clamp_int(prefs.get('maxclients', 32), 2, 64, 32)
    else:
        maxclients = clamp_int(maxclients, 2, 64, 32)
    maxclients = max(maxclients, bot_num + free_clients + 1, 8)
    return [
        str(exe),
        '+set', 'game', mod_name,
        '+set', 'dedicated', '0',
        '+set', 'deathmatch', '1',
        '+set', 'coop', '0',
        '+set', 'maxclients', str(maxclients),
        '+set', 'pocketbots', '1',
        '+set', 'bot_num', str(bot_num),
        '+set', 'bot_free_clients', str(free_clients),
        '+set', 'pb_bot_rescue', str(bot_rescue),
        '+set', 'pb_no_handgrenade', str(no_handgrenade),
        '+set', 'skill', str(skill),
        '+set', 'dmflags', str(int(dmflags)),
        '+set', 'timelimit', '0',
        '+set', 'fraglimit', '0',
        '+exec', CONFIG_NAME,
        '+map', map_name,
    ]


def write_pocketbot_config(mod_dir: Path, prefs: dict, bot_num: int,
                           lithium: dict | None = None) -> tuple[Path, Path | None]:
    mod_dir = Path(mod_dir)
    if not mod_dir.is_dir():
        raise FileNotFoundError(f'Mod directory missing: {mod_dir}')
    content = pocketbot_config(prefs, bot_num, lithium=lithium)
    target = mod_dir / CONFIG_NAME
    if target.is_file() and target.read_text(encoding='latin1') == content:
        return target, None
    backup = None
    if target.is_file():
        backup = mod_dir / f'{CONFIG_NAME}.backup-{datetime.now():%Y%m%d-%H%M%S-%f}'
        shutil.copy2(target, backup)
    tmp = mod_dir / (CONFIG_NAME + '.tmp')
    try:
        tmp.write_text(content, encoding='ascii')
        tmp.replace(target)
    finally:
        if tmp.exists():
            tmp.unlink()
    return target, backup


def prefs_path(app_data_dir: Path) -> Path:
    return Path(app_data_dir) / 'pocketbot_prefs.json'


def companions_path(app_data_dir: Path) -> Path:
    return Path(app_data_dir) / 'pocketbot_companions.json'


def load_prefs(app_data_dir: Path) -> dict:
    path = prefs_path(app_data_dir)
    data = dict(DEFAULT_PREFS)
    raw_keys: set[str] = set()
    loaded: dict = {}
    try:
        parsed = json.loads(path.read_text(encoding='utf-8'))
        if isinstance(parsed, dict):
            loaded = parsed
            raw_keys = set(loaded)
            data.update({k: loaded[k] for k in DEFAULT_PREFS if k in loaded})
    except (OSError, ValueError, TypeError):
        pass
    # Upgrade path: old prefs only had `skill` for both monsters and bots.
    legacy = clamp_skill(data.get('skill', 1))
    for key in ('pb_squad_skill', 'pb_rescue_skill', 'pb_enemy_skill'):
        if key not in raw_keys:
            data[key] = legacy
        else:
            data[key] = clamp_skill(data.get(key), legacy)
    data['skill'] = clamp_skill(data.get('skill', 1))
    # Rename: include_ctf_skins → include_ctf_by_default (same 0/1 meaning for auto-check).
    if 'include_ctf_by_default' not in raw_keys and 'include_ctf_skins' in loaded:
        try:
            data['include_ctf_by_default'] = 1 if int(loaded.get('include_ctf_skins', 0)) else 0
        except (TypeError, ValueError):
            pass
    # Rescue appearance: soldier/fun combobox → Quake2 defaults scope.
    mode = str(data.get('pb_rescue_mode', 'soldier')).casefold()
    scope = str(data.get('rescue_scope', '')).strip()
    if mode != 'fun' and scope in ('', 'Select by model'):
        data['rescue_scope'] = 'Quake2 defaults'
        data['pb_rescue_mode'] = 'soldier'
    elif scope.casefold() in ('quake2 defaults', 'q2 defaults', 'map defaults', 'soldier'):
        data['rescue_scope'] = 'Quake2 defaults'
        data['pb_rescue_mode'] = 'soldier'
    # Enemy leash used to be raw units (e.g. 400); now level 1–10 like squad.
    try:
        el = int(data.get('pb_enemy_leash', 3))
    except (TypeError, ValueError):
        el = 3
    if el > 10:
        el = max(1, min(10, int(round(el / 200.0))))
    data['pb_enemy_leash'] = max(1, min(10, el))
    return data


def save_prefs(app_data_dir: Path, prefs: dict) -> None:
    path = prefs_path(app_data_dir)
    path.parent.mkdir(parents=True, exist_ok=True)
    merged = dict(DEFAULT_PREFS)
    merged.update({k: prefs.get(k, DEFAULT_PREFS[k]) for k in DEFAULT_PREFS})
    tmp = path.with_suffix('.tmp')
    tmp.write_text(json.dumps(merged, indent=2), encoding='utf-8')
    tmp.replace(path)
