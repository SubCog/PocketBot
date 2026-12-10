"""Filesystem, Quake II configuration, and session bookkeeping for the PocketBot launcher.
No third-party dependencies. This module does not launch the game by itself.
"""
from __future__ import annotations

from dataclasses import dataclass, field, asdict
from datetime import datetime, timezone
from pathlib import Path
from typing import Optional
import errno
import io
import json
import os
import re
import random
import shutil
import struct
import sys
import threading
import time
import zipfile

from balance import balance_config_lines, is_single_weapon_mode


def release_version() -> str:
    """The PocketBot release number, shared with the GitHub release tag."""
    if getattr(sys, "frozen", False):
        path = Path(sys.executable).resolve().parent / "VERSION"
    else:
        path = Path(__file__).resolve().parent.parent / "VERSION"
    try:
        text = path.read_text(encoding="utf-8")
    except OSError:
        text = ""
    line = text.strip().splitlines()[0].strip() if text.strip() else ""
    return line or "0.7.11"


APP_VERSION = release_version()
# Bump when a release needs map facts the saved records do not have.
LIBRARY_SCAN_REVISION = 1
MAP_PATTERN = re.compile(r"^maps/([^/\\]+)\.bsp$", re.IGNORECASE)
MAP_ID = re.compile(r"^[a-zA-Z0-9_.-]{1,80}$")
ROUTE_SUFFIXES = (".rt2", ".rt3", ".rtz", ".rte", ".rt")
FAVORITE_TOKEN = "EU_LAUNCHER_FAVORITE"
MAP_EVENT = re.compile(r"\bSpawnServer:\s*([A-Za-z0-9_.-]+)", re.IGNORECASE)
MAP_EVENT_ALT = re.compile(r"\b(?:Loading map|Changing map to)\s*:?\s*([A-Za-z0-9_.-]+)\b", re.IGNORECASE)


def now_iso() -> str:
    return datetime.now(timezone.utc).astimezone().isoformat(timespec="seconds")


def safe_map_name(s: str) -> str:
    if not MAP_ID.fullmatch(s):
        raise ValueError(f"Unsafe map name: {s!r}")
    return s.lower()


def cfg_quote(s: str) -> str:
    """Prevent injection into Q2 config commands (avoid newlines/quotes/backslashes)."""
    first_line = str(s).splitlines()
    clean = "".join(c for c in (first_line[0] if first_line else "") if c not in '\x00"\\;')
    return '"' + clean[:110] + '"'


def _map_from_filename(filename: str) -> Optional[str]:
    m = MAP_PATTERN.fullmatch(filename.replace('\\', '/'))
    if m and MAP_ID.fullmatch(m.group(1)):
        return m.group(1).lower()
    return None


@dataclass
class MapRecord:
    name: str
    sources: list[str] = field(default_factory=list)
    route_files: list[str] = field(default_factory=list)
    route_active_files: list[str] = field(default_factory=list)  # Found in active mod or baseq2; else library-only.
    favorite: bool = False
    rating: int = 0
    played_count: int = 0
    last_played: str = ""
    route_review: str = "Unreviewed"  # Unreviewed, Verified, Needs work, Broken
    notes: str = ""
    map_type: str = "Unknown" # Based on BSP entities; Never a guarantee of mode compatibility.
    mode_override: str = "Auto" # User correction (Auto/Deathmatch/CTF).
    family_override: str = "Auto" # Optional user-defined map collection.
    author: str = "" # Detected credit; never guessed from filename prefix.
    author_source: str = "" # Provenance such as local readme/BSP worldspawn.
    author_override: str = "Auto" # User-editable credit.
    default_players: int = 0 # Ideal player count from a scored route. 0 = unscored.
    obsolete: bool = False # An older copy of another installed map.
    replaced_by: str = "" # The newer map this one duplicates.
    keep_version: bool = False # The user wants this older copy in the list.


# Families are filename series, not a guarantee of who built the map.
# Jester's original readmes credit him on jschzm, jstress and jslug.
_STOCK_MAPS = frozenset({
    'base1', 'base2', 'base3', 'bunk1', 'city1', 'city2', 'city3', 'command', 'cool1',
    'fact1', 'fact2', 'fact3', 'hangar1', 'hangar2', 'jail1', 'jail2', 'jail3', 'jail4', 'jail5',
    'lab', 'mine1', 'mine2', 'mine3', 'mine4', 'power1', 'power2', 'security', 'space', 'strike',
    'train', 'waste1', 'waste2', 'waste3', 'warehouse', 'biggun', 'boss1', 'boss2',
    *(f'q2dm{i}' for i in range(1, 9)),
})
_PREFIX_FAMILIES = (
    ('4u2map', '4u2'),
    ('marics', 'Maric (marics*)'),
    ('leray', 'Le Ray (leray*)'),
    ('demondm', 'Dirt Demon (demondm*)'),
    ('sherm_', 'Sherminator (sherm_*)'),
    ('homers', 'Homer (homers*)'),
    ('clrail', 'Thrash (clrail*)'),
    ('cldm', 'Curtis (cldm*)'),
    ('trdm', 'Trebz (trdm*)'),
    ('chaos', 'Chaos (prefix)'),
    ('js', 'Jester (js*; inferred)'),
)
FAMILY_OPTIONS = (
    'Stock Quake II',
    '4u2',
    'Chaos (prefix)',
    'Curtis (cldm*)',
    'Dirt Demon (demondm*)',
    'Homer (homers*)',
    'Jester (js*; inferred)',
    'Le Ray (leray*)',
    'Maric (marics*)',
    'Renegade (rene*)',
    'Sherminator (sherm_*)',
    'Thrash (clrail*)',
    'Trebz (trdm*)',
    'Custom / ungrouped',
)

def map_family(name: str, override: str = 'Auto') -> str:
    if override and override != 'Auto':
        return override
    n = str(name).lower()
    if n in _STOCK_MAPS:
        return 'Stock Quake II'
    if len(n) > 4 and n.startswith('rene') and n[4].isdigit():
        return 'Renegade (rene*)'
    for prefix, label in _PREFIX_FAMILIES:
        if n.startswith(prefix):
            return label
    return 'Custom / ungrouped'


def map_author(record: MapRecord) -> str:
    """Manual credit takes precedence, then detected metadata, then Unknown."""
    return (record.author_override if record.author_override not in ('', 'Auto')
            else record.author or 'Unknown')


def filter_author_names(names: list[str], query: str) -> list[str]:
    """Author names that contain the search text, ignoring case."""
    needle = query.strip().casefold()
    if not needle:
        return list(names)
    return [name for name in names if needle in name.casefold()]


def author_menu_entries(names: list[str], query: str, favorites: Optional[list[str]] = None) -> list[str]:
    """Dropdown rows. Favorites come first. 'All authors' stays until a search is typed."""
    matches = filter_author_names(names, query)
    favorite_names = {name.casefold() for name in (favorites or [])}
    starred = [name for name in matches if name.casefold() in favorite_names]
    rest = [name for name in matches if name.casefold() not in favorite_names]
    ordered = starred + rest
    if query.strip():
        return ordered
    return ['All authors', *ordered]


# Map-library groups that sit above author names. Stock deathmatch is the
# id maps q2dm1–q2dm8. 64-player maps use the same names with a 64 suffix,
# such as base64 and city64.
LIBRARY_ALL = 'All maps'
LIBRARY_CATEGORIES = (
    'Stock Q2 deathmatch',
    '64-player',
)
_STOCK_DM_MAPS = frozenset(f'q2dm{i}' for i in range(1, 9))


def map_library_category(name: str) -> str | None:
    """Category for the map library menu, or None when the map is ungrouped."""
    n = str(name).lower()
    if n in _STOCK_DM_MAPS:
        return 'Stock Q2 deathmatch'
    if n.endswith('64'):
        return '64-player'
    return None


def library_menu_entries(names: list[str], query: str, favorites: Optional[list[str]] = None) -> list[str]:
    """Categories first, then authors. 'All maps' stays until a search is typed."""
    needle = query.strip().casefold()
    categories = [label for label in LIBRARY_CATEGORIES if not needle or needle in label.casefold()]
    authors = [name for name in author_menu_entries(names, query, favorites) if name != 'All authors']
    if needle:
        return [*categories, *authors]
    return [LIBRARY_ALL, *categories, *authors]


def library_row_label(name: str, favorite: bool) -> str:
    """Categories and the All maps row have no favorite star."""
    if name in {LIBRARY_ALL, *LIBRARY_CATEGORIES}:
        return name
    return author_row_label(name, favorite)


def author_row_label(name: str, favorite: bool) -> str:
    """Star column for the author menu. All authors has no star."""
    if name == 'All authors':
        return name
    return ('★ ' if favorite else '☆ ') + name


def author_row_name(label: str) -> str:
    """Author name stored behind a star prefix."""
    if label.startswith('★ ') or label.startswith('☆ '):
        return label[2:]
    return label


