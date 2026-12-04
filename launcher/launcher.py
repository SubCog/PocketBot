"""PocketBot launcher - a self-contained tkinter app (Windows-friendly)."""
from __future__ import annotations

import os
import queue
import shutil
from datetime import datetime
import threading
import random
import subprocess
import sys
import time
from pathlib import Path

# Must run before other imports when possible. PYTHON_JIT itself only takes
# effect if set before process start — see _ensure_stable_runtime() below.
os.environ.setdefault('PYTHON_JIT', '0')
os.environ.setdefault('PYTHONDONTWRITEBYTECODE', '1')
sys.dont_write_bytecode = True


def _ensure_stable_runtime() -> None:
    """Re-exec once with the experimental JIT disabled if it is turned on.

    Python 3.13+ builds may ship an experimental JIT that has caused hard
    hangs after source changes. Opening via Start Launcher.bat already sets
    PYTHON_JIT=0; this covers IDE / bare `python launcher.py` starts too.
    """
    jit = getattr(sys, '_jit', None)
    if jit is None or not getattr(jit, 'is_available', lambda: False)():
        return
    if not getattr(jit, 'is_enabled', lambda: False)():
        return
    if os.environ.get('_EU_LAUNCHER_REEXEC') == '1':
        return
    env = os.environ.copy()
    env['PYTHON_JIT'] = '0'
    env['_EU_LAUNCHER_REEXEC'] = '1'
    env.setdefault('PYTHONDONTWRITEBYTECODE', '1')
    if getattr(sys, 'frozen', False):
        env['PYINSTALLER_RESET_ENVIRONMENT'] = '1'
        for key in (
            '_MEIPASS', '_MEIPASS2', '_PYI_APPLICATION_HOME_DIR',
            '_PYI_ARCHIVE_FILE', '_PYI_PARENT_PROCESS_LEVEL', '_PYI_SPLASH_IPC',
        ):
            env.pop(key, None)
    os.execve(sys.executable, [sys.executable, *sys.argv], env)


_splash_ready: bool | None = None


def _splash_update(text: str) -> bool:
    """Update the boot splash. It is only present in the packaged launcher."""
    global _splash_ready
    if not getattr(sys, 'frozen', False) or _splash_ready is False:
        return False
    try:
        import pyi_splash
        if not pyi_splash.is_alive():
            _splash_ready = False
            return False
        pyi_splash.update_text(text)
        _splash_ready = True
        return True
    except Exception:
        _splash_ready = False
        return False


def _splash_close() -> None:
    if not getattr(sys, 'frozen', False):
        return
    try:
        import pyi_splash
        if pyi_splash.is_alive():
            pyi_splash.close()
    except Exception:
        pass


_ensure_stable_runtime()

import tkinter as tk
from tkinter import ttk, filedialog, messagebox, simpledialog

from core import APP_VERSION, Library, LogInterpreter, make_launch_args, make_launch_config, write_launch_files, now_iso, compatible_map_type, effective_map_type, map_author, author_row_name, library_menu_entries, library_row_label, LIBRARY_ALL, LIBRARY_CATEGORIES, map_library_category, lookup_tastyspleen_author, apply_map_default_bots, is_duel_count, describe_route_coverage, active_route_files, backup_active_routes, route_default_players
from lithium import LITHIUM_DEFAULTS
from lithium_tab import build_lithium_page
from balance import (SPECS, BALANCE_KEY_PREFIX, WISH_DEFAULTS, balanced_starters_preset,
                     default_balanced_settings, PROFILES, PROFILE_CLASSIC, START_WEAPONS, profile_cvar,
                     resolved_start_weapon, safe_weapon_roster, BOT_DAMAGE_PAIRS, player_bot_config_key)
from damage_controls import DamageStepper, OptionalDamageStepper
from weapon_references import quake2_reference, QUAKE2_DM_NUMERIC, PAUL_PRESET_DAMAGE
from bot_presets import (
    SCOPE_BY_MODEL, delete_preset, is_builtin_scope, load_preset, rename_preset,
    save_preset, scope_choices, stem_for_scope_label, stem_from_display,
    display_name_for_stem,
)
from bot_roster import Bot, safe_random_bot, list_installed_skins, write_bot_config
from bot_selection_panel import BotSelectionPanel
from challenge_campaign import ChallengeCampaign
from content_packs import (
    PACKS, ContentPackError, InstallCancelled, download_file, extract_zip,
    format_install_time, lookup_install, observed_install, remember_install,
    format_bytes, install_pak, partial_path,
)
from loading_cover import LoadingCover
from kmquake2_setup import (
    KMQuake2Error, content_length, extract_engine, fetch_latest_build,
    find_kmquake2, remove_obsolete_pk3,
)
from launcher_update import (
    UpdateDialog, fetch_latest, recent_update_problem, should_offer,
)
from pocketbot_launch import build_spawn_roster
from pocketbot_tab import PocketBotTab
from route_sync import RouteSync
from search_field import install_search_styles, search_entry

BG = '#111827'
PANEL = '#192337'
PANEL2 = '#202e45'
INK = '#eaf1fb'
MUTED = '#93a4b9'
TEAL = '#3bd3b5'
BORDER = '#324156'
YELLOW = '#f4c866'
LEVEL_RATINGS = (
    (5, '5 - Excellent'),
    (4, '4 - Great'),
    (3, '3 - Good'),
    (2, '2 - Meh'),
    (1, '1 - Bad'),
    (0, 'No rating yet'),
)


def level_rating_label(value):
    for number, label in LEVEL_RATINGS:
        if number == value:
            return label
    return 'No rating yet'


def level_rating_value(label):
    for number, text in LEVEL_RATINGS:
        if text == label:
            return number
    return 0

ERASER_DLL_POCKETBOT_MATCH = 'pocketbot_match'

DEFAULTS = {
    'exe': '', 'mod': 'pocketbot', 'mode': 'Local / LAN', 'hostname': 'PocketBot Server',
    'port': '27910', 'maxclients': '64', 'bot_num': '7', 'skill': '1',
    'bot_auto_skill': 0, 'bot_chat': 1, 'bot_calc_nodes': 1,
    'bot_density': '1', 'specify_bot_num': 0,
    'bot_free_clients': '2', 'bot_allow_client_commands': 0, 'teamplay': 0,
    'timelimit': '15', 'fraglimit': '30', 'ctffraglimit': '150', 'dmflags': '0',
    'game_type': 'Automatic / mod default', 'use_runes': 0,
    'queue_random': 0, 'weapon_mode': 'Normal arsenal', 'onegun_weapon': '4', 'use_replacelist': 0, 'replace_file': 'replace.lst',
    'route_extra_paths': '',
    'share_routes': 1,
    'route_save_folder': 'pocketbot',
    # Which game DLL Arena / Challenges use.
    'eraser_dll': ERASER_DLL_POCKETBOT_MATCH,

    **{'bot_same_' + weapon: 1 for weapon in ('blaster','shotgun','sshotgun','machinegun','chaingun','rocketlauncher','hyperblaster','railgun','bfg')},
    'favorite_key': 'F9', 'favorite_hotkey': 0,
    'game_fov': '110', 'game_fps': '', 'game_fps_target': 'Auto (by profile)',
    'game_sensitivity': '', 'game_crosshair': 'Keep game setting',
    'game_always_run': 'Keep game setting', 'game_weapon_hand': 'Keep game setting',
    'game_show_weapon': 'Keep game setting',     'game_player_name': '',
    **default_balanced_settings(),
    **LITHIUM_DEFAULTS,
}


def app_data_path() -> Path:
    base = os.environ.get('APPDATA') if os.name == 'nt' else None
    return (Path(base) if base else Path.home() / '.config') / 'EraserUltraLauncher' / 'library.json'


class KMQuake2Dialog:
    """Prompt for Knightmare's engine and install the latest test build."""

    def __init__(self, app, folder: Path | None):
        self.app = app
        self.folder = Path(folder) if folder else None
        self._cancel = None
        self._build = None
        self._bar_mode = ''
        win = tk.Toplevel(app)
        self.window = win
        win.title('KMQuake2 required')
        win.configure(bg=BG)
        win.transient(app)
        win.grab_set()
        win.resizable(False, False)
        win.protocol('WM_DELETE_WINDOW', self._close)
        tk.Label(
            win, text='KMQuake2 required', bg=BG, fg=INK,
            font=('Segoe UI Semibold', 14),
        ).pack(anchor='w', padx=18, pady=(16, 6))
        tk.Label(
            win,
            text=(
                'PocketBot needs KMQuake2, Knightmare\'s Quake II engine. '
                'It is not in the game folder yet.\n\n'
                'Download and install the latest test build from kmq2.toastednet.org. '
                'The zip includes kmquake2.exe and kmquake2_x64.exe. Files with the same '
                'name are replaced. A read-only leftover is unlocked and written again. '
                'A file that is still locked, such as one you missed while cleaning up, '
                'is left as it is and the install continues. Quit Quake II first. '
                'Older kmquake2.pk3 and kmquake2_extras.pk3 files are removed, which '
                'this build\'s notes say to delete.'
            ),
            bg=BG, fg=MUTED, justify='left', wraplength=560,
        ).pack(anchor='w', padx=18, pady=(0, 10))
        self.folder_var = tk.StringVar(value=str(self.folder) if self.folder else 'No Quake II folder chosen')
        tk.Label(win, textvariable=self.folder_var, bg=BG, fg=INK, wraplength=560, justify='left').pack(
            anchor='w', padx=18, pady=(0, 8))
        ttk.Button(win, text='Choose Quake II folder', command=self._browse).pack(anchor='w', padx=18, pady=(0, 8))
        self.bar = ttk.Progressbar(win, style='Teal.Horizontal.TProgressbar', length=560, mode='indeterminate')
        self.bar.pack(padx=18, pady=(4, 4))
        self.bar.start(12)
        self._bar_mode = 'indeterminate'
        self.detail = tk.StringVar(value='Checking kmq2.toastednet.org for the latest build…')
        tk.Label(win, textvariable=self.detail, bg=BG, fg=INK, justify='left', wraplength=560).pack(
            anchor='w', padx=18, pady=(0, 8))
        buttons = ttk.Frame(win)
        buttons.pack(padx=18, pady=(0, 16))
        self.install_btn = ttk.Button(
            buttons, text='Download and install', style='Accent.TButton',
            command=self._start, state='disabled',
        )
        self.install_btn.pack(side='left', padx=(0, 8))
        ttk.Button(buttons, text='Not now', command=self._close).pack(side='left')
        win.update_idletasks()
        win.geometry(f'+{app.winfo_rootx() + 80}+{app.winfo_rooty() + 70}')
        threading.Thread(target=self._lookup, daemon=True, name='KMQuake2Lookup').start()

    def _lookup(self):
        try:
            url, date = fetch_latest_build()
            size = content_length(url)
        except (OSError, KMQuake2Error) as exc:
            self.app.after(0, lambda e=exc: self._lookup_failed(e))
            return
        self.app.after(0, lambda u=url, d=date, n=size: self._lookup_ready(u, d, n))

    def _lookup_failed(self, exc: Exception):
        if not self.window.winfo_exists():
            return
        self._stop_bar()
        self.detail.set(str(exc))

    def _lookup_ready(self, url: str, date: str, size: int):
        if not self.window.winfo_exists():
            return
        self._build = (url, date, size)
        self._stop_bar()
        self.detail.set(f'Latest test build is {date} ({format_bytes(size)}).')
        self._refresh_install_button()

    def _stop_bar(self):
        if self._bar_mode == 'indeterminate':
            self.bar.stop()
            self.bar.configure(mode='determinate', maximum=1, value=0)
            self._bar_mode = 'determinate'

    def _browse(self):
        chosen = filedialog.askdirectory(title='Choose the Quake II folder', parent=self.window)
        if not chosen:
            return
        folder = Path(chosen)
        if not (folder / 'baseq2').is_dir():
            messagebox.showerror(
                'KMQuake2',
                'Choose the Quake II folder that contains baseq2.',
                parent=self.window,
            )
            return
        found = find_kmquake2(folder)
        if found is not None:
            self._use_engine(found)
            return
        self.folder = folder
        self.folder_var.set(str(folder))
        self._refresh_install_button()

    def _refresh_install_button(self):
        ready = (
            self._cancel is None
            and self._build is not None
            and self.folder is not None
            and (self.folder / 'baseq2').is_dir()
        )
        self.install_btn.configure(state='normal' if ready else 'disabled')

    def _start(self):
        if self._cancel is not None or self._build is None or self.folder is None:
            return
        url, date, size = self._build
        cancel = threading.Event()
        self._cancel = cancel
        self.install_btn.configure(state='disabled')
        name = url.rsplit('/', 1)[-1]
        threading.Thread(
            target=self._worker,
            args=(url, date, size, name, cancel),
            daemon=True,
            name='KMQuake2Install',
        ).start()

    def _worker(self, url: str, date: str, size: int, name: str, cancel: threading.Event):
        last = 0.0

        def progress(phase, done, total):
            nonlocal last
            now = time.monotonic()
            if done not in (0, total) and now - last < 0.25:
                return
            last = now
            self.app.after(0, lambda p=phase, d=done, t=total: self._show_progress(date, p, d, t))

        try:
            self.app.after(0, lambda: self._show_connecting(date))
            partial = partial_path(self.folder, name)
            download_file(url, partial, expected_size=size, cancel=cancel, progress=lambda done, total: progress('download', done, total))
            skipped: list[str] = []
            engine = extract_engine(
                partial, self.folder, cancel=cancel,
                progress=lambda done, total: progress('install', done, total),
                skipped=skipped,
            )
            partial.unlink(missing_ok=True)
            removed = remove_obsolete_pk3(self.folder, skipped)
        except InstallCancelled:
            self.app.after(0, self._cancelled)
            return
        except (OSError, KMQuake2Error) as exc:
            self.app.after(0, lambda e=exc: self._failed(e))
            return
        self.app.after(
            0, lambda found=engine, gone=removed, left=list(skipped): self._use_engine(found, gone, left))

    def _show_connecting(self, date: str):
        if not self.window.winfo_exists():
            return
        if self._bar_mode != 'indeterminate':
            self.bar.configure(mode='indeterminate', maximum=100)
            self.bar.start(12)
            self._bar_mode = 'indeterminate'
        self.detail.set(f'Connecting to download the {date} build…')

    def _show_progress(self, date: str, phase: str, done: int, total: int):
        if not self.window.winfo_exists():
            return
        if self._bar_mode != 'determinate':
            self.bar.stop()
            self.bar.configure(mode='determinate')
            self._bar_mode = 'determinate'
        self.bar.configure(maximum=max(total, 1), value=min(done, total))
        if phase == 'download':
            self.detail.set(f'Downloading the {date} build, {done // (1024 * 1024)} of {max(total, 1) // (1024 * 1024)} MB.')
        else:
            self.detail.set(f'Installing KMQuake2, {done:,} of {total:,} files.')

    def _use_engine(self, engine: Path, removed: list[str] | None = None, skipped: list[str] | None = None):
        self._cancel = None
        self.app.vars['exe'].set(str(engine))
        self.app.vars['mod'].set('pocketbot')
        if hasattr(self.app, 'pocketbot_tab'):
            self.app.pocketbot_tab.mod_var.set('pocketbot')
        self.app.save_settings()
        note = f'KMQuake2 is ready: {engine.name}.'
        if removed:
            note += ' Removed ' + ' and '.join(removed) + '.'
        if skipped:
            shown = ', '.join(skipped[:4])
            if len(skipped) > 4:
                shown += f', and {len(skipped) - 4} more'
            note += ' Could not replace ' + shown + '.'
        self.app.status(note)
        self._close()

    def _cancelled(self):
        self._cancel = None
        if self.window.winfo_exists():
            self._stop_bar()
            self.detail.set('Download cancelled. Start again to resume it.')
            self._refresh_install_button()

    def _failed(self, exc: Exception):
        self._cancel = None
        if self.window.winfo_exists():
            self._stop_bar()
            self.detail.set('The install stopped.')
            self._refresh_install_button()
            messagebox.showerror('KMQuake2', str(exc), parent=self.window)

    def _close(self):
        if self._cancel is not None:
            self._cancel.set()
            self.detail.set('Cancelling…')
            self._cancel = None
        if self.window.winfo_exists():
            self.window.destroy()


