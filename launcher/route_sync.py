"""Fetch and share PocketBot route files with subcog.net.

The site stores one plain .rt3 per map. The game prefers a .rtz when one
is present, so a shared file that is richer than the local zip is written
as .rt3 and the weaker .rtz is renamed aside.
"""
from __future__ import annotations

import json
import math
import struct
import threading
import time
import zipfile
from dataclasses import dataclass
from pathlib import Path
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen

ROUTE_ORIGIN = 'https://subcog.net/pocketbot'
ROUTE_UPLOAD_URL = ROUTE_ORIGIN + '/route.php'
ROUTE_ZIP_URL = ROUTE_ORIGIN + '/routes.zip'
ROUTE_MANIFEST_URL = ROUTE_ORIGIN + '/routes.json'
MAX_ROUTE_BYTES = 2 * 1024 * 1024
MAX_COLLECTION_BYTES = 64 * 1024 * 1024
TRAIL_LENGTH = 750
MISS_SECONDS = 60 * 60
FETCH_WORKERS = 4
LAUNCH_WAIT_SECONDS = 2.5


@dataclass(frozen=True)
class RouteInfo:
    version: int
    nodes: int
    coverage: int


def route_rank(info: RouteInfo) -> tuple[int, int, int]:
    """Richer routes sort later. Node count beats a claimed coverage number."""
    return (info.nodes, info.coverage, info.version)


class RouteParseError(ValueError):
    pass


def parse_route(data: bytes) -> RouteInfo:
    """Walk a version 10–14 trail the way the game reads it.

    The file must be consumed exactly. A short, padded, or non-route body fails.
    """
    if not data or len(data) > MAX_ROUTE_BYTES:
        raise RouteParseError('size')
    off = 0

    def need(n: int) -> bytes:
        nonlocal off
        if n < 0 or off + n > len(data):
            raise RouteParseError('short')
        chunk = data[off:off + n]
        off += n
        return chunk

    def i32() -> int:
        return struct.unpack('<i', need(4))[0]

    def f32() -> float:
        value = struct.unpack('<f', need(4))[0]
        return value

    def vec() -> None:
        values = struct.unpack('<3f', need(12))
        if not all(math.isfinite(v) for v in values):
            raise RouteParseError('coord')

    def i16() -> int:
        return struct.unpack('<h', need(2))[0]

    def i8() -> int:
        return struct.unpack('<b', need(1))[0]

    version = i32()
    if not 10 <= version <= 14:
        raise RouteParseError('version')
    coverage = 0
    if version >= 14:
        _ideal, _low, _high, bots, _trip, _degree, items, spawns, coverage = struct.unpack('<4i2f3i', need(36))
        if not 0 <= coverage <= 100:
            raise RouteParseError('coverage')
        if not 0 <= items <= 10000 or not 0 <= spawns <= 512:
            raise RouteParseError('counts')
        if not 0 <= bots <= 64:
            raise RouteParseError('bots')
        if not math.isfinite(_trip) or not math.isfinite(_degree):
            raise RouteParseError('score')
    if version > 6:
        marker = i32()
        paths = 0
        while marker > -1:
            paths += 1
            if paths > 64:
                raise RouteParseError('flagpaths')
            vec(); vec(); vec()
            marker = i32()
    if version >= 4:
        _float_run(f32)
        _float_run(f32)
    if version > 12:
        _float_run(f32)
    if version > 10:
        teams = 0
        while True:
            team = i32()
            if team <= -1:
                break
            teams += 1
            if teams > 8:
                raise RouteParseError('flags')
            vec(); vec()
    if version > 11:
        flag = i32()
        items_n = 0
        while flag > -1:
            items_n += 1
            if items_n > 80:
                raise RouteParseError('ctf')
            length = 0
            while True:
                byte = need(1)
                if byte == b'\x00':
                    break
                length += 1
                if length > 80:
                    raise RouteParseError('name')
            vec(); vec()
            flag = i32()
    nodes = 0
    while off < len(data):
        if off + 4 > len(data):
            raise RouteParseError('trailing')
        node_id = i32()
        if node_id < 0 or node_id >= TRAIL_LENGTH:
            raise RouteParseError('node')
        i32()
        vec(); f32(); vec(); vec(); vec(); vec()
        if version > 1:
            i32()
            i8()
        steps = 0
        while True:
            step = i16()
            steps += 1
            if steps > 80:
                raise RouteParseError('paths')
            if step == -2:
                break
        steps = 0
        while True:
            link = i8() if version >= 10 else i16()
            steps += 1
            if steps > 800:
                raise RouteParseError('links')
            if link == -99:
                break
            if version < 10:
                need(1)
        nodes += 1
        if nodes > TRAIL_LENGTH:
            raise RouteParseError('too many')
    if nodes < 1 or off != len(data):
        raise RouteParseError('empty')
    return RouteInfo(version, nodes, coverage)