def parse_readme_author(raw: str) -> str:
    """Extract an explicit map credit, not a name inferred from the filename."""
    for line in raw.splitlines()[:130]:
        match = re.match(r'^\s*(?:map\s+)?authors?(?:\(s\))?(?:\s+name)?\s*[:=]\s*(.+?)\s*$', line, flags=re.I)
        if not match:
            continue
        candidate = re.sub(r'\s+', ' ', match.group(1)).strip(' -\t')[:100]
        if (2 <= len(candidate) <= 100 and not candidate.startswith(('http:', 'https:'))
                and not candidate.lower() in ('unknown','n/a','none')):
            return candidate
    # A number of 1990s Quake II map readmes have a title followed by an
    # unlabelled 'by Jester' credit rather than an 'Author:' field.
    for line in raw.splitlines()[:16]:
        found=re.match(r'^\s*(?:created\s+|designed\s+)?by\s+([^<>\r\n]{2,100})\s*$',line,flags=re.I)
        if found:
            candidate=found.group(1).strip(' -*')
            if candidate: return candidate[:100]
    return ''


def readme_author(path: Path) -> str:
    try:
        if path.stat().st_size > 150_000:
            return ''
        return parse_readme_author(path.read_bytes().decode('latin1','replace'))
    except OSError:
        return ''


# A map title credits the author after "by". These words before "by" name a
# secondary contribution (logos by, concept by), so that name is not the mapper.
_TITLE_BY = re.compile(
    r'(?:^|[~;<>\[{(/|\s:\-–—.,)*+=\]])by\s*:?\s*(?:[-–—]+\s+)?',
    re.I)
_TITLE_ROLE = re.compile(
    r'(?:logos?|textures?|concepts?|sounds?|music|models?|skins?|gfx|graphics)\s*$',
    re.I)
_TITLE_EMAIL = re.compile(r'\s*\([^)]*@[^)]*\)')
_TITLE_NOTE_PAREN = re.compile(r'\s*\(\s*(?:and|for|aka|a\.k\.a\.?|version|ver|v\.?)\b[^)]*\)', re.I)
_TITLE_DASH_NOTE = re.compile(r'\s+--?\s+.*$')
_TITLE_COMMA_NOTE = re.compile(
    r',\s*(?:winter|summer|spring|fall|autumn|ya|yeah|edition|version|remake|remix|final)\b.*$',
    re.I)
_TITLE_MONTH = (
    r'(?:jan(?:uary)?|feb(?:ruary)?|mar(?:ch)?|apr(?:il)?|may|june?|july?|'
    r'aug(?:ust)?|sep(?:t(?:ember)?)?|oct(?:ober)?|nov(?:ember)?|dec(?:ember)?)'
)
_TITLE_DATE = re.compile(rf'\s+(?:{_TITLE_MONTH}\.?\s+)?\d{{4}}\b.*$', re.I)
_TITLE_VERSION = re.compile(r'\s+v\.?\s*\d.*$', re.I)
_TITLE_THE_WORD = re.compile(r'^the\s+\S+$', re.I)
_TITLE_STOP = frozenset({
    'the', 'a', 'an', 'me', 'you', 'us', 'it', 'map', 'level', 'quake', 'quake2',
    'dm', 'deathmatch', 'unknown', 'n/a', 'na', 'none', 'anonymous', 'various',
    'someone', 'author', 'by',
})


def _q2_plain(text: str) -> str:
    """Quake II stores colored letters as ASCII with the high bit set."""
    out = []
    for ch in text:
        code = ord(ch)
        if code < 128:
            out.append(ch)
            continue
        low = code & 127
        out.append(chr(low) if 32 <= low < 127 else ' ')
    return ''.join(out)


def title_author(message: str) -> str:
    """Mapper named in a level title, such as 'Bunker by Electric9'."""
    text = _q2_plain(message).replace('\\n', '\n').replace('\r', '\n')
    matches = list(_TITLE_BY.finditer(text))
    primary: list[str] = []
    secondary: list[str] = []
    for index, match in enumerate(matches):
        before = text[:match.start()].rstrip(' \t-:|/.\\')
        end = matches[index + 1].start() if index + 1 < len(matches) else len(text)
        credit = _credit_after_by(text[match.end():end])
        if not credit:
            continue
        inside = text[:match.start()].count('(') > text[:match.start()].count(')')
        if inside or _TITLE_ROLE.search(before):
            secondary.append(credit)
        else:
            primary.append(credit)
    return _prefer_title_credit(primary, secondary)


def _prefer_title_credit(primary: list[str], secondary: list[str]) -> str:
    """A phrase such as 'by the Sea' loses to a later named credit."""
    for group in (primary, secondary):
        named = [credit for credit in group if not _TITLE_THE_WORD.match(credit)]
        if named:
            return named[0]
        if group:
            return group[0]
    return ''


def _credit_after_by(chunk: str) -> str:
    """Use the name on the by-line, or the next line when that line is only art."""
    lines = chunk.split('\n')
    if not lines:
        return ''
    direct = _clean_title_credit(lines[0])
    if direct:
        return direct
    for line in lines[1:5]:
        if not line.strip():
            continue
        credit = _clean_title_credit(line)
        if credit:
            return credit
    return ''


def _clean_title_credit(raw: str) -> str:
    name = re.sub(r'\s+', ' ', raw).strip().lstrip(' :|-]>*')
    if len(name) >= 2 and name.startswith('*') and name.endswith('*'):
        name = name.strip('*').strip()
    cut = re.match(r'^(.*?)\.{3,}.*$', name)
    if cut and cut.group(1).strip():
        name = cut.group(1)
    else:
        name = name.lstrip('.')
    name = _TITLE_EMAIL.sub('', name)
    name = re.sub(r'\s+\S+@\S+.*$', '', name)
    name = re.sub(r'\s*[\[<(]?\s*https?://\S+', '', name, flags=re.I)
    name = re.sub(r'\s*:?\s*UIN\s*:.*$', '', name, flags=re.I)
    name = re.sub(r'\s+idea\s+from\b.*$', '', name, flags=re.I)
    name = _TITLE_NOTE_PAREN.sub('', name)
    name = re.sub(r'\s*\((?:modified|and|for|aka|version|ver|v\.?)\b[^)]*$', '', name, flags=re.I)
    name = _TITLE_COMMA_NOTE.sub('', name)
    name = _TITLE_DASH_NOTE.sub('', name)
    name = _TITLE_DATE.sub('', name)
    name = _TITLE_VERSION.sub('', name)
    name = re.sub(r'\s*[:;]-?[)D(]+\s*$', '', name)
    name = name.strip(' \t.,;:|-*')
    while name.endswith(')') and name.count(')') > name.count('('):
        name = name[:-1].rstrip(' \t.,;:|-*')
    while name.endswith(']') and name.count(']') > name.count('['):
        name = name[:-1].rstrip(' \t.,;:|-*')
    name = re.sub(
        r'\s+(?:logos?|textures?|concepts?|sounds?|music|models?|skins?|gfx|graphics|editing)\s*$',
        '', name, flags=re.I).strip()
    if name.startswith('(') and name.endswith(')') and name.count('(') == 1:
        name = name[1:-1].strip()
    name = re.sub(r'\s+', ' ', name).strip()
    if not re.search(r'[A-Za-z]', name) or not 2 <= len(name) <= 80:
        return ''
    if len(name.split()) > 8 or 'http' in name.lower() or 'hence' in name.lower():
        return ''
    if name.casefold() in _TITLE_STOP:
        return ''
    return name


def _worldspawn_body(entities: str) -> str:
    """First worldspawn block. Braces inside a quoted title stay in the block."""
    start = entities.find('{')
    while start >= 0:
        i = start + 1
        quoted = False
        while i < len(entities):
            ch = entities[i]
            if ch == '\\' and quoted and i + 1 < len(entities):
                i += 2
                continue
            if ch == '"':
                quoted = not quoted
            elif ch == '}' and not quoted:
                body = entities[start + 1:i]
                if re.search(r'"classname"\s+"worldspawn"', body, re.I):
                    return body
                start = entities.find('{', i + 1)
                break
            i += 1
        else:
            return ''
    return ''


def entity_text_credit(entities: str) -> tuple[str, str]:
    """Return (name, kind) from a worldspawn author key, or from its title line."""
    body = _worldspawn_body(entities)
    if not body:
        return '', ''
    found = re.search(r'"(?:_?author|map_author|mapper)"\s+"([^"\r\n]{2,100})"', body, re.I)
    if found and found.group(1).strip():
        return found.group(1).strip()[:100], 'BSP author key'
    message = re.search(r'"message"\s+"([^"]{0,400})"', body, re.I)
    if not message:
        return '', ''
    named = title_author(message.group(1))
    return (named, 'BSP map title') if named else ('', '')


def bsp_credit(data: bytes) -> tuple[str, str]:
    """Read a worldspawn credit from BSP bytes. Kind is 'BSP author key' or 'BSP map title'."""
    if len(data) < 160 or data[:4] != b'IBSP':
        return '', ''
    try:
        version, = struct.unpack_from('<i', data, 4)
        start, length = struct.unpack_from('<ii', data, 8)
    except struct.error:
        return '', ''
    if version != 38 or start < 160 or not 0 <= length <= 2_000_000 or start + length > len(data):
        return '', ''
    entities = data[start:start + length].decode('latin1', 'replace')
    return entity_text_credit(entities)


def bsp_author(data: bytes) -> str:
    """Read a worldspawn credit: an author key, or a 'by Name' level title."""
    return bsp_credit(data)[0]


