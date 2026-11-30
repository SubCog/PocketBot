"""PocketBot companion presets stored as *_bots.cfg files in AppData.

Presets are per role under bot_presets/<squad|rescue|enemy|match>/.
"""
from __future__ import annotations

import re
import shutil
from pathlib import Path

from bot_roster import Bot, parse_bot_config, render_bot_config
from pocketbot_launch import OFFICIAL_Q2_SKINS

PRESET_SUFFIX = '_bots.cfg'
LEGACY_SUFFIX = '_bot.cfg'  # pre-v0.7.0 filename shape
Q2_OFFICIAL_STEM = 'Q2_Official'
SCOPE_BY_MODEL = 'Select by model'
# Rescue-only: keep map/stock soldier look; no models/skins UI.
SCOPE_Q2_DEFAULTS = 'Quake2 defaults'
PRESET_ROLES = ('squad', 'rescue', 'enemy', 'match')
_STEM_OK = re.compile(r'^[A-Za-z0-9][A-Za-z0-9_.-]{0,48}$')


def is_builtin_scope(label: str | None) -> bool:
    """True for non-cfg scope labels (Select by model / Quake2 defaults)."""
    text = (label or '').strip()
    return text in (SCOPE_BY_MODEL, SCOPE_Q2_DEFAULTS)


def _normalize_role(role: str | None) -> str:
    key = (role or 'squad').strip().casefold()
    return key if key in PRESET_ROLES else 'squad'


def presets_root(app_data_dir: Path) -> Path:
    return Path(app_data_dir) / 'bot_presets'


def presets_dir(app_data_dir: Path, role: str = 'squad') -> Path:
    return presets_root(app_data_dir) / _normalize_role(role)


def ensure_presets_dir(app_data_dir: Path, role: str = 'squad') -> Path:
    migrate_legacy_presets(app_data_dir)
    path = presets_dir(app_data_dir, role)
    path.mkdir(parents=True, exist_ok=True)
    return path


def display_name_for_stem(stem: str) -> str:
    """UI label is the cfg filename itself (e.g. Q2_Official_bots.cfg)."""
    return f'{stem}{PRESET_SUFFIX}'


def stem_from_display(name: str) -> str:
    """Accept a stem, display label, or full *.cfg / *_bots.cfg name."""
    raw = name.strip()
    if raw.casefold().endswith('.cfg'):
        raw = raw[:-4]
    if raw.casefold().endswith('_bots'):
        raw = raw[:-5]
    elif raw.casefold().endswith('_bot'):
        raw = raw[:-4]
    raw = re.sub(r'[^A-Za-z0-9_.\-]+', '_', raw).strip('._-')
    if not raw:
        raise ValueError('Preset name must include letters or numbers.')
    if not _STEM_OK.fullmatch(raw):
        raise ValueError('Preset name must be short and use letters, numbers, dash, underscore or period.')
    return raw


def preset_path(app_data_dir: Path, stem: str, role: str = 'squad') -> Path:
    safe = stem_from_display(stem) if not _STEM_OK.fullmatch(stem) else stem
    return ensure_presets_dir(app_data_dir, role) / f'{safe}{PRESET_SUFFIX}'


def migrate_legacy_presets(app_data_dir: Path) -> None:
    """Flatten legacy names into role folders (default: squad)."""
    root = presets_root(app_data_dir)
    root.mkdir(parents=True, exist_ok=True)
    squad = root / 'squad'
    squad.mkdir(parents=True, exist_ok=True)

    # Move flat *.cfg sitting directly in bot_presets/ into squad/.
    for path in list(root.glob('*.cfg')):
        dest = squad / path.name
        if dest.exists():
            try:
                path.unlink()
            except OSError:
                pass
            continue
        try:
            path.replace(dest)
        except OSError:
            try:
                shutil.copy2(path, dest)
                path.unlink()
            except OSError:
                pass

    # Rename older *_bot.cfg → *_bots.cfg inside each role folder (+ flat leftover).
    for folder in [root, *(root / r for r in PRESET_ROLES)]:
        if not folder.is_dir():
            continue
        for path in list(folder.glob(f'*{LEGACY_SUFFIX}')):
            name = path.name
            if name.casefold().endswith(PRESET_SUFFIX.casefold()):
                continue
            if not name.casefold().endswith(LEGACY_SUFFIX.casefold()):
                continue
            stem = name[: -len(LEGACY_SUFFIX)]
            if not stem:
                continue
            if stem.casefold() == 'q2_official':
                stem = Q2_OFFICIAL_STEM
            dest_dir = squad if folder == root else folder
            dest = dest_dir / f'{stem}{PRESET_SUFFIX}'
            if dest.exists():
                try:
                    path.unlink()
                except OSError:
                    pass
                continue
            try:
                path.replace(dest)
            except OSError:
                pass


def list_preset_stems(app_data_dir: Path, role: str = 'squad') -> list[str]:
    folder = ensure_presets_dir(app_data_dir, role)
    stems = []
    for path in sorted(folder.glob(f'*{PRESET_SUFFIX}'), key=lambda p: p.name.casefold()):
        name = path.name
        if not name.casefold().endswith(PRESET_SUFFIX.casefold()):
            continue
        stem = name[: -len(PRESET_SUFFIX)]
        if stem:
            stems.append(stem)
    return stems