def _float_run(read_f32) -> None:
    count = 0
    value = read_f32()
    while value >= 0:
        count += 1
        if count > 500:
            raise RouteParseError('run')
        value = read_f32()


def safe_route_map(name: str) -> str:
    text = str(name).strip().lower()
    if not text or len(text) > 80:
        raise RouteParseError('map')
    if any(c not in 'abcdefghijklmnopqrstuvwxyz0123456789_.-' for c in text):
        raise RouteParseError('map')
    if text in ('.', '..') or text.startswith('.'):
        raise RouteParseError('map')
    return text


def rt3_from_rtz(path: Path) -> bytes | None:
    """The .rt3 stored inside a game .rtz, or None when the zip is not one route."""
    try:
        with zipfile.ZipFile(path) as bundle:
            names = [
                info.filename for info in bundle.infolist()
                if not info.is_dir()
                and info.filename.replace('\\', '/').lower().endswith('.rt3')
                and '..' not in info.filename.replace('\\', '/')
            ]
            if len(names) != 1:
                return None
            info = bundle.getinfo(names[0])
            if info.file_size <= 0 or info.file_size > MAX_ROUTE_BYTES:
                return None
            return bundle.read(names[0])
    except (OSError, zipfile.BadZipFile, KeyError):
        return None


def local_route(routes: Path, map_name: str) -> tuple[bytes | None, RouteInfo | None]:
    """Best local copy of this map. A .rtz is unpacked before it is compared."""
    try:
        name = safe_route_map(map_name)
    except RouteParseError:
        return None, None
    best_data: bytes | None = None
    best: RouteInfo | None = None
    rt3 = routes / f'{name}.rt3'
    if rt3.is_file():
        try:
            data = rt3.read_bytes()
            info = parse_route(data)
        except (OSError, RouteParseError):
            data = None
            info = None
        if info is not None and data is not None:
            best_data, best = data, info
    rtz = routes / f'{name}.rtz'
    if rtz.is_file():
        packed = rt3_from_rtz(rtz)
        if packed is not None:
            try:
                info = parse_route(packed)
            except RouteParseError:
                info = None
            if info is not None and (best is None or route_rank(info) > route_rank(best)):
                best_data, best = packed, info
    return best_data, best


def install_shared_route(routes: Path, map_name: str, data: bytes) -> str:
    """Write a downloaded route when it is richer than what is already here.

    Returns 'installed', 'kept', or 'invalid'.
    """
    try:
        name = safe_route_map(map_name)
        remote = parse_route(data)
    except (RouteParseError, OSError):
        return 'invalid'
    routes.mkdir(parents=True, exist_ok=True)
    _local_data, local = local_route(routes, name)
    if local is not None and route_rank(local) >= route_rank(remote):
        return 'kept'
    target = routes / f'{name}.rt3'
    tmp = routes / f'{name}.rt3.part'
    tmp.write_bytes(data)
    tmp.replace(target)
    rtz = routes / f'{name}.rtz'
    if rtz.is_file():
        packed = rt3_from_rtz(rtz)
        weaker = True
        if packed is not None:
            try:
                weaker = route_rank(parse_route(packed)) < route_rank(remote)
            except RouteParseError:
                weaker = True
        if weaker:
            bak = routes / f'{name}.rtz.bak'
            try:
                if bak.exists():
                    bak.unlink()
                rtz.replace(bak)
            except OSError:
                pass
    return 'installed'


def _http_bytes(url: str, timeout: float, *, data: bytes | None = None, headers: dict | None = None, limit: int = MAX_ROUTE_BYTES) -> tuple[int, bytes]:
    req_headers = {'User-Agent': 'PocketBotLauncher/route'}
    if headers:
        req_headers.update(headers)
    request = Request(url, data=data, headers=req_headers, method='POST' if data is not None else 'GET')
    try:
        with urlopen(request, timeout=timeout) as response:
            status = getattr(response, 'status', None) or response.getcode()
            return int(status or 0), response.read(limit + 1)
    except HTTPError as exc:
        body = exc.read(4096) if exc.fp is not None else b''
        return int(exc.code), body
    except (URLError, TimeoutError, OSError):
        return 0, b''