def bsp_file_credit(path: Path) -> tuple[str, str]:
    try:
        with path.open('rb') as f:
            header = f.read(160)
            if len(header) != 160 or header[:4] != b'IBSP':
                return '', ''
            start, length = struct.unpack_from('<ii', header, 8)
            if start < 160 or not 0 <= length <= 2_000_000 or start + length > path.stat().st_size:
                return '', ''
            f.seek(start)
            # Reconstruct a minimal contiguous BSP without reading all geometry.
            entities = f.read(length)
            prefix = bytearray(160)
            prefix[:4] = b'IBSP'
            struct.pack_into('<i', prefix, 4, 38)
            struct.pack_into('<ii', prefix, 8, 160, length)
            return bsp_credit(bytes(prefix) + entities)
    except (OSError, struct.error):
        return '', ''


def bsp_file_author(path: Path) -> str:
    return bsp_file_credit(path)[0]


def lookup_tastyspleen_author(name: str, opener=None) -> tuple[str,str]:
    """User-initiated public .txt readme lookup. No bulk scans or site crawling.

    Return (author, source URL). Only trusted fixed hosts and safe local map ids
    are queried, over HTTPS. Requests are capped in time and size.
    """
    from urllib.request import Request, urlopen
    from urllib.error import URLError, HTTPError
    name=safe_map_name(name)
    opener = opener or urlopen
    for folder in ('https://tastyspleen.net/~quake2/baseq2/maps/',
                   'https://tastyspleen.net/~p1/quake2/weapons/maps/'):
        url=folder+name+'.txt'
        try:
            req=Request(url,headers={'User-Agent':'EraserUltraLauncher/0.6 (readme metadata; single-map lookup)'})
            with opener(req,timeout=6) as response:
                raw=response.read(150001)
            if len(raw)>150000:continue
            author=parse_readme_author(raw.decode('latin1','replace'))
            if author: return author,url
        except (OSError,URLError,HTTPError,TimeoutError,ValueError):
            continue
    return '',''


def _bsp_entity_lump(data: bytes) -> bytes:
    """Return lowercase entity lump bytes from a Q2 IBSP, or empty."""
    if len(data) < 160 or data[:4] != b'IBSP':
        return b''
    try:
        version, = struct.unpack_from('<i', data, 4)
        start, length = struct.unpack_from('<ii', data, 8)
    except struct.error:
        return b''
    if version != 38 or start < 160 or length < 0 or length > 2_000_000 or start + length > len(data):
        return b''
    return data[start:start + length].lower()


def bsp_map_type(data: bytes) -> str:
    """Identify CTF map entities from the Quake II BSP header/entity lump."""
    entities = _bsp_entity_lump(data)
    if not entities:
        return 'Unknown'
    if b'"item_flag_team1"' in entities and b'"item_flag_team2"' in entities:
        return 'CTF'
    if b'"info_player_deathmatch"' in entities:
        return 'Deathmatch'
    return 'Unknown'


def bsp_has_rescues(data: bytes) -> bool:
    """True if the BSP entity lump contains PocketBot-rescuable prisoners."""
    entities = _bsp_entity_lump(data)
    if not entities:
        return False
    # PocketBot registers misc_insane / misc_actor as rescue prisoners.
    return b'"classname" "misc_insane"' in entities or b'"classname" "misc_actor"' in entities