def scope_choices(app_data_dir: Path, role: str = 'squad') -> list[str]:
    """Combobox values for a role, then each preset cfg filename.

    Rescue: Quake2 defaults, Select by model, then *.cfg.
    Squad/enemy: Select by model, then *.cfg (squad seeds Q2_Official first).
    """
    role = _normalize_role(role)
    if role == 'squad':
        ensure_q2_official_preset(app_data_dir, role=role)
    stems = list_preset_stems(app_data_dir, role)
    ordered = []
    if role == 'squad' and any(s.casefold() == Q2_OFFICIAL_STEM.casefold() for s in stems):
        official = next(s for s in stems if s.casefold() == Q2_OFFICIAL_STEM.casefold())
        ordered.append(official)
        stems = [s for s in stems if s.casefold() != Q2_OFFICIAL_STEM.casefold()]
    ordered.extend(stems)
    cfg_labels = [display_name_for_stem(s) for s in ordered]
    if role == 'rescue':
        return [SCOPE_Q2_DEFAULTS, SCOPE_BY_MODEL] + cfg_labels
    return [SCOPE_BY_MODEL] + cfg_labels


def stem_for_scope_label(app_data_dir: Path, label: str, role: str = 'squad') -> str | None:
    if not label or is_builtin_scope(label):
        return None
    # Legacy friendly label from older prefs.
    if label.casefold() in ('q2 official', 'q2_official'):
        return Q2_OFFICIAL_STEM
    try:
        wanted = stem_from_display(label)
    except ValueError:
        wanted = None
    for stem in list_preset_stems(app_data_dir, role):
        if display_name_for_stem(stem).casefold() == label.casefold():
            return stem
        if stem.casefold() == label.casefold():
            return stem
        if wanted and stem.casefold() == wanted.casefold():
            return stem
    return wanted


def normalize_scope_label(app_data_dir: Path, label: str | None, role: str = 'squad') -> str:
    """Map saved prefs / legacy labels onto a current combobox value."""
    role = _normalize_role(role)
    text = (label or '').strip()
    if text == SCOPE_BY_MODEL:
        return SCOPE_BY_MODEL
    if text == SCOPE_Q2_DEFAULTS or text.casefold() in (
            'quake2 defaults', 'q2 defaults', 'map defaults', 'soldier'):
        return SCOPE_Q2_DEFAULTS if role == 'rescue' else (
            display_name_for_stem(Q2_OFFICIAL_STEM) if role == 'squad' else SCOPE_BY_MODEL)
    if not text:
        if role == 'squad':
            return display_name_for_stem(Q2_OFFICIAL_STEM)
        if role == 'rescue':
            return SCOPE_Q2_DEFAULTS
        return SCOPE_BY_MODEL
    stem = stem_for_scope_label(app_data_dir, text, role)
    if stem:
        return display_name_for_stem(stem)
    if role == 'squad':
        return display_name_for_stem(Q2_OFFICIAL_STEM)
    if role == 'rescue':
        return SCOPE_Q2_DEFAULTS
    return SCOPE_BY_MODEL


def load_preset(app_data_dir: Path, stem: str, role: str = 'squad') -> list[Bot]:
    path = preset_path(app_data_dir, stem, role)
    if not path.is_file():
        raise FileNotFoundError(f'Preset not found: {path.name}')
    return parse_bot_config(path.read_bytes().decode('latin1'))


def save_preset(app_data_dir: Path, stem: str, bots: list[Bot], role: str = 'squad') -> Path:
    path = preset_path(app_data_dir, stem, role)
    text = render_bot_config('[bots]\n', bots)
    tmp = path.with_suffix('.tmp')
    tmp.write_bytes(text.encode('latin1', 'replace'))
    tmp.replace(path)
    return path


def delete_preset(app_data_dir: Path, stem: str, role: str = 'squad') -> None:
    path = preset_path(app_data_dir, stem, role)
    if path.is_file():
        path.unlink()


def rename_preset(app_data_dir: Path, old_stem: str, new_stem: str, role: str = 'squad') -> Path:
    old_path = preset_path(app_data_dir, old_stem, role)
    if not old_path.is_file():
        raise FileNotFoundError(f'Preset not found: {old_path.name}')
    new_path = preset_path(app_data_dir, new_stem, role)
    if new_path.resolve() == old_path.resolve():
        return new_path
    if new_path.exists():
        raise ValueError(f'A preset named {new_path.name} already exists.')
    old_path.replace(new_path)
    return new_path


def q2_official_bots() -> list[Bot]:
    from bot_roster import name_from_skin

    bots = []
    used: set[str] = set()
    for skin in OFFICIAL_Q2_SKINS:
        name = name_from_skin(skin, used)
        used.add(name.casefold())
        bots.append(Bot(name, skin, (3, 3, 3, 6, 0, 0), True))
    return bots


def ensure_q2_official_preset(app_data_dir: Path, role: str = 'squad') -> Path:
    """Create the built-in Q2_Official_bots.cfg once if missing (squad only)."""
    role = _normalize_role(role)
    migrate_legacy_presets(app_data_dir)
    path = preset_path(app_data_dir, Q2_OFFICIAL_STEM, role)
    if role == 'squad' and not path.is_file():
        save_preset(app_data_dir, Q2_OFFICIAL_STEM, q2_official_bots(), role)
    return path
