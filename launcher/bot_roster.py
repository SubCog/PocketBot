"""Conservative bot-roster management for original Eraser/Ultra bots.cfg.

Support historical six- and seven-integer rows (the seventh is cosmetic ping). Sections other than [bots],
including custom teams and view-weapon rules, are copied untouched.
"""
from __future__ import annotations
from dataclasses import dataclass, asdict
from pathlib import Path
from datetime import datetime
import json
import os
import random
import re
import shutil
import struct
import zipfile

# Bump when a release needs a different skin listing than the saved file.
SKIN_LIST_REVISION = 1

BOT_ROW = re.compile(r'^\s*(#\s*)?"([^"\r\n]{1,60})"\s+"([A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+)"\s+(-?\d+)\s+(-?\d+)\s+(-?\d+)\s+(-?\d+)\s+(-?\d+)\s+(-?\d+)(?:\s+(-?\d+))?\s*(?:\r?\n)?$')
SECTION = re.compile(r'^\s*\[[^\]\r\n]+\]\s*$', re.I)
NAME_OK = re.compile(r'^[^"\r\n\\;]{1,60}$')
SKIN_OK = re.compile(r'^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$')
STOCK = ('male', 'female', 'cyborg')
# Quake II pers.netname is 16 bytes including NUL — keep generated names in range.
MAX_BOT_NETNAME = 15

@dataclass
class Bot:
    name: str
    skin: str
    attrs: tuple[int, int, int, int, int, int] = (3, 3, 3, 6, 0, 0)
    enabled: bool = True
    ping: int | None = None  # Legacy six-field records remain six-field until edited.
    @property
    def model(self) -> str:
        return self.skin.split('/')[0]
    def validated(self) -> 'Bot':
        if not NAME_OK.fullmatch(self.name):
            raise ValueError('Bot name must be 1–60 characters, no quotes, semicolons or line breaks.')
        if not SKIN_OK.fullmatch(self.skin):
            raise ValueError('Skin must be an installed model/skin name.')
        if len(self.attrs) != 6 or any(not isinstance(x, int) or not (-99 <= x <= 99) for x in self.attrs):
            raise ValueError('Each bot requires six gameplay attributes; displayed ping is optional.')
        if not (1 <= self.attrs[0] <= 5 and 1 <= self.attrs[1] <= 5 and 1 <= self.attrs[2] <= 5):
            raise ValueError('Accuracy, aggression and combat skill must each be from 1 to 5.')
        if not (0 <= self.attrs[3] <= 9):
            raise ValueError('Favorite weapon must be from 0 to 9.')
        if any(x not in (0, 1) for x in self.attrs[4:]):
            raise ValueError('Quad Freak and Camper must be either 0 or 1.')
        if self.ping is not None and (not isinstance(self.ping,int) or not (0 <= self.ping <= 999)):
            raise ValueError('Displayed ping must be between 0 and 999.')
        return self
    def to_record(self) -> dict:
        return asdict(self)
    @classmethod
    def from_record(cls, d: dict):
        return cls(str(d['name']), str(d['skin']), tuple(int(v) for v in d['attrs']), bool(d.get('enabled',True)), None if d.get('ping') is None else int(d['ping'])).validated()

def parse_bot_config(contents: str) -> list[Bot]:
    in_bots = False
    result = []
    for line in contents.splitlines():
        if SECTION.fullmatch(line):
            in_bots = line.strip().casefold() == '[bots]'
            continue
        if not in_bots: continue
        match = BOT_ROW.match(line)
        if match:
            disabled, name, skin, *nums = match.groups()
            result.append(Bot(name, skin, tuple(int(x) for x in nums[:6]), not bool(disabled), None if nums[6] is None else int(nums[6])).validated())
    return result

def name_from_skin(skin: str, used_names: set[str] | None = None,
                   *, max_len: int = MAX_BOT_NETNAME) -> str:
    """Derive a bot callsign from the skin file (model/skin → Skin).

    Duplicate skins (or colliding stems) get a numeric suffix: Astro, Astro2, …
    """
    used = used_names if used_names is not None else set()
    raw = str(skin or '').replace('\\', '/').strip()
    stem = raw.split('/')[-1] if raw else ''
    stem = re.sub(r'[^A-Za-z0-9_.\-]', '', stem).strip('._-') or 'Bot'
    if stem[0].isalpha():
        base = stem[0].upper() + stem[1:]
    else:
        base = stem
    base = base[:max_len] or 'Bot'
    if base.casefold() not in used:
        return base
    n = 2
    while n < 10000:
        suffix = str(n)
        room = max(1, max_len - len(suffix))
        candidate = (base[:room] + suffix)[:max_len]
        if candidate.casefold() not in used:
            return candidate
        n += 1
    return f'Bot{len(used) + 1}'[:max_len]


