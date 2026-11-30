"""Isolated experimental Quake II co-op launch probe.

Nothing here enables co-op support in Eraser's game DLL; the probe only
separates command-line/configuration problems from game-module limitations.
"""
from __future__ import annotations

from datetime import datetime
from pathlib import Path
import re
import shutil

# No quoted text, path separators, semicolons or line breaks: values end up
# in Quake II console commands / binds and must not permit command injection.
_TOKEN = re.compile(r'[A-Za-z0-9_][A-Za-z0-9_.-]{0,59}\Z')
_MOD = re.compile(r'[A-Za-z0-9_][A-Za-z0-9_ .-]{0,79}\Z')
CONFIG_NAME = 'eu_coop_probe.cfg'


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


def probe_config(bot: str) -> str:
    name = probe_token(bot, 'Bot name')
    return '\n'.join([
        '// Eraser Ultra / Pocket Bots co-op DIAGNOSTIC (not a co-op gameplay patch).',
        '// Only these F-keys and bot-population settings are changed by this config.',
        '// F7 and F8 use an existing bot defined in the on-disk bots.cfg.',
        'set bot_num 0',
        'set bot_free_clients 0',
        f'bind F7 "bot_name {name}"',
        f'bind F8 "bot_num 0; bot_drop {name}"',
        'bind F9 "bot_num 1"',
        'bind F10 "bot_num 0"',
        'bind F11 "status"',
        f'echo "Co-op probe: F7 spawn {name} | F8 drop | F9 count 1 | F10 count 0 | F11 status"',
        '',
    ])


def probe_args(exe: Path, mod: str, map_name: str = 'base1', *, vanilla: bool = False) -> list[str]:
    map_name = probe_token(map_name, 'Campaign map')
    mod_name = 'baseq2' if vanilla else probe_mod(mod)
    args = [str(exe), '+set', 'game', mod_name, '+set', 'dedicated', '0',
            '+set', 'deathmatch', '0', '+set', 'coop', '1',
            '+set', 'maxclients', '8', '+set', 'skill', '1',
            '+map', map_name]
    if not vanilla:
        args += ['+exec', CONFIG_NAME]
    return args


def write_probe_config(mod_dir: Path, bot: str) -> tuple[Path, Path | None]:
    """Create/update only launcher-owned diagnostic cfg, backing up changes.

    Does not write bots.cfg, autoexec.cfg, maps.txt or standard launcher cfg.
    """
    mod_dir = Path(mod_dir)
    if not mod_dir.is_dir():
        raise FileNotFoundError(f'Mod directory missing: {mod_dir}')
    content = probe_config(bot)
    target = mod_dir / CONFIG_NAME
    if target.is_file() and target.read_text(encoding='latin1') == content:
        return target, None
    backup = None
    if target.is_file():
        backup = mod_dir / (f'{CONFIG_NAME}.backup-{datetime.now():%Y%m%d-%H%M%S-%f}')
        shutil.copy2(target, backup)
    tmp = mod_dir / (CONFIG_NAME + '.tmp')
    try:
        tmp.write_text(content, encoding='ascii')
        tmp.replace(target)
    finally:
        if tmp.exists():
            tmp.unlink()
    return target, backup
