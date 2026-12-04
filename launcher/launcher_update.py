"""Check GitHub for a newer PocketBot release and install it.

The check runs from the frozen launcher. A newer release is downloaded,
checked, and copied into place after this process exits, because Windows
keeps the running exe locked.
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
from dataclasses import dataclass
from pathlib import Path
from urllib.parse import urlparse
from urllib.request import Request, urlopen

from core import APP_VERSION

API_URL = 'https://api.github.com/repos/SubCog/PocketBot/releases/latest'
REPO_PATH = '/SubCog/PocketBot/releases/download/'
_FILE = re.compile(r'^[A-Za-z0-9_.-]{1,80}\Z')
_ROOT_FILES = {'pocketbot_launcher.exe', 'version'}


class UpdateError(Exception):
    """The release could not be downloaded or prepared."""


class UpdateCancelled(Exception):
    """The user stopped the download."""


@dataclass(frozen=True)
class ReleaseUpdate:
    version: str
    notes: str
    url: str
    size: int


def parse_version(text: str) -> tuple[int, int, int] | None:
    """Return (major, minor, patch) for a release number such as 0.7.2 or v0.7.2."""
    raw = str(text or '').strip().splitlines()[0].strip() if str(text or '').strip() else ''
    if raw.lower().startswith('v'):
        raw = raw[1:]
    parts = raw.split('.')
    if len(parts) != 3:
        return None
    try:
        numbers = tuple(int(part) for part in parts)
    except ValueError:
        return None
    if any(number < 0 or number > 999 for number in numbers):
        return None
    return numbers  # type: ignore[return-value]


def should_offer(current: str, latest: str, skipped: str | None = None) -> bool:
    """True when latest is a newer release the user has not dismissed."""
    have = parse_version(current)
    offer = parse_version(latest)
    if have is None or offer is None or offer <= have:
        return False
    dismissed = parse_version(skipped or '')
    return dismissed is None or dismissed < offer


def allowed_download_url(url: str, version: str) -> bool:
    """The asset must be this repo's release zip on github.com."""
    parsed = urlparse(url)
    expected = f'{REPO_PATH}v{version}/PocketBot-Windows-{version}.zip'
    return (
        parsed.scheme == 'https'
        and (parsed.hostname or '').lower() == 'github.com'
        and parsed.path == expected
    )


def release_from_api(payload: dict) -> ReleaseUpdate | None:
    """Pick the Windows zip from a GitHub release document."""
    if not isinstance(payload, dict) or payload.get('draft') or payload.get('prerelease'):
        return None
    version_text = str(payload.get('tag_name') or '')
    if version_text.lower().startswith('v'):
        version_text = version_text[1:]
    if parse_version(version_text) is None:
        return None
    name = f'PocketBot-Windows-{version_text}.zip'
    for asset in payload.get('assets') or []:
        if not isinstance(asset, dict) or asset.get('name') != name:
            continue
        url = str(asset.get('browser_download_url') or '')
        if not allowed_download_url(url, version_text):
            return None
        try:
            size = int(asset.get('size') or 0)
        except (TypeError, ValueError):
            return None
        if size <= 0:
            return None
        notes = str(payload.get('body') or '').strip()
        return ReleaseUpdate(version_text, notes, url, size)
    return None


def fetch_latest(opener=None) -> ReleaseUpdate | None:
    """Ask GitHub for the latest release. Network failures return None."""
    request = Request(API_URL, headers={
        'User-Agent': f'PocketBotLauncher/{APP_VERSION}',
        'Accept': 'application/vnd.github+json',
        'X-GitHub-Api-Version': '2022-11-28',
    })
    open_url = opener or urlopen
    with open_url(request, timeout=20) as response:
        import json
        payload = json.loads(response.read().decode('utf-8'))
    if not isinstance(payload, dict):
        return None
    return release_from_api(payload)


def safe_release_member(name: str) -> Path | None:
    """A path inside the install folder, or None when the zip entry is not ours."""
    raw = (name or '').replace('\\', '/')
    if '\x00' in raw or raw.startswith('/') or (len(raw) >= 2 and raw[1] == ':'):
        return None
    parts = [part for part in raw.split('/') if part not in ('', '.')]
    if not parts or any(part == '..' for part in parts):
        return None
    if any(not _FILE.fullmatch(part) for part in parts):
        return None
    if len(parts) == 1 and parts[0].casefold() in _ROOT_FILES:
        return Path(parts[0])
    if len(parts) >= 2 and parts[0].casefold() == 'pocketbot':
        return Path(*parts)
    if len(parts) >= 4 and parts[0].casefold() == 'baseq2' and parts[1].casefold() == 'players':
        return Path(*parts)
    return None