def apply_skin_names(bots: list[Bot]) -> list[Bot]:
    """Reassign each bot's name from its skin, keeping attrs/enabled/ping."""
    used: set[str] = set()
    out: list[Bot] = []
    for bot in bots:
        name = name_from_skin(bot.skin, used)
        used.add(name.casefold())
        if name == bot.name:
            out.append(bot)
        else:
            out.append(Bot(name, bot.skin, bot.attrs, bot.enabled, bot.ping))
    return out


def safe_random_bot(skin: str, existing_names: set[str], rng=None) -> Bot:
    rng = rng or random
    name = name_from_skin(skin, existing_names)
    # Restrained human-like values from historical samples, not maximized 9s.
    nums = (rng.randint(2, 4), rng.randint(2, 4), rng.randint(2, 4),
            rng.randint(4, 7), rng.randint(0,1), rng.randint(0,1))
    return Bot(name,skin,nums)

def generate_for_skins(skins: list[str], existing: list[Bot], rng=None) -> list[Bot]:
    used_names = {b.name.casefold() for b in existing}
    used_skins = {b.skin.casefold() for b in existing}
    created=[]
    for skin in sorted(set(skins),key=str.casefold):
        if skin.casefold() in used_skins: continue
        bot=safe_random_bot(skin,used_names,rng)
        bot.enabled=False  # Let user choose pool; do not unleash hundreds at first launch.
        used_names.add(bot.name.casefold())
        used_skins.add(skin.casefold())
        created.append(bot)
    return created

def skin_cache_file(data_dir: Path) -> Path:
    return Path(data_dir) / 'skins.json'


def read_skin_cache(data_dir: Path, game_root: Path) -> list[str] | None:
    """Saved skin list for this game folder, or None when it must be rebuilt."""
    try:
        data = json.loads(skin_cache_file(data_dir).read_text(encoding='utf-8'))
    except (OSError, json.JSONDecodeError):
        return None
    if not isinstance(data, dict) or data.get('revision') != SKIN_LIST_REVISION:
        return None
    saved = str(data.get('game_root') or '')
    try:
        same = os.path.normcase(str(Path(saved).resolve())) == os.path.normcase(str(Path(game_root).resolve()))
    except OSError:
        return None
    skins = data.get('skins')
    if not same or not isinstance(skins, list):
        return None
    return [str(skin) for skin in skins]


def write_skin_cache(data_dir: Path, game_root: Path, skins: list[str]) -> None:
    path = skin_cache_file(data_dir)
    path.parent.mkdir(parents=True, exist_ok=True)
    payload = {
        'revision': SKIN_LIST_REVISION,
        'game_root': str(Path(game_root).resolve()),
        'skins': list(skins),
    }
    path.write_text(json.dumps(payload), encoding='utf-8')