class RouteSync:
    """Background fetch for the queue, upload after a session, and a full download."""

    def __init__(self, app):
        self.app = app
        self._lock = threading.Lock()
        self._pending: list[str] = []
        self._inflight: set[str] = set()
        self._events: dict[str, threading.Event] = {}
        self._miss_until: dict[str, float] = {}
        self._wake = threading.Event()
        self._stop = False
        self._thread: threading.Thread | None = None
        self._session_mark = 0.0
        self._session_dir: Path | None = None
        self._bulk = False

    def enabled(self) -> bool:
        var = self.app.vars.get('share_routes')
        if var is None:
            return True
        return str(var.get()).strip().lower() in ('1', 'true', 'yes')

    def routes_dir(self) -> Path | None:
        exe_var = self.app.vars.get('exe')
        if exe_var is None:
            return None
        exe = Path(str(exe_var.get()).strip())
        if not exe.is_file():
            return None
        return exe.parent / 'pocketbot' / 'routes'

    def request(self, names) -> None:
        if not self.enabled() or self.routes_dir() is None:
            return
        added = 0
        with self._lock:
            for raw in names:
                try:
                    name = safe_route_map(raw)
                except RouteParseError:
                    continue
                if name in self._inflight or name in self._pending:
                    self._events.setdefault(name, threading.Event())
                    continue
                if self._miss_until.get(name, 0) > time.monotonic():
                    self._events.setdefault(name, threading.Event()).set()
                    continue
                self._pending.append(name)
                self._events[name] = threading.Event()
                added += 1
        if added:
            self._status(f'Fetching routes for {added} map{"s" if added != 1 else ""}.')
            self._ensure_thread()
            self._wake.set()

    def prepare(self, names, routes: Path | None = None) -> None:
        """Queue these maps and give in-flight downloads a short head start."""
        folder = routes or self.routes_dir()
        if folder is not None:
            self._session_dir = folder
            self._session_mark = time.time()
        if not self.enabled():
            return
        self.request(names)
        deadline = time.monotonic() + LAUNCH_WAIT_SECONDS
        for raw in names:
            try:
                name = safe_route_map(raw)
            except RouteParseError:
                continue
            event = self._events.get(name)
            if event is None or event.is_set():
                continue
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                break
            event.wait(remaining)

    def share_session(self) -> None:
        folder = self._session_dir
        mark = self._session_mark
        if not self.enabled() or folder is None or not folder.is_dir():
            return
        names = []
        try:
            for path in folder.iterdir():
                if not path.is_file():
                    continue
                if path.suffix.lower() not in ('.rt3', '.rtz'):
                    continue
                try:
                    if path.stat().st_mtime + 1 < mark:
                        continue
                    names.append(path.stem)
                except OSError:
                    continue
        except OSError:
            return
        unique = []
        seen = set()
        for name in names:
            try:
                key = safe_route_map(name)
            except RouteParseError:
                continue
            if key not in seen:
                seen.add(key)
                unique.append(key)
        if not unique:
            return
        threading.Thread(
            target=self._share_names, args=(folder, unique), daemon=True, name='route-share',
        ).start()

    def download_all(self) -> None:
        if not self.enabled():
            self._status('Turn on Fetch and share route files to download the collection.')
            return
        if self._bulk:
            return
        folder = self.routes_dir()
        if folder is None:
            self._status('Set the game executable under Settings → General first.')
            return
        self._bulk = True
        threading.Thread(target=self._download_all, args=(folder,), daemon=True, name='route-all').start()

    def _ensure_thread(self) -> None:
        with self._lock:
            if self._thread is not None and self._thread.is_alive():
                return
            self._thread = threading.Thread(target=self._worker, daemon=True, name='route-fetch')
            self._thread.start()

    def _worker(self) -> None:
        while not self._stop:
            batch = []
            with self._lock:
                while self._pending and len(batch) < FETCH_WORKERS:
                    name = self._pending.pop(0)
                    self._inflight.add(name)
                    batch.append(name)
            if not batch:
                self._wake.wait(2.0)
                self._wake.clear()
                with self._lock:
                    if not self._pending:
                        continue
                continue
            threads = [
                threading.Thread(target=self._fetch_one, args=(name,), daemon=True)
                for name in batch
            ]
            for thread in threads:
                thread.start()
            for thread in threads:
                thread.join()

    def _finish(self, name: str) -> None:
        with self._lock:
            self._inflight.discard(name)
            event = self._events.get(name)
            if event is not None:
                event.set()

    def _fetch_one(self, name: str) -> None:
        try:
            if not self.enabled():
                return
            folder = self.routes_dir()
            if folder is None:
                return
            self._sync_one(folder, name, upload=True)
        except (OSError, URLError, TimeoutError, zipfile.BadZipFile):
            return
        finally:
            self._finish(name)

    def _sync_one(self, folder: Path, name: str, *, upload: bool) -> str:
        local_data, local = local_route(folder, name)
        status, body = _http_bytes(f'{ROUTE_ORIGIN}/routes/{name}.rt3', 4.0)
        if status == 404:
            self._miss_until[name] = time.monotonic() + MISS_SECONDS
            if upload and local_data is not None and local is not None:
                return self._upload(name, local_data)
            return 'missing'
        if status != 200 or len(body) > MAX_ROUTE_BYTES:
            return 'error'
        try:
            remote = parse_route(body)
        except RouteParseError:
            return 'invalid'
        if local is None or route_rank(remote) > route_rank(local):
            result = install_shared_route(folder, name, body)
            if result == 'installed':
                self._status(f'Fetched route for {name}.')
            return result
        if upload and route_rank(local) > route_rank(remote) and local_data is not None:
            return self._upload(name, local_data)
        return 'kept'

    def _upload(self, name: str, data: bytes) -> str:
        status, body = _http_bytes(
            ROUTE_UPLOAD_URL, 8.0, data=data,
            headers={'Content-Type': 'application/octet-stream', 'X-PocketBot-Map': name},
        )
        if status != 200:
            return 'error'
        try:
            payload = json.loads(body.decode('utf-8', errors='replace') or '{}')
        except json.JSONDecodeError:
            return 'error'
        kept = str(payload.get('kept') or '')
        if kept == 'uploaded':
            self._status(f'Shared route for {name}.')
            self._miss_until.pop(name, None)
            return 'uploaded'
        if kept == 'existing':
            self._status(f'Kept the shared route for {name}. It covers more.')
            return 'existing'
        return 'error'

    def _share_names(self, folder: Path, names: list[str]) -> None:
        for name in names:
            if not self.enabled():
                return
            local_data, local = local_route(folder, name)
            if local_data is None or local is None:
                continue
            status, body = _http_bytes(f'{ROUTE_ORIGIN}/routes/{name}.rt3', 4.0)
            if status == 404:
                self._upload(name, local_data)
                continue
            if status != 200:
                continue
            try:
                remote = parse_route(body)
            except RouteParseError:
                continue
            if route_rank(local) > route_rank(remote):
                self._upload(name, local_data)

    def _download_all(self, folder: Path) -> None:
        try:
            self._status('Downloading the shared route collection…')
            folder.mkdir(parents=True, exist_ok=True)
            installed = 0
            saw_collection = False
            status, blob = _http_bytes(ROUTE_ZIP_URL, 60.0, limit=MAX_COLLECTION_BYTES)
            if status == 200 and len(blob) <= MAX_COLLECTION_BYTES and blob[:2] == b'PK':
                saw_collection = True
                installed += self._unpack_zip(folder, blob)
            status, body = _http_bytes(ROUTE_MANIFEST_URL, 8.0)
            listing: dict = {}
            if status == 200:
                saw_collection = True
                try:
                    payload = json.loads(body.decode('utf-8', errors='replace') or '{}')
                    maps = payload.get('maps') if isinstance(payload, dict) else None
                    if isinstance(maps, dict):
                        listing = maps
                except json.JSONDecodeError:
                    listing = {}
            for raw, meta in listing.items():
                if not self.enabled():
                    break
                try:
                    name = safe_route_map(raw)
                except RouteParseError:
                    continue
                remote_bytes = 0
                if isinstance(meta, dict):
                    try:
                        remote_bytes = int(meta.get('bytes') or 0)
                    except (TypeError, ValueError):
                        remote_bytes = 0
                local_path = folder / f'{name}.rt3'
                try:
                    if local_path.is_file() and remote_bytes and local_path.stat().st_size == remote_bytes:
                        continue
                except OSError:
                    pass
                if self._sync_one(folder, name, upload=False) == 'installed':
                    installed += 1
            if installed:
                self._status(f'Updated {installed} shared route{"s" if installed != 1 else ""}.')
            elif saw_collection:
                self._status('Shared routes are already up to date.')
            else:
                self._status('The shared route collection is empty.')
        except (OSError, URLError, TimeoutError, zipfile.BadZipFile):
            self._status('The shared route collection could not be downloaded.')
        finally:
            self._bulk = False

    def _unpack_zip(self, folder: Path, blob: bytes) -> int:
        installed = 0
        try:
            from io import BytesIO
            with zipfile.ZipFile(BytesIO(blob)) as bundle:
                for info in bundle.infolist():
                    if info.is_dir() or info.file_size <= 0 or info.file_size > MAX_ROUTE_BYTES:
                        continue
                    leaf = info.filename.replace('\\', '/').rsplit('/', 1)[-1]
                    if not leaf.lower().endswith('.rt3') or '..' in info.filename:
                        continue
                    try:
                        name = safe_route_map(leaf[:-4])
                        data = bundle.read(info)
                    except (RouteParseError, zipfile.BadZipFile, KeyError):
                        continue
                    if install_shared_route(folder, name, data) == 'installed':
                        installed += 1
        except zipfile.BadZipFile:
            return 0
        return installed

    def _status(self, text: str) -> None:
        try:
            self.app.after(0, lambda message=text: self.app.status(message))
        except Exception:
            pass