def _is_symlink(info: zipfile.ZipInfo) -> bool:
    return (info.external_attr >> 16) & 0o170000 == 0o120000


def extract_release(zip_path: Path, stage: Path, version: str) -> None:
    """Unpack a checked release into an empty stage folder."""
    stage = Path(stage)
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)
    anchor = stage.resolve()
    try:
        archive = zipfile.ZipFile(zip_path)
    except zipfile.BadZipFile as exc:
        raise UpdateError('The download is not a zip archive.') from exc
    with archive:
        for info in archive.infolist():
            relative = None if info.is_dir() or _is_symlink(info) else safe_release_member(info.filename)
            if relative is None:
                continue
            target = (stage / relative).resolve()
            if anchor != target and anchor not in target.parents:
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with archive.open(info, 'r') as src, target.open('wb') as out:
                shutil.copyfileobj(src, out, length=256 * 1024)
    exe = stage / 'PocketBot_Launcher.exe'
    version_file = stage / 'VERSION'
    if not exe.is_file() or exe.stat().st_size < 1000:
        raise UpdateError('The release zip has no PocketBot launcher.')
    try:
        found = parse_version(version_file.read_text(encoding='utf-8'))
    except OSError as exc:
        raise UpdateError('The release zip has no VERSION file.') from exc
    if found != parse_version(version):
        raise UpdateError('The release zip is a different PocketBot version than the one announced.')