def list_installed_skins(root: Path, mod: str) -> list[str]:
    """Find installed player model/skin pairs in loose folders and PAK/PK3 files.

    A skin must have model/player.md2 or tris.md2.  Q2 .pcx skins with
    matching _i icons are used; PNG/TGA/JPG allowed for modern engines.
    KMQuake2 CL_LoadClientinfo also requires the _i icon or captives fall
    back to male/grunt — so icon-less stems are omitted.
    """
    models=set()
    names=set()
    icons=set()
    def record_name(raw):
        name=raw.replace('\\','/').lower()
        parts=name.split('/')
        if len(parts)!=3 or parts[0]!='players':return
        model,file=parts[1],parts[2]
        if not re.fullmatch(r'[a-z0-9_.-]{1,60}',model):return
        if file in ('tris.md2','player.md2','tris.md3'):
            models.add(model)
        elif '.' in file:
            stem,ext=file.rsplit('.',1)
            if ext not in ('pcx','png','tga','jpg','jpeg','webp'):
                return
            if stem.endswith('_i'):
                base=stem[:-2]
                if re.fullmatch(r'[a-z0-9_.-]{1,60}',base):
                    icons.add((model,base))
                return
            if stem not in ('weapon','weapon2','tris','player'):
                if re.fullmatch(r'[a-z0-9_.-]{1,60}',stem): names.add((model,stem))
    for folder in (root/'baseq2',root/mod):
        if not folder.exists():continue
        players=folder/'players'
        if players.is_dir():
            for model in players.iterdir():
                if not model.is_dir(): continue
                for f in model.iterdir():
                    if f.is_file(): record_name('players/'+model.name+'/'+f.name)
        for pak in folder.glob('*.pak'):
            try:
                with pak.open('rb') as f:
                    hdr=f.read(12)
                    if len(hdr)!=12 or hdr[:4]!=b'PACK':continue
                    offset,size=struct.unpack('<ii',hdr[4:])
                    if size<0 or size%64 or size>32_000_000 or offset<12:continue
                    f.seek(offset)
                    for i in range(size//64):
                        item=f.read(64)
                        if len(item)!=64:break
                        record_name(item[:56].split(b'\0',1)[0].decode('latin1','replace'))
            except OSError:continue
        for archive in list(folder.glob('*.pk3')) + list(folder.glob('*.pkz')):
            try:
                with zipfile.ZipFile(archive) as z:
                    for name in z.namelist():record_name(name)
            except (OSError,zipfile.BadZipFile):continue
    return sorted(
        (m+'/'+skin for m,skin in names if m in models and (m,skin) in icons),
        key=str.casefold)


def player_skin_is_complete(root: Path, mod: str, skin: str) -> bool:
    """True if KMQuake2 can load this model/skin without falling back to grunt."""
    raw = str(skin or '').replace('\\', '/').strip()
    if '/' not in raw:
        return False
    model, stem = raw.split('/', 1)
    if not model or not stem:
        return False
    for folder in (Path(root) / 'baseq2', Path(root) / mod):
        players = folder / 'players' / model
        if not players.is_dir():
            continue
        tris = (players / 'tris.md2').is_file() or (players / 'player.md2').is_file()
        weap = (players / 'weapon.md2').is_file()
        pcx = any((players / f'{stem}.{ext}').is_file() for ext in ('pcx', 'png', 'tga', 'jpg', 'jpeg'))
        icon = any((players / f'{stem}_i.{ext}').is_file() for ext in ('pcx', 'png', 'tga', 'jpg', 'jpeg'))
        if tris and weap and pcx and icon:
            return True
    return False


def coerce_player_skin(root: Path, mod: str, skin: str, *, installed: list[str] | None = None) -> str | None:
    """Return skin if loadable, else another skin for the same model, else None."""
    raw = str(skin or '').replace('\\', '/').strip()
    if player_skin_is_complete(root, mod, raw):
        return raw
    pool = installed if installed is not None else list_installed_skins(root, mod)
    model = raw.split('/', 1)[0].casefold() if '/' in raw else ''
    for cand in pool:
        if cand.split('/', 1)[0].casefold() == model:
            return cand
    return None


def coerce_skin_list(root: Path, mod: str, skins: list[str]) -> list[str]:
    """Drop/repair skins that would render as male/grunt in KMQuake2."""
    installed = list_installed_skins(root, mod)
    out: list[str] = []
    seen: set[str] = set()
    for skin in skins:
        fixed = coerce_player_skin(root, mod, skin, installed=installed)
        if not fixed:
            continue
        key = fixed.casefold()
        if key in seen:
            continue
        seen.add(key)
        out.append(fixed)
    return out

def render_bot_config(original: str, bots: list[Bot]) -> str:
    """Replace recognized [bots] rows; retain all non-bot lines and other sections."""
    dedup=set()
    for bot in bots:
        bot.validated()
        key=bot.name.casefold()
        if key in dedup: raise ValueError(f'Duplicate bot name: {bot.name}')
        dedup.add(key)
    rows=[''+('' if b.enabled else '#')+f'"{b.name}" "{b.skin}" '+' '.join(map(str,b.attrs)) + ((' '+str(b.ping)) if b.ping is not None else '') for b in bots]
    lines=original.splitlines(keepends=True)
    in_section=False; section_found=False; emitted=False
    rendered=[]
    for line in lines:
        if SECTION.fullmatch(line.rstrip('\r\n')):
            if in_section and not emitted:
                rendered.extend(r+'\n' for r in rows)
                emitted=True
            in_section=line.strip().lower()=='[bots]'
            section_found |= in_section
            rendered.append(line)
            continue
        if in_section and BOT_ROW.fullmatch(line.rstrip('\r\n')):
            if not emitted:
                rendered.extend(r+'\n' for r in rows)
                emitted=True
            continue
        rendered.append(line)
    if not section_found:
        rendered.append(('\n' if lines and not lines[-1].endswith('\n') else '')+'[bots]\n')
        rendered.extend(r+'\n' for r in rows)
    elif in_section and not emitted:
        rendered.extend(r+'\n' for r in rows)
    return ''.join(rendered)

def write_bot_config(mod_dir: Path, bots: list[Bot], *, filename: str = 'bots.cfg') -> tuple[Path, Path|None]:
    """Back up original bots.cfg (or named cfg) when contents change. Preserves non-[bots] sections."""
    mod_dir=Path(mod_dir)
    if not mod_dir.is_dir(): raise ValueError('Invalid mod directory')
    name=Path(filename).name
    if name != filename or not name.endswith('.cfg'):
        raise ValueError('Bot config filename must be a simple *.cfg name')
    path=mod_dir/name
    old=path.read_bytes().decode('latin1') if path.exists() else ''
    new=render_bot_config(old,bots)
    if old==new: return path,None
    backup=None
    if path.exists():
        backup=mod_dir/(name+'.backup-'+datetime.now().strftime('%Y%m%d-%H%M%S-%f'))
        shutil.copy2(path,backup)
    tmp=mod_dir/(name+'.eu.tmp')
    try:
        tmp.write_bytes(new.encode('latin1','replace'))
        tmp.replace(path)
    finally:
        if tmp.exists():tmp.unlink()
    return path,backup