def pak_map_details(path: Path) -> tuple[dict[str, str], dict[str, tuple[str, str]]]:
    """Read map type and worldspawn credit from a Quake PAK. Bounded, no extraction."""
    found: dict[str, str] = {}
    credits: dict[str, tuple[str, str]] = {}
    try:
        with open(path, 'rb') as f:
            hdr = f.read(12)
            if len(hdr) != 12:
                return found, credits
            magic, offset, size = struct.unpack('<4sii', hdr)
            total = path.stat().st_size
            if magic != b'PACK' or offset < 12 or size < 0 or size % 64 or size > 64 * 200000 or offset + size > total:
                return found, credits
            f.seek(offset)
            entries = []
            for _ in range(size // 64):
                raw = f.read(64)
                if len(raw) != 64:
                    break
                name = _map_from_filename(raw[:56].split(b'\0', 1)[0].decode('latin1', errors='replace'))
                item_at, item_len = struct.unpack_from('<ii', raw, 56)
                if name and item_at >= 0 and 160 <= item_len <= 100_000_000 and item_at + item_len <= total:
                    entries.append((name, item_at, item_len))
            for name, item_at, item_len in entries:
                f.seek(item_at)
                hdr = f.read(160)
                if len(hdr) < 160:
                    continue
                try:
                    ent_at, ent_len = struct.unpack_from('<ii', hdr, 8)
                except struct.error:
                    continue
                if (hdr[:4] == b'IBSP' and ent_at >= 160 and 0 <= ent_len <= 2_000_000
                        and ent_at + ent_len <= item_len):
                    f.seek(item_at + ent_at)
                    # Avoid reading entire map into memory to detect entity type.
                    raw_ent = f.read(ent_len)
                    entity = raw_ent.lower()
                    if b'"item_flag_team1"' in entity and b'"item_flag_team2"' in entity:
                        found[name] = 'CTF'
                    elif b'"info_player_deathmatch"' in entity:
                        found[name] = 'Deathmatch'
                    credit, kind = entity_text_credit(raw_ent.decode('latin1', 'replace'))
                    if credit:
                        credits[name] = (credit, kind)
    except OSError:
        pass
    return found, credits


def pak_map_types(path: Path) -> dict[str, str]:
    """Read BSP entity metadata from Quake PAK; bounded, no extraction."""
    kinds, _credits = pak_map_details(path)
    return kinds


def version_title_key(message: str) -> str:
    """Level title with notes such as beta, remix, and bracketed tags removed."""
    text = message.lower().replace('\\n', ' ').replace('\n', ' ')
    text = re.sub(r'\[[^\]]*\]', ' ', text)
    text = re.sub(r'\([^)]*\)', ' ', text)
    text = re.sub(r'[^a-z0-9]+', ' ', text)
    text = re.sub(r'\b(?:beta|final|remix|version|ver|v1|v2|old)\b', ' ', text)
    return re.sub(r'\s+', ' ', text).strip()


def revision_rank(name: str) -> tuple[str, tuple]:
    """Group id and newness. A later letter, or a v2/final suffix, ranks newer."""
    name = name.lower()
    older = re.match(r'^(.*?)(?:_old|_beta|_b1)$', name)
    if older and older.group(1):
        return older.group(1), (0, '')
    newer = re.match(r'^(.*?)(?:_v2|v2|final)$', name)
    if newer and newer.group(1):
        return newer.group(1), (2, '')
    letter = re.match(r'^(.*\d)([a-z])$', name)
    if letter:
        return letter.group(1), (1, letter.group(2))
    return name, (1, '')


def newer_map_versions(rows: list[tuple[str, str, int]]) -> dict[str, str]:
    """Map an older installed copy to the newer map it duplicates.

    rows are (name, worldspawn message, file size). Names that only share a
    number stay separate until their level titles match. A file smaller than
    half the largest copy is not treated as the current version.
    """
    grouped: dict[str, list[tuple[str, str, tuple, int]]] = {}
    for name, message, size in rows:
        group, rank = revision_rank(name)
        title = version_title_key(message)
        if len(title) < 3:
            continue
        grouped.setdefault(group, []).append((name, title, rank, max(0, int(size))))
    replaced: dict[str, str] = {}
    for members in grouped.values():
        by_title: dict[str, list[tuple[str, str, tuple, int]]] = {}
        for member in members:
            by_title.setdefault(member[1], []).append(member)
        for titled in by_title.values():
            if len(titled) < 2:
                continue
            largest = max(member[3] for member in titled)
            floor = largest * 0.5
            eligible = [member for member in titled if largest <= 0 or member[3] >= floor]
            if not eligible:
                eligible = titled
            keeper = max(eligible, key=lambda member: member[2])[0]
            for name, _title, _rank, _size in titled:
                if name != keeper:
                    replaced[name] = keeper
    return replaced


def bsp_file_message(path: Path) -> str:
    """Worldspawn message, or empty when the map has no level title."""
    try:
        with path.open('rb') as handle:
            header = handle.read(160)
            if len(header) != 160 or header[:4] != b'IBSP':
                return ''
            start, length = struct.unpack_from('<ii', header, 8)
            if start < 160 or not 0 <= length <= 2_000_000 or start + length > path.stat().st_size:
                return ''
            handle.seek(start)
            entities = handle.read(length).decode('latin1', 'replace')
    except (OSError, struct.error):
        return ''
    found = re.search(r'"message"\s+"([^"]{0,400})"', _worldspawn_body(entities), re.I)
    return found.group(1) if found else ''


def bsp_file_type(path: Path) -> str:
    try:
        if path.stat().st_size > 100_000_000:
            return 'Unknown'
        with open(path, 'rb') as f:
            header = f.read(160)
            if len(header) != 160 or header[:4] != b'IBSP':
                return 'Unknown'
            version, = struct.unpack_from('<i', header, 4)
            offset, size = struct.unpack_from('<ii', header, 8)
            if version != 38 or offset < 160 or size < 0 or size > 2_000_000:
                return 'Unknown'
            if offset + size > path.stat().st_size:
                return 'Unknown'
            f.seek(offset)
            entities = f.read(size).lower()
        if b'"item_flag_team1"' in entities and b'"item_flag_team2"' in entities:
            return 'CTF'
        if b'"info_player_deathmatch"' in entities:
            return 'Deathmatch'
    except OSError:
        pass
    return 'Unknown'


def effective_map_type(rec: MapRecord) -> str:
    """User correction when set, otherwise the type read from the map."""
    if rec.mode_override in ('Deathmatch', 'CTF'):
        return rec.mode_override
    return rec.map_type or 'Unknown'


def compatible_map_type(rec: MapRecord, game_type: str) -> bool:
    """Unknown maps remain visible. Explicit mismatches are excluded."""
    kind = rec.map_type if rec.mode_override == 'Auto' else rec.mode_override
    if game_type == 'Capture the Flag':
        return kind in ('CTF', 'Unknown')
    if game_type == 'Freeze tag':
        return kind in ('Deathmatch', 'Unknown')
    if game_type == 'Crate deathmatch':
        return kind in ('Deathmatch', 'Unknown')
    # Free-for-all and any unknown/legacy game_type string filter like deathmatch.
    return kind in ('Deathmatch', 'Unknown')


def replace_file(src: Path, dst: Path, attempts: int = 8) -> None:
    """Replace dst with src.

    Windows often returns sharing-violation (WinError 32) for a moment after
    a multi-megabyte write, while the previous file is still open. Wait and
    try the rename again.
    """
    delay = 0.05
    last: OSError | None = None
    for attempt in range(attempts):
        try:
            os.replace(src, dst)
            return
        except OSError as exc:
            last = exc
            sharing = getattr(exc, 'winerror', None) in (5, 32) or exc.errno in (
                errno.EACCES, errno.EPERM, errno.EBUSY)
            if not sharing or attempt + 1 == attempts:
                raise
            time.sleep(delay)
            delay = min(delay * 2, 0.4)
    if last is not None:
        raise last


class Library:
    def __init__(self, state_path: Path):
        self.state_path = Path(state_path)
        self.state: dict = {}
        self._save_lock = threading.Lock()
        self.load()

    def load(self) -> None:
        self.state = {"maps": {}, "queue": [], "settings": {}, "sessions": [], "rotation_hash": ""}
        if self.state_path.is_file():
            try:
                data = json.loads(self.state_path.read_text(encoding="utf-8"))
                if isinstance(data, dict):
                    self.state.update(data)
            except (OSError, json.JSONDecodeError):
                pass
        for key, fallback in (("maps", {}), ("queue", []), ("settings", {}), ("sessions", [])):
            if not isinstance(self.state[key], type(fallback)):
                self.state[key] = fallback

    def save(self) -> None:
        payload = json.dumps(self.state, indent=2, ensure_ascii=False)
        with self._save_lock:
            self.state_path.parent.mkdir(parents=True, exist_ok=True)
            temp = self.state_path.with_suffix(".tmp")
            temp.write_text(payload, encoding="utf-8")
            try:
                replace_file(temp, self.state_path)
            except OSError:
                temp.unlink(missing_ok=True)
                raise

    def record(self, name: str) -> MapRecord:
        name = safe_map_name(name)
        raw = self.state["maps"].get(name, {})
        clean = {k: raw[k] for k in MapRecord.__dataclass_fields__ if k in raw}
        return MapRecord(name=name, **{k: v for k, v in clean.items() if k != 'name'})

    def update(self, rec: MapRecord) -> None:
        self.state["maps"][safe_map_name(rec.name)] = asdict(rec)

    def mark_played(self, name: str) -> None:
        rec = self.record(name)
        rec.played_count += 1
        rec.last_played = now_iso()
        self.update(rec)
        self.save()

    def mark_favorite(self, name: str, favorite: Optional[bool] = None) -> bool:
        rec = self.record(name)
        rec.favorite = not rec.favorite if favorite is None else favorite
        self.update(rec)
        self.save()
        return rec.favorite

    def saved_records(self) -> list[MapRecord]:
        """Installed maps already stored in the registry. Does not read game files."""
        rows = []
        for name, raw in self.state["maps"].items():
            if isinstance(raw, dict) and raw.get("sources"):
                rows.append(self.record(name))
        return sorted(rows, key=lambda rec: rec.name)

    def registry_action(self, game_root: Path) -> str:
        """'ready' draws the saved list. 'stamp' adopts it. 'scan' reads map files."""
        maps = self.state.get("maps") or {}
        installed = any(isinstance(raw, dict) and raw.get("sources") for raw in maps.values())
        if not installed:
            return "scan"
        revision = self.state.get("scan_revision")
        root = self.state.get("scanned_root") or ""
        if not isinstance(revision, int) or revision < 1 or not root:
            return "stamp"
        if revision < LIBRARY_SCAN_REVISION:
            return "scan"
        if not _same_folder(str(root), game_root):
            return "scan"
        return "ready"

    def adopt_registry(self, game_root: Path) -> None:
        """Trust the saved map list for this game folder. Does not open map files."""
        self.state["scan_revision"] = LIBRARY_SCAN_REVISION
        self.state["scanned_root"] = str(Path(game_root).resolve())
        self.save()

    def attach_route(self, path: Path, *, active: bool) -> bool:
        """Record one route file on its map. The caller saves. Returns True if it changed."""
        try:
            name = safe_map_name(Path(path).stem)
        except ValueError:
            return False
        raw = self.state["maps"].get(name)
        if not isinstance(raw, dict) or not raw.get("sources"):
            return False
        rec = self.record(name)
        location = str(Path(path))
        changed = False
        if location not in rec.route_files:
            rec.route_files = sorted([*rec.route_files, location])
            changed = True
        if active and location not in rec.route_active_files:
            rec.route_active_files = sorted([*rec.route_active_files, location])
            changed = True
        players = route_default_players(rec.route_files, rec.route_active_files)
        if players != rec.default_players:
            rec.default_players = players
            changed = True
        if changed:
            self.update(rec)
        return changed

    def _apply_older_versions(self, names) -> None:
        """Flag older copies when a newer file of the same level is installed."""
        buckets: dict[str, list[str]] = {}
        for name in names:
            buckets.setdefault(revision_rank(name)[0], []).append(name)
        candidates = [name for group in buckets.values() if len(group) > 1 for name in group]
        rows = []
        for name in candidates:
            rec = self.record(name)
            path = next((Path(src) for src in rec.sources
                         if ' :: ' not in src and src.lower().endswith('.bsp')), None)
            if path is None or not path.is_file():
                rows.append((name, '', 0))
                continue
            rows.append((name, bsp_file_message(path), path.stat().st_size))
        replaced = newer_map_versions(rows)
        for name in names:
            rec = self.record(name)
            keeper = replaced.get(name, '')
            if rec.obsolete == bool(keeper) and rec.replaced_by == keeper:
                continue
            rec.obsolete = bool(keeper)
            rec.replaced_by = keeper
            self.update(rec)

    def scan(self, game_dir: Path, mod_name: str, extra_dirs: Optional[list[Path]] = None) -> list[MapRecord]:
        root = Path(game_dir)
        game_dirs = [root / "baseq2", root / mod_name]
        # Additional paths are route libraries, not necessarily installed map dirs.
        found: dict[str, set[str]] = {}
        routes: dict[str, set[str]] = {}
        active_routes: dict[str, set[str]] = {}
        map_types: dict[str, str] = {}
        # rank: map title 1, author key 2, readme 3. A later equal rank replaces.
        author_credits: dict[str, tuple[str, str, int]] = {}

        def add_map(name: Optional[str], src: str) -> None:
            if name:
                found.setdefault(name, set()).add(src)

        def note_author(map_name: str, credit: str, source: str, rank: int) -> None:
            if not credit:
                return
            prev = author_credits.get(map_name)
            if prev is None or rank >= prev[2]:
                author_credits[map_name] = (credit, source, rank)

        def add_route(name: Optional[str], src: str, active: bool = False) -> None:
            if name and MAP_ID.fullmatch(name):
                routes.setdefault(name.lower(), set()).add(src)
                if active:
                    active_routes.setdefault(name.lower(), set()).add(src)

        for directory in game_dirs:
            if not directory.is_dir():
                continue
            map_dir = directory / "maps"
            if map_dir.is_dir():
                for p in map_dir.glob("*.bsp"):
                    name = _map_from_filename('maps/' + p.name)
                    add_map(name, str(p))
                    if name:
                        map_types[name] = bsp_file_type(p)
                        credit, kind = bsp_file_credit(p)
                        if credit:
                            note_author(name, credit, f'{kind}: {p}', 2 if kind == 'BSP author key' else 1)
                        for readme in (map_dir / (p.stem + '.txt'), directory / (p.stem + '.txt')):
                            if readme.is_file():
                                from_readme = readme_author(readme)
                                if from_readme:
                                    note_author(name, from_readme, 'Readme: ' + str(readme), 3)
                                    break
            for p in directory.iterdir():
                if not p.is_file():
                    continue
                if p.suffix.lower() == '.pak':
                    for name in read_pak_map_names(p):
                        add_map(name, str(p))
                    kinds, credits = pak_map_details(p)
                    for name, kind in kinds.items():
                        if kind != 'Unknown':
                            map_types[name] = kind
                    for name, (credit, how) in credits.items():
                        note_author(name, credit, f'{how}: {p}', 2 if how == 'BSP author key' else 1)
                elif p.suffix.lower() in ('.pk3', '.pkz'):
                    try:
                        with zipfile.ZipFile(p) as zf:
                            info_files=zf.infolist()
                            for fi in info_files:
                                name = _map_from_filename(fi.filename)
                                add_map(name, str(p))
                                if name and 160 <= fi.file_size <= 100_000_000:
                                    try:
                                        payload = zf.read(fi)
                                        kind = bsp_map_type(payload)
                                        if kind != 'Unknown':
                                            map_types[name] = kind
                                        credit, how = bsp_credit(payload)
                                        if credit:
                                            note_author(name, credit, f'{how}: {p} :: {fi.filename}',
                                                        2 if how == 'BSP author key' else 1)
                                    except (OSError, RuntimeError, zipfile.BadZipFile, ValueError):
                                        pass
                            # PK3s sometimes include accompanying readmes.
                            for fi in info_files:
                                if fi.is_dir() or fi.file_size > 150_000 or not fi.filename.lower().endswith('.txt'):
                                    continue
                                candidate = Path(fi.filename.replace('\\','/')).stem.lower()
                                if candidate not in found:
                                    continue
                                try:
                                    author=parse_readme_author(zf.read(fi).decode('latin1','replace'))
                                    if author:
                                        note_author(candidate, author, f'PK3 readme: {p} :: {fi.filename}', 3)
                                except (OSError,RuntimeError,zipfile.BadZipFile,ValueError):
                                    pass
                    except (OSError, zipfile.BadZipFile):
                        continue
        # Discover routes across sibling mods (including historical eraser/r​outes),
        # optional user-selected folders, and PAK/PK3 archives. Never move files.
        for name, location, is_active in discover_route_files(root, mod_name, extra_dirs):
            add_route(name, location, is_active)
        for name in found:
            rec = self.record(name)
            rec.sources = sorted(found[name])
            rec.route_files = sorted(routes.get(name, []))
            rec.route_active_files = sorted(active_routes.get(name, []))
            rec.default_players = route_default_players(rec.route_files, rec.route_active_files)
            if map_types.get(name, 'Unknown') != 'Unknown':
                rec.map_type = map_types[name]
            if name in author_credits:
                rec.author, rec.author_source, _rank = author_credits[name]
            self.update(rec)
        self._apply_older_versions(found)
        # Do not destroy records for uninstalled maps; they preserve play history.
        self.state["scan_revision"] = LIBRARY_SCAN_REVISION
        self.state["scanned_root"] = str(root.resolve())
        self.save()
        return sorted((self.record(n) for n in found), key=lambda r: r.name)


def _same_folder(saved: str, game_root: Path) -> bool:
    try:
        left = os.path.normcase(str(Path(saved).resolve()))
        right = os.path.normcase(str(Path(game_root).resolve()))
    except OSError:
        return False
    return left == right


def _archive_routes(path: Path) -> list[tuple[str, str]]:
    """List plausible route files in PAK/PK3 archives without extraction."""
    results = []
    try:
        if path.suffix.lower() == '.pak':
            with path.open('rb') as f:
                header = f.read(12)
                if len(header) != 12: return results
                magic, offset, size = struct.unpack('<4sii', header)
                total = path.stat().st_size
                if magic != b'PACK' or offset < 12 or size < 0 or size % 64 or size > 64 * 200000 or offset + size > total:
                    return results
                f.seek(offset)
                for _ in range(size // 64):
                    entry = f.read(64)
                    if len(entry) != 64: break
                    internal = entry[:56].split(b'\0', 1)[0].decode('latin1', 'replace').replace('\\', '/')
                    leaf = Path(internal).name
                    stem, suffix = os.path.splitext(leaf)
                    if suffix.lower() in ROUTE_SUFFIXES and MAP_ID.fullmatch(stem):
                        results.append((stem.lower(), f'{path} :: {internal}'))
        elif path.suffix.lower() in ('.pk3', '.pkz'):
            with zipfile.ZipFile(path) as zf:
                for name in zf.namelist():
                    leaf = Path(name.replace('\\', '/')).name
                    stem, suffix = os.path.splitext(leaf)
                    if suffix.lower() in ROUTE_SUFFIXES and MAP_ID.fullmatch(stem):
                        results.append((stem.lower(), f'{path} :: {name}'))
    except (OSError, zipfile.BadZipFile, RuntimeError, ValueError):
        pass
    return results


def discover_route_files(game_root: Path, mod_name: str, extra_dirs: Optional[list[Path]] = None) -> list[tuple[str, str, bool]]:
    """Read-only route search. Return (map name, source, active-mod accessible).

    Scans plausible route dirs throughout sibling Quake II mods; optional external
    folders; plus archives sitting in top-level mod directories. Does not assume a
    route in an unrelated mod folder is automatically available to Eraser Ultra.
    """
    root = Path(game_root)
    active_folders = {str((root / x).resolve()).casefold() for x in ('baseq2', mod_name)}
    # Yamagi Quake II writes configuration / mod data into Documents/YamagiQ2
    # on Windows, unless launched with -portable. This is separate from Quake2/.
    # Check it automatically only when the known Yamagi executable is present.
    user_mods = []
    if (root / 'yquake2.exe').is_file() or (root / 'quake2.exe').is_file() and (root / 'yquake2.dll').is_file():
        candidates = [Path.home() / 'Documents' / 'YamagiQ2']
        if os.environ.get('OneDrive'):
            candidates.append(Path(os.environ['OneDrive']) / 'Documents' / 'YamagiQ2')
        for base in candidates:
            if base.is_dir():
                try: user_mods.extend(d for d in base.iterdir() if d.is_dir() and not d.is_symlink())
                except OSError: pass
                for name in ('baseq2', mod_name):
                    active_folders.add(str((base / name).resolve()).casefold())
    paths = []
    try:
        paths = [p for p in root.iterdir() if p.is_dir() and not p.is_symlink()]
    except OSError:
        pass
    extras = [Path(p) for p in (extra_dirs or []) if str(p).strip()]
    # Limit archive scans to likely Quake II mod directories, not arbitrary other folders.
    scan_roots = list(dict.fromkeys([root / 'baseq2', root / mod_name, *paths, *user_mods, *extras]))
    discovered: dict[tuple[str, str], bool] = {}
    def record(name: str, source: str, active: bool):
        key=(name, source)
        discovered[key] = discovered.get(key, False) or active
    for directory in scan_roots:
        if not directory.is_dir() or directory.is_symlink():
            continue
        # If a user points to a routes folder, scan it as well.
        top = directory.name.casefold()
        direct_route_dir = top in ('routes', 'route')
        active = (str(directory.resolve()).casefold() in active_folders)
        route_folders = [directory] if direct_route_dir else [directory / 'routes', directory / 'route']
        # Also permit historically nonstandard nested collections, bounded to 4 levels.
        for path, dirs, _files in os.walk(directory, followlinks=False):
            rel = Path(path).relative_to(directory)
            depth = len(rel.parts)
            dirs[:] = [d for d in dirs if not (Path(path) / d).is_symlink() and d not in ('.git','__pycache__') and depth < 4]
            if Path(path).name.casefold() in ('routes', 'route') and Path(path) not in route_folders:
                route_folders.append(Path(path))
        # Support loose routes in the top level too, as v0.5.8 did.
        if not direct_route_dir:
            route_folders.append(directory)
        for folder in dict.fromkeys(route_folders):
            if not folder.is_dir(): continue
            # Route files directly inside each folder; nested /routes folders discovered above.
            try:
                for path in folder.iterdir():
                    if path.is_file() and path.suffix.lower() in ROUTE_SUFFIXES and MAP_ID.fullmatch(path.stem):
                        record(path.stem.lower(), str(path), active)
            except OSError: continue
        # Only scan archives in the mod root, avoiding costly scans of nested assets.
        # If custom directory is provided, its archives are included as a route library.
        try:
            archives=(p for p in directory.iterdir() if p.is_file() and p.suffix.lower() in ('.pak','.pk3','.pkz'))
            for archive in archives:
                for name, source in _archive_routes(archive):
                    record(name, source, active)
        except OSError:
            pass
    return [(name, source, active) for (name, source), active in sorted(discovered.items())]


def read_pak_map_names(path: Path) -> set[str]:
    """Read Quake II PAK directory only, without extracting untrusted content."""
    names: set[str] = set()
    try:
        with open(path, 'rb') as f:
            hdr = f.read(12)
            if len(hdr) != 12:
                return names
            magic, offset, size = struct.unpack('<4sii', hdr)
            file_size = path.stat().st_size
            if magic != b'PACK' or offset < 12 or size < 0 or size % 64 != 0 or size > 64 * 200000 or offset + size > file_size:
                return names
            f.seek(offset)
            for _ in range(size // 64):
                entry = f.read(64)
                if len(entry) != 64:
                    break
                raw_name = entry[:56].split(b'\x00', 1)[0]
                name = _map_from_filename(raw_name.decode('latin1', errors='replace'))
                if name:
                    names.add(name)
    except OSError:
        pass
    return names


def client_config_lines(settings: dict) -> list[str]:
    """Quake II *client* preferences; blanks don't overwrite installed preferences.

    +mlook is a console command (not a settable cvar). freelook is also set
    for engines which prefer that persistent cvar. Frame cap differs by port.
    """
    from balance import PROFILE_048

    lines = ['// Player / client settings (not server match rules).',
             'set freelook "1"', 'set lookspring "0"', '+mlook',
             'bind w "+forward"', 'bind a "+moveleft"',
             'bind s "+back"', 'bind d "+moveright"',
             'bind KP_PLUS "sizeup"', 'bind KP_MINUS "sizedown"']

    def optional_int(key: str, cvar: str, minimum: int, maximum: int, default: str | None = None) -> None:
        raw = str(settings.get(key, '')).strip()
        if not raw:
            if default is None:
                return
            raw = default
        if not re.fullmatch(r'[0-9]{1,6}', raw):
            raise ValueError(f'{key}: enter a whole number ({minimum}–{maximum}), or leave blank.')
        value = int(raw)
        if not minimum <= value <= maximum:
            raise ValueError(f'{key}: enter a value from {minimum} to {maximum}.')
        lines.append(f'set {cvar} "{value}"')

    optional_int('game_fov', 'fov', 60, 140, default='110')
    fps = str(settings.get('game_fps', '')).strip()
    if fps:
        target = str(settings.get('game_fps_target', 'Auto (by profile)'))
        target_cvars = {
            'Original Quake II (cl_maxfps)': 'cl_maxfps',
            'KMQuake2 (r_maxfps)': 'r_maxfps',
            'Yamagi Quake II (vid_maxfps)': 'vid_maxfps',
        }
        if target == 'Auto (by profile)':
            target_cvar = 'r_maxfps' if settings.get('balance_profile') == PROFILE_048 else 'cl_maxfps'
        elif target in target_cvars:
            target_cvar = target_cvars[target]
        else:
            raise ValueError('Choose a supported frame-cap command.')
        optional_int('game_fps', target_cvar, 30, 1000)

    raw_sensitivity = str(settings.get('game_sensitivity', '')).strip()
    if raw_sensitivity:
        if not re.fullmatch(r'(?:[0-9]{1,2})(?:\.[0-9]{1,3})?', raw_sensitivity):
            raise ValueError('Mouse sensitivity: enter a number from 0.1 to 30, or leave blank.')
        n = float(raw_sensitivity)
        if not 0.1 <= n <= 30:
            raise ValueError('Mouse sensitivity: enter a number from 0.1 to 30.')
        lines.append(f'set sensitivity "{format(n, "g")}"')

    selection = {
        'game_crosshair': ('crosshair', {'Off': '0', '1': '1', '2': '2', '3': '3'}),
        'game_always_run': ('cl_run', {'On': '1', 'Off': '0'}),
        'game_weapon_hand': ('hand', {'Right': '0', 'Left': '1', 'Centered': '2'}),
        'game_show_weapon': ('cl_gun', {'Show': '1', 'Hide': '0'}),
    }
    for key, (cvar, valid) in selection.items():
        value = str(settings.get(key, 'Keep game setting'))
        if value == 'Keep game setting':
            continue
        if value not in valid:
            raise ValueError(f'{key}: unsupported selection.')
        lines.append(f'set {cvar} "{valid[value]}"')
    player_name = str(settings.get('game_player_name', '')).strip()
    if player_name:
        if len(player_name) > 24:
            raise ValueError('Player name must be at most 24 characters.')
        lines.append('set name ' + cfg_quote(player_name))
    return lines


ROUTE_POP_STRUCT = struct.Struct('<4i2f3i')
ROUTE_POP_BYTES = ROUTE_POP_STRUCT.size


def _setting_on(value) -> bool:
    return str(value).strip().lower() in ('1', 'true', 'yes')


def specify_bot_num_enabled(settings: dict) -> bool:
    """True when every map should use the typed bot count.

    Older saves stored the opposite switch, map_default_bots. Checked meant
    "use the route." A save that never had either key follows the map.
    """
    if 'specify_bot_num' in settings and str(settings.get('specify_bot_num')).strip() != '':
        return _setting_on(settings.get('specify_bot_num'))
    if 'map_default_bots' in settings:
        return not _setting_on(settings.get('map_default_bots'))
    return False


def map_default_bots_enabled(settings: dict) -> bool:
    return not specify_bot_num_enabled(settings)


def bot_density_factor(settings: dict) -> float:
    """Scale for a map's scored bot count. 1 leaves it unchanged. Clamped to 0–4."""
    try:
        factor = float(str(settings.get('bot_density', 1)).strip() or '1')
    except (TypeError, ValueError):
        factor = 1.0
    if factor < 0:
        factor = 0.0
    if factor > 4:
        factor = 4.0
    return factor


def scale_route_bots(count: int, factor: float) -> int:
    scaled = int(float(count) * float(factor) + 0.5)
    if scaled < 0:
        scaled = 0
    if scaled > 63:
        scaled = 63
    return scaled


# Base64's average route trip is 12.5 seconds. That map is the 32-player ruler.
ROUTE_FIT_SECONDS = 12.5 / 32
# Base64's viewshed. At or below this, travel time stands.
ROUTE_OPEN_NEUTRAL = 6.61
# Across the next 0.55 visible nodes the travel score fades to the one-room floor.
# Amtal is just open of Base64 with a short trip, and that width lands it at 6.
ROUTE_OPEN_SPAN = 0.55
# A fully open room keeps this share of its travel score. 4u2map10a's shorter
# trip then lands at 3 players, and anything more open stays on this floor.
ROUTE_OPEN_FLOOR = 0.30
# A scored map at this size or smaller is a duel: you meet someone within a few rooms.
DUEL_PLAYER_LIMIT = 4


def route_player_count(seconds: float, degree: float, items: int, spawns: int) -> Optional[tuple[int, int]]:
    """(players, bots) from a measured route. None when the trip is too short to score.

    Travel time is the size of the map. Openness is how many route nodes a
    typical node can see, which drops as the map breaks into more rooms.
    Past Base64's viewshed the travel score fades, over the next 0.55 visible
    nodes, down to 30%. Amtal sits in that band and holds 6 players. A fully
    open room, such as 4u2map10a, is already on the floor and holds 3. A
    tighter graph keeps the travel score.
    Item count and spawn pads can only lower the result.
    """
    try:
        seconds = float(seconds)
        degree = float(degree)
        items = int(items)
        spawns = int(spawns)
    except (TypeError, ValueError):
        return None
    if seconds <= 1:
        return None
    fit = seconds / ROUTE_FIT_SECONDS
    if degree > ROUTE_OPEN_NEUTRAL:
        fade = min(1.0, (degree - ROUTE_OPEN_NEUTRAL) / ROUTE_OPEN_SPAN)
        fit *= 1.0 - fade * (1.0 - ROUTE_OPEN_FLOOR)
    ideal = int(fit + 0.5)
    if ideal < 2:
        ideal = 2
    if ideal > 64:
        ideal = 64
    if items > 0:
        cap = items // 3
        if cap < 2:
            cap = 2
        if ideal > cap:
            ideal = cap
    if spawns > 0 and ideal > spawns:
        ideal = spawns
    if ideal < 1:
        ideal = 1
    return ideal, max(0, ideal - 1)


def is_duel_count(players: int) -> bool:
    """True when a scored map is small enough that two players fill it."""
    try:
        players = int(players)
    except (TypeError, ValueError):
        return False
    return 1 <= players <= DUEL_PLAYER_LIMIT


def parse_route_population(data: bytes) -> Optional[tuple[int, int]]:
    """(ideal players, bot count) from the front of a version-14 route, or None.

    The stored player count is replaced from the trip time, so a file saved
    with an older ruler still reports the current score.
    """
    if len(data) < 4 + ROUTE_POP_BYTES:
        return None
    version = struct.unpack_from('<i', data, 0)[0]
    if version < 14:
        return None
    ideal, _low, _high, bots, trip, degree, items, spawns, _coverage = ROUTE_POP_STRUCT.unpack_from(data, 4)
    scored = route_player_count(trip, degree, items, spawns)
    if scored:
        return scored
    if ideal < 2 or bots < 0 or bots > 63:
        return None
    return int(ideal), int(bots)


@dataclass(frozen=True)
class RouteCoverage:
    """Item link percent and spawn-pad count stored in a version-14 route.

    coverage is the percent of counted items already linked. spawns is how
    many deathmatch pads the map had when the file was saved.
    """
    items: int
    coverage: int
    spawns: int


def parse_route_coverage(data: bytes) -> Optional[RouteCoverage]:
    if len(data) < 4 + ROUTE_POP_BYTES:
        return None
    version = struct.unpack_from('<i', data, 0)[0]
    if version < 14:
        return None
    _ideal, _low, _high, _bots, _trip, _degree, items, spawns, coverage = ROUTE_POP_STRUCT.unpack_from(data, 4)
    items = max(0, int(items))
    spawns = max(0, int(spawns))
    coverage = max(0, min(100, int(coverage)))
    return RouteCoverage(items, coverage, spawns)


def _read_route_header(source: str) -> Optional[bytes]:
    """First bytes of a loose or archived .rt3/.rtz. Archive hits use 'pak :: internal'."""
    need = 4 + ROUTE_POP_BYTES

    def from_rt3(handle) -> bytes:
        return handle.read(need)

    def from_rtz(bundle) -> Optional[bytes]:
        name = next((entry for entry in bundle.namelist() if entry.lower().endswith('.rt3')), '')
        if not name:
            return None
        with bundle.open(name) as handle:
            return from_rt3(handle)

    try:
        if ' :: ' in source:
            archive, internal = source.split(' :: ', 1)
            path = Path(archive)
            leaf = internal.replace('\\', '/').lower()
            if path.suffix.lower() not in ('.pk3', '.pkz', '.zip'):
                return None
            with zipfile.ZipFile(path) as bundle:
                if leaf.endswith('.rt3'):
                    with bundle.open(internal) as handle:
                        return from_rt3(handle)
                if leaf.endswith('.rtz'):
                    with zipfile.ZipFile(io.BytesIO(bundle.read(internal))) as inner:
                        return from_rtz(inner)
            return None
        path = Path(source)
        suffix = path.suffix.lower()
        if suffix == '.rtz':
            with zipfile.ZipFile(path) as bundle:
                return from_rtz(bundle)
        if suffix == '.rt3':
            with path.open('rb') as handle:
                return from_rt3(handle)
    except (OSError, zipfile.BadZipFile, KeyError, struct.error, RuntimeError):
        return None
    return None


def route_file_population(path: Path) -> Optional[tuple[int, int]]:
    """Read a loose .rt3 or .rtz. Only the header is loaded."""
    header = _read_route_header(str(path))
    if not header:
        return None
    return parse_route_population(header)


def route_source_population(source: str) -> Optional[tuple[int, int]]:
    """Read a discovered route. Archive hits look like 'pak :: internal/name'."""
    header = _read_route_header(source)
    if not header:
        return None
    return parse_route_population(header)


def _route_source_order(sources: list[str], active: Optional[list[str]] = None) -> list[str]:
    """Active-mod files first, then current .rt3/.rtz ahead of older suffixes."""
    active_set = set(active or [])

    def rank(src: str) -> int:
        leaf = src.lower().rsplit(' :: ', 1)[-1]
        return 0 if leaf.endswith(('.rt3', '.rtz')) else 1

    return sorted(active or [], key=rank) + sorted((s for s in sources if s not in active_set), key=rank)


def describe_route_coverage(sources: list[str], active: Optional[list[str]] = None) -> str:
    """Coverage line for the details pane. Uses the same file the score uses."""
    if not sources:
        return 'No route file for this map.'
    saw = False
    for src in _route_source_order(sources, active):
        header = _read_route_header(src)
        if not header:
            continue
        saw = True
        coverage = parse_route_coverage(header)
        if coverage:
            return (
                f'Items linked: {coverage.coverage}% of {coverage.items}.\n'
                f'Spawn pads: {coverage.spawns}/{coverage.spawns}.'
            )
    if saw:
        return 'This route is older than version 14, so item and spawn coverage are not in the file.'
    return 'A route file is listed, but its coverage could not be read.'


def active_route_files(mod_dir: Path, map_name: str) -> list[Path]:
    """Loose route files the game loads for this map from the mod's routes folder."""
    try:
        map_name = safe_map_name(map_name)
    except ValueError:
        return []
    mod_dir = Path(mod_dir)
    try:
        root = mod_dir.resolve()
    except OSError:
        return []
    if not root.is_dir():
        return []
    found: list[Path] = []
    seen: set[Path] = set()
    for folder_name in ('routes', 'route'):
        folder = root / folder_name
        if not folder.is_dir() or folder.is_symlink():
            continue
        try:
            entries = list(folder.iterdir())
        except OSError:
            continue
        for path in entries:
            if not path.is_file() or path.is_symlink():
                continue
            lower = path.name.lower()
            current = path.suffix.lower() in ROUTE_SUFFIXES and path.stem.lower() == map_name
            legacy = lower == f'{map_name}_rt.zipped'
            if not current and not legacy:
                continue
            try:
                resolved = path.resolve()
                resolved.relative_to(root)
            except (OSError, ValueError):
                continue
            if resolved in seen:
                continue
            seen.add(resolved)
            found.append(path)
    return sorted(found, key=lambda p: p.name.lower())


def backup_active_routes(mod_dir: Path, map_name: str) -> list[tuple[Path, Path]]:
    """Rename the mod's route files for this map so the next visit builds a new one.

    Each file stays in its folder with .bak added. A second backup of the same
    map gets a timestamp so the earlier backup is kept. Routes in other mods
    and inside archives are left where they are.
    """
    moved: list[tuple[Path, Path]] = []
    for path in active_route_files(mod_dir, map_name):
        dest = path.with_name(path.name + '.bak')
        if dest.exists():
            stamp = datetime.now().strftime('%Y%m%d-%H%M%S')
            dest = path.with_name(f'{path.name}.bak-{stamp}')
            extra = 2
            while dest.exists():
                dest = path.with_name(f'{path.name}.bak-{stamp}-{extra}')
                extra += 1
        path.rename(dest)
        moved.append((path, dest))
    return moved


def route_default_players(sources: list[str], active: Optional[list[str]] = None) -> int:
    """Ideal player count from the best scored route, or 0 when none is scored.

    Active-mod files win over copies found elsewhere. Current .rt3/.rtz files
    win over older route suffixes.
    """
    for src in _route_source_order(sources, active):
        found = route_source_population(src)
        if found:
            return found[0]
    return 0


def route_default_bots(mod_dir: Path, map_name: str) -> Optional[int]:
    """Bot count stored in a version-14 route file, or None when the file has no score."""
    try:
        map_name = safe_map_name(map_name)
    except ValueError:
        return None
    routes = Path(mod_dir) / 'routes'
    for path in (routes / f'{map_name}.rtz', routes / f'{map_name}.rt3'):
        found = route_file_population(path)
        if found:
            return found[1]
    return None


def apply_map_default_bots(mod_dir: Path, settings: dict, map_name: str, queue: Optional[list[str]] = None) -> dict:
    """Scale each route's bot count by the density for this launch.

    The typed number stays the fallback until a map has a score, and it is
    the count for every map when Specify number of bots is on.
    bot_num follows the opening map. roster_bots and maxclients follow the
    largest scored map in the queue, because a later map cannot grow the
    roster file or the latched client limit.
    """
    settings = dict(settings)
    if not map_default_bots_enabled(settings):
        return settings
    factor = bot_density_factor(settings)
    names: list[str] = []
    for name in (map_name, *(queue or [])):
        if name and name not in names:
            names.append(name)
    counts = [scale_route_bots(found, factor) for name in names if (found := route_default_bots(mod_dir, name)) is not None]
    if not counts:
        return settings
    opening = route_default_bots(mod_dir, map_name)
    if opening is not None:
        settings['bot_num'] = scale_route_bots(opening, factor)
    settings['roster_bots'] = max(counts)
    try:
        free = int(settings.get('bot_free_clients') or 0)
    except (TypeError, ValueError):
        free = 0
    try:
        clients = int(settings.get('maxclients') or 0)
    except (TypeError, ValueError):
        clients = 0
    need = min(64, max(counts) + max(free, 0) + 1)
    if clients < need:
        settings['maxclients'] = need
    return settings


ARENA_SKILL_LABELS = (
    '0 — Easy',
    '1 — Medium',
    '2 — Hard',
    '3 — Nightmare',
)


def arena_skill_level(value) -> int:
    """Arena deathmatch skill. Accepts 0–3 or the named labels."""
    text = str(value if value is not None else '').strip()
    for index, label in enumerate(ARENA_SKILL_LABELS):
        if text.casefold() == label.casefold():
            return index
    try:
        return max(0, min(3, int(text)))
    except (TypeError, ValueError):
        digit = text[:1]
        if digit.isdigit():
            return int(digit)
        return 1


def arena_skill_label(value) -> str:
    return ARENA_SKILL_LABELS[arena_skill_level(value)]


def make_launch_config(settings: dict, *, favorite_hotkey: bool = False) -> str:
    """Common Eraser cvars. Unknown Ultra-specific cvars are intentionally omitted."""
    int_settings = {
        'deathmatch': (1, 1), 'maxclients': (2, 64), 'timelimit': (0, 999),
        'fraglimit': (0, 9999), 'dmflags': (0, 2147483647), 'skill': (0, 3),
        'bot_num': (0, 64), 'bot_auto_skill': (0, 1), 'bot_chat': (0, 1),
        'bot_calc_nodes': (0, 1), 'bot_free_clients': (0, 64),
        'teamplay': (0, 1), 'bot_allow_client_commands': (0, 1),
        'ctffraglimit': (0, 9999)
    }
    lines = ['// Generated by PocketBot. Based on Eraser Ultra. Safe to regenerate.', '// Original defaults.cfg / autoexec.cfg are not modified.']
    for key, (low, high) in int_settings.items():
        value = settings.get(key, 0)
        if key == 'skill':
            n = arena_skill_level(value)
        else:
            try:
                n = max(low, min(high, int(value)))
            except (ValueError, TypeError):
                n = low
        lines.append(f'set {key} "{n}"')
    lines.append('set pb_map_bots "1"' if map_default_bots_enabled(settings) else 'set pb_map_bots "0"')
    lines.append(f'set pb_bot_density "{bot_density_factor(settings):g}"')
    lines.append('set hostname ' + cfg_quote(settings.get('hostname', 'PocketBot Server')))
    lines.extend(['', *client_config_lines(settings)])
    # The previous launcher only wrote maps.txt and manually started queue[0],
    # leaving the mod's use_mapqueue disabled or pointed at another filename.
    # These names come directly from the user's original Paul.cfg.
    lines.extend(['', '// Enable map rotation.'])
    lines.append('set use_mapqueue "1"')
    lines.append('set mapqueue "eu-mapqueue.txt"')
    lines.append('set mapmod_random "1"' if str(settings.get('queue_random','0')) in ('1','true','True')
                 else 'set mapmod_random "0"')
    game_type = settings.get('game_type', 'Free-for-all deathmatch')
    if game_type == 'Capture the Flag':
        lines += ['set ctf "1"', 'set lmctf "0"', 'set teamplay "0"', 'set pb_freezetag "0"', 'set pb_cratedm "0"']
    elif game_type == 'Freeze tag':
        try:
            rounds = int(settings.get('freeze_rounds', 5))
        except (TypeError, ValueError):
            rounds = 5
        if rounds <= 0:
            rounds = 5
        rounds = max(1, min(50, rounds))
        try:
            flags = int(settings.get('dmflags', 0))
        except (TypeError, ValueError):
            flags = 0
        lines += [
            'set ctf "0"', 'set lmctf "0"', 'set teamplay "0"',
            'set pb_freezetag "1"', 'set fraglimit "0"',
            f'set pb_freeze_rounds "{rounds}"',
            f'set dmflags "{flags | 256}"',
            'set pb_cratedm "0"',
        ]
    elif game_type == 'Crate deathmatch':
        try:
            crates = int(settings.get('crate_min', 24))
        except (TypeError, ValueError):
            crates = 24
        crates = max(0, min(80, crates))
        lines += [
            'set ctf "0"', 'set lmctf "0"', 'set teamplay "0"',
            'set pb_freezetag "0"', 'set pb_cratedm "1"',
            f'set pb_crate_min "{crates}"',
        ]
    else:
        # Free-for-all, legacy Automatic, or any other string → explicit FFA cvars.
        lines += ['set ctf "0"', 'set lmctf "0"', 'set teamplay "0"', 'set pb_freezetag "0"', 'set pb_cratedm "0"']
    # The single-weapon choice is match-wide. Weapon roster settings are retained
    # in launcher state but intentionally ignored by the generated single-gun kit.
    # Instagib keeps that kit and only raises the damage to a one-hit kill.
    instagib = str(settings.get('instagib', 0)).strip().lower() in ('1', 'true', 'yes')
    onegun = is_single_weapon_mode(settings.get('weapon_mode'))
    if onegun:
        from balance import onegun_config_lines, onegun_weapon_code
        # The DLL treats 1 as "pick a gun at random". Pass the chosen weapon id.
        lines.append(f'set use_onegun "{onegun_weapon_code(settings)}"')
        lines.extend(onegun_config_lines(settings))
    else:
        lines.append('set use_onegun "0"')
    from lithium import lithium_config_lines
    lines.extend(lithium_config_lines(settings))
    # The original Paul.cfg supports referencing an existing replacement file.
    # Editing its grammar is deliberately out-of-scope until we verify it.
    if not onegun and str(settings.get('use_replacelist', 0)).strip().lower() in ('1', 'true', 'yes'):
        from balance import PROFILE_CLASSIC
        if settings.get('balance_profile', PROFILE_CLASSIC) != PROFILE_CLASSIC:
            raise ValueError('Replacement-list cvars are confirmed only for the classic profile.')
        filename = str(settings.get('replace_file', 'replace.lst')).strip()
        if not re.fullmatch(r'[A-Za-z0-9_-][A-Za-z0-9_.-]{0,79}\.lst', filename, re.I):
            raise ValueError('Replacement list must be a simple .lst filename in the mod folder.')
        lines += ['set use_replacelist "1"', 'set replace_file ' + cfg_quote(filename)]
    else:
        lines.append('set use_replacelist "0"')
    balance_lines = balance_config_lines(settings)
    if balance_lines:
        lines.extend(['', *balance_lines])
    # PocketBot DLL match mode: Ultra-style DM/CTF with campaign/rescue/tether off.
    # CVAR_LATCH — also injected on the command line in make_launch_args.
    if str(settings.get('eraser_dll', '')).strip() == 'pocketbot_match':
        lines.append('set pocketbots "0"')
    if favorite_hotkey:
        key = settings.get('favorite_key', 'F9').upper()
        if not re.fullmatch(r'F(?:[1-9]|1[0-2])', key):
            key = 'F9'
        lines.append('// Emit a marker that the launcher can observe in qconsole.log.')
        lines.append(f'bind {key} "echo {FAVORITE_TOKEN}"')
    if instagib:
        from balance import instagib_config_lines
        lines.extend(['', *instagib_config_lines(settings)])
    from balance import throwable_grenade_config_lines
    lines.extend(['', *throwable_grenade_config_lines(settings)])
    return '\n'.join(lines) + '\n'


def make_launch_args(exe: Path, mod_name: str, settings: dict, queue: list[str]) -> list[str]:
    if not queue:
        raise ValueError('Add at least one map to the queue.')
    if not mod_name or not re.fullmatch(r'[A-Za-z0-9_ .-]+', mod_name):
        raise ValueError('Mod must be a single folder inside the Quake II directory.')
    validated = [safe_map_name(m) for m in queue]
    # Eraser Ultra chooses the *subsequent* random maps, not its opening map.
    # Randomize only the launch map, without changing the saved queue order.
    random_order = str(settings.get('queue_random', '0')).casefold() in ('1','true','yes')
    first = random.choice(validated) if random_order else validated[0]
    mode = settings.get('mode', 'Local / LAN')
    dedicated = '1' if mode == 'Public dedicated' else '0'
    public = '1' if mode == 'Public dedicated' else '0'
    port = max(1024, min(65535, int(settings.get('port', 27910))))
    # logfile 2 keeps qconsole.log. developer 1 makes KMQuake2 skip the
    # loading screen, which leaves the console and the main menu up
    # over the map.
    args = [str(exe), '+set', 'game', mod_name, '+set', 'dedicated', dedicated,
            '+set', 'public', public, '+set', 'port', str(port),
            '+set', 'logfile', '2']
    # pocketbots is CVAR_LATCH — cmdline must set it before +exec.
    if str(settings.get('eraser_dll', '')).strip() == 'pocketbot_match':
        args.extend(['+set', 'pocketbots', '0'])
    args.extend(['+exec', 'eu_launcher.cfg', '+map', first])
    return args


def write_launch_files(mod_dir: Path, queue: list[str], settings: dict, *, favorite_hotkey: bool = False) -> list[Path]:
    """Write launcher-owned config and private rotation list. Do not edit maps.txt.

    Eraser Ultra must explicitly have use_mapqueue 1 and mapqueue pointing to
    the actual list. A separate eu-mapqueue.txt avoids overriding existing lists.
    """
    if not mod_dir.is_dir():
        raise FileNotFoundError(f'Mod folder not found: {mod_dir}')
    clean_queue = [safe_map_name(m) for m in queue]
    if not clean_queue:
        raise ValueError('Map queue cannot be empty')
    settings = apply_map_default_bots(mod_dir, settings, clean_queue[0], clean_queue)
    cfg = mod_dir / 'eu_launcher.cfg'
    maps = mod_dir / 'eu-mapqueue.txt'
    content = '\n'.join(clean_queue) + '\n'
    changed = not maps.is_file() or maps.read_text(encoding='latin1', errors='replace') != content
    if maps.is_file() and changed:
        backup = mod_dir / (f'eu-mapqueue.txt.backup-{datetime.now():%Y%m%d-%H%M%S-%f}')
        shutil.copy2(maps, backup)
    new_cfg = make_launch_config(settings, favorite_hotkey=favorite_hotkey)
    if cfg.is_file() and cfg.read_text(encoding='latin1', errors='replace') != new_cfg:
        # Also preserve anything that existed at the launcher-owned filename.
        old_cfg = mod_dir / (f'eu_launcher.cfg.backup-{datetime.now():%Y%m%d-%H%M%S-%f}')
        shutil.copy2(cfg, old_cfg)
    cfg.write_text(new_cfg, encoding='ascii', errors='replace')
    if changed:
        maps.write_text(content, encoding='ascii')
    return [cfg, maps]


class LogInterpreter:
    """Best-effort Quake II console event parser. Never guesses subsequent map changes."""
    def __init__(self, known_maps: set[str], initial_map: str):
        self.known_maps = {m.lower() for m in known_maps}
        self.active_map = safe_map_name(initial_map)
        self.last_observed = None

    def read_line(self, line: str) -> tuple[str, Optional[str]]:
        match = MAP_EVENT.search(line) or MAP_EVENT_ALT.search(line)
        if match:
            name = match.group(1).lower().removesuffix('.bsp')
            if name in self.known_maps:
                changed = name != self.last_observed
                self.active_map = name
                self.last_observed = name
                if changed:
                    return ('map', name)
        if FAVORITE_TOKEN in line and self.last_observed is not None and not line.lstrip().lower().startswith('bind '):
            return ('favorite', self.active_map)
        return ('', None)