def download_release(url: str, dest: Path, expected_size: int, cancel: threading.Event, progress) -> None:
    """Download the release zip. The size must match the GitHub asset."""
    dest = Path(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.is_file() and dest.stat().st_size != expected_size:
        dest.unlink()
    if dest.is_file() and dest.stat().st_size == expected_size:
        progress(expected_size, expected_size)
        return
    request = Request(url, headers={'User-Agent': f'PocketBotLauncher/{APP_VERSION}'})
    with urlopen(request, timeout=60) as response:
        status = int(getattr(response, 'status', None) or response.getcode() or 0)
        if status != 200:
            raise UpdateError(f'GitHub returned HTTP {status}.')
        written = 0
        progress(0, expected_size)
        with dest.open('wb') as out:
            while True:
                if cancel.is_set():
                    raise UpdateCancelled()
                chunk = response.read(256 * 1024)
                if not chunk:
                    break
                out.write(chunk)
                written += len(chunk)
                if written > expected_size:
                    break
                progress(written, expected_size)
    final = dest.stat().st_size if dest.is_file() else 0
    if final != expected_size:
        dest.unlink(missing_ok=True)
        raise UpdateError(
            f'The download is {final} bytes. PocketBot expected {expected_size} and did not install it.'
        )


def _ps_quote(value: str) -> str:
    return "'" + str(value).replace("'", "''") + "'"


def updater_script(stage: Path, install_root: Path, pid: int) -> str:
    """PowerShell that copies a staged release after the given process exits."""
    log = Path(install_root) / 'pocketbot_update.log'
    return f"""$ErrorActionPreference = 'Stop'
$pidToWait = {int(pid)}
$stage = {_ps_quote(stage)}
$dest = {_ps_quote(install_root)}
$exeName = 'PocketBot_Launcher.exe'
$versionName = 'VERSION'
$log = {_ps_quote(log)}
function Note($message) {{
  Add-Content -LiteralPath $log -Value ((Get-Date).ToString('s') + ' ' + $message)
}}
function Start-Clean($path) {{
  if (-not (Test-Path -LiteralPath $path)) {{ return }}
  foreach ($name in @(
    '_MEIPASS', '_MEIPASS2',
    '_PYI_APPLICATION_HOME_DIR', '_PYI_ARCHIVE_FILE',
    '_PYI_PARENT_PROCESS_LEVEL', '_PYI_SPLASH_IPC'
  )) {{
    Remove-Item -Path "Env:$name" -ErrorAction SilentlyContinue
  }}
  $env:PYINSTALLER_RESET_ENVIRONMENT = '1'
  Start-Process -FilePath $path
}}
function Copy-Tree($from, $to, $skip) {{
  New-Item -ItemType Directory -Force -Path $to | Out-Null
  $failed = 0
  foreach ($item in @(Get-ChildItem -LiteralPath $from -Force)) {{
    if ($skip -contains $item.Name) {{ continue }}
    $target = Join-Path $to $item.Name
    try {{
      if ($item.PSIsContainer) {{
        $failed += Copy-Tree $item.FullName $target @()
      }} else {{
        Copy-Item -LiteralPath $item.FullName -Destination $target -Force
      }}
    }} catch {{
      $failed++
      Note ($item.Name + ': ' + $_.Exception.Message)
    }}
  }}
  return $failed
}}
function Copy-ReleaseFile($from, $to) {{
  $last = 'copy failed'
  for ($try = 0; $try -lt 40; $try++) {{
    try {{
      Copy-Item -LiteralPath $from -Destination $to -Force
      return $true
    }} catch {{
      $last = $_.Exception.Message
      Start-Sleep -Milliseconds 250
    }}
  }}
  Note ((Split-Path -Leaf $to) + ': ' + $last)
  return $false
}}
try {{
  Note 'waiting for the launcher to close'
  # PyInstaller keeps a parent process after Python exits, and that parent
  # still has the exe locked. Wait for every launcher process, not one pid.
  $deadline = (Get-Date).AddSeconds(45)
  do {{
    $alive = @(Get-Process -Name 'PocketBot_Launcher' -ErrorAction SilentlyContinue | Where-Object {{ $_.Id -ne $PID }})
    if ($alive.Count -eq 0) {{ break }}
    Start-Sleep -Milliseconds 300
  }} while ((Get-Date) -lt $deadline)
  $keep = @($exeName, $versionName)
  $problems = Copy-Tree $stage $dest $keep
  if ($problems -gt 0) {{
    Note 'some game files were left unchanged'
  }}
  $exeTo = Join-Path $dest $exeName
  $exeOk = Copy-ReleaseFile (Join-Path $stage $exeName) $exeTo
  $verOk = Copy-ReleaseFile (Join-Path $stage $versionName) (Join-Path $dest $versionName)
  if ($exeOk -and $verOk) {{
    Note 'updated'
  }} else {{
    Note 'left the current launcher in place'
  }}
  Start-Clean $exeTo
}} catch {{
  Note $_.Exception.Message
  Start-Clean (Join-Path $dest $exeName)
}}
Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $PSCommandPath -Force -ErrorAction SilentlyContinue
"""


def start_apply(stage: Path, install_root: Path) -> None:
    """Hand the staged files to a helper that copies them after this process exits."""
    stage = Path(stage).resolve()
    install_root = Path(install_root).resolve()
    script = Path(tempfile.gettempdir()) / 'PocketBot-update.ps1'
    script.write_text(updater_script(stage, install_root, os.getpid()), encoding='utf-8')
    flags = 0
    if sys.platform == 'win32':
        flags = 0x08000000 | 0x00000200
    subprocess.Popen(
        ['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(script)],
        creationflags=flags,
        close_fds=True,
    )


def prepare_release(offer: ReleaseUpdate, cancel: threading.Event, progress) -> Path:
    """Download and unpack the release. The returned folder is ready to apply."""
    root = Path(tempfile.gettempdir()) / 'PocketBot-update'
    archive = root / f'PocketBot-Windows-{offer.version}.zip'
    stage = root / 'stage'

    def on_download(done: int, total: int) -> None:
        progress('download', done, total)

    download_release(offer.url, archive, offer.size, cancel, on_download)
    if cancel.is_set():
        raise UpdateCancelled()
    progress('install', 0, 1)
    extract_release(archive, stage, offer.version)
    progress('install', 1, 1)
    return stage


def recent_update_problem(install_root: Path) -> str | None:
    """A message when the last update, moments ago, could not replace the files."""
    log = Path(install_root) / 'pocketbot_update.log'
    try:
        if time.time() - log.stat().st_mtime > 600:
            return None
        lines = log.read_text(encoding='utf-8', errors='replace').splitlines()
    except OSError:
        return None
    if lines and 'left the current launcher in place' in lines[-1]:
        return (
            'The update could not replace every file. Quit Quake II, then update again. '
            'The details are in pocketbot_update.log beside the launcher.'
        )
    return None


def _megabytes(size: int) -> str:
    return f'{max(0, size) / (1024 * 1024):.1f} MB'


class UpdateDialog:
    """Ask before downloading a newer GitHub release."""

    def __init__(self, app, offer: ReleaseUpdate):
        import tkinter as tk
        from tkinter import ttk

        self.app = app
        self.offer = offer
        self._cancel = threading.Event()
        self._busy = False
        win = tk.Toplevel(app)
        self.window = win
        win.title('PocketBot update')
        win.configure(bg='#111827')
        win.transient(app)
        win.grab_set()
        win.resizable(False, False)
        win.protocol('WM_DELETE_WINDOW', self._skip)
        tk.Label(
            win, text=f'PocketBot {offer.version} is available',
            bg='#111827', fg='#eaf1fb', font=('Segoe UI Semibold', 14),
        ).pack(anchor='w', padx=18, pady=(16, 6))
        tk.Label(
            win,
            text=(
                f'This copy is {APP_VERSION}. The update replaces the launcher, the PocketBot '
                'game files, and the player models included in the release. Your settings, '
                'routes you added, and other maps stay where they are.\n\n'
                'Quit Quake II first. The launcher closes and opens again when the copy finishes.'
            ),
            bg='#111827', fg='#93a4b9', justify='left', wraplength=520,
        ).pack(anchor='w', padx=18, pady=(0, 8))
        notes = tk.Text(
            win, height=8, width=62, bg='#192337', fg='#eaf1fb', relief='flat',
            wrap='word', padx=8, pady=6, font=('Segoe UI', 9),
        )
        shown = offer.notes.strip() or 'No release notes.'
        if len(shown) > 1800:
            shown = shown[:1800].rstrip() + '…'
        notes.insert('1.0', shown)
        notes.configure(state='disabled')
        notes.pack(fill='x', padx=18, pady=(0, 8))
        self.bar = ttk.Progressbar(win, style='Teal.Horizontal.TProgressbar', length=520, mode='determinate')
        self.detail = tk.StringVar(value='')
        self.detail_label = tk.Label(
            win, textvariable=self.detail, bg='#111827', fg='#eaf1fb',
            justify='left', wraplength=520,
        )
        self.detail_label.pack(anchor='w', padx=18, pady=(0, 8))
        buttons = ttk.Frame(win)
        buttons.pack(padx=18, pady=(0, 16))
        self.update_btn = ttk.Button(
            buttons, text='Update', style='Accent.TButton', command=self._start,
        )
        self.update_btn.pack(side='left', padx=(0, 8))
        self.later_btn = ttk.Button(buttons, text='Not now', command=self._skip)
        self.later_btn.pack(side='left')
        win.update_idletasks()
        win.geometry(f'+{app.winfo_rootx() + 80}+{app.winfo_rooty() + 70}')

    def _skip(self):
        if self._busy:
            self._cancel.set()
            self.detail.set('Stopping the download…')
            return
        self.app.lib.state['update_skipped'] = self.offer.version
        try:
            self.app.lib.save()
        except OSError:
            pass
        self.window.destroy()

    def _start(self):
        if self._busy:
            self._cancel.set()
            self.detail.set('Stopping the download…')
            return
        self._busy = True
        self._cancel.clear()
        self.update_btn.configure(text='Cancel')
        self.later_btn.configure(state='disabled')
        if not self.bar.winfo_ismapped():
            self.bar.pack(padx=18, pady=(0, 8), before=self.detail_label)
        self.bar.configure(mode='determinate', maximum=100, value=0)
        self.detail.set('Connecting to GitHub…')
        threading.Thread(target=self._run, daemon=True, name='PocketBotUpdate').start()

    def _run(self):
        try:
            stage = prepare_release(self.offer, self._cancel, self._progress)
        except UpdateCancelled:
            self.app.after(0, self._stopped)
            return
        except (OSError, UpdateError) as exc:
            self.app.after(0, lambda e=exc: self._failed(e))
            return
        self.app.after(0, lambda path=stage: self._apply(path))

    def _progress(self, phase: str, done: int, total: int):
        self.app.after(0, lambda p=phase, d=done, t=total: self._show(p, d, t))

    def _show(self, phase: str, done: int, total: int):
        if not self.window.winfo_exists():
            return
        percent = 0 if total <= 0 else min(100, int(done * 100 / total))
        self.bar.configure(value=percent)
        if phase == 'download':
            self.detail.set(f'Downloading {_megabytes(done)} of {_megabytes(total)}.')
        else:
            self.detail.set('Checking the downloaded release…')

    def _apply(self, stage: Path):
        if not self.window.winfo_exists():
            return
        install_root = Path(sys.executable).resolve().parent
        try:
            start_apply(stage, install_root)
        except OSError as exc:
            self._failed(exc)
            return
        self.detail.set('Closing so the new version can be copied into place.')
        self.app.after(300, self.app.destroy)

    def _failed(self, exc: Exception):
        if not self.window.winfo_exists():
            return
        self._busy = False
        self._cancel.clear()
        self.update_btn.configure(text='Update')
        self.later_btn.configure(state='normal')
        self.detail.set(str(exc))

    def _stopped(self):
        if not self.window.winfo_exists():
            return
        self._busy = False
        self._cancel.clear()
        self.update_btn.configure(text='Update')
        self.later_btn.configure(state='normal')
        self.detail.set('Download stopped.')