class ContentPackDialog:
    """Tastyspleen pack picker embedded on the Settings → Downloads page."""

    def __init__(self, app, parent):
        self.app = app
        self.quake_root = Path()
        self._cancel = None
        self._bar_mode = ''
        self.pack_buttons = {}
        self.pack_status_labels = {}
        host = ttk.Frame(parent)
        host.pack(fill='both', expand=True, padx=8, pady=8)
        self.window = host
        tk.Label(
            host, text='Tastyspleen downloads', bg=BG, fg=INK,
            font=('Segoe UI Semibold', 14),
        ).pack(anchor='w', padx=18, pady=(16, 6))
        tk.Label(
            host,
            text=(
                'These files come from tastyspleen.net/quake/downloads. '
                'Each pack has its own download. A pack already installed here shows the date, '
                'and downloading it again replaces files of the same name. Quit Quake II first.'
            ),
            bg=BG, fg=MUTED, justify='left', wraplength=720,
        ).pack(anchor='w', padx=18, pady=(0, 10))
        self.dest = tk.StringVar(value='quake')
        ttk.Radiobutton(
            host, text='Quake II folders', variable=self.dest, value='quake',
        ).pack(anchor='w', padx=18, pady=(8, 0))
        tk.Label(
            host,
            text='Writes baseq2 and the other mod folders included in each archive (xatrix, rogue, chaos, and the rest).',
            bg=BG, fg=MUTED, justify='left', wraplength=720,
        ).pack(anchor='w', padx=40, pady=(0, 4))
        ttk.Radiobutton(
            host, text='PocketBot folder only', variable=self.dest, value='pocketbot',
        ).pack(anchor='w', padx=18, pady=(2, 0))
        tk.Label(
            host,
            text='Installs the baseq2 portion into the pocketbot folder and skips the other mods, so the rest of the Quake II install stays as it is.',
            bg=BG, fg=MUTED, justify='left', wraplength=720,
        ).pack(anchor='w', padx=40, pady=(0, 12))
        for pack in PACKS:
            block = tk.Frame(host, bg=BG)
            block.pack(fill='x', padx=18, pady=(0, 12))
            row = tk.Frame(block, bg=BG)
            row.pack(fill='x')
            tk.Label(
                row, text=pack.title, bg=BG, fg=INK, font=('Segoe UI Semibold', 11),
            ).pack(side='left')
            tk.Label(
                row, text=format_bytes(pack.size), bg=BG, fg=MUTED,
            ).pack(side='left', padx=(10, 0))
            button = ttk.Button(row, text='Download', style='Accent.TButton',
                                command=lambda p=pack: self._start(p))
            button.pack(side='right')
            self.pack_buttons[pack.key] = button
            tk.Label(
                block, text=pack.detail, bg=BG, fg=MUTED, justify='left', wraplength=680,
            ).pack(anchor='w', pady=(2, 0))
            status = tk.Label(block, text='Not downloaded yet.', bg=BG, fg=MUTED, anchor='w')
            status.pack(anchor='w', pady=(2, 0))
            self.pack_status_labels[pack.key] = status
        self.dest.trace_add('write', lambda *_: self._refresh_install_notes())
        exe_var = app.vars.get('exe')
        if exe_var is not None:
            exe_var.trace_add('write', lambda *_: self._refresh_install_notes())
        self._refresh_install_notes()
        self.bar = ttk.Progressbar(host, style='Teal.Horizontal.TProgressbar', mode='determinate')
        self.bar.pack(fill='x', padx=18, pady=(8, 4))
        self.detail = tk.StringVar(value='')
        tk.Label(host, textvariable=self.detail, bg=BG, fg=INK, justify='left', wraplength=720).pack(
            anchor='w', padx=18, pady=(0, 8))
        self.cancel_btn = ttk.Button(host, text='Cancel', command=self._cancel_download, state='disabled')
        self.cancel_btn.pack(anchor='w', padx=18, pady=(0, 8))
        routes = tk.Frame(host, bg=BG)
        routes.pack(fill='x', padx=18, pady=(4, 16))
        ttk.Checkbutton(
            routes, text='Fetch and share route files',
            variable=app.vars['share_routes'],
        ).pack(anchor='w')
        where = tk.Frame(routes, bg=BG)
        where.pack(anchor='w', pady=(6, 0))
        tk.Label(where, text='Save downloaded routes to', bg=BG, fg=INK).pack(side='left')
        ttk.Radiobutton(
            where, text='PocketBot folder', variable=app.vars['route_save_folder'], value='pocketbot',
        ).pack(side='left', padx=(10, 0))
        ttk.Radiobutton(
            where, text='Quake II folder', variable=app.vars['route_save_folder'], value='baseq2',
        ).pack(side='left', padx=(10, 0))
        tk.Label(
            routes,
            text=(
                'Queued maps pick up a shared route before launch. A route you walk is uploaded '
                'when it covers more than the one already shared. Downloads go to the folder '
                'selected above. Uploads send the richer file from pocketbot/routes or baseq2/routes. '
                'The PocketBot mod loads pocketbot/routes.'
            ),
            bg=BG, fg=MUTED, justify='left', wraplength=720,
        ).pack(anchor='w', pady=(4, 8))
        ttk.Button(
            routes, text='Download all shared routes',
            command=app.route_sync.download_all,
        ).pack(anchor='w')

    def _install_history(self) -> dict:
        history = self.app.lib.state.get('content_installs')
        if not isinstance(history, dict):
            history = {}
            self.app.lib.state['content_installs'] = history
        return history

    def _refresh_install_notes(self):
        exe_var = self.app.vars.get('exe')
        exe = Path(exe_var.get().strip()) if exe_var is not None else Path()
        history = self.app.lib.state.get('content_installs')
        if not isinstance(history, dict):
            history = {}
        dest = 'pocketbot' if self.dest.get() == 'pocketbot' else 'quake'
        root = exe.parent if exe.is_file() else None
        for pack in PACKS:
            label = self.pack_status_labels.get(pack.key)
            button = self.pack_buttons.get(pack.key)
            if label is None or button is None:
                continue
            when = lookup_install(history, root, dest, pack.key) if root is not None else ''
            if not when and root is not None:
                when = observed_install(root, dest, pack)
            if when:
                label.configure(text=f'Downloaded {format_install_time(when)}.', fg=TEAL)
                button.configure(text='Download again', style='TButton')
            else:
                label.configure(text='Not downloaded yet.', fg=MUTED)
                button.configure(text='Download', style='Accent.TButton')

    def _remember_install(self, pack) -> None:
        when = datetime.now().astimezone().isoformat(timespec='seconds')
        remember_install(self._install_history(), self.quake_root, self.dest.get(), pack.key, when)
        try:
            self.app.lib.save()
        except OSError:
            pass
        self._refresh_install_notes()

    def _set_busy(self, busy: bool):
        state = 'disabled' if busy else 'normal'
        self._set_choice_state(state)
        for button in self.pack_buttons.values():
            button.configure(state=state)
        self.cancel_btn.configure(state='normal' if busy else 'disabled')

    def _set_choice_state(self, state: str):
        def walk(widget):
            for child in widget.winfo_children():
                if child.winfo_class() in ('TCheckbutton', 'TRadiobutton'):
                    child.configure(state=state)
                walk(child)
        walk(self.window)

    def _start(self, pack):
        if self._cancel is not None:
            return
        selected = [pack]
        exe = Path(self.app.vars['exe'].get().strip())
        if not exe.is_file():
            messagebox.showinfo(
                'Tastyspleen downloads',
                'Set the game executable under Settings → General first.',
                parent=self.app,
            )
            return
        self.quake_root = exe.parent
        pocketbot_only = self.dest.get() == 'pocketbot'
        if pocketbot_only and not (self.quake_root / 'pocketbot').is_dir():
            messagebox.showerror(
                'Tastyspleen downloads',
                'The pocketbot folder must sit beside the Quake II executable.',
                parent=self.app,
            )
            return
        if not pocketbot_only and not (self.quake_root / 'baseq2').is_dir():
            messagebox.showerror(
                'Tastyspleen downloads',
                'The baseq2 folder must sit beside the Quake II executable.',
                parent=self.app,
            )
            return
        remaining = []
        installed_bytes = 0
        for pack in selected:
            partial = partial_path(self.quake_root, pack.filename)
            already = partial.stat().st_size if partial.is_file() else 0
            remaining.append(max(0, pack.size - min(already, pack.size)))
            installed_bytes += pack.size
        needed = installed_bytes + (max(remaining) if remaining else 0)
        try:
            free = shutil.disk_usage(self.quake_root).free
        except OSError as exc:
            messagebox.showerror('Tastyspleen downloads', str(exc), parent=self.app)
            return
        if free < needed:
            messagebox.showerror(
                'Tastyspleen downloads',
                'The selected packs need about '
                f'{needed / (1024 ** 3):.1f} GB free. {free / (1024 ** 3):.1f} GB is free.',
                parent=self.app,
            )
            return
        cancel = threading.Event()
        self._cancel = cancel
        self._set_busy(True)
        self.detail.set('Starting the download…')
        threading.Thread(
            target=self._worker,
            args=(selected, pocketbot_only, cancel),
            daemon=True,
            name='TastyspleenDownloads',
        ).start()

    def _worker(self, selected, pocketbot_only: bool, cancel: threading.Event):
        last = 0.0
        installed = []

        def progress(title, phase, done, total, index, count):
            nonlocal last
            now = time.monotonic()
            if done not in (0, total) and now - last < 0.25:
                return
            last = now
            self.app.after(0, lambda: self._show_progress(title, phase, done, total, index, count))

        try:
            total_packs = len(selected)
            for index, pack in enumerate(selected, start=1):
                partial = partial_path(self.quake_root, pack.filename)
                self.app.after(0, lambda title=pack.title, index=index: self._show_connecting(title, index, total_packs))
                download_file(
                    pack.url, partial, expected_size=pack.size, cancel=cancel,
                    progress=lambda done, total, title=pack.title, index=index: progress(
                        title, 'download', done, total, index, total_packs),
                )
                if pack.kind == 'pak':
                    progress(pack.title, 'install', 1, 1, index, total_packs)
                    install_pak(partial, self.quake_root, pocketbot_only=pocketbot_only)
                    installed.append((pack, 1))
                else:
                    count = extract_zip(
                        partial, self.quake_root, folder=pack.folder,
                        pocketbot_only=pocketbot_only, cancel=cancel,
                        progress=lambda done, total, title=pack.title, index=index: progress(
                            title, 'install', done, total, index, total_packs),
                    )
                    partial.unlink(missing_ok=True)
                    installed.append((pack, count))
        except InstallCancelled:
            self.app.after(0, self._cancelled)
            return
        except (OSError, ContentPackError) as exc:
            self.app.after(0, lambda e=exc: self._failed(e))
            return
        self.app.after(0, lambda rows=installed: self._finished(rows))

    def _show_connecting(self, title: str, index: int, count: int):
        if not self.window.winfo_exists():
            return
        if self._bar_mode != 'indeterminate':
            self.bar.configure(mode='indeterminate', maximum=100)
            self.bar.start(12)
            self._bar_mode = 'indeterminate'
        prefix = title if count == 1 else f'{index} of {count}: {title}'
        self.detail.set(f'{prefix}. Connecting…')

    def _show_progress(self, title: str, phase: str, done: int, total: int, index: int, count: int):
        if not self.window.winfo_exists():
            return
        if self._bar_mode != 'determinate':
            self.bar.stop()
            self.bar.configure(mode='determinate')
            self._bar_mode = 'determinate'
        self.bar.configure(maximum=max(total, 1), value=min(done, total))
        which = title if count == 1 else f'{index} of {count}: {title}'
        if phase == 'download':
            self.detail.set(f'{which}. Downloading {done // (1024 * 1024)} of {max(total, 1) // (1024 * 1024)} MB.')
        else:
            self.detail.set(f'{which}. Installing {done:,} of {total:,} files.')

    def _refresh_library(self, keys: set[str]):
        exe = Path(self.app.vars['exe'].get().strip())
        mod = self.app.vars['mod'].get().strip() or 'pocketbot'
        if not exe.is_file():
            return
        if 'players' in keys:
            self.app._refresh_installed_bots(exe.parent, mod)
            if hasattr(self.app, 'pocketbot_tab'):
                self.app.pocketbot_tab.scan_skins()
        if 'maps' in keys and (exe.parent / mod).is_dir():
            self.app.scan()

    def _end_run(self):
        self._cancel = None
        if self.window.winfo_exists():
            if self._bar_mode == 'indeterminate':
                self.bar.stop()
            self._bar_mode = ''
            self._set_busy(False)

    def _finished(self, rows):
        if not self.window.winfo_exists():
            return
        self.bar.configure(mode='determinate', maximum=1, value=1)
        names = ', '.join(pack.title for pack, _count in rows)
        files = sum(count for _pack, count in rows)
        self.detail.set(f'Installed {files:,} files from {names}.')
        for pack, _count in rows:
            self._remember_install(pack)
        self._refresh_library({pack.key for pack, _count in rows})
        where = 'the pocketbot folder' if self.dest.get() == 'pocketbot' else 'the Quake II folders'
        self.app.status(f'Installed {names} into {where}.')
        self._end_run()

    def _cancelled(self):
        if self.window.winfo_exists():
            self.detail.set('Download cancelled. Start again to resume it.')
            self.app.status('Tastyspleen download cancelled. Start again to resume it.')
        self._end_run()

    def _failed(self, exc: Exception):
        if self.window.winfo_exists():
            self.detail.set('The install stopped.')
            self.app.status('Tastyspleen download stopped.')
            messagebox.showerror('Tastyspleen downloads', str(exc), parent=self.app)
        self._end_run()

    def _cancel_download(self):
        if self._cancel is not None:
            self._cancel.set()
            self.detail.set('Cancelling…')


class Launcher(tk.Tk):
    def __init__(self):
        super().__init__()
        self._splash_up = _splash_update('Starting PocketBot…')
        if self._splash_up:
            self.withdraw()
        self.title(f'PocketBot  ·  {APP_VERSION}')
        self.geometry('1420x850')
        self.minsize(1120, 680)
        self.configure(bg=BG)
        self.lib = Library(app_data_path())
        self.records = []
        self.vars = {}
        self.process = None
        self.log_positions = {}
        self.log_remainders = {}
        self.log_interpreter = None
        self.seen_maps = set()
        self.selected_map = ''
        self.detail_source = 'library'
        self._ignore_select = False
        self.installed_skins = []
        self.match_bots: list[Bot] = []
        self.match_model_bots: list[Bot] = []
        self._match_models: set[str] = set()
        self._match_skins: set[str] = set()
        self._match_refreshing = False
        self._match_skins_dirty = True
        self._skins_scanned = False
        self._startup_finished = False
        self._startup_arming = False
        self._startup_steps = 0
        self._mode = 'pocketbot'
        self._mode_prompted = set()
        self._download_dialog = None
        self.author_lookup_queue = queue.SimpleQueue()
        self.cvar_name_labels = []
        self._style()
        self._build()
        self._load_settings()
        self._load_bot_state()
        self.refresh_queue()
        self.refresh_history()
        self._sync_gear_summaries()
        self.status('Choose a gameplay mode. Set the game executable under Settings if prompted.')
        self.after(500, self._poll_logs)
        self.protocol('WM_DELETE_WINDOW', self._on_close)
        # Paint the window before map/skin scans so a busy first open does not look hung.
        self.update_idletasks()
        self.after_idle(self._deferred_startup)

    def _style(self):
        st = ttk.Style(self)
        st.theme_use('clam')
        st.configure('.', background=BG, foreground=INK, font=('Segoe UI', 10))
        st.configure('TFrame', background=BG)
        st.configure('Panel.TFrame', background=PANEL)
        st.configure('TLabel', background=BG, foreground=INK)
        st.configure('Muted.TLabel', foreground=MUTED, background=BG)
        st.configure('Panel.TLabel', foreground=INK, background=PANEL)
        st.configure('PanelMuted.TLabel', foreground=MUTED, background=PANEL)
        st.configure('TButton', background=PANEL2, foreground=INK, padding=(12, 8), borderwidth=0)
        st.map('TButton', background=[('active', '#364964')])
        st.configure('Accent.TButton', background=TEAL, foreground='#0d1d28', padding=(16, 9), font=('Segoe UI Semibold', 10))
        st.map('Accent.TButton', background=[('active', '#71ecd5')])
        st.configure('Nav.TButton', background=BG, foreground=MUTED, padding=(14, 14), font=('Segoe UI Semibold', 10))
        st.map('Nav.TButton', background=[('active', PANEL)], foreground=[('active', INK)])
        st.configure('NavSelected.TButton', background=PANEL2, foreground=TEAL, padding=(14, 14), font=('Segoe UI Semibold', 10))
        st.map('NavSelected.TButton', background=[('active', PANEL2)], foreground=[('active', TEAL)])
        st.configure('TEntry', fieldbackground=PANEL2, foreground=INK, insertcolor=INK, padding=6)
        st.configure('AuthorHint.TEntry', fieldbackground=PANEL2, foreground=MUTED, insertcolor=INK, padding=6)
        install_search_styles(st)
        st.configure('TSpinbox', fieldbackground=PANEL2, foreground=INK, arrowsize=14)
        st.configure('TCombobox', fieldbackground=PANEL2, background=PANEL2, foreground=INK, arrowcolor=INK, selectforeground=INK, selectbackground=PANEL2, padding=5)
        st.map('TCombobox', fieldbackground=[('readonly', PANEL2)], foreground=[('readonly', INK)])
        st.configure('TCheckbutton', background=BG, foreground=INK)
        st.configure('TRadiobutton', background=BG, foreground=INK)
        st.map('TRadiobutton', background=[('active', BG)])
        st.configure(
            'Teal.Horizontal.TProgressbar',
            troughcolor=PANEL2, background=TEAL, bordercolor=PANEL2,
            lightcolor=TEAL, darkcolor=TEAL,
        )
        st.configure('Panel.TCheckbutton', background=PANEL, foreground=INK)
        st.configure('Panel.TRadiobutton', background=PANEL, foreground=INK)
        # Match the individual weapon rows to zebra-striping while keeping native input states.
        for suffix, shade in (('Even', PANEL), ('Odd', PANEL2)):
            st.configure(f'Roster{suffix}.TCheckbutton', background=shade, foreground=INK)
            st.configure(f'Roster{suffix}.TRadiobutton', background=shade, foreground=INK)
            st.map(f'Roster{suffix}.TCheckbutton', background=[('active', shade), ('disabled', shade)])
            st.map(f'Roster{suffix}.TRadiobutton', background=[('active', shade), ('disabled', shade)])
        # Clam maps a tiny selected-tab padding by default, which makes the
        # active tab visibly smaller than idle ones. Keep padding identical and
        # use color (not size) for the selected state.
        tab_pad = (18, 10, 18, 10)
        st.configure('TNotebook', background=BG, borderwidth=0, tabmargins=(4, 6, 4, 0))
        st.configure(
            'TNotebook.Tab',
            background=PANEL,
            foreground=MUTED,
            padding=tab_pad,
            borderwidth=1,
            lightcolor=BORDER,
            darkcolor=BORDER,
            bordercolor=BORDER,
        )
        st.map(
            'TNotebook.Tab',
            background=[('selected', PANEL2), ('active', '#24344d')],
            foreground=[('selected', INK), ('active', INK)],
            padding=[('selected', tab_pad), ('active', tab_pad)],
            lightcolor=[('selected', TEAL), ('active', BORDER)],
            darkcolor=[('selected', PANEL2), ('active', BORDER)],
            bordercolor=[('selected', TEAL), ('active', BORDER)],
            expand=[('selected', (0, 0, 0, 0))],
        )
        st.configure('Treeview', background=PANEL, foreground=INK, fieldbackground=PANEL, borderwidth=0, rowheight=29)
        st.configure('Treeview.Heading', background=PANEL2, foreground=INK, relief='flat', padding=8)
        self.tree_stripe_even = PANEL
        self.tree_stripe_odd = PANEL2
        st.map('Treeview', background=[('selected', '#1f665f')], foreground=[('selected', '#ffffff')])
        st.configure('TSeparator', background=BORDER)
        st.configure('TScrollbar', background=PANEL2, troughcolor=PANEL)

    def _build(self):
        # Shared settings vars (used by mode gear panels and launch).
        self.vars['exe'] = tk.StringVar()
        self.vars['mod'] = tk.StringVar()
        self.vars['share_routes'] = tk.IntVar(value=1)
        self.vars['route_save_folder'] = tk.StringVar(value='pocketbot')
        self.vars['balance_profile'] = tk.StringVar()
        self.vars['eraser_dll'] = tk.StringVar()

        brand = ttk.Frame(self)
        self._brand = brand
        brand.pack(fill='x', padx=20, pady=(16, 8))
        tk.Label(brand, text='POCKETBOT', bg=BG, fg=TEAL,
                 font=('Segoe UI Semibold', 22)).pack(side='left')
        tk.Label(brand, text='Based on Eraser Ultra', bg=BG, fg=MUTED,
                 font=('Segoe UI', 11)).pack(side='left', padx=(12, 0), pady=(8, 0))
        self.summary_label = ttk.Label(brand, text='', style='Muted.TLabel')
        self.summary_label.pack(side='right', padx=(0, 12))

        body = ttk.Frame(self)
        body.pack(fill='both', expand=True, padx=16, pady=(0, 8))
        body.columnconfigure(1, weight=1)
        body.rowconfigure(0, weight=1)

        rail = ttk.Frame(body, style='Panel.TFrame')
        rail.grid(row=0, column=0, sticky='nsw', padx=(0, 12))
        self._nav_buttons = {}
        for index, (key, label) in enumerate((
            ('pocketbot', 'Campaign Coop'),
            ('eraser', 'Arena'),
            ('challenge', 'Challenges'),
            ('settings', 'Settings'),
        )):
            btn = ttk.Button(rail, text=label, style='Nav.TButton',
                             command=lambda k=key: self._select_mode(k))
            btn.pack(fill='x', padx=8, pady=(14, 3) if index == 0 else 3)
            self._nav_buttons[key] = btn

        self.mode_host = ttk.Frame(body)
        self.mode_host.grid(row=0, column=1, sticky='nsew')
        self.mode_frames = {}
        self.gear_summaries = {}
        self._mode_notebooks = {}

        self.route_sync = RouteSync(self)
        self._build_eraser_mode()
        self._build_pocketbot_mode()
        self._build_challenge_mode()
        self._build_settings_mode()
        self.vars['exe'].trace_add('write', lambda *_: self._sync_gear_summaries())
        self.vars['mod'].trace_add('write', lambda *_: self._sync_gear_summaries())
        self.vars['exe'].trace_add('write', lambda *_: self._prefetch_queued_routes())
        self.vars['share_routes'].trace_add('write', lambda *_: self._prefetch_queued_routes())

        self.status_var = tk.StringVar()
        tk.Label(self, textvariable=self.status_var, bg=BG, fg=MUTED, anchor='w',
                 font=('Segoe UI', 9)).pack(fill='x', padx=20, pady=(0, 10))

        # Compatibility alias: older helpers referred to the flat top notebook.
        self.tabs = self.eraser_tabs
        self._select_mode('pocketbot', prompt=False)

    def _build_eraser_mode(self):
        frame = ttk.Frame(self.mode_host)
        self.mode_frames['eraser'] = frame
        toolbar = ttk.Frame(frame)
        toolbar.pack(fill='x', pady=(0, 6))
        tk.Label(toolbar, text='ARENA', bg=BG, fg=INK,
                 font=('Segoe UI Semibold', 14)).pack(side='left')
        self.gear_summaries['eraser'] = ttk.Label(toolbar, text='', style='Muted.TLabel')
        self.gear_summaries['eraser'].pack(side='left', padx=(12, 0))
        ttk.Button(toolbar, text='LAUNCH QUAKE II  ▶', style='Accent.TButton',
                   command=self.launch).pack(side='right')

        self.eraser_tabs = ttk.Notebook(frame)
        self.eraser_tabs.pack(fill='both', expand=True)
        self.map_tab = ttk.Frame(self.eraser_tabs)
        self.settings_tab = ttk.Frame(self.eraser_tabs)
        self.bot_tab = ttk.Frame(self.eraser_tabs)
        self.balance_tab = ttk.Frame(self.eraser_tabs)
        self.lithium_tab = ttk.Frame(self.eraser_tabs)
        self.history_tab = ttk.Frame(self.eraser_tabs)
        self.eraser_tabs.add(self.map_tab, text='  MAP LIBRARY & QUEUE  ')
        self.eraser_tabs.add(self.settings_tab, text='  MATCH & SERVER  ')
        self.eraser_tabs.add(self.bot_tab, text='  BOTS  ')
        self.eraser_tabs.add(self.balance_tab, text='  GAMEPLAY BALANCE  ')
        self.eraser_tabs.add(self.lithium_tab, text='  LITHIUM  ')
        self.eraser_tabs.add(self.history_tab, text='  SESSION HISTORY  ')
        self.eraser_tabs.bind('<<NotebookTabChanged>>', self._on_eraser_tab_changed)
        self._mode_notebooks['eraser'] = self.eraser_tabs
        self._map_layout()
        self._settings_layout()
        self._bots_layout()
        self._balance_layout()
        build_lithium_page(self, self.lithium_tab)
        self._history_layout()

    def _build_pocketbot_mode(self):
        frame = ttk.Frame(self.mode_host)
        self.mode_frames['pocketbot'] = frame
        toolbar = ttk.Frame(frame)
        toolbar.pack(fill='x', pady=(0, 6))
        tk.Label(toolbar, text='CAMPAIGN COOP', bg=BG, fg=INK,
                 font=('Segoe UI Semibold', 14)).pack(side='left')
        self.gear_summaries['pocketbot'] = ttk.Label(toolbar, text='', style='Muted.TLabel')
        self.gear_summaries['pocketbot'].pack(side='left', padx=(12, 0))
        ttk.Button(toolbar, text='LAUNCH POCKETBOT  ▶', style='Accent.TButton',
                   command=self._launch_pocketbot).pack(side='right')

        pb_tabs = ttk.Notebook(frame)
        pb_tabs.pack(fill='both', expand=True)
        self.pocketbot_tabs = pb_tabs
        self._mode_notebooks['pocketbot'] = pb_tabs
        # PocketBotTab owns Campaign / Squad / Rescue / Enemy secondary pages.
        self.pocketbot_tab = PocketBotTab(self, pb_tabs, show_chrome=False)
        self.coop_tab = self.pocketbot_tab.campaign_page  # alias for older callers
        self.pocketbot_tab.mod_var.set('pocketbot')
        self.pocketbot_tab.mod_var.trace_add('write', lambda *_: self._sync_gear_summaries())
        coop_lithium = ttk.Frame(pb_tabs)
        pb_tabs.add(coop_lithium, text='  LITHIUM  ')
        build_lithium_page(self, coop_lithium)

    def _build_challenge_mode(self):
        frame = ttk.Frame(self.mode_host)
        self.mode_frames['challenge'] = frame
        toolbar = ttk.Frame(frame)
        toolbar.pack(fill='x', pady=(0, 6))
        tk.Label(toolbar, text='CHALLENGES', bg=BG, fg=INK,
                 font=('Segoe UI Semibold', 14)).pack(side='left')
        self.gear_summaries['challenge'] = ttk.Label(toolbar, text='', style='Muted.TLabel')
        self.gear_summaries['challenge'].pack(side='left', padx=(12, 0))

        ch_tabs = ttk.Notebook(frame)
        ch_tabs.pack(fill='both', expand=True)
        self.challenge_tab = ttk.Frame(ch_tabs)
        ch_tabs.add(self.challenge_tab, text='  MISSIONS  ')
        self.challenge_tabs = ch_tabs
        self._mode_notebooks['challenge'] = ch_tabs
        self.challenge_campaign = ChallengeCampaign(self, self.challenge_tab)

    def _select_mode(self, mode: str, *, prompt: bool = True):
        if mode not in self.mode_frames:
            return
        self._mode = mode
        for key, frame in self.mode_frames.items():
            if key == mode:
                frame.pack(fill='both', expand=True)
            else:
                frame.pack_forget()
        for key, btn in self._nav_buttons.items():
            btn.configure(style='NavSelected.TButton' if key == mode else 'Nav.TButton')
        self._sync_gear_summaries()
        if prompt:
            self.after_idle(lambda: self._ensure_mode_ready(mode))
        if mode == 'pocketbot' and hasattr(self, 'pocketbot_tab'):
            self.pocketbot_tab.ensure_ready()
            self.pocketbot_tab.reload_shared_presets()
            self.pocketbot_tab.mod_var.set('pocketbot')
        if mode == 'eraser' and self._bots_tab_visible():
            self._reload_shared_preset()

    def _build_settings_mode(self):
        """Settings: General, Game Settings, and Downloads."""
        frame = ttk.Frame(self.mode_host)
        self.mode_frames['settings'] = frame
        toolbar = ttk.Frame(frame)
        toolbar.pack(fill='x', pady=(0, 6))
        tk.Label(toolbar, text='SETTINGS', bg=BG, fg=INK,
                 font=('Segoe UI Semibold', 14)).pack(side='left')
        self.gear_summaries['settings'] = ttk.Label(toolbar, text='', style='Muted.TLabel')
        self.gear_summaries['settings'].pack(side='left', padx=(12, 0))

        body = ttk.Frame(frame)
        body.pack(fill='both', expand=True)
        body.columnconfigure(1, weight=1)
        body.rowconfigure(0, weight=1)
        rail = ttk.Frame(body, style='Panel.TFrame')
        rail.grid(row=0, column=0, sticky='nsw', padx=(0, 12))
        self._settings_nav = {}
        self._settings_pages = {}
        for index, (key, label) in enumerate((
            ('general', 'General'),
            ('game', 'Game Settings'),
            ('downloads', 'Downloads'),
        )):
            btn = ttk.Button(rail, text=label, style='Nav.TButton',
                             command=lambda k=key: self._select_settings_page(k))
            btn.pack(fill='x', padx=8, pady=(14, 3) if index == 0 else 3)
            self._settings_nav[key] = btn
            page = ttk.Frame(body)
            self._settings_pages[key] = page
        self._build_settings_general(self._settings_pages['general'])
        self.game_tab = self._settings_pages['game']
        self._game_settings_layout()
        self._download_dialog = ContentPackDialog(self, self._settings_pages['downloads'])
        self._select_settings_page('general')

    def _build_settings_general(self, page: ttk.Frame):
        outer = ttk.Frame(page)
        outer.pack(fill='both', expand=True, padx=8, pady=8)
        panel = self._panel(
            outer, 'General',
            'Campaign Coop, Arena, and Challenges share this game executable and the pocketbot folder beside it.')
        panel.pack(fill='x')
        row = ttk.Frame(panel, style='Panel.TFrame')
        row.pack(fill='x', padx=14, pady=(0, 8))
        ttk.Label(row, text='GAME EXE', style='PanelMuted.TLabel').pack(anchor='w')
        entry_row = ttk.Frame(row, style='Panel.TFrame')
        entry_row.pack(fill='x', pady=(6, 0))
        ttk.Entry(entry_row, textvariable=self.vars['exe']).pack(side='left', fill='x', expand=True)
        ttk.Button(entry_row, text='Browse…', command=self.browse_exe).pack(side='left', padx=(8, 0))
        ttk.Button(panel, text='Check for updates', command=self._check_for_updates).pack(
            anchor='w', padx=14, pady=(4, 16))

    def _select_settings_page(self, key: str):
        if key not in self._settings_pages:
            return
        for name, page in self._settings_pages.items():
            if name == key:
                page.grid(row=0, column=1, sticky='nsew')
            else:
                page.grid_forget()
        for name, btn in self._settings_nav.items():
            btn.configure(style='NavSelected.TButton' if name == key else 'Nav.TButton')

    def _mode_incomplete(self, mode: str) -> bool:
        if not self.vars.get('exe') or not self.vars['exe'].get().strip():
            return True
        if mode == 'eraser':
            if self.vars.get('eraser_dll') and self.vars['eraser_dll'].get() == ERASER_DLL_POCKETBOT_MATCH:
                return not bool(self._pocketbot_match_mod_name())
            return not self.vars['mod'].get().strip()
        if mode == 'pocketbot' and hasattr(self, 'pocketbot_tab'):
            return not self.pocketbot_tab.mod_var.get().strip()
        return False

    def _sync_gear_summaries(self):
        exe = Path(self.vars['exe'].get().strip()) if self.vars.get('exe') else Path()
        exe_name = exe.name if exe and str(exe) else 'no exe'
        mod = self.vars['mod'].get().strip() if self.vars.get('mod') else ''
        if 'eraser' in self.gear_summaries:
            launch_mod = self._pocketbot_match_mod_name() or mod
            self.gear_summaries['eraser'].configure(
                text=f'{exe_name}  ·  {launch_mod or "no mod"}')
        if 'pocketbot' in self.gear_summaries:
            pb_mod = ''
            if hasattr(self, 'pocketbot_tab'):
                pb_mod = self.pocketbot_tab.mod_var.get().strip()
            self.gear_summaries['pocketbot'].configure(
                text=f'{exe_name}  ·  {pb_mod or "no PocketBot mod"}')
        if 'challenge' in self.gear_summaries:
            self.gear_summaries['challenge'].configure(text=exe_name)
        if 'settings' in self.gear_summaries:
            self.gear_summaries['settings'].configure(text=exe_name)

    def _ensure_mode_ready(self, mode: str):
        if mode == 'settings' or not self._mode_incomplete(mode):
            return
        self._select_mode('settings', prompt=False)
        self._select_settings_page('general')
        if mode in self._mode_prompted:
            return
        self._mode_prompted.add(mode)
        missing = []
        if not self.vars['exe'].get().strip():
            missing.append('game executable')
        if mode == 'eraser':
            if self.vars.get('eraser_dll') and self.vars['eraser_dll'].get() == ERASER_DLL_POCKETBOT_MATCH:
                if not self._pocketbot_match_mod_name():
                    missing.append('PocketBot mod folder')
            elif not self.vars['mod'].get().strip():
                missing.append('mod folder')
        if mode == 'pocketbot':
            if hasattr(self, 'pocketbot_tab') and not self.pocketbot_tab.mod_var.get().strip():
                missing.append('PocketBot mod folder')
        if messagebox.askyesno(
            'Settings',
            'This mode needs a ' + ' and '.join(missing) + '.\n\nBrowse for the game executable now?',
        ):
            self.browse_exe()
        if not self._mode_incomplete(mode):
            self._select_mode(mode, prompt=False)
        self._sync_gear_summaries()

    def _launch_pocketbot(self):
        if hasattr(self, 'pocketbot_tab'):
            self.pocketbot_tab.ensure_ready()
            self.pocketbot_tab.mod_var.set('pocketbot')
            self.pocketbot_tab.launch()

    def _panel(self, parent, title, subtitle):
        outer = ttk.Frame(parent, style='Panel.TFrame')
        tk.Label(outer, text=title, bg=PANEL, fg=INK, font=('Segoe UI Semibold', 13)).pack(anchor='w', padx=14, pady=(12, 3))
        tk.Label(outer, text=subtitle, bg=PANEL, fg=MUTED, font=('Segoe UI', 9)).pack(anchor='w', padx=14, pady=(0, 10))
        return outer

    def _map_layout(self):
        content = ttk.Frame(self.map_tab)
        content.pack(fill='both', expand=True, padx=3, pady=10)
        content.columnconfigure(0, weight=5, minsize=440)
        content.columnconfigure(1, weight=3, minsize=260)
        content.columnconfigure(2, weight=4, minsize=310)
        content.rowconfigure(0, weight=1)
        left = self._panel(content, 'Map library', 'Discover maps and identify route files')
        left.grid(row=0, column=0, sticky='nsew', padx=(0, 10))
        finder = ttk.Frame(left, style='Panel.TFrame')
        finder.pack(fill='x', padx=12, pady=(0, 9))
        self.search_var = tk.StringVar()
        self.search_var.trace_add('write', lambda *_: self.refresh_maps())
        search_entry(finder, textvariable=self.search_var).pack(side='left', fill='x', expand=True)
        self.filter_var = tk.StringVar(value='All maps')
        filt = ttk.Combobox(finder, state='readonly', textvariable=self.filter_var, width=15,
                            values=['All maps','Compatible with game type','Unplayed','Favorites','Has route file','Routes elsewhere','No route file'])
        filt.pack(side='left', padx=(8,0))
        filt.bind('<<ComboboxSelected>>', lambda e: self.refresh_maps())
        author_filters = ttk.Frame(left, style='Panel.TFrame')
        author_filters.pack(fill='x', padx=12, pady=(0,9))
        self.author_filter_var = tk.StringVar(value=LIBRARY_ALL)
        self._author_choices: list[str] = []
        self._author_popup: tk.Toplevel | None = None
        self._author_search: ttk.Entry | None = None
        self._author_list: tk.Listbox | None = None
        self._author_anchor: tuple[int, int, int, int] | None = None
        self.author_filter = ttk.Combobox(author_filters, textvariable=self.author_filter_var,
            state='readonly', values=(LIBRARY_ALL,), width=36)
        self.author_filter.pack(side='left', fill='x', expand=True)
        for sequence in ('<Button-1>', '<Down>', '<KP_Down>'):
            self.author_filter.bind(sequence, self._toggle_author_menu)
        self.author_filter.bind('<MouseWheel>', lambda _e: 'break')
        self.bind_all('<Button-1>', self._author_global_click, add='+')
        self.bind('<Configure>', self._author_window_moved, add='+')
        kind_filters = ttk.Frame(left, style='Panel.TFrame')
        kind_filters.pack(fill='x', padx=12, pady=(0, 9))
        self.type_filter_var = tk.StringVar(value='All types')
        self.type_filter = ttk.Combobox(kind_filters, textvariable=self.type_filter_var,
            state='readonly', values=['All types', 'Deathmatch', 'CTF', 'Unknown'], width=16)
        self.type_filter.pack(side='left', fill='x', expand=True)
        self.type_filter.bind('<<ComboboxSelected>>', lambda _e: self.refresh_maps())
        self.players_filter_var = tk.StringVar(value='Any player count')
        self.players_filter = ttk.Combobox(kind_filters, textvariable=self.players_filter_var,
            state='readonly', values=['Any player count', 'Duel maps', 'Unscored'], width=18)
        self.players_filter.pack(side='left', fill='x', expand=True, padx=(8, 0))
        self.players_filter.bind('<<ComboboxSelected>>', lambda _e: self.refresh_maps())
        self.show_obsolete_var = tk.BooleanVar(value=False)
        ttk.Checkbutton(kind_filters, text='Show obsolete', variable=self.show_obsolete_var,
                        style='Panel.TCheckbutton', command=self.refresh_maps).pack(side='left', padx=(8, 0))
        route_add = ttk.Frame(left, style='Panel.TFrame')
        route_add.pack(fill='x', padx=12, pady=(0,8))
        self.vars['route_extra_paths'] = tk.StringVar()
        ttk.Button(route_add,text='Route folders…',command=self._manage_route_folders).pack(side='left')
        ttk.Label(route_add,text='Includes mod folders and Yamagi user data',style='PanelMuted.TLabel').pack(side='left',padx=8)
        ttk.Button(route_add, text='Scan maps', command=self.scan).pack(side='right')
        tree_frame = ttk.Frame(left, style='Panel.TFrame')
        tree_frame.pack(fill='both', expand=True, padx=12)
        self.map_tree = ttk.Treeview(tree_frame, show='headings', selectmode='extended', columns=('map','type','players','route','played','star'), height=10)
        for col, title, width, anchor in [('map','MAP',180,'w'),('type','TYPE',78,'w'),('players','PLAYERS',78,'center'),('route','ROUTES',92,'w'),('played','PLAYS',43,'center'),('star','★',32,'center')]:
            self.map_tree.heading(col, text=title, anchor='w')
            self.map_tree.column(col, width=width, minwidth=30, anchor=anchor, stretch=(col=='map'))
        self.map_tree.tag_configure('even', background=PANEL)
        self.map_tree.tag_configure('odd', background=PANEL2)
        self.map_tree.pack(side='left', fill='both', expand=True)
        yscroll = ttk.Scrollbar(tree_frame, orient='vertical', command=self.map_tree.yview)
        self.map_tree.configure(yscrollcommand=yscroll.set)
        yscroll.pack(side='right', fill='y')
        self.map_tree.bind('<<TreeviewSelect>>', self._select_map)
        self.map_tree.bind('<Double-1>', lambda _e: self.add_selected())
        self._library_cover = LoadingCover(tree_frame, 'Loading maps…')
        self._library_cover.show()
        buttons = ttk.Frame(left, style='Panel.TFrame')
        buttons.pack(fill='x', padx=12, pady=12)
        ttk.Button(buttons, text='Add selected →', command=self.add_selected).pack(side='left')
        ttk.Button(buttons, text='Add all filtered', command=self.add_all_filtered).pack(side='left', padx=6)

        center = self._panel(content, 'Map queue', 'Order played from eu-mapqueue.txt (rotation enabled at launch)')
        center.grid(row=0, column=1, sticky='nsew', padx=(0, 10))
        qframe = ttk.Frame(center, style='Panel.TFrame')
        qframe.pack(fill='both', expand=True, padx=12)
        self.queue_list = tk.Listbox(qframe, bg=PANEL2, fg=INK, selectbackground='#1f665f',
                                     selectforeground='white', relief='flat', highlightthickness=0,
                                     font=('Consolas', 11), activestyle='none', exportselection=False)
        self.queue_list.pack(side='left', fill='both', expand=True)
        scroll = ttk.Scrollbar(qframe, command=self.queue_list.yview)
        self.queue_list.configure(yscrollcommand=scroll.set)
        scroll.pack(side='right', fill='y')
        self.queue_list.bind('<<ListboxSelect>>', self._select_queued_map)
        self.queue_list.bind('<Delete>', lambda _e: self.remove_selected())
        qb = ttk.Frame(center, style='Panel.TFrame')
        qb.pack(fill='x', padx=12, pady=(9, 4))
        ttk.Button(qb, text='↑ Up', command=lambda: self.move_queue(-1)).pack(side='left', fill='x', expand=True)
        ttk.Button(qb, text='↓ Down', command=lambda: self.move_queue(1)).pack(side='left', padx=5, fill='x', expand=True)
        qb2 = ttk.Frame(center, style='Panel.TFrame')
        qb2.pack(fill='x', padx=12, pady=(5, 12))
        ttk.Button(qb2, text='Remove', command=self.remove_selected).pack(side='left')
        ttk.Button(qb2, text='Shuffle', command=self.shuffle_queue).pack(side='left', padx=5)
        ttk.Button(qb2, text='Clear', command=self.clear_queue).pack(side='left')
        self.vars['queue_random'] = tk.IntVar()
        ttk.Checkbutton(center, text='Random order (otherwise cycle sequentially)',
              variable=self.vars['queue_random'], style='Panel.TCheckbutton').pack(anchor='w',padx=14,pady=(0,10))

        # Author metadata adds another useful field; make details scrollable so
        # Notes and Save remain accessible on ordinary laptop-sized windows.
        right_column=ttk.Frame(content,style='Panel.TFrame')
        right_column.grid(row=0,column=2,sticky='nsew')
        right_canvas=tk.Canvas(right_column,bg=PANEL,borderwidth=0,highlightthickness=0)
        right_ybar=ttk.Scrollbar(right_column,orient='vertical',command=right_canvas.yview)
        right_canvas.configure(yscrollcommand=right_ybar.set)
        right_ybar.pack(side='right',fill='y')
        right_canvas.pack(side='left',fill='both',expand=True)
        right=self._panel(right_canvas, 'Map details', 'Curate your own collection')
        right_window=right_canvas.create_window((0,0),window=right,anchor='nw')
        right.bind('<Configure>',lambda _e: right_canvas.configure(scrollregion=right_canvas.bbox('all')))
        right_canvas.bind('<Configure>',lambda e: right_canvas.itemconfigure(right_window,width=e.width))
        self.detail_title = tk.Label(right, text='Select a map', bg=PANEL, fg=TEAL, font=('Segoe UI Semibold', 17), anchor='w')
        self.detail_title.pack(fill='x', padx=14, pady=(4, 3))
        self.detail_meta = tk.Label(right, text='', bg=PANEL, fg=MUTED, justify='left', wraplength=245, anchor='nw')
        self.detail_meta.pack(fill='x', padx=14, pady=(0,5))
        reference_row = ttk.Frame(right,style='Panel.TFrame')
        reference_row.pack(fill='x',padx=14,pady=(0,8))
        ttk.Button(reference_row,text='Route paths…',command=self.show_route_locations).pack(side='left')
        self.author_lookup_button = ttk.Button(reference_row,text='Find author online',command=self._lookup_author_online)
        self.author_lookup_button.pack(side='left',padx=(7,0))
        row = ttk.Frame(right, style='Panel.TFrame')
        row.pack(fill='x', padx=14, pady=3)
        self.favorite_button = ttk.Button(row, text='☆  Favorite', command=self.toggle_favorite)
        self.favorite_button.pack(side='left', fill='x', expand=True)
        ttk.Button(row, text='Mark played', command=self.mark_selected_played).pack(side='left', padx=(5,0), fill='x', expand=True)
        tk.Label(right, text='MAP TYPE (auto-detected; editable)', bg=PANEL, fg=MUTED).pack(anchor='w', padx=14, pady=(9, 3))
        self.map_type_var = tk.StringVar(value='Auto')
        self.map_type_combo = ttk.Combobox(right, textvariable=self.map_type_var,
              values=['Auto', 'Deathmatch', 'CTF'], state='readonly')
        self.map_type_combo.pack(fill='x', padx=14)
        self.map_type_combo.bind('<<ComboboxSelected>>', lambda _e: self.save_detail())
        tk.Label(right, text='MAP AUTHOR (detected or manually credited)', bg=PANEL, fg=MUTED).pack(anchor='w',padx=14,pady=(8,3))
        self.author_var = tk.StringVar()
        self.author_entry = ttk.Entry(right,textvariable=self.author_var)
        self.author_entry.pack(fill='x',padx=14)
        self.author_source_label = tk.Label(right,text='No author metadata found',bg=PANEL,fg=MUTED,
             wraplength=255,justify='left',anchor='w',font=('Segoe UI',8))
        self.author_source_label.pack(fill='x',padx=14,pady=(2,3))
        tk.Label(right, text='ROUTE COVERAGE', bg=PANEL, fg=MUTED).pack(anchor='w', padx=14, pady=(8, 3))
        self.route_score = tk.Label(right, text='No route file for this map.', bg=PANEL, fg=INK,
                                     justify='left', wraplength=255, anchor='w')
        self.route_score.pack(fill='x', padx=14)
        ttk.Button(right, text='Back up route', command=self.backup_selected_route).pack(anchor='w', padx=14, pady=(6, 0))
        self.obsolete_frame = ttk.Frame(right, style='Panel.TFrame')
        self.obsolete_label = tk.Label(self.obsolete_frame, text='', bg=PANEL, fg=YELLOW,
                                        justify='left', wraplength=255, anchor='w')
        self.obsolete_label.pack(anchor='w')
        self.keep_version_var = tk.BooleanVar(value=False)
        ttk.Checkbutton(self.obsolete_frame, text='Keep this older version in the list',
                        variable=self.keep_version_var, style='Panel.TCheckbutton',
                        command=self.toggle_keep_version).pack(anchor='w', pady=(4, 0))
        self.rating_heading = tk.Label(right, text='LEVEL RATING', bg=PANEL, fg=MUTED)
        self.rating_heading.pack(anchor='w', padx=14, pady=(8, 3))
        self.rating_var = tk.StringVar(value='No rating yet')
        rating = ttk.Combobox(right, textvariable=self.rating_var,
                               values=[label for _number, label in LEVEL_RATINGS], state='readonly')
        rating.pack(fill='x', padx=14)
        rating.bind('<<ComboboxSelected>>', lambda _e: self.save_detail())
        tk.Label(right, text='NOTES', bg=PANEL, fg=MUTED).pack(anchor='w', padx=14, pady=(8, 3))
        self.notes = tk.Text(right, bg=PANEL2, fg=INK, insertbackground=INK, height=2, width=25, relief='flat',
                             highlightthickness=1, highlightbackground=BORDER, wrap='word', font=('Segoe UI', 10))
        self.notes.pack(fill='x', padx=14)
        ttk.Button(right, text='Save map notes', command=self.save_detail).pack(anchor='e', padx=14, pady=6)

    def _settings_layout(self):
        # Scroll the entire Match & Server tab; otherwise the new weapon-mode
        # controls would push frag/time limits below the bottom of the window.
        canvas = tk.Canvas(self.settings_tab, bg=BG, borderwidth=0, highlightthickness=0)
        ybar = ttk.Scrollbar(self.settings_tab, orient='vertical', command=canvas.yview)
        canvas.configure(yscrollcommand=ybar.set)
        ybar.pack(side='right', fill='y')
        canvas.pack(side='left', fill='both', expand=True)
        scroll = ttk.Frame(canvas)
        window = canvas.create_window((0, 0), window=scroll, anchor='nw')
        scroll.bind('<Configure>', lambda _e: canvas.configure(scrollregion=canvas.bbox('all')))
        canvas.bind('<Configure>', lambda e: canvas.itemconfigure(window, width=e.width))
        canvas.bind('<Enter>', lambda _e: canvas.bind_all('<MouseWheel>',
                      lambda ev: canvas.yview_scroll(-int(ev.delta / 120), 'units')))
        canvas.bind('<Leave>', lambda _e: canvas.unbind_all('<MouseWheel>'))
        for i in range(3): scroll.columnconfigure(i, weight=1)
        groups = []
        for i, (title, desc) in enumerate([
            ('Server', 'Local listen or public dedicated'),
            ('Game rules', 'Time, score, players and flags'),
            ('Bots', 'Standard Eraser-family console options')]):
            g = self._panel(scroll, title, desc)
            g.grid(row=0, column=i, sticky='nsew', padx=(0, 14) if i<2 else 0)
            groups.append(g)
        server, rules, bots = groups
        self._field(server, 'Play mode', 'mode', ['Local / LAN','Public dedicated'])
        self._field(server, 'Server name', 'hostname')
        self._field(server, 'UDP server port', 'port')
        self._check(server, 'In-game favorite hotkey (experimental)', 'favorite_hotkey')
        self._field(server, 'Favorite key', 'favorite_key', ['F8','F9','F10','F11','F12'])
        tk.Label(server, text='Public hosting may require UDP port forwarding,\na compatible engine, and firewall configuration.',
                 bg=PANEL, fg=MUTED, justify='left', wraplength=320).pack(anchor='w', padx=15, pady=15)
        self._field(rules, 'Game type', 'game_type',
                    ['Automatic / mod default','Free-for-all deathmatch','Capture the Flag'])
        self.weapon_mode_field = self._field(rules, 'Weapon rules', 'weapon_mode',
                    ['Normal arsenal','One-gun challenge'])
        self.weapon_mode_field.bind('<<ComboboxSelected>>', self._on_weapon_mode_changed)
        tk.Label(rules, text='One-gun temporarily overrides your normal starting kit and map pickups.',
                 bg=PANEL, fg=MUTED, justify='left', wraplength=320).pack(anchor='w', padx=15, pady=(0,8))
        tk.Label(rules, text='One-gun weapon', bg=PANEL, fg=MUTED, font=('Segoe UI',9)).pack(anchor='w', padx=15, pady=(4,3))
        self.onegun_display = tk.StringVar()
        self.vars['onegun_weapon'] = tk.StringVar()
        self.onegun_choice = ttk.Combobox(rules, state='readonly', textvariable=self.onegun_display,
                    values=[f'{c}: {name}' for c,name in START_WEAPONS if c != '0'])
        self.onegun_choice.pack(fill='x', padx=15, pady=(0,5))
        self.onegun_choice.bind('<<ComboboxSelected>>', self._on_onegun_weapon_changed)
        self.onegun_hint = tk.Label(rules, text='Experimental on classic 0.47b; not verified for the 0.48 adaptation.',
                   bg=PANEL, fg=YELLOW, justify='left', wraplength=320)
        self.onegun_hint.pack(anchor='w', padx=15, pady=(0,8))
        tk.Label(rules, text='Automatic preserves mod behavior. Explicit modes set ctf on/off. '
                 'CTF maps should contain both flag entities; mixed rotations may be unsuitable.',
                 bg=PANEL, fg=MUTED, justify='left', wraplength=320).pack(anchor='w', padx=15, pady=(0,12))
        self._field(rules, 'Maximum clients', 'maxclients')
        self._field(rules, 'Time limit (minutes, 0 = none)', 'timelimit')
        self._field(rules, 'Frag limit (0 = none)', 'fraglimit')
        self._field(rules, 'CTF score limit (ctffraglimit)', 'ctffraglimit')
        self._field(rules, 'DM flags (integer bit mask)', 'dmflags')
        self._check(rules, 'Legacy teamplay (automatic mode only)', 'teamplay')
        self._check(rules, 'Enable runes', 'use_runes')
        self.bot_density_entry = self._field(bots, 'Bot density', 'bot_density')
        tk.Label(bots, text='Multiplies each map\'s default bot count. 1 keeps that number. '
                 '1.5 means half again as many bots, and 0.5 means half as many.',
                 bg=PANEL, fg=MUTED, justify='left', wraplength=310).pack(anchor='w', padx=15, pady=(0, 4))
        self._check(bots, 'Specify number of bots', 'specify_bot_num')
        self.vars['specify_bot_num'].trace_add('write', lambda *_: self._sync_map_bots())
        self.bot_num_entry = self._field(bots, 'Number of bots', 'bot_num')
        tk.Label(bots, text='When checked, every map uses this number. '
                 'When unchecked, a map that has not been scored yet still uses it. '
                 'In a route-building map, 1 hops between spawn pads, 2 pauses the auto-hop, 3 shows the node network, and 0 starts the match early.',
                 bg=PANEL, fg=MUTED, justify='left', wraplength=310).pack(anchor='w', padx=15, pady=(0, 8))
        self._field(bots, 'Bot skill (0–3)', 'skill', ['0','1','2','3'])
        tk.Label(bots, text='Global difficulty modifies each bot’s personality. Auto-skill changes difficulty based on human kills/deaths.',
                 bg=PANEL, fg=MUTED, justify='left', wraplength=310).pack(anchor='w', padx=15, pady=(1,8))
        self._field(bots, 'Reserved human slots', 'bot_free_clients')
        self._check(bots, 'Automatic bot skill adjustment', 'bot_auto_skill')
        self._check(bots, 'Bot chat', 'bot_chat')
        self._check(bots, 'Dynamic route learning', 'bot_calc_nodes')
        self._check(bots, 'Allow client bot commands', 'bot_allow_client_commands')
        footer = ttk.Frame(scroll)
        footer.grid(row=1, column=0, columnspan=3, sticky='ew', pady=18)
        tk.Label(footer, text='Settings are saved locally. Launch creates eu_launcher.cfg in the mod directory. Original configs remain untouched.',
                 bg=BG, fg=MUTED).pack(side='left')
        ttk.Button(footer, text='Save settings', command=self.save_settings).pack(side='right')

    def _load_bot_state(self):
        self.match_bots = []
        for entry in self.lib.state.get('match_bots') or []:
            try:
                self.match_bots.append(Bot.from_record(entry))
            except (ValueError, TypeError, KeyError):
                pass
        self.match_model_bots = []
        for entry in self.lib.state.get('match_model_bots') or []:
            try:
                self.match_model_bots.append(Bot.from_record(entry))
            except (ValueError, TypeError, KeyError):
                pass
        self._match_models = {str(m) for m in (self.lib.state.get('match_models') or []) if str(m).strip()}
        self._match_skins = {str(s) for s in (self.lib.state.get('match_skins') or []) if str(s).strip()}
        saved = str(self.lib.state.get('match_scope') or SCOPE_BY_MODEL)
        choices = scope_choices(self.lib.state_path.parent, 'squad')
        if saved not in choices:
            saved = SCOPE_BY_MODEL
        self.match_scope_var.set(saved)
        try:
            self.match_include_ctf.set(int(self.lib.state.get('match_include_ctf') or 0))
        except (TypeError, ValueError):
            self.match_include_ctf.set(0)
        loaded = self._read_squad_preset(saved)
        if loaded is not None:
            self.match_bots = loaded
        self._refresh_match_panel()

    def _persist_match(self, *, refresh: bool = False):
        self.lib.state['match_bots'] = [b.to_record() for b in self.match_bots]
        self.lib.state['match_model_bots'] = [b.to_record() for b in self.match_model_bots]
        self.lib.state['match_models'] = sorted(self._match_models, key=str.casefold)
        self.lib.state['match_skins'] = sorted(self._match_skins, key=str.casefold)
        self.lib.state['match_include_ctf'] = int(self.match_include_ctf.get())
        self.lib.state['match_scope'] = self.match_scope_var.get()
        self.lib.save()
        if refresh:
            self._refresh_match_panel()

    def _bots_tab_visible(self) -> bool:
        try:
            return self._mode == 'eraser' and str(self.eraser_tabs.select()) == str(self.bot_tab)
        except (tk.TclError, AttributeError):
            return False

    def _on_eraser_tab_changed(self, _event=None):
        if not self._bots_tab_visible():
            return
        self._reload_shared_preset()
        if self._match_skins_dirty:
            self._refresh_match_panel()

    def _reveal_window(self) -> None:
        """Hand off from the boot splash to the real window."""
        self.deiconify()
        self.lift()
        self.update_idletasks()
        _splash_close()
        self._splash_up = False

    def _deferred_startup(self):
        """Show the window with spinners, then read campaign files and the map library."""
        self._sync_gear_summaries()
        self._reveal_window()
        self._offer_kmquake2()
        exe_ok = bool(self.vars['exe'].get().strip())
        self._startup_arming = True
        self._startup_steps = 0
        if hasattr(self, 'pocketbot_tab'):
            self.pocketbot_tab.mod_var.set('pocketbot')
            if exe_ok:
                self._startup_steps += 1
                self.pocketbot_tab.ensure_ready(on_done=self._startup_step_done)
            else:
                self.pocketbot_tab.release_loading()
        if exe_ok:
            self._startup_steps += 1
            self.scan(background=True, on_done=self._startup_step_done)
        else:
            self._hide_library_loading()
            if hasattr(self, 'match_panel'):
                self.match_panel.end_loading()
        self._startup_arming = False
        if self._startup_steps <= 0:
            self._finish_startup()

    def _startup_step_done(self) -> None:
        self._startup_steps -= 1
        if not self._startup_arming and self._startup_steps <= 0:
            self._finish_startup()

    def _show_library_loading(self) -> None:
        cover = getattr(self, '_library_cover', None)
        if cover is not None:
            cover.show('Loading maps…')

    def _hide_library_loading(self) -> None:
        cover = getattr(self, '_library_cover', None)
        if cover is not None:
            cover.hide()

    def _prefetch_queued_routes(self):
        if not getattr(self, '_startup_finished', False) or not hasattr(self, 'route_sync'):
            return
        self.route_sync.request(self.lib.state.get('queue') or [])

    def _finish_startup(self) -> None:
        if self._startup_finished:
            return
        self._startup_finished = True
        if hasattr(self, 'route_sync'):
            self.route_sync.request(self.lib.state.get('queue') or [])
        # Auto-open setup if the active mode is incomplete.
        self._ensure_mode_ready(self._mode)
        self._offer_update()

    def _check_for_updates(self):
        """Settings → General: always report whether GitHub has a newer release."""
        self.status('Checking GitHub for a newer PocketBot…')
        self._offer_update(manual=True)

    def _offer_update(self, manual: bool = False):
        """Ask about a newer GitHub release. Source launches stay on the files in this tree."""
        if getattr(self, '_update_busy', False):
            return
        if not manual and not getattr(sys, 'frozen', False):
            return
        self._update_busy = True
        if not manual and getattr(sys, 'frozen', False):
            problem = recent_update_problem(Path(sys.executable).resolve().parent)
            if problem:
                messagebox.showwarning('PocketBot update', problem, parent=self)
        skipped = str(self.lib.state.get('update_skipped') or '')

        def work():
            offer = None
            failed = False
            try:
                offer = fetch_latest()
            except (OSError, ValueError):
                failed = True
            self.after(0, lambda offer=offer, failed=failed: self._show_update(
                offer, skipped, manual=manual, failed=failed))

        threading.Thread(target=work, daemon=True, name='UpdateCheck').start()

    def _show_update(self, offer, skipped: str, *, manual: bool = False, failed: bool = False):
        self._update_busy = False
        if not self.winfo_exists():
            return
        if failed or offer is None:
            if manual:
                messagebox.showwarning(
                    'Check for updates',
                    'GitHub could not be reached. The current launcher stays as it is.',
                    parent=self,
                )
            return
        if not should_offer(APP_VERSION, offer.version, None if manual else skipped):
            if manual:
                messagebox.showinfo(
                    'Check for updates',
                    f'PocketBot {APP_VERSION} is the latest release.',
                    parent=self,
                )
            return
        if not getattr(sys, 'frozen', False):
            if manual:
                messagebox.showinfo(
                    'Check for updates',
                    f'PocketBot {offer.version} is on GitHub. This window is running from the source tree, so it will not replace itself.',
                    parent=self,
                )
            return
        UpdateDialog(self, offer)

    def _offer_kmquake2(self):
        """Ask for a download when the game folder has no KMQuake2 engine."""
        raw = self.vars['exe'].get().strip()
        current = Path(raw) if raw else None
        if current is not None and current.is_file() and current.name.casefold() in ('kmquake2.exe', 'kmquake2_x64.exe'):
            return
        folder = current.parent if current is not None and current.parent.is_dir() else None
        found = find_kmquake2(folder) if folder is not None else None
        if found is not None:
            self.vars['exe'].set(str(found))
            self.vars['mod'].set('pocketbot')
            if hasattr(self, 'pocketbot_tab'):
                self.pocketbot_tab.mod_var.set('pocketbot')
            self.save_settings()
            self.status(f'KMQuake2 is installed. Using {found.name}.')
            self._sync_gear_summaries()
            return
        dialog = KMQuake2Dialog(self, folder)
        self.wait_window(dialog.window)

    def _refresh_installed_bots(self, root, mod):
        try:
            self.installed_skins = list_installed_skins(root, mod)
        except OSError:
            self.installed_skins = []
        self._skins_scanned = True
        self._match_skins_dirty = True
        if self._bots_tab_visible():
            self._refresh_match_panel()

    def _match_model_names(self) -> list[str]:
        return sorted({s.split('/')[0] for s in self.installed_skins if '/' in s}, key=str.casefold)

    def _skins_for_models(self, models: set[str]) -> list[str]:
        wanted = {m.casefold() for m in models}
        skins = [s for s in self.installed_skins if s.split('/')[0].casefold() in wanted]
        if not self.match_include_ctf.get():
            skins = [s for s in skins if 'ctf' not in s.partition('/')[2].casefold()]
        return skins

    def _refresh_match_panel(self):
        if not hasattr(self, 'match_panel'):
            return
        self._match_refreshing = True
        try:
            panel = self.match_panel
            panel.set_scope_choices(scope_choices(self.lib.state_path.parent, 'squad'))
            panel.update_mode_visibility()
            if self.match_scope_var.get().strip() == SCOPE_BY_MODEL and self.installed_skins:
                panel.model_picker.set_items(self._match_model_names(), keep_selection=False)
                panel.model_picker.set_selected(self._match_models)
                skins = self._skins_for_models(self._match_models)
                allowed = {s.casefold() for s in skins}
                self._match_skins = {s for s in self._match_skins if s.casefold() in allowed}
                panel.skin_picker.set_items(skins, keep_selection=False)
                panel.skin_picker.set_selected(self._match_skins)
            elif self.match_scope_var.get().strip() != SCOPE_BY_MODEL:
                panel.set_roster(self.match_bots, installed_skins=self.installed_skins)
            self._update_match_summary()
        finally:
            self._match_refreshing = False
        self._match_skins_dirty = False
        if self._skins_scanned and hasattr(self, 'match_panel'):
            self.match_panel.end_loading()

    def _update_match_summary(self):
        if not hasattr(self, 'match_panel'):
            return
        if self.match_scope_var.get().strip() == SCOPE_BY_MODEL:
            n = len(self._match_skins)
            text = (f'{n} skin{"s" if n != 1 else ""} checked. '
                    'Checked skins are the bots who can play. '
                    'Save as a preset to keep this pool.')
        else:
            total = len(self.match_bots)
            active = sum(b.enabled for b in self.match_bots)
            text = (f'{active} checked of {total} in this preset. '
                    'Checked bots play, and those checks are saved in the shared preset file.')
        text += (' If Number of bots is higher than that count, '
                 'those bots repeat with unique names to fill the slots.')
        self.match_panel.set_summary(text)

    def _read_squad_preset(self, label: str) -> list[Bot] | None:
        """Load a squad *_bots.cfg. None means this label is not a preset file."""
        if is_builtin_scope(label):
            return None
        stem = stem_for_scope_label(self.lib.state_path.parent, label, 'squad')
        if not stem:
            return None
        try:
            return load_preset(self.lib.state_path.parent, stem, 'squad')
        except (OSError, ValueError, FileNotFoundError):
            return None

    def _write_squad_preset(self):
        """Write checkbox state back to the shared squad preset file."""
        label = self.match_scope_var.get().strip()
        stem = stem_for_scope_label(self.lib.state_path.parent, label, 'squad')
        if not stem:
            return
        try:
            save_preset(self.lib.state_path.parent, stem, self.match_bots, 'squad')
        except (OSError, ValueError):
            pass

    def _reload_shared_preset(self):
        if not hasattr(self, 'match_scope_var'):
            return
        loaded = self._read_squad_preset(self.match_scope_var.get().strip())
        if loaded is not None:
            self.match_bots = loaded
        self._refresh_match_panel()

    def _on_match_scope(self):
        if self._match_refreshing:
            return
        label = self.match_scope_var.get().strip()
        loaded = self._read_squad_preset(label)
        if loaded is None:
            self._persist_match(refresh=True)
            return
        self.match_bots = loaded
        self._persist_match(refresh=True)

    def _on_match_models(self, models: set[str]):
        if self._match_refreshing:
            return
        prev = {m.casefold() for m in self._match_models}
        now = {m.casefold() for m in models}
        added = now - prev
        removed = prev - now
        skins = self._skins_for_models(models)
        kept = {s for s in self._match_skins if s.split('/')[0].casefold() not in removed}
        if added:
            kept |= {s for s in skins if s.split('/')[0].casefold() in added}
        self._match_models = set(models)
        self._match_skins = kept
        self._match_refreshing = True
        try:
            self.match_panel.skin_picker.set_items(skins, keep_selection=False)
            self.match_panel.skin_picker.set_selected(kept)
        finally:
            self._match_refreshing = False
        self._persist_match()
        self._update_match_summary()

    def _on_match_skins(self, skins: set[str]):
        if self._match_refreshing:
            return
        self._match_skins = set(skins)
        self._persist_match()
        self._update_match_summary()

    def _on_match_ctf(self):
        if self._match_refreshing:
            return
        skins = self._skins_for_models(self._match_models)
        allowed = {s.casefold(): s for s in skins}
        self._match_skins = {allowed[s.casefold()] for s in self._match_skins if s.casefold() in allowed}
        self._match_refreshing = True
        try:
            self.match_panel.skin_picker.set_items(skins, keep_selection=False)
            self.match_panel.skin_picker.set_selected(self._match_skins)
        finally:
            self._match_refreshing = False
        self._persist_match()
        self._update_match_summary()

    def _on_match_roster_changed(self):
        self._persist_match(refresh=True)
        self._write_squad_preset()

    def _on_match_toggle(self, idx: int):
        if 0 <= idx < len(self.match_bots):
            self.match_bots[idx].enabled = not self.match_bots[idx].enabled
            self._persist_match()
            self._write_squad_preset()
            self._update_match_summary()

    def _match_set_enabled(self, enabled: bool):
        for bot in self.match_bots:
            bot.enabled = bool(enabled)
        self._persist_match(refresh=True)
        self._write_squad_preset()

    def _on_match_select_bot(self):
        idxs = self.match_panel.bot_list.selected_indices()
        if not idxs or idxs[0] >= len(self.match_bots):
            return
        bot = self.match_bots[idxs[0]]
        self.match_panel.set_icon(None, text=bot.skin.replace('/', '\n'))

    def _match_scan_skins(self, on_done=None):
        exe = Path(self.vars['exe'].get().strip())
        mod = self.vars['mod'].get().strip() or 'pocketbot'
        if not exe.is_file():
            messagebox.showinfo('Scan skins', 'Set the game executable under Settings → General first.')
            if on_done:
                on_done()
            return
        self.match_panel.begin_loading('Loading skins…')
        root = exe.parent

        def work():
            error = None
            skins: list[str] = []
            try:
                skins = list_installed_skins(root, mod)
            except OSError as exc:
                error = str(exc)
            self.after(0, lambda s=skins, e=error: self._apply_match_skins(s, e, on_done))

        threading.Thread(target=work, name='pocketbot-match-skins', daemon=True).start()

    def _apply_match_skins(self, skins: list[str], error: str | None, on_done=None):
        self.installed_skins = skins
        self._skins_scanned = True
        self._match_skins_dirty = True
        self._refresh_match_panel()
        if hasattr(self, 'match_panel'):
            self.match_panel._installed_skins = list(self.installed_skins)
        if on_done:
            on_done()
        if error:
            messagebox.showerror('Scan skins', error)
            return
        self.status(f'{len(self.installed_skins)} skins found.')

    def _bots_for_skins(self, skins: list[str]) -> list[Bot]:
        by_skin = {b.skin.casefold(): b for b in self.match_model_bots}
        used = {b.name.casefold() for b in self.match_model_bots}
        out: list[Bot] = []
        changed = False
        for skin in skins:
            bot = by_skin.get(skin.casefold())
            if bot is None:
                bot = safe_random_bot(skin, used)
                bot.enabled = True
                used.add(bot.name.casefold())
                self.match_model_bots.append(bot)
                by_skin[skin.casefold()] = bot
                changed = True
            else:
                bot.enabled = True
            out.append(bot)
        if changed:
            self._persist_match()
        return out

    def _match_spawn_pool(self) -> list[Bot]:
        """Checked bots win. A preset's unchecked rows stay out of the match."""
        if self.match_scope_var.get().strip() == SCOPE_BY_MODEL:
            skins = sorted(self._match_skins, key=str.casefold)
            return self._bots_for_skins(skins)
        return list(self.match_bots)

    def _match_preset_bots(self) -> list[Bot]:
        if self.match_scope_var.get().strip() == SCOPE_BY_MODEL:
            return self._bots_for_skins(sorted(self._match_skins, key=str.casefold))
        return list(self.match_bots)

    def _ask_preset_stem(self, title: str, initial: str = '') -> str | None:
        name = simpledialog.askstring(title, 'Preset name', initialvalue=initial, parent=self)
        if name is None:
            return None
        try:
            return stem_from_display(name)
        except ValueError as err:
            messagebox.showerror('Preset name', str(err))
            return None

    def _on_match_save(self):
        label = self.match_scope_var.get().strip()
        if is_builtin_scope(label):
            self._on_match_save_as()
            return
        stem = stem_for_scope_label(self.lib.state_path.parent, label, 'squad')
        if not stem:
            self._on_match_save_as()
            return
        bots = self._match_preset_bots()
        if not bots:
            messagebox.showinfo('Nothing to save', 'Check at least one bot or skin first.')
            return
        try:
            save_preset(self.lib.state_path.parent, stem, bots, 'squad')
        except (OSError, ValueError) as err:
            messagebox.showerror('Save preset', str(err))
            return
        self.status(f'Saved {display_name_for_stem(stem)}.')

    def _on_match_save_as(self):
        bots = self._match_preset_bots()
        if not bots:
            messagebox.showinfo('Nothing to save', 'Check models and skins, or open a preset, before saving.')
            return
        stem = self._ask_preset_stem('Save preset as')
        if not stem:
            return
        try:
            save_preset(self.lib.state_path.parent, stem, bots, 'squad')
        except (OSError, ValueError) as err:
            messagebox.showerror('Save preset', str(err))
            return
        self.match_bots = bots
        self.match_scope_var.set(display_name_for_stem(stem))
        self._persist_match(refresh=True)
        self.status(f'Saved {display_name_for_stem(stem)}.')

    def _on_match_rename(self):
        label = self.match_scope_var.get().strip()
        stem = stem_for_scope_label(self.lib.state_path.parent, label, 'squad')
        if not stem:
            messagebox.showinfo('Rename preset', 'Choose a saved preset first.')
            return
        new_stem = self._ask_preset_stem('Rename preset', display_name_for_stem(stem))
        if not new_stem or new_stem.casefold() == stem.casefold():
            return
        try:
            rename_preset(self.lib.state_path.parent, stem, new_stem, 'squad')
        except (OSError, ValueError) as err:
            messagebox.showerror('Rename preset', str(err))
            return
        self.match_scope_var.set(display_name_for_stem(new_stem))
        self._persist_match(refresh=True)

    def _on_match_delete(self):
        label = self.match_scope_var.get().strip()
        stem = stem_for_scope_label(self.lib.state_path.parent, label, 'squad')
        if not stem:
            messagebox.showinfo('Delete preset', 'Choose a saved preset first.')
            return
        if not messagebox.askyesno('Delete preset', f'Delete {display_name_for_stem(stem)}?'):
            return
        try:
            delete_preset(self.lib.state_path.parent, stem, 'squad')
        except OSError as err:
            messagebox.showerror('Delete preset', str(err))
            return
        self.match_bots = []
        self.match_scope_var.set(SCOPE_BY_MODEL)
        self._persist_match(refresh=True)

    def _bots_layout(self):
        outer = ttk.Frame(self.bot_tab)
        outer.pack(fill='both', expand=True, padx=8, pady=8)
        head = ttk.Frame(outer)
        head.pack(fill='x', padx=8, pady=(5, 8))
        tk.Label(head, text='BOTS', bg=BG, fg=TEAL, font=('Segoe UI Semibold', 18)).pack(side='left')
        self.match_scope_var = tk.StringVar(value=SCOPE_BY_MODEL)
        self.match_include_ctf = tk.IntVar(value=0)
        self.match_panel = BotSelectionPanel(
            outer,
            scope_var=self.match_scope_var,
            include_ctf_var=self.match_include_ctf,
            selected_models=set(),
            selected_skins=set(),
            on_scope_changed=self._on_match_scope,
            on_models_changed=self._on_match_models,
            on_skins_changed=self._on_match_skins,
            on_include_ctf_changed=self._on_match_ctf,
            on_scan_skins=self._match_scan_skins,
            on_preset_save=self._on_match_save,
            on_preset_save_as=self._on_match_save_as,
            on_preset_rename=self._on_match_rename,
            on_preset_delete=self._on_match_delete,
            on_toggle_bot=self._on_match_toggle,
            on_select_bot=self._on_match_select_bot,
            on_select_all_bots=lambda: self._match_set_enabled(True),
            on_unselect_all_bots=lambda: self._match_set_enabled(False),
            on_roster_changed=self._on_match_roster_changed,
            hint=('Same *_bots.cfg files as PocketBot squad companions. '
                  'Checked bots are who play, and the checks are stored in that file. '
                  'Select all on the models and skins, then Save as, to keep that pool. '
                  'Number of bots is under Match & Server.'),
        )
        self.match_panel.begin_loading('Loading skins…')
        self.match_panel.pack(fill='both', expand=True, padx=8, pady=(0, 8))

    def _game_settings_layout(self):
        """Client options kept separate from match-wide and bot settings."""
        outer = ttk.Frame(self.game_tab)
        outer.pack(fill='both', expand=True, padx=22, pady=16)
        tk.Label(outer, text='GAME / PLAYER SETTINGS', bg=BG, fg=TEAL,
                 font=('Segoe UI Semibold', 18)).pack(anchor='w', pady=(0, 5))
        tk.Label(outer, text='Your personal Quake II preferences. Leave optional fields blank to keep the game\'s existing values.',
                 bg=BG, fg=MUTED).pack(anchor='w', pady=(0, 16))
        row = ttk.Frame(outer)
        row.pack(fill='both', expand=False)
        row.columnconfigure(0, weight=1)
        row.columnconfigure(1, weight=1)
        row.columnconfigure(2, weight=1)
        view = self._panel(row, 'View & display', 'Choose field of view and the rendered frame cap')
        mouse = self._panel(row, 'Mouse & movement', 'Mouse look is automatically enabled')
        player = self._panel(row, 'Player preferences', 'Optional overrides for this launch')
        for col, panel in enumerate([view,mouse,player]):
            panel.grid(row=0,column=col,sticky='nsew',padx=(0,14) if col < 2 else 0)
        self._field(view, 'Field of view (60–140)', 'game_fov')
        self._field(view, 'FPS cap (30–1000; blank = unchanged)', 'game_fps')
        self._field(view, 'FPS command / engine', 'game_fps_target',
                    ['Auto (by profile)', 'Original Quake II (cl_maxfps)',
                     'KMQuake2 (r_maxfps)', 'Yamagi Quake II (vid_maxfps)'])
        tk.Label(view, text='Auto uses cl_maxfps for classic, r_maxfps for 0.48.\n'
                 'Choose Yamagi if you use yquake2.exe, regardless of mod version.\n'
                 'Classic physics can behave differently above ~95 FPS.',
                 bg=PANEL, fg=YELLOW, justify='left', wraplength=345).pack(
                     anchor='w', padx=15, pady=(12,20))
        self._field(mouse, 'Mouse sensitivity (blank = unchanged)', 'game_sensitivity')
        self._field(mouse, 'Always run', 'game_always_run', ['Keep game setting','On','Off'])
        tk.Label(mouse, text='Enabled automatically at launch: freelook 1, lookspring 0, +mlook.\n'
                 'WASD moves: W forward, A left, S back, D right.\n'
                 'These are written on each launch.',
                 bg=PANEL, fg=TEAL, justify='left', wraplength=345).pack(
                     anchor='w', padx=15, pady=(12,20))
        self._field(player, 'Player name (blank = unchanged)', 'game_player_name')
        self._field(player, 'Crosshair', 'game_crosshair', ['Keep game setting','Off','1','2','3'])
        self._field(player, 'Weapon hand', 'game_weapon_hand', ['Keep game setting','Right','Left','Centered'])
        self._field(player, 'First-person weapon model', 'game_show_weapon',
                    ['Keep game setting','Show','Hide'])
        actions = ttk.Frame(outer)
        actions.pack(fill='x', pady=20)
        ttk.Button(actions, text='Preview client config', command=self._preview_game_cfg).pack(side='left')
        ttk.Button(actions, text='Save game settings', command=self.save_settings).pack(side='right')
        tk.Label(outer, text='Client settings are written to the launcher-owned eu_launcher.cfg and run before the first map. '
                 'WASD and field of view are set on each launch. Other key bindings stay as they are.',
                 bg=BG, fg=MUTED, justify='left', wraplength=1000).pack(anchor='w')

    def _preview_game_cfg(self):
        from core import client_config_lines
        try:
            lines = client_config_lines(self.get_settings())
        except ValueError as exc:
            messagebox.showerror('Invalid game settings', str(exc))
            return
        popup = tk.Toplevel(self)
        popup.title('Game client configuration preview')
        popup.geometry('660x380')
        popup.configure(bg=BG)
        editor = tk.Text(popup, bg=PANEL, fg=INK, font=('Consolas', 11),
                         wrap='none', relief='flat', padx=16, pady=14)
        editor.pack(fill='both', expand=True, padx=14, pady=14)
        editor.insert('1.0', '\n'.join(lines) + '\n')
        editor.configure(state='disabled')

    def _field(self, panel, label, key, options=None):
        var = tk.StringVar()
        self.vars[key] = var
        tk.Label(panel, text=label.upper(), bg=PANEL, fg=MUTED, font=('Segoe UI', 9)).pack(anchor='w', padx=15, pady=(10, 3))
        if options:
            w = ttk.Combobox(panel, textvariable=var, values=options, state='readonly')
        else:
            w = ttk.Entry(panel, textvariable=var)
        w.pack(fill='x', padx=15, pady=(0, 3))
        return w

    def _check(self, panel, label, key):
        var = tk.IntVar()
        self.vars[key] = var
        ttk.Checkbutton(panel, text=label, variable=var, style='Panel.TCheckbutton').pack(anchor='w', padx=15, pady=8)

    def _balance_layout(self):
        """Game balance editor: only source-confirmed settings are written as cvars."""
        shell = ttk.Frame(self.balance_tab)
        shell.pack(fill='both', expand=True, padx=18, pady=8)

        top = self._panel(shell, 'GAMEPLAY / BALANCE LAB',
                          'Configure loadouts, weapon strength, map pickups, and spawn safety.')
        top.pack(fill='x', pady=(0, 10))
        controls = ttk.Frame(top, style='Panel.TFrame')
        controls.pack(fill='x', padx=14, pady=(2, 12))
        self._check(controls, 'Enable custom gameplay settings (off = let the mod use its own settings)', 'balance_enabled')
        tk.Label(controls, text='Off skips the weapon, loadout, damage, health and respawn settings below. '
                 'It does not undo values the game may have already loaded. Restart Quake II to compare.',
                 bg=PANEL, fg=MUTED, font=('Segoe UI',9), justify='left',
                 wraplength=1180).pack(anchor='w', padx=15, pady=(0, 5))
        actions = ttk.Frame(controls, style='Panel.TFrame')
        actions.pack(fill='x', padx=15, pady=(3, 0))
        ttk.Button(actions, text='★  My balanced starters', style='Accent.TButton',
                   command=self._apply_balanced_starters).pack(side='left', padx=(0, 8))
        ttk.Button(actions, text='Repair weapon roster', command=self._restore_safe_weapons).pack(side='left', padx=(0, 8))
        ttk.Button(actions, text='Reset balance to 0.48 reference', command=self._restore_balance_defaults).pack(side='left', padx=(0, 8))
        ttk.Button(actions, text='Preview generated config', command=self._preview_balance_cfg).pack(side='left')
        self.balance_notice = tk.Label(controls,
            text='Presets: My balanced starters = your shotgun + machinegun balance; Repair roster = restore both guns and all map pickups only; '
                 'Reset balance to 0.48 reference = restores known loadout/damage references, but keeps your timers. '
                 'Shotgun rate and HP decay are experimental.',
            bg=PANEL, fg=YELLOW, font=('Segoe UI', 9), anchor='w', justify='left', wraplength=1190)
        self.balance_notice.pack(fill='x', padx=15, pady=(12, 0))

        footer = ttk.Frame(shell)
        footer.pack(side='bottom', fill='x', pady=(8, 4))
        ttk.Label(footer, text='Only enabled, source-supported settings are exported. '
                  'Backups are made before replacing a changed launcher config.', style='Muted.TLabel').pack(side='left')
        ttk.Label(footer, text='Saved on launch and exit', style='Muted.TLabel').pack(side='right')

        self.balance_tabs = ttk.Notebook(shell)
        self.balance_tabs.pack(fill='both', expand=True)
        weapon_tab = ttk.Frame(self.balance_tabs)
        self.balance_tabs.add(weapon_tab, text=' WEAPON ROSTER ')
        self._weapon_roster(weapon_tab)
        categories = [
            ('Starting equipment', ' START AMMO '),
            ('Health & spawn safety', ' HEALTH & SAFETY '),
        ]
        for group_name, title in categories:
            frame = ttk.Frame(self.balance_tabs)
            self.balance_tabs.add(frame, text=title)
            content_host = self._balance_scrollhost(frame)
            panel = self._panel(content_host, group_name, 'Source-verified gameplay settings from Eraser Ultra')
            panel.pack(fill='x', expand=False, padx=5, pady=9)
            region = ttk.Frame(panel, style='Panel.TFrame')
            region.pack(fill='both', expand=True, padx=16, pady=(4, 20))
            region.columnconfigure(0, weight=1)
            region.columnconfigure(1, weight=1)
            region.rowconfigure(0, weight=1)
            inner = []
            for ci in range(2):
                column = ttk.Frame(region, style='Panel.TFrame')
                column.grid(row=0, column=ci, sticky='new', padx=(0, 25) if ci == 0 else (15, 0))
                inner.append(column)
            specs = [s for s in SPECS if s.group == group_name and not (group_name == 'Starting equipment' and s.name.startswith('sk_start_') and s.name not in ('sk_start_bullets','sk_start_shells','sk_start_health','sk_start_armor'))
                     and not (group_name == 'Weapon damage' and s.name not in ('sk_shotgun_count','sk_bot_shotgun_count'))]
            column_break = (len(specs) + 1) // 2
            for index, spec in enumerate(specs):
                self._balance_setting_row(inner[index // column_break], spec)

        timers = ttk.Frame(self.balance_tabs)
        self.balance_tabs.add(timers, text=' RESPAWN TIMERS ')
        timers_host = self._balance_scrollhost(timers)
        timer_panel = self._panel(timers_host, 'WEAPON & ITEM RESPAWN',
            'Customize respawn timing without changing individual Quake II item rules unless you want to.')
        timer_panel.pack(fill='x', padx=5, pady=9)
        timing_grid = ttk.Frame(timer_panel, style='Panel.TFrame')
        timing_grid.pack(fill='x', padx=15, pady=(8, 8))
        weapon_box = ttk.Frame(timing_grid, style='Panel.TFrame')
        weapon_box.pack(side='left', fill='both', expand=True, padx=(6,20), anchor='n')
        tk.Label(weapon_box, text='WEAPON PICKUPS', bg=PANEL, fg=TEAL,
                 font=('Segoe UI Semibold',10)).pack(anchor='w')
        self.vars['respawn_weapon_seconds'] = tk.StringVar()
        weapon_entry = ttk.Entry(weapon_box, textvariable=self.vars['respawn_weapon_seconds'], width=12)
        weapon_entry.pack(anchor='w', pady=(8,6))
        weapon_entry.bind('<KeyRelease>', lambda _e:self._enable_balance())
        tk.Label(weapon_box,text='seconds  ·  Quake II default: 30 seconds',
                 bg=PANEL,fg=MUTED,font=('Segoe UI',9)).pack(anchor='w',pady=(0,8))
        item_box = ttk.Frame(timing_grid, style='Panel.TFrame')
        item_box.pack(side='left', fill='both', expand=True, padx=(6,20), anchor='n')
        tk.Label(item_box, text='OTHER ITEM PICKUPS', bg=PANEL, fg=TEAL,
                 font=('Segoe UI Semibold',10)).pack(anchor='w')
        self.vars['respawn_item_seconds'] = tk.StringVar()
        self.item_respawn_entry = ttk.Entry(item_box,
              textvariable=self.vars['respawn_item_seconds'],width=12)
        self.item_respawn_entry.pack(anchor='w',pady=(8,6))
        self.item_respawn_entry.bind('<KeyRelease>', lambda _e:self._enable_balance())
        self.vars['respawn_item_use_defaults'] = tk.IntVar(value=1)
        ttk.Checkbutton(item_box,text='Use Quake II defaults (different timings per item)',
             variable=self.vars['respawn_item_use_defaults'],style='Panel.TCheckbutton',
             command=self._toggle_item_respawn_defaults).pack(anchor='w',pady=(4,8))
        self.item_respawn_explain = tk.Label(item_box,
             text='When selected, no global item timer is sent to the game.',
             bg=PANEL,fg=MUTED,font=('Segoe UI',9),justify='left',wraplength=480)
        self.item_respawn_explain.pack(anchor='w',pady=(0,8))
        for category in ('weapon','item'):
            # Retain legacy keys for backward-compatible data and core export.
            self.vars[f'respawn_{category}_enabled'] = tk.IntVar(value=1)
            self.vars[f'respawn_{category}_cvar'] = tk.StringVar(value=f'{category}_respawn')
        self.vars['respawn_imported_from'] = tk.StringVar()
        tk.Label(timer_panel,text='Weapon respawn uses one timer for weapon pickups. '
                 'Quake II has different respawn delays for health, armor, ammo and powerups. '
                 'Uncheck the item-defaults box to replace those with one custom item timer. '
                 'Custom gameplay settings must be enabled above for either value to apply.',
                 bg=PANEL,fg=MUTED,font=('Segoe UI',9),justify='left',wraplength=1040
        ).pack(anchor='w',padx=20,pady=(2,15))

        future = ttk.Frame(self.balance_tabs)
        self.balance_tabs.add(future, text=' EXPERIMENTAL GOALS ')
        future_host = self._balance_scrollhost(future)
        wishlist_panel = self._panel(future_host, 'TARGET GAMEPLAY — NOT ACTIVE YET',
            'These preferences are not emitted until verified as supported game options.')
        wishlist_panel.pack(fill='x', expand=False, padx=5, pady=9)
        wishes = [
            ('wish_shotgun_fire_rate_percent', 'Shotgun firing rate (% of stock)',
             'Weapon_Shotgun uses fixed gun animation frames. A faster cycle needs a code patch.'),
            ('wish_health_decay_floor', 'Overheal decay floor (HP)',
             'The game has a MegaHealth decay routine, but not a universal decay for extra spawning health.'),
            ('wish_health_decay_hp_per_second', 'Overheal decay (HP / second)',
             'Future custom-DLL goal: 150 → 100, without draining damage-earned health beneath 100.'),
        ]
        self.wish_vars = {}
        for key, label, explanation in wishes:
            row = ttk.Frame(wishlist_panel, style='Panel.TFrame')
            row.pack(fill='x', padx=20, pady=(10, 7))
            left = ttk.Frame(row, style='Panel.TFrame')
            left.pack(side='left', fill='x', expand=True)
            tk.Label(left, text=label, bg=PANEL, fg=INK, font=('Segoe UI Semibold', 11), anchor='w').pack(fill='x')
            tk.Label(left, text=explanation, bg=PANEL, fg=MUTED, font=('Segoe UI', 9),
                     anchor='w', justify='left', wraplength=950).pack(fill='x', pady=(4, 0))
            var = tk.StringVar()
            self.vars[key] = var
            self.wish_vars[key] = var
            ttk.Entry(row, textvariable=var, width=12).pack(side='right', padx=(12, 0))
        tk.Label(wishlist_panel, text='These preferences DO NOT affect an unmodified game. '
                 'They are never emitted as pretend cvars. A compatible rebuilt game DLL is required.',
                 bg=PANEL, fg=YELLOW, font=('Segoe UI Semibold', 10), wraplength=1080,
                 anchor='w', justify='left').pack(fill='x', padx=20, pady=(18, 18))
        # The full balance preset contains additional keys (e.g. no_quad and
        # no_pent) without a visible control in this tab. Keep them registered
        # so Apply/Restore, saved preferences, and config generation agree.
        for spec in SPECS:
            key = BALANCE_KEY_PREFIX + spec.name
            if key not in self.vars:
                self.vars[key] = tk.StringVar()

    def _weapon_roster(self, parent):
        """Compact, striped weapon matrix with relative player/bot damage steppers."""
        from balance import BY_NAME, WEAPON_ID_TO_KEY, CLASSIC_EXTRA_DAMAGE
        host = self._balance_scrollhost(parent)
        panel = self._panel(host, 'WEAPON ROSTER',
            'Tune weapon availability and loadouts. Buff / nerf amounts compare against Ultra 0.48; Q2 DM values are separate historical references.')
        panel.pack(fill='x', padx=5, pady=9)
        self.onegun_banner = tk.Label(panel,
            text='ONE-GUN MODE ACTIVE — Normal weapon choices are temporarily inactive. '
                 'Change the weapon under Match & Server Options → Game rules. Your selections are saved.',
            bg='#5b411e', fg='#ffe4a1', font=('Segoe UI Semibold', 10),
            justify='left', wraplength=1100, padx=14, pady=12)
        grid = ttk.Frame(panel, style='Panel.TFrame')
        self.weapon_roster_grid = grid
        grid.pack(fill='x', padx=12, pady=(8, 8))
        headings = ['WEAPON', 'MAP PICKUP', 'START WITH', 'HELD', 'PLAYER DAMAGE', 'BOT DAMAGE']
        # Avoid the original expanding name column, which separated names from their controls.
        for col, width in enumerate((178, 88, 92, 56, 287, 287)):
            grid.columnconfigure(col, minsize=width, weight=0)
        grid.columnconfigure(6, weight=1)
        for column, heading in enumerate(headings):
            tk.Label(grid, text=heading, bg=PANEL, fg=TEAL, font=('Segoe UI Semibold', 9),
                     anchor='w').grid(
                row=0, column=column, sticky='ew', padx=8, pady=(10,12))
        names = [
           ('blaster','Blaster (pistol)'),('shotgun','Shotgun'),('sshotgun','Super Shotgun'),
           ('machinegun','Machinegun'),('chaingun','Chaingun'),('grenadelauncher','Grenade Launcher'),
           ('rocketlauncher','Rocket Launcher'),('hyperblaster','Hyperblaster'),
           ('railgun','Railgun'),('bfg','BFG')]
        damage_cvars = {
            'blaster': ('sk_blaster_damage','bot_blaster_damage'),
            'shotgun': ('sk_shotgun_damage','sk_bot_shotgun_damage'),
            'sshotgun': ('sk_sshotgun_damage','sk_bot_sshotgun_damage'),
            'machinegun': ('sk_machinegun_damage','sk_bot_machinegun_damage'),
            'chaingun': ('sk_chaingun_damage','bot_chaingun_damage'),
            'grenadelauncher': (None,None),  # grenade_damage is not necessarily launcher-only
            'rocketlauncher': ('rocket_damage','bot_rocket_damage'),
            'hyperblaster': ('hyperblaster_damage','bot_hyperblaster_damage'),
            'railgun': ('sk_railgun_damage','bot_railgun_damage'),
            'bfg': ('bfg_damage','bot_bfg_damage'),
        }
        self.vars['start_weapon'] = tk.StringVar()
        self.weapon_availability = {}
        self.weapon_roster_controls = []
        self.weapon_roster_radios = []
        self.classic_damage_entries = []
        self.damage_steppers = {}
        self.extra_damage_widgets = []
        self.bot_same_rows = {}
        self.bot_same_controls = []
        for i, (key, label) in enumerate(names):
            row_num = 1 + 2*i
            zebra = PANEL if i % 2 == 0 else PANEL2
            style_suffix = 'Even' if i % 2 == 0 else 'Odd'
            # Background spans *the whole row*, including the unused right-hand space.
            tk.Frame(grid, bg=zebra).grid(row=row_num, column=0, columnspan=7, sticky='nsew')
            tk.Label(grid, text=label, bg=zebra, fg=INK, font=('Segoe UI',10),
                     anchor='w').grid(row=row_num, column=0, sticky='ew', padx=10, pady=8)
            start_key='balance_sk_start_'+key
            sv=tk.StringVar()
            self.vars[start_key]=sv
            checkbox=ttk.Checkbutton(grid, variable=sv, onvalue='1', offvalue='0',
               style=f'Roster{style_suffix}.TCheckbutton', command=self._start_weapons_changed)
            checkbox.grid(row=row_num,column=2,pady=5,padx=8,sticky='w')
            self.weapon_roster_controls.append(checkbox)
            ban_key='balance_sk_no_'+key
            if 'sk_no_'+key in BY_NAME:
                bv=tk.StringVar()
                self.vars[ban_key]=bv
                available=tk.IntVar()
                self.weapon_availability[key]=available
                def sync_from_cvar(*_ignored, b=bv, a=available):
                    a.set(0 if b.get() == '1' else 1)
                def sync_to_cvar(b=bv, a=available):
                    b.set('0' if a.get() else '1')
                    self._enable_balance()
                bv.trace_add('write',sync_from_cvar)
                checkbox=ttk.Checkbutton(grid,variable=available,
                    style=f'Roster{style_suffix}.TCheckbutton', command=sync_to_cvar)
                checkbox.grid(row=row_num,column=1,pady=5,padx=8,sticky='w')
                self.weapon_roster_controls.append(checkbox)
            else:
                tk.Label(grid,text='N/A',bg=zebra,fg=MUTED).grid(row=row_num,column=1,pady=5,padx=8,sticky='w')
            code=next(id for id, name in WEAPON_ID_TO_KEY.items() if name==key)
            radio=ttk.Radiobutton(grid, value=code, variable=self.vars['start_weapon'],
                style=f'Roster{style_suffix}.TRadiobutton',command=self._change_start_weapon)
            radio.grid(row=row_num,column=3,pady=5,padx=8,sticky='w')
            self.weapon_roster_controls.append(radio)
            self.weapon_roster_radios.append(radio)
            for column, name in zip((4,5), damage_cvars[key]):
                if name in BY_NAME:
                    var_key = BALANCE_KEY_PREFIX + name
                    default = int(BY_NAME[name].default)
                elif name in CLASSIC_EXTRA_DAMAGE:
                    var_key = 'extra_damage_' + name
                    default = None  # The user's Paul.cfg values are customized, NOT documented defaults.
                else:
                    tk.Label(grid,text=('Q2 DM: 120 (reference only)' if key == 'grenadelauncher' and column == 4 else '—'),
                        bg=zebra,fg=MUTED,font=('Segoe UI',9)).grid(row=row_num,column=column,pady=5)
                    continue
                var=tk.StringVar()
                self.vars[var_key]=var
                cell=tk.Frame(grid,bg=zebra)
                cell.grid(row=row_num,column=column,padx=3,pady=5,sticky='w')
                editor_parent = cell
                if column == 5:
                    same_var = tk.IntVar(value=1)
                    self.vars['bot_same_'+key] = same_var
                    same_cb = ttk.Checkbutton(cell, text='Same as player', variable=same_var,
                        style=f'Roster{style_suffix}.TCheckbutton',
                        command=lambda weapon=key: self._toggle_bot_same(weapon))
                    same_cb.pack(anchor='w')
                    editor_parent = tk.Frame(cell,bg=zebra)
                    editor_parent.pack(anchor='w',pady=(3,0))
                    self.bot_same_rows[key] = (same_var, editor_parent, same_cb)
                    self.bot_same_controls.append((key,same_cb))
                    self.weapon_roster_controls.append(same_cb)
                if default is not None:
                    editor=DamageStepper(editor_parent, variable=var, baseline=default, maximum=int(BY_NAME[name].maximum),
                        background=zebra, on_change=self._enable_balance,
                        q2_dm_reference=(QUAKE2_DM_NUMERIC.get(key) if column == 4 else None))
                    editor.pack(side='left',anchor='w')
                    self.damage_steppers[var_key]=editor
                    self.weapon_roster_controls.extend(editor.buttons)
                else:
                    # Paul's original values provide a meaningful *historical*
                    # comparison, but are not falsely called mod factory defaults.
                    # No cvar is sent unless the user touches +/-; ↺ passes through.
                    use_key = 'extra_damage_use_game_' + name
                    use_game = tk.IntVar(value=1)
                    self.vars[use_key] = use_game
                    editor = OptionalDamageStepper(editor_parent, variable=var, use_game=use_game,
                        baseline=PAUL_PRESET_DAMAGE[name], background=zebra,
                        reference_name='Paul preset', on_change=self._enable_balance)
                    editor.pack(side='left',anchor='w')
                    self.extra_damage_widgets.append((use_game,editor,None))
                    self.weapon_roster_controls.extend(editor.buttons)
                    self.classic_damage_entries.extend(editor.buttons)
                if key == 'shotgun':
                    # Place pellets beside the buff/nerf widget, not on a second weapon row.
                    pellet_key = ('sk_shotgun_count' if column == 4 else 'sk_bot_shotgun_count')
                    pellet_var = tk.StringVar()
                    self.vars[BALANCE_KEY_PREFIX + pellet_key] = pellet_var
                    pellet_group = tk.Frame(editor_parent,bg=zebra)
                    pellet_group.pack(side='left',padx=(10,0),anchor='center')
                    tk.Label(pellet_group,text='Pellets',bg=zebra,fg=MUTED,
                             font=('Segoe UI',9)).pack(side='left',padx=(0,5))
                    pellet_field=ttk.Entry(pellet_group,textvariable=pellet_var,width=5)
                    pellet_field.pack(side='left')
                    pellet_field.bind('<KeyRelease>',lambda _e:self._enable_balance())
                    self.weapon_roster_controls.append(pellet_field)
            # Subtle horizontal line between every weapon.
            tk.Frame(grid,bg=BORDER,height=1).grid(row=row_num+1,column=0,columnspan=7,sticky='ew')
        tk.Label(panel,text='Green + = buff  ·  Orange − = nerf  ·  Gray 0 = unchanged. '
          'Parentheses show absolute damage; Ultra 0.48 base is the adapted mod reference. Q2 DM is the '
          'original Quake II multiplayer reference (not the mod default). Bot defaults may differ. '
          'Bot damage defaults to Same as player; uncheck to edit independently. When Player says Game, both are left to game settings. '
          'Game = game-controlled damage (no override); ± compares against your historical Paul.cfg preset. '
          'Click ↺ to return to game-controlled damage. Grenade Launcher remains reference-only.',
          bg=PANEL,fg=MUTED,font=('Segoe UI',9),justify='left',wraplength=1100
          ).pack(anchor='w',padx=22,pady=(8,14))
        rep = self._panel(host,'OPTIONAL EXISTING REPLACEMENT LIST',
            'Can reference a list you already have; this launcher does not write replacement rules without verified syntax.')
        rep.pack(fill='x',padx=5,pady=9)
        self._check(rep,'Enable an existing replace.lst (classic profile only)','use_replacelist')
        self._field(rep,'Existing replacement filename in mod directory','replace_file')
        tk.Label(rep,text='Uses use_replacelist and replace_file from Paul.cfg. '
           'No per-weapon "replace with" dropdown yet: the list-file format has not been verified.',
           bg=PANEL,fg=YELLOW,justify='left',wraplength=1020).pack(anchor='w',padx=15,pady=(3,16))

    def _refresh_item_respawn_state(self):
        enabled = bool(self.vars['respawn_item_use_defaults'].get())
        self.item_respawn_entry.configure(state='disabled' if enabled else 'normal')
        self.item_respawn_explain.configure(text=(
            'Using the game\'s item-specific respawn timings.' if enabled else
            'Custom timer: the same number of seconds for other item pickups.'))

    def _toggle_item_respawn_defaults(self):
        self._refresh_item_respawn_state()
        self._enable_balance()

    def _toggle_bot_same(self, weapon):
        self._sync_bot_same_ui()
        self._enable_balance()

    def _sync_bot_same_ui(self):
        classic = self.vars.get('balance_profile') and self.vars['balance_profile'].get() == PROFILE_CLASSIC
        onegun = self.vars.get('weapon_mode') and self.vars['weapon_mode'].get() == 'One-gun challenge'
        for weapon, (same, details, checkbox) in self.bot_same_rows.items():
            bot_key = BOT_DAMAGE_PAIRS[weapon][1]
            supported = bot_key.startswith('sk_') or bool(classic)
            checkbox.configure(state='disabled' if onegun or not supported else 'normal')
            if same.get() or not supported:
                details.pack_forget()
            else:
                details.pack(anchor='w',pady=(3,0))

    def _sync_single_extra_damage(self, use_game, field):
        restricted = (self.vars.get('weapon_mode') and
                      self.vars['weapon_mode'].get() == 'One-gun challenge') or (
                          self.vars.get('balance_profile') and
                          self.vars['balance_profile'].get() != PROFILE_CLASSIC)
        field.configure(state='disabled' if use_game.get() or restricted else 'normal')
        # Switching back to the game value never destroys the saved custom number.

    def _balance_scrollhost(self, parent):
        """Make every balance sub-tab accessible, even on short Windows screens."""
        canvas = tk.Canvas(parent, bg=BG, borderwidth=0, highlightthickness=0)
        scrollbar = ttk.Scrollbar(parent, orient='vertical', command=canvas.yview)
        canvas.configure(yscrollcommand=scrollbar.set)
        scrollbar.pack(side='right', fill='y')
        canvas.pack(side='left', fill='both', expand=True)
        inside = ttk.Frame(canvas)
        window_id = canvas.create_window((0, 0), window=inside, anchor='nw')
        inside.bind('<Configure>', lambda _e: canvas.configure(scrollregion=canvas.bbox('all')))
        canvas.bind('<Configure>', lambda e: canvas.itemconfigure(window_id, width=e.width))
        canvas.bind('<Enter>', lambda _e: canvas.bind_all(
            '<MouseWheel>', lambda e: canvas.yview_scroll(-int(e.delta / 120), 'units')))
        canvas.bind('<Leave>', lambda _e: canvas.unbind_all('<MouseWheel>'))
        return inside

    def _balance_setting_row(self, parent, spec):
        row = ttk.Frame(parent, style='Panel.TFrame')
        row.pack(fill='x', pady=(3, 9))
        label_frame = ttk.Frame(row, style='Panel.TFrame')
        label_frame.pack(side='left', fill='x', expand=True)
        tk.Label(label_frame, text=spec.label, bg=PANEL, fg=INK,
                 font=('Segoe UI', 10), anchor='w').pack(fill='x')
        cvar_name = tk.StringVar(value=spec.name)
        self.cvar_name_labels.append((spec, cvar_name))
        tk.Label(label_frame, textvariable=cvar_name, bg=PANEL, fg=MUTED,
                 font=('Consolas', 8), anchor='w').pack(fill='x')
        key = BALANCE_KEY_PREFIX + spec.name
        var = tk.StringVar()
        self.vars[key] = var
        if spec.maximum == 1 and spec.minimum == 0:
            widget = ttk.Checkbutton(row, variable=var, onvalue='1', offvalue='0',
                                     style='Panel.TCheckbutton', command=self._enable_balance)
        else:
            widget = ttk.Entry(row, width=11, textvariable=var)
            widget.bind('<KeyRelease>', lambda _e: self._enable_balance())
        widget.pack(side='right', padx=(14, 0))

    def _enable_balance(self):
        self.vars['balance_enabled'].set(1)

    def _start_weapons_changed(self):
        self._enable_balance()
        self._keep_spawn_weapon_equipped()

    def _keep_spawn_weapon_equipped(self):
        # UI and actual launch config must agree on the weapon in hand.
        try:
            selected = resolved_start_weapon(self.get_settings())
        except ValueError:
            return  # Launch preflight shows a specific, actionable error.
        if self.vars['start_weapon'].get() != selected:
            self.vars['start_weapon'].set(selected)
            self._sync_start_weapon_ui()
            self.status('Held-at-spawn weapon updated to match your selected starting inventory.')

    def _restore_safe_weapons(self):
        # Deliberately preserve existing weapon damage, respawn timers, and queue.
        for key, value in safe_weapon_roster().items():
            if key in self.vars:
                self.vars[key].set(value)
        self._sync_start_weapon_ui()
        self.save_settings()
        self.status('Restored shotgun + machinegun starters and enabled all map weapon pickups. Other balance values preserved.')

    def _sync_version_ui(self):
        """Arena always launches the PocketBot DLL in match mode."""
        from balance import PROFILE_048
        if self.vars['eraser_dll'].get() != ERASER_DLL_POCKETBOT_MATCH:
            self.vars['eraser_dll'].set(ERASER_DLL_POCKETBOT_MATCH)
        if self.vars['balance_profile'].get() != PROFILE_048:
            self.vars['balance_profile'].set(PROFILE_048)

    def _pocketbot_match_mod_name(self) -> str:
        """Arena and Campaign Coop both launch the pocketbot folder."""
        exe = self.vars['exe'].get().strip() if self.vars.get('exe') else ''
        if exe and (Path(exe).parent / 'pocketbot').is_dir():
            return 'pocketbot'
        return ''

    def _resolve_eraser_launch_mod(self, settings: dict | None = None) -> str:
        """Every mode loads the pocketbot folder beside the engine."""
        return 'pocketbot'

    def _on_profile_changed(self, _event=None):
        self._sync_version_ui()
        self._refresh_cvar_labels()

    def _refresh_cvar_labels(self):
        profile = self.vars['balance_profile'].get()
        for spec, label in self.cvar_name_labels:
            try:
                label.set(profile_cvar(spec, profile) or '(not verified for this version)')
            except ValueError:
                label.set('Check config profile')

    def _change_start_weapon(self, _event=None):
        from balance import WEAPON_ID_TO_KEY
        code = self.vars['start_weapon'].get()
        if code in WEAPON_ID_TO_KEY:
            self.vars['balance_sk_start_'+WEAPON_ID_TO_KEY[code]].set('1')
        self._enable_balance()

    def _on_onegun_weapon_changed(self, _event=None):
        self.vars['onegun_weapon'].set(self.onegun_display.get().split(':',1)[0])
        self.save_settings()

    def _on_weapon_mode_changed(self, _event=None):
        self._update_onegun_state()
        self.save_settings()

    def _update_onegun_state(self):
        enabled = self.vars['weapon_mode'].get() == 'One-gun challenge'
        self.onegun_choice.configure(state='readonly' if enabled else 'disabled')
        for control in self.weapon_roster_controls:
            classic_only = (control in self.weapon_roster_radios or control in self.classic_damage_entries) and self.vars['balance_profile'].get() != PROFILE_CLASSIC
            control.configure(state='disabled' if enabled or classic_only else 'normal')
        # Optional damage steppers are disabled by the roster_controls loop.
        self._sync_bot_same_ui()
        if enabled:
            self.onegun_banner.pack(fill='x', padx=22, pady=(8,5), before=self.weapon_roster_grid)
        else:
            self.onegun_banner.pack_forget()

    def _sync_onegun_ui(self):
        code=self.vars['onegun_weapon'].get()
        for key,name in START_WEAPONS:
            if code==key and code!='0':
                self.onegun_display.set(f'{key}: {name}')
                break
        else:
            self.vars['onegun_weapon'].set('4')
            self.onegun_display.set('4: Machinegun')
        self._update_onegun_state()

    def _apply_balanced_starters(self):
        selected_profile = self.vars['balance_profile'].get()
        for key, value in balanced_starters_preset().items():
            self.vars[key].set(value)
        self.vars['balance_profile'].set(selected_profile)
        self._sync_version_ui()
        self._refresh_item_respawn_state()
        for use_game, _field, _check in self.extra_damage_widgets:
            use_game.set(1)
        self._sync_start_weapon_ui()
        self._sync_bot_same_ui()
        self.status('Balanced starter preset applied: weapons 7s, items 6s (custom).')
        self.save_settings()

    def _restore_balance_defaults(self):
        selected_profile = self.vars['balance_profile'].get()
        current_timer_values = {category: self.vars[f'respawn_{category}_seconds'].get()
                                for category in ('weapon','item')}
        current_item_defaults = self.vars['respawn_item_use_defaults'].get()
        defaults = default_balanced_settings()
        for key, value in defaults.items():
            self.vars[key].set(value)
        for category in ('weapon','item'):
            self.vars[f'respawn_{category}_enabled'].set(1)
            self.vars[f'respawn_{category}_seconds'].set(current_timer_values[category])
        self.vars['balance_profile'].set(selected_profile)
        for use_game, _field, _check in self.extra_damage_widgets:
            use_game.set(1)
        self.vars['respawn_item_use_defaults'].set(current_item_defaults)
        self._refresh_item_respawn_state()
        self._sync_version_ui()
        self.vars['balance_enabled'].set(1)
        self._sync_start_weapon_ui()
        self.save_settings()
        self.status('Restored 0.48 loadout/damage references (0.47b may differ); your respawn times were preserved.')

    def _preview_balance_cfg(self):
        try:
            rendered = make_launch_config(self.get_settings(),
                                          favorite_hotkey=bool(self.vars['favorite_hotkey'].get()))
        except ValueError as ex:
            messagebox.showerror('Invalid balance setting', str(ex))
            return
        preview = tk.Toplevel(self)
        preview.title('Generated Quake II config (preview only)')
        preview.geometry('820x640')
        preview.configure(bg=BG)
        tk.Label(preview, text='GENERATED eu_launcher.cfg', bg=BG, fg=TEAL,
                 font=('Segoe UI Semibold', 17)).pack(anchor='w', padx=18, pady=(15, 4))
        tk.Label(preview, text='Preview only — nothing is written to the Quake II folder until Launch.',
                 bg=BG, fg=MUTED).pack(anchor='w', padx=18, pady=(0, 12))
        frame = ttk.Frame(preview)
        frame.pack(fill='both', expand=True, padx=18, pady=(0, 15))
        area = tk.Text(frame, bg=PANEL2, fg=INK, insertbackground=INK,
                       font=('Consolas', 10), relief='flat', padx=12, pady=12, wrap='none')
        scrollbar = ttk.Scrollbar(frame, orient='vertical', command=area.yview)
        area.configure(yscrollcommand=scrollbar.set)
        scrollbar.pack(side='right', fill='y')
        area.pack(side='left', fill='both', expand=True)
        area.insert('1.0', rendered)
        area.configure(state='disabled')

    def _history_layout(self):
        outer = self._panel(self.history_tab, 'Previous launches', 'Maps observed in qconsole logs + manual history')
        outer.pack(fill='both', expand=True, padx=3, pady=12)
        columns = ('time','mode','maps','map_first')
        self.history = ttk.Treeview(outer, columns=columns, show='headings')
        for name, title, width in [('time','STARTED',235),('mode','MODE',170),('maps','QUEUE SIZE',120),('map_first','FIRST MAP',250)]:
            self.history.heading(name, text=title, anchor='w')
            self.history.column(name, width=width)
        self.history.tag_configure('even', background=PANEL)
        self.history.tag_configure('odd', background=PANEL2)
        self.history.pack(fill='both', expand=True, padx=15, pady=15)
        tk.Label(outer, text='Note: Play counts are based on detected server map-load messages or manual marking; not every engine emits the same messages.',
                 fg=MUTED, bg=PANEL).pack(anchor='w', padx=15, pady=(0,15))

    def status(self, text):
        self._plain_status = text
        hold = getattr(self, '_route_hold', '')
        self.status_var.set(hold or text)

    def browse_exe(self):
        chosen = filedialog.askopenfilename(title='Choose your Quake II engine', filetypes=[('Quake II executable','*.exe'),('All files','*.*')])
        if chosen:
            self.vars['exe'].set(chosen)
            self.vars['mod'].set('pocketbot')
            if hasattr(self, 'pocketbot_tab'):
                self.pocketbot_tab.mod_var.set('pocketbot')
                self.pocketbot_tab.refresh_mod_choices()
            self._sync_gear_summaries()
            self.scan()

    def _load_settings(self):
        user = self.lib.state.get('settings', {})
        for key, var in self.vars.items():
            if key.startswith('bot_same_') and key not in user:
                weapon = key.removeprefix('bot_same_')
                player, bot = BOT_DAMAGE_PAIRS[weapon]
                pkey = player_bot_config_key(player)
                bkey = player_bot_config_key(bot)
                pv = str(user.get(pkey, ''))
                bv = str(user.get(bkey, ''))
                # Preserve legacy distinct bot tuning when upgrading; settings
                # with no old bot customizations default to Same as player.
                separated = bool(bv and pv and pv != bv)
                if bot.startswith('bot_') and str(user.get('extra_damage_use_game_'+bot, '1')) in ('0','False','false'):
                    separated = True
                var.set(0 if separated else 1)
            elif key.startswith('extra_damage_use_game_') and key not in user:
                original = user.get('extra_damage_' + key.removeprefix('extra_damage_use_game_'), '')
                var.set(0 if str(original).strip() else 1)
            elif key == 'specify_bot_num' and key not in user:
                # The old checkbox was the opposite switch: on meant "use the map."
                legacy = user.get('map_default_bots', None)
                if legacy is None:
                    var.set(0)
                else:
                    using_map = str(legacy).strip().lower() in ('1', 'true', 'yes')
                    var.set(0 if using_map else 1)
            elif key == 'game_fov':
                saved = str(user.get(key, '')).strip()
                var.set(saved or DEFAULTS['game_fov'])
            elif key == 'mod':
                var.set('pocketbot')
            elif key == 'hostname':
                saved = str(user.get(key, DEFAULTS['hostname']))
                if saved == 'Eraser Ultra Server':
                    saved = 'PocketBot Server'
                var.set(saved)
            elif key == 'respawn_item_use_defaults' and key not in user:
                # A prior install with a stored custom time must keep that time.
                var.set(0 if 'respawn_item_seconds' in user else 1)
            else:
                var.set(user.get(key, DEFAULTS.get(key, '')))
        # Optional reference steppers render 'Game' when the saved switch is on;
        # they don't have a disabled Entry field to synchronize.
        self._refresh_item_respawn_state()
        for category in ('weapon','item'):
            self.vars[f'respawn_{category}_enabled'].set(1)
            self.vars[f'respawn_{category}_cvar'].set(f'{category}_respawn')
        self._keep_spawn_weapon_equipped()
        self._sync_start_weapon_ui()
        self._sync_version_ui()
        self._refresh_cvar_labels()
        self._sync_onegun_ui()
        self._sync_bot_same_ui()
        self._sync_map_bots()

    def _sync_map_bots(self):
        number = getattr(self, 'bot_num_entry', None)
        density = getattr(self, 'bot_density_entry', None)
        if number is None and density is None:
            return
        specify = str(self.vars['specify_bot_num'].get()).strip().lower() in ('1', 'true', 'yes')
        if number is not None:
            number.configure(state='normal' if specify else 'disabled')
        if density is not None:
            density.configure(state='disabled' if specify else 'normal')

    def _sync_start_weapon_ui(self):
        # Radio buttons share start_weapon directly; no second widget to sync.
        from balance import WEAPON_ID_TO_KEY
        if self.vars['start_weapon'].get() not in WEAPON_ID_TO_KEY:
            self._keep_spawn_weapon_equipped()

    def get_settings(self):
        settings = {k: v.get() for k, v in self.vars.items()}
        # Both timers are exposed directly: no hidden opt-out flags in the GUI.
        for category in ('weapon', 'item'):
            settings[f'respawn_{category}_enabled'] = 1
            settings[f'respawn_{category}_cvar'] = f'{category}_respawn'
        return settings

    def save_settings(self):
        self.lib.state['settings'] = self.get_settings()
        self.lib.save()
        if hasattr(self, 'pocketbot_tab'):
            try:
                self.pocketbot_tab.save_prefs()
            except (OSError, ValueError, TypeError):
                pass
        self.status('Settings saved.')

    def _manage_route_folders(self):
        popup = tk.Toplevel(self)
        popup.title('Additional route libraries')
        popup.geometry('720x360')
        popup.configure(bg=BG)
        tk.Label(popup,text='ADDITIONAL ROUTE FOLDERS',bg=BG,fg=TEAL,
                 font=('Segoe UI Semibold',14)).pack(anchor='w',padx=15,pady=(12,6))
        tk.Label(popup,text='Automatic: all Quake II mod folders and YamagiQ2\'s Documents location. Add any other route archives or folders, one path per line. Files are never moved.',
                 bg=BG,fg=MUTED,wraplength=665,justify='left').pack(anchor='w',padx=15)
        box=tk.Text(popup,bg=PANEL2,fg=INK,insertbackground=INK,relief='flat',height=8)
        box.pack(fill='both',expand=True,padx=15,pady=10)
        box.insert('1.0','\n'.join(v.strip() for v in self.vars['route_extra_paths'].get().split(';') if v.strip()))
        buttons=tk.Frame(popup,bg=BG)
        buttons.pack(fill='x',padx=15,pady=(0,15))
        def add_dir():
            folder=filedialog.askdirectory(parent=popup,title='Select route library folder')
            if folder:
                existing=box.get('1.0','end').strip()
                box.insert('end', ('\n' if existing else '')+folder)
        def save():
            paths=[x.strip() for x in box.get('1.0','end').splitlines() if x.strip()]
            self.vars['route_extra_paths'].set(';'.join(dict.fromkeys(paths)))
            popup.destroy()
            self.scan()
        ttk.Button(buttons,text='Add folder…',command=add_dir).pack(side='left')
        ttk.Button(buttons,text='Save and rescan',command=save).pack(side='right')

    def _add_route_folder(self):
        folder = filedialog.askdirectory(title='Select an existing Eraser route library folder')
        if not folder: return
        existing = [v.strip() for v in self.vars['route_extra_paths'].get().split(';') if v.strip()]
        if folder not in existing: existing.append(folder)
        self.vars['route_extra_paths'].set(';'.join(existing))
        self.scan()

    def show_route_locations(self):
        if not self.selected_map: return
        rec = self.lib.record(self.selected_map)
        active = set(rec.route_active_files)
        popup = tk.Toplevel(self)
        popup.title('Routes for ' + rec.name)
        popup.geometry('880x420')
        popup.configure(bg=BG)
        tk.Label(popup, text=f'ROUTE FILES — {rec.name}',bg=BG,fg=TEAL,
                 font=('Segoe UI Semibold',14)).pack(anchor='w',padx=16,pady=(14,6))
        tk.Label(popup,text='ACTIVE = found in selected mod or baseq2; ELSEWHERE = discovered but not automatically available to the game. No files are moved.',
                 bg=BG,fg=MUTED,wraplength=830,justify='left').pack(anchor='w',padx=16)
        area=tk.Text(popup,bg=PANEL2,fg=INK,insertbackground=INK,relief='flat',wrap='none')
        area.pack(fill='both',expand=True,padx=16,pady=12)
        for location in rec.route_files:
            area.insert('end', ('ACTIVE     ' if location in active else 'ELSEWHERE  ') + location + '\n')
        if not rec.route_files: area.insert('end', 'No matching routes found. Click + Route folder to include other collections.\n')
        area.configure(state='disabled')

    def scan(self, *, background: bool = False, on_done=None):
        self.save_detail(silent=True)
        exe = Path(self.vars['exe'].get().strip())
        if not exe.is_file():
            self.status('Choose a valid Quake II executable. No game files have been modified.')
            self._hide_library_loading()
            if on_done:
                on_done()
            return
        root = exe.parent
        mod = 'pocketbot'
        self.vars['mod'].set(mod)
        if not (root / mod).is_dir():
            self._hide_library_loading()
            messagebox.showwarning('Missing mod folder', 'The pocketbot folder must sit beside the Quake II executable.')
            if on_done:
                on_done()
            return
        try:
            extra = [Path(s.strip()) for s in self.vars['route_extra_paths'].get().split(';') if s.strip()]
        except (AttributeError, tk.TclError):
            extra = []
        self._show_library_loading()
        if not background:
            try:
                self.update_idletasks()
            except tk.TclError:
                pass

        def finish(records, error):
            try:
                if error is not None:
                    messagebox.showerror('Scan failed', str(error))
                else:
                    self._apply_scanned_records(records, root, mod)
            finally:
                self._hide_library_loading()
                if on_done:
                    on_done()

        if background:
            def work():
                try:
                    records = self.lib.scan(root, mod, extra_dirs=extra)
                except OSError as exc:
                    self.after(0, lambda exc=exc: finish(None, exc))
                    return
                self.after(0, lambda records=records: finish(records, None))
            threading.Thread(target=work, name='pocketbot-scan', daemon=True).start()
            return
        try:
            records = self.lib.scan(root, mod, extra_dirs=extra)
        except OSError as exc:
            finish(None, exc)
            return
        finish(records, None)

    def _apply_scanned_records(self, records, root, mod):
        self.records = records
        self.save_settings()
        self.refresh_maps()
        self.refresh_queue()
        self._refresh_authors()
        self._refresh_installed_bots(root, mod)
        if hasattr(self, 'pocketbot_tab'):
            self.pocketbot_tab.mod_var.set('pocketbot')
            self.pocketbot_tab.refresh_mod_choices(reload_files=False)
        self._refresh_player_filter()
        active = sum(bool(r.route_active_files) for r in self.records)
        any_routes = sum(bool(r.route_files) for r in self.records)
        older = sum(1 for r in self.records if r.obsolete and not r.keep_version)
        older_note = f' {older} older versions hidden.' if older else ''
        self.status(f'Scanned {len(self.records)} maps · {any_routes} routes detected ({active} in active mod/baseq2).{older_note} Elsewhere-found routes may need installing; scan never copies files.')

    def _refresh_authors(self):
        authors = sorted({map_author(self.lib.record(r.name)) for r in self.records
                          if map_author(self.lib.record(r.name)) != 'Unknown'}, key=str.casefold)
        self._author_choices = authors
        current = author_row_name(self.author_filter_var.get().strip()) or LIBRARY_ALL
        if current.casefold() == 'all authors':
            current = LIBRARY_ALL
        known = {LIBRARY_ALL.casefold(), *(label.casefold() for label in LIBRARY_CATEGORIES)}
        known.update(name.casefold() for name in authors)
        if current.casefold() not in known:
            current = LIBRARY_ALL
        shown = library_row_label(current, self._author_is_favorite(current))
        self.author_filter_var.set(shown)
        self.author_filter.configure(values=(shown,))
        if self._author_popup is not None and self._author_popup.winfo_exists():
            self._fill_author_menu()

    def _toggle_author_menu(self, _event=None):
        if self._author_popup is not None and self._author_popup.winfo_exists():
            self._close_author_menu()
        else:
            self._open_author_menu()
        return 'break'

    def _open_author_menu(self):
        if self._author_popup is not None and self._author_popup.winfo_exists():
            return
        popup = tk.Toplevel(self)
        popup.overrideredirect(True)
        popup.configure(bg=BORDER)
        self._author_popup = popup
        inner = tk.Frame(popup, bg=PANEL)
        inner.pack(fill='both', expand=True, padx=1, pady=1)
        search = search_entry(inner, style='SearchHint.TEntry')
        search.pack(fill='x', padx=6, pady=(6, 4))
        search.insert(0, 'Search categories or authors')
        self._author_search = search
        self._author_search_hint = True
        holder = tk.Frame(inner, bg=PANEL)
        holder.pack(fill='both', expand=True, padx=6, pady=(0, 6))
        rows = tk.Listbox(
            holder, height=12, activestyle='none', bg=PANEL2, fg=INK,
            selectbackground='#1f665f', selectforeground='white', relief='flat',
            highlightthickness=0, exportselection=False, font=('Segoe UI', 10))
        bar = ttk.Scrollbar(holder, command=rows.yview)
        rows.configure(yscrollcommand=bar.set)
        rows.pack(side='left', fill='both', expand=True)
        bar.pack(side='right', fill='y')
        self._author_list = rows
        search.bind('<Key>', self._author_search_key)
        search.bind('<KeyRelease>', self._author_search_changed)
        search.bind('<Down>', lambda _e: self._author_move(1))
        search.bind('<Up>', lambda _e: self._author_move(-1))
        search.bind('<Return>', self._author_choose)
        search.bind('<Escape>', lambda _e: self._close_author_menu())
        rows.bind('<ButtonRelease-1>', self._author_choose)
        rows.bind('<Return>', self._author_choose)
        rows.bind('<Double-Button-1>', self._author_choose)
        rows.bind('<Escape>', lambda _e: self._close_author_menu())
        rows.bind('<Up>', self._author_list_up)
        popup.bind('<MouseWheel>', self._author_wheel)
        popup.bind('<FocusOut>', self._author_focus_out)
        self._fill_author_menu()
        self.update_idletasks()
        anchor = self.author_filter
        width = max(anchor.winfo_width(), 280)
        height = 292
        x = anchor.winfo_rootx()
        y = anchor.winfo_rooty() + anchor.winfo_height()
        if x + width > self.winfo_screenwidth():
            x = max(0, self.winfo_screenwidth() - width)
        if y + height > self.winfo_screenheight():
            y = max(0, anchor.winfo_rooty() - height)
        popup.geometry(f'{width}x{height}+{x}+{y}')
        self._author_anchor = (self.winfo_rootx(), self.winfo_rooty(), self.winfo_width(), self.winfo_height())
        self._author_ready_at = time.monotonic() + 0.2
        search.focus_set()

    def _fill_author_menu(self):
        rows = self._author_list
        search = self._author_search
        if rows is None or search is None:
            return
        items = library_menu_entries(self._author_choices, self._author_query(), self._favorite_authors())
        rows.delete(0, 'end')
        if not items:
            rows.insert('end', 'No matching categories or authors')
            rows.itemconfigure('end', fg=MUTED)
            return
        for item in items:
            rows.insert('end', library_row_label(item, self._author_is_favorite(item)))
            rows.itemconfigure('end', fg=YELLOW if self._author_is_favorite(item) else INK)
        current = author_row_name(self.author_filter_var.get().strip()) or LIBRARY_ALL
        index = next((i for i, name in enumerate(items) if name.casefold() == current.casefold()), 0)
        rows.selection_clear(0, 'end')
        rows.selection_set(index)
        rows.activate(index)
        rows.see(index)

    def _author_query(self) -> str:
        if self._author_search is None or getattr(self, '_author_search_hint', False):
            return ''
        return self._author_search.get()

    def _author_search_key(self, event):
        search = self._author_search
        if search is None or not getattr(self, '_author_search_hint', False):
            return
        if len(event.char) != 1 or not event.char.isprintable():
            return
        search.delete(0, 'end')
        search.configure(style='Search.TEntry')
        self._author_search_hint = False

    def _author_search_changed(self, event):
        if event.keysym in {
            'Up', 'Down', 'Return', 'Escape', 'Left', 'Right', 'Tab',
            'Shift_L', 'Shift_R', 'Control_L', 'Control_R', 'Alt_L', 'Alt_R',
        }:
            return
        search = self._author_search
        if search is not None and not self._author_search_hint and not search.get():
            self._author_search_hint = True
            search.insert(0, 'Search categories or authors')
            search.configure(style='SearchHint.TEntry')
        self._fill_author_menu()

    def _author_move(self, delta: int):
        rows = self._author_list
        if rows is None or rows.size() == 0 or rows.get(0) == 'No matching categories or authors':
            return 'break'
        current = rows.curselection()
        index = 0 if not current else max(0, min(rows.size() - 1, current[0] + delta))
        rows.selection_clear(0, 'end')
        rows.selection_set(index)
        rows.activate(index)
        rows.see(index)
        rows.focus_set()
        return 'break'

    def _author_list_up(self, _event):
        rows = self._author_list
        search = self._author_search
        if rows is None or search is None:
            return 'break'
        current = rows.curselection()
        if current and current[0] == 0:
            search.focus_set()
            return 'break'
        return None

    def _author_wheel(self, event):
        if self._author_list is not None:
            self._author_list.yview_scroll(int(-event.delta / 120), 'units')
        return 'break'

    def _author_choose(self, event=None):
        if (event is not None and getattr(event, 'type', None) == tk.EventType.ButtonRelease
                and time.monotonic() < getattr(self, '_author_ready_at', 0)):
            return 'break'
        if (event is not None and getattr(event, 'type', None) == tk.EventType.ButtonRelease
                and getattr(event, 'x', 99) <= 26):
            return self._author_toggle_star(event)
        rows = self._author_list
        if rows is None or rows.size() == 0:
            return 'break'
        current = rows.curselection()
        value = author_row_name(rows.get(current[0] if current else 0))
        if value == 'No matching categories or authors':
            return 'break'
        shown = library_row_label(value, self._author_is_favorite(value))
        self.author_filter.configure(values=(shown,))
        self.author_filter_var.set(shown)
        self._close_author_menu()
        self.refresh_maps()
        return 'break'

    def _favorite_authors(self) -> list[str]:
        raw = self.lib.state.get('favorite_authors') or []
        return [str(name) for name in raw if str(name).strip()]

    def _author_is_favorite(self, name: str) -> bool:
        needle = name.casefold()
        return any(saved.casefold() == needle for saved in self._favorite_authors())

    def _author_toggle_star(self, event):
        rows = self._author_list
        if rows is None or rows.size() == 0:
            return 'break'
        index = rows.nearest(event.y)
        box = rows.bbox(index)
        if not box or event.y < box[1] or event.y > box[1] + box[3]:
            return 'break'
        name = author_row_name(rows.get(index))
        if name in ('', LIBRARY_ALL, 'All authors', *LIBRARY_CATEGORIES, 'No matching categories or authors'):
            return 'break'
        needle = name.casefold()
        kept = [saved for saved in self._favorite_authors() if saved.casefold() != needle]
        if len(kept) == len(self._favorite_authors()):
            kept.append(name)
        self.lib.state['favorite_authors'] = kept
        self.lib.save()
        selected = author_row_name(self.author_filter_var.get().strip())
        if selected.casefold() == needle:
            shown = library_row_label(selected, self._author_is_favorite(selected))
            self.author_filter_var.set(shown)
            self.author_filter.configure(values=(shown,))
        self._fill_author_menu()
        return 'break'

    def _author_focus_out(self, _event):
        self.after(80, self._author_close_if_idle)

    def _author_close_if_idle(self):
        popup = self._author_popup
        if popup is None or not popup.winfo_exists():
            return
        try:
            focus = self.focus_get()
        except tk.TclError:
            focus = None
        if focus is None:
            return
        if focus is self.author_filter:
            return
        try:
            if focus.winfo_toplevel() is popup:
                return
        except tk.TclError:
            pass
        self._close_author_menu()

    def _author_global_click(self, event):
        popup = self._author_popup
        if popup is None or not popup.winfo_exists():
            return
        widget = event.widget
        if widget is self.author_filter:
            return
        try:
            if widget.winfo_toplevel() is popup:
                return
        except tk.TclError:
            pass
        self._close_author_menu()

    def _author_window_moved(self, event):
        if event.widget is not self or self._author_popup is None or self._author_anchor is None:
            return
        here = (self.winfo_rootx(), self.winfo_rooty(), self.winfo_width(), self.winfo_height())
        if here != self._author_anchor:
            self._close_author_menu()

    def _close_author_menu(self):
        popup = self._author_popup
        self._author_popup = None
        self._author_search = None
        self._author_list = None
        self._author_anchor = None
        if popup is not None:
            try:
                popup.destroy()
            except tk.TclError:
                pass

    def _refresh_player_filter(self):
        counts = sorted({r.default_players for r in self.records if r.default_players})
        values = ['Any player count', 'Duel maps', 'Unscored', *[f'{n} players' for n in counts]]
        self.players_filter['values'] = values
        if self.players_filter_var.get() not in values:
            self.players_filter_var.set('Any player count')

    def _filtered(self):
        query = self.search_var.get().lower().strip()
        filt = self.filter_var.get()
        result = []
        for existing in self.records:
            r = self.lib.record(existing.name)
            if query and not any(query in s.lower() for s in (r.name, r.notes, map_author(r))): continue
            selected_author = author_row_name(self.author_filter_var.get().strip())
            if selected_author and selected_author.casefold() not in ('all authors', LIBRARY_ALL.casefold()):
                category = next((label for label in LIBRARY_CATEGORIES if label.casefold() == selected_author.casefold()), '')
                if category:
                    if map_library_category(r.name) != category:
                        continue
                elif map_author(r).casefold() != selected_author.casefold():
                    continue
            if filt == 'Compatible with game type' and not compatible_map_type(r, self.vars['game_type'].get()): continue
            if filt == 'Unplayed' and r.played_count: continue
            if filt == 'Favorites' and not r.favorite: continue
            if filt == 'Has route file' and not r.route_files: continue
            if filt == 'Routes elsewhere' and (not r.route_files or r.route_active_files): continue
            if filt == 'No route file' and r.route_files: continue
            if r.obsolete and not r.keep_version and not self.show_obsolete_var.get():
                continue
            selected_type = self.type_filter_var.get()
            if selected_type not in ('', 'All types') and effective_map_type(r) != selected_type:
                continue
            selected_players = self.players_filter_var.get()
            if selected_players == 'Unscored':
                if r.default_players:
                    continue
            elif selected_players == 'Duel maps':
                if not is_duel_count(r.default_players):
                    continue
            elif selected_players not in ('', 'Any player count'):
                try:
                    want = int(selected_players.split()[0])
                except ValueError:
                    want = 0
                if r.default_players != want:
                    continue
            result.append(self.lib.record(r.name))
        return result

    def _library_summary(self) -> str:
        hidden = sum(1 for r in self.records if r.obsolete and not r.keep_version)
        hidden_note = f'  ·  {hidden} older versions hidden' if hidden and not self.show_obsolete_var.get() else ''
        return f'{len(self.records)} maps{hidden_note}  ·  {len(self.lib.state["queue"])} queued'

    def refresh_maps(self):
        chosen = self.selected_map
        self.map_tree.delete(*self.map_tree.get_children())
        for index, r in enumerate(self._filtered()):
            route = ('In active mod' if r.route_active_files else
                     'Elsewhere' if r.route_files else 'Missing')
            players = f'{r.default_players} duel' if is_duel_count(r.default_players) else (str(r.default_players) if r.default_players else '')
            self.map_tree.insert('', 'end', iid=r.name, values=(r.name,effective_map_type(r),players,route,r.played_count,'★' if r.favorite else ''), tags=('even' if index % 2 == 0 else 'odd',))
        if self.detail_source != 'queue' and chosen and self.map_tree.exists(chosen):
            self._ignore_select = True
            try:
                self.map_tree.selection_set(chosen)
            finally:
                self._ignore_select = False
        self.summary_label.configure(text=self._library_summary())

    def refresh_queue(self):
        chosen = self.selected_map if self.detail_source == 'queue' else ''
        self.queue_list.delete(0, tk.END)
        for n, name in enumerate(self.lib.state['queue'], 1):
            self.queue_list.insert(tk.END, f'{n:>2}.  {name}')
            self.queue_list.itemconfig(tk.END, background=(PANEL if n % 2 else PANEL2), foreground=INK)
        if chosen and chosen in self.lib.state['queue']:
            self._ignore_select = True
            try:
                index = self.lib.state['queue'].index(chosen)
                self.queue_list.selection_set(index)
                self.queue_list.see(index)
            finally:
                self._ignore_select = False
        self.summary_label.configure(text=self._library_summary())

    def _save_queue(self):
        self.lib.save()
        self.refresh_queue()

    def add_selected(self):
        selected = list(self.map_tree.selection())
        if not selected: return
        q = self.lib.state['queue']
        added = []
        for name in selected:
            if name not in q:
                q.append(name)
                added.append(name)
        self._save_queue()
        if added and hasattr(self, 'route_sync'):
            self.route_sync.request(added)
        self.status(f'Added {len(selected)} map(s) to the queue.')

    def add_all_filtered(self):
        q = self.lib.state['queue']
        added = []
        for rec in self._filtered():
            if rec.name not in q:
                q.append(rec.name)
                added.append(rec.name)
        self._save_queue()
        if added and hasattr(self, 'route_sync'):
            self.route_sync.request(added)

    def move_queue(self, direction):
        sel = self.queue_list.curselection()
        if not sel: return
        i = sel[0]; j = i + direction
        q = self.lib.state['queue']
        if 0 <= j < len(q):
            q[i], q[j] = q[j], q[i]
            self._save_queue(); self.queue_list.selection_set(j)

    def remove_selected(self):
        selected = self.queue_list.curselection()
        if not selected: return
        self.lib.state['queue'].pop(selected[0])
        self._save_queue()

    def shuffle_queue(self):
        random.shuffle(self.lib.state['queue'])
        self._save_queue()

    def clear_queue(self):
        if self.lib.state['queue'] and messagebox.askyesno('Clear queue', 'Remove every map from the queue? (The map library remains unchanged.)'):
            self.lib.state['queue'].clear()
            self._save_queue()

    def _lookup_author_online(self):
        if not self.selected_map:
            messagebox.showinfo('Select a map','Choose a map before looking up its author.')
            return
        name=self.selected_map
        self.author_lookup_button.configure(state='disabled')
        self.status(f'Checking Tastyspleen readmes for {name}…')
        def work():
            try:
                result=lookup_tastyspleen_author(name)
            except Exception:
                result=('', '')
            self.author_lookup_queue.put((name,*result))
        threading.Thread(target=work,daemon=True,name='MapAuthorLookup').start()
        self.after(150,self._finish_author_lookup)

    def _finish_author_lookup(self):
        try:
            name,author,url=self.author_lookup_queue.get_nowait()
        except queue.Empty:
            self.after(150,self._finish_author_lookup)
            return
        self.author_lookup_button.configure(state='normal')
        if not author:
            self.status(f'No credited author found for {name} in the checked Tastyspleen readmes.')
            return
        record=self.lib.record(name)
        record.author=author
        record.author_source='Tastyspleen readme: '+url
        self.lib.update(record)
        self.lib.save()
        self._refresh_authors()
        if self.selected_map == name:
            self.author_var.set(map_author(record))
            self.author_source_label.configure(text='Found in: '+url)
        self.refresh_maps()
        self.status(f'{name}: credited to {author} (Tastyspleen readme).')

    def _select_map(self, _event=None):
        if self._ignore_select:
            return
        selected = self.map_tree.selection()
        if not selected:
            return
        self._show_map(selected[0], 'library')

    def _select_queued_map(self, _event=None):
        if self._ignore_select:
            return
        selected = self.queue_list.curselection()
        if not selected:
            return
        queue_names = self.lib.state['queue']
        index = selected[0]
        if index >= len(queue_names):
            return
        self._show_map(queue_names[index], 'queue')

    def _show_map(self, name, source):
        if name != self.selected_map:
            self.save_detail(silent=True)
        self.selected_map = name
        self.detail_source = source
        self._ignore_select = True
        try:
            if source == 'queue':
                current = self.map_tree.selection()
                if current:
                    self.map_tree.selection_remove(current)
            elif self.queue_list.curselection():
                self.queue_list.selection_clear(0, tk.END)
        finally:
            self._ignore_select = False
        self._fill_details(name)

    def _fill_details(self, name):
        r = self.lib.record(name)
        self.detail_title.config(text=r.name)
        short_src = '; '.join(Path(s).name for s in r.sources[:3]) or 'Unknown'
        details = f'{len(r.route_files)} route file(s) found ({len(r.route_active_files)} active)\n{r.played_count} plays'
        if r.last_played: details += f'\nLast played: {r.last_played[:10]}'
        details += f'\nSource: {short_src}\nDetected map type: {r.map_type}'
        if r.default_players:
            details += f'\nDefault players: {r.default_players}'
            if is_duel_count(r.default_players):
                details += ' · duel'
        else:
            details += '\nDefault players: not scored'
        self.detail_meta.configure(text=details)
        self.favorite_button.configure(text='★  Favorited' if r.favorite else '☆  Favorite')
        self.route_score.configure(text=describe_route_coverage(r.route_files, r.route_active_files))
        self.map_type_var.set(r.mode_override)
        self.author_var.set(map_author(r) if map_author(r) != 'Unknown' else '')
        self.author_source_label.configure(text=('Found in: '+r.author_source[:135]) if r.author_source else 'No explicit map credit found; you may enter one.')
        self.rating_var.set(level_rating_label(r.rating))
        if r.obsolete and r.replaced_by:
            self.obsolete_label.configure(text=f'Older version of {r.replaced_by}.')
            self.keep_version_var.set(bool(r.keep_version))
            self.obsolete_frame.pack(fill='x', padx=14, pady=(8, 0), before=self.rating_heading)
        else:
            self.obsolete_frame.pack_forget()
        self.notes.delete('1.0', tk.END)
        self.notes.insert('1.0', r.notes)

    def toggle_keep_version(self):
        if not self.selected_map:
            return
        rec = self.lib.record(self.selected_map)
        rec.keep_version = bool(self.keep_version_var.get())
        self.lib.update(rec)
        self.lib.save()
        for existing in self.records:
            if existing.name == rec.name:
                existing.keep_version = rec.keep_version
        self.refresh_maps()

    def backup_selected_route(self):
        if not self.selected_map:
            messagebox.showinfo('Select a map', 'Choose a map before backing up its route.')
            return
        self.save_detail(silent=True)
        settings = self.get_settings()
        exe = Path(str(settings.get('exe', '')).strip())
        mod_name = self._resolve_eraser_launch_mod(settings)
        if not exe.is_file() or not mod_name or Path(mod_name).name != mod_name:
            messagebox.showerror('Missing mod', 'Set the Quake II executable and the mod folder this mode launches before backing up a route.')
            return
        mod_dir = exe.parent / mod_name
        if not mod_dir.is_dir():
            messagebox.showerror('Missing mod', f'The {mod_name} folder is not beside the Quake II executable.')
            return
        found = active_route_files(mod_dir, self.selected_map)
        if not found:
            messagebox.showinfo(
                'No route to back up',
                f'No route file for {self.selected_map} is in {mod_name}\\routes.\n\n'
                'That is the folder the game loads. Copies found in other mods were left in place.',
            )
            return
        listing = '\n'.join(path.name for path in found[:8])
        if len(found) > 8:
            listing += f'\n…and {len(found) - 8} more'
        if not messagebox.askyesno(
            'Back up route',
            f'Rename the route for {self.selected_map} in {mod_name}\\routes?\n\n'
            f'{listing}\n\n'
            'Each file keeps its place and gains .bak. The next visit builds a new route. '
            'Copies in other folders stay where they are.',
        ):
            return
        try:
            moved = backup_active_routes(mod_dir, self.selected_map)
        except OSError as exc:
            messagebox.showerror('Route backup failed', str(exc))
            return
        removed = {str(src.resolve()).casefold() for src, _dest in moved}
        record = self.lib.record(self.selected_map)

        def still_there(source: str) -> bool:
            if ' :: ' in source:
                return True
            try:
                return str(Path(source).resolve()).casefold() not in removed
            except OSError:
                return True

        record.route_files = [source for source in record.route_files if still_there(source)]
        record.route_active_files = [source for source in record.route_active_files if still_there(source)]
        record.default_players = route_default_players(record.route_files, record.route_active_files)
        self.lib.update(record)
        self.lib.save()
        for existing in self.records:
            if existing.name == self.selected_map:
                existing.route_files = list(record.route_files)
                existing.route_active_files = list(record.route_active_files)
                existing.default_players = record.default_players
        self.refresh_maps()
        self._fill_details(self.selected_map)
        names = ', '.join(dest.name for _src, dest in moved)
        self.status(f'Backed up the {self.selected_map} route: {names}')

    def save_detail(self, silent=False):
        if not self.selected_map: return
        r = self.lib.record(self.selected_map)
        if self.notes:
            r.notes = self.notes.get('1.0', tk.END).strip()
            selected_mode = self.map_type_var.get()
            r.mode_override = selected_mode if selected_mode in ('Auto','Deathmatch','CTF') else 'Auto'
            manual_author = self.author_var.get().strip()[:100]
            r.author_override = manual_author if manual_author and manual_author != r.author else 'Auto'
            r.rating = level_rating_value(self.rating_var.get())
            self.lib.update(r)
            self.lib.save()
            if not silent:
                self._refresh_authors()
                self.status(f'Updated {r.name}.')
                self.refresh_maps()

    def toggle_favorite(self):
        if not self.selected_map: return
        self.save_detail(silent=True)
        self.lib.mark_favorite(self.selected_map)
        self._fill_details(self.selected_map)
        self.refresh_maps()

    def mark_selected_played(self):
        if not self.selected_map: return
        self.lib.mark_played(self.selected_map)
        self._fill_details(self.selected_map)
        self.refresh_maps()
        self.status(f'Marked {self.selected_map} as played.')

    def refresh_history(self):
        self.history.delete(*self.history.get_children())
        for index, s in enumerate(reversed(self.lib.state.get('sessions', [])[-150:])):
            self.history.insert('', tk.END, values=(s.get('started',''),s.get('mode',''),s.get('queue_size',0),s.get('first_map','')), tags=('even' if index % 2 == 0 else 'odd',))

    def launch(self):
        self.save_detail(silent=True)
        self.save_settings()
        settings = self.get_settings()
        if (str(settings.get('balance_enabled','0')) in ('1','True','true')
                and settings.get('weapon_mode', 'Normal arsenal') != 'One-gun challenge'):
            try:
                selected = resolved_start_weapon(settings)
            except ValueError as exc:
                messagebox.showerror('Unsafe starting kit', str(exc))
                return
            if settings.get('balance_profile') == PROFILE_CLASSIC and settings.get('start_weapon') != selected:
                self.vars['start_weapon'].set(selected)
                self._sync_start_weapon_ui()
                settings = self.get_settings()
                self.save_settings()
        exe = Path(settings['exe'].strip())
        if exe.name.casefold() == 'kmquake2_x64.exe' and not (exe.parent / 'pocketbot' / 'kmq2gamex64.dll').is_file():
            win32 = exe.parent / 'kmquake2.exe'
            if win32.is_file():
                self.status('kmquake2_x64.exe needs kmq2gamex64.dll in pocketbot. Launching kmquake2.exe.')
                exe = win32
        match_mode = str(settings.get('eraser_dll', ERASER_DLL_POCKETBOT_MATCH)) == ERASER_DLL_POCKETBOT_MATCH
        mod_name = self._resolve_eraser_launch_mod(settings)
        q = self.lib.state['queue']
        if not exe.is_file():
            messagebox.showerror('Missing executable','Choose the installed Quake II engine executable first.'); return
        if match_mode:
            from pocketbot_launch import looks_like_kmquake2
            if not looks_like_kmquake2(exe):
                if not messagebox.askyesno(
                    'Engine may be incompatible',
                    'PocketBot match mode expects a KMQuake2-style engine.\n\n'
                    f'Selected: {exe.name}\n\nLaunch anyway?',
                ):
                    return
            if not mod_name:
                messagebox.showerror(
                    'Missing PocketBot mod',
                    'The pocketbot folder must sit beside the game executable chosen in Settings → General.',
                )
                return
        mod_dir = exe.parent / mod_name
        if not mod_name or Path(mod_name).name != mod_name or not mod_dir.is_dir():
            messagebox.showerror(
                'Missing mod',
                'PocketBot mod folder must exist beside the engine executable.'
                if match_mode else
                'Mod folder must exist directly beside the engine executable.',
            )
            return
        if not q:
            messagebox.showwarning('Empty queue','Add at least one map to the queue.'); return
        known = {r.name for r in self.records}
        if any(m not in known for m in q):
            messagebox.showwarning('Missing maps','Your queue contains a map not found in this game installation. Scan the maps and remove unavailable entries.'); return
        if self.process and self.process.poll() is None:
            messagebox.showinfo('Already running','A previously launched game process is still running.'); return
        game_type = settings.get('game_type', 'Automatic / mod default')
        incompatible = [name for name in q if not compatible_map_type(self.lib.record(name), game_type)]
        if incompatible:
            if not messagebox.askyesno('Possible map/game type mismatch',
                'These queued maps appear incompatible with the selected game type: '
                + ', '.join(incompatible[:12]) +
                (' ...' if len(incompatible)>12 else '') +
                '\n\nMap classification comes from BSP entities and may be incomplete. '
                'Launch anyway?'):
                return
        if (str(settings.get('use_replacelist', 0)) == '1'
                and settings.get('weapon_mode') != 'One-gun challenge'):
            filename = str(settings.get('replace_file','replace.lst')).strip()
            if settings.get('balance_profile') != PROFILE_CLASSIC:
                messagebox.showerror('Replacement list version','Existing replacement lists are currently classic-profile only.')
                return
            if not (filename.lower().endswith('.lst') and filename == Path(filename).name
                    and (mod_dir / filename).is_file()):
                messagebox.showerror('Replacement list missing',
                    'Put your existing replacement .lst file in the mod directory or disable replacements.')
                return
        try:
            args = make_launch_args(exe, mod_name, settings, q)
            effective = apply_map_default_bots(mod_dir, settings, q[0], q)
            try:
                bot_num = max(0, min(64, int(effective.get('bot_num') or 0)))
            except (TypeError, ValueError):
                bot_num = 0
            try:
                roster_num = max(bot_num, min(64, int(effective.get('roster_bots') or bot_num)))
            except (TypeError, ValueError):
                roster_num = bot_num
            if bot_num > 0 or roster_num > 0:
                pool = self._match_spawn_pool()
                if not any(b.enabled for b in pool):
                    messagebox.showerror(
                        'No bots selected',
                        'Check at least one bot in the preset, or check models and skins under Select by model.')
                    return
                roster = build_spawn_roster(pool, roster_num, limit=64)
                try:
                    free = int(effective.get('bot_free_clients') or 0)
                except (TypeError, ValueError):
                    free = 0
                need = min(64, roster_num + max(free, 0) + 1)
                try:
                    clients = int(effective.get('maxclients') or 0)
                except (TypeError, ValueError):
                    clients = 0
                if clients < need:
                    effective['maxclients'] = need
                write_bot_config(mod_dir, roster)
            write_launch_files(mod_dir, q, effective, favorite_hotkey=bool(settings.get('favorite_hotkey')))
            possible_logs = [mod_dir/'qconsole.log', exe.parent/'baseq2'/'qconsole.log', exe.parent/'qconsole.log']
            self.log_positions = {str(p): p.stat().st_size if p.is_file() else 0 for p in possible_logs}
            self.log_remainders = {}
            first_map = args[-1]  # selected opening map, possibly randomized
            self.log_interpreter = LogInterpreter(known, first_map)
            self.seen_maps = set()
            if hasattr(self, 'route_sync'):
                self.route_sync.prepare(q, mod_dir / 'routes')
            self.process = subprocess.Popen(args, cwd=exe.parent)
            record = {'started': now_iso(), 'mode': settings['mode'], 'queue_size': len(q), 'first_map': first_map, 'pid': self.process.pid}
            self.lib.state['sessions'].append(record)
            self.lib.state['sessions'] = self.lib.state['sessions'][-500:]
            self.lib.save()
            self.refresh_history()
            self.status('Started: ' + subprocess.list2cmdline(args) + '  |  F-key favorite depends on engine logging.')
            self.tabs.select(self.map_tab)
        except (OSError, ValueError) as e:
            messagebox.showerror('Launch failed', str(e))

    def _poll_logs(self):
        exit_code = None
        try:
            if self.challenge_campaign.awaiting_result:
                try:
                    self.challenge_campaign.poll_live_scores()
                    self.challenge_campaign.poll_match_result()
                except (OSError, ValueError, tk.TclError, TypeError):
                    pass
            elif (
                hasattr(self, 'pocketbot_tab')
                and getattr(self.pocketbot_tab, '_campaign_watch', None)
            ):
                try:
                    self.pocketbot_tab.poll_campaign_result()
                except (OSError, ValueError):
                    pass
            try:
                if self.log_interpreter and self.process:
                    for path_str, pos in list(self.log_positions.items()):
                        path = Path(path_str)
                        if not path.exists(): continue
                        size = path.stat().st_size
                        if size < pos:
                            pos = 0
                            self.log_remainders.pop(path_str, None)
                        if size == pos: continue
                        with path.open('rb') as f:
                            f.seek(pos)
                            chunk = f.read(min(512000, size-pos))
                            self.log_positions[path_str] = f.tell()
                        if self.challenge_campaign.awaiting_result and chunk:
                            self.challenge_campaign.on_log_activity(path)
                        # Preserve partial log lines between polling intervals. A match-end
                        # marker must not be consumed before its newline is written.
                        data = self.log_remainders.get(path_str, '') + chunk.decode('latin1', errors='replace')
                        lines = data.split('\n')
                        self.log_remainders[path_str] = lines.pop()
                        for line in lines:
                            line=line.rstrip('\r')
                            if self.challenge_campaign.awaiting_result:
                                self.challenge_campaign.on_game_log_line(line)
                            event, name = self.log_interpreter.read_line(line)
                            if event == 'map' and name and name not in self.seen_maps:
                                self.seen_maps.add(name)
                                self.lib.mark_played(name)
                                self.status(f'Observed map loaded: {name}. Play history updated.')
                                self.refresh_maps()
                            elif event == 'favorite' and name:
                                self.lib.mark_favorite(name, True)
                                self.status(f'Favorite marked from inside the game: {name} (log-based; check map if uncertain).')
                                self.refresh_maps()
            except (OSError, ValueError, tk.TclError, TypeError, UnicodeError):
                pass
            # Exit detection stays outside log parsing so a bad line still
            # reaches the results window.
            if self.process is not None and self.process.poll() is not None:
                exit_code = self.process.returncode
                self.process = None
                self.log_interpreter = None
                try:
                    self.status(f'Quake II exited (code {exit_code}). Maps played are counted only when detected in logs or manually marked.')
                except tk.TclError:
                    pass
        except tk.TclError:
            exit_code = None
        if exit_code is not None:
            self._on_launched_process_exit(exit_code)
        try:
            self.after(750, self._poll_logs)
        except tk.TclError:
            pass

    def _on_launched_process_exit(self, exit_code):
        """Hand the exit to Challenge or PocketBot, then refresh the map library.

        The results dialog runs a nested Tk loop. Scanning the library or
        opening another dialog from that loop closes the launcher on Windows,
        so the scan waits until the results window has returned.
        """
        if hasattr(self, 'route_sync'):
            self.route_sync.share_session()
        if self.challenge_campaign.awaiting_result:
            self.after(100, lambda code=exit_code: self._finish_challenge(code))
            return
        if (
            hasattr(self, 'pocketbot_tab')
            and getattr(self.pocketbot_tab, '_campaign_watch', None)
        ):
            self.after(100, self.pocketbot_tab.poll_campaign_result)
        self.after(100, self.scan)

    def _finish_challenge(self, code):
        try:
            self.challenge_campaign.on_game_exit(code)
        except Exception as exc:
            try:
                self.status(f'Challenge results could not be shown ({exc}).')
            except tk.TclError:
                pass
        try:
            self.after(200, self.scan)
        except tk.TclError:
            pass

    def _on_close(self):
        self.save_detail(silent=True)
        self.save_settings()
        self.destroy()


if __name__ == '__main__':
    from single_instance import acquire_or_focus_existing
    if not acquire_or_focus_existing():
        raise SystemExit(0)
    try:
        Launcher().mainloop()
    except Exception:
        # Surface startup failures when launched without a console (pythonw / IDE).
        import traceback
        traceback.print_exc()
        try:
            messagebox.showerror('Launcher failed to start', traceback.format_exc())
        except Exception:
            pass
        raise
