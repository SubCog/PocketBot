"""PocketBot mode pages: Campaign, Squad Companions, Rescue bots, Enemy bots."""
from __future__ import annotations

import json
import subprocess
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import ttk, filedialog, messagebox, simpledialog

from bot_presets import (
    SCOPE_BY_MODEL, SCOPE_Q2_DEFAULTS, Q2_OFFICIAL_STEM, PRESET_SUFFIX, scope_choices,
    stem_for_scope_label, display_name_for_stem, load_preset, save_preset, delete_preset,
    rename_preset, ensure_q2_official_preset, stem_from_display, normalize_scope_label,
    is_builtin_scope,
)
from bot_roster import (
    Bot, STOCK, list_installed_skins, write_bot_config, generate_for_skins, apply_skin_names,
    coerce_skin_list, read_skin_cache, write_skin_cache,
)
from bot_selection_panel import BotSelectionPanel
from loading_cover import LoadingCover
from loadouts_cfg import (
    LoadoutDocument, LoadoutItem, parse_loadouts, write_loadouts, safe_map_token,
    LOADOUT_WEAPONS, LOADOUT_AMMO, LOADOUT_ARMOR, WEAPON_AMMO,
    kit_from_items, items_from_kit,
)
from match_report import (
    build_brief, clear_result, make_challenge_id, read_result, result_matches, write_brief,
)
from model_picker import CheckListPanel
from pcx_preview import find_skin_icon_ppm
from pocketbot_launch import (
    OFFICIAL_Q2_SKINS, DEFAULT_PREFS, DIFFICULTY_LABELS, detect_pocketbot_mods,
    load_prefs, save_prefs, companions_path, pocketbot_args, write_pocketbot_config,
    sanitize_skin_list, looks_like_kmquake2, build_spawn_roster, skill_from_label,
    clamp_skill, dmflags_for_prefs, BIND_ACTIONS, normalize_bind_key, quake_key_from_event,
)
from pocketbot_progress import (
    format_best_stats, is_successful_map_clear, load_progress, map_record,
    merge_map_clear, save_progress, unit_cleared_counts, unit_key_for_map,
)
from rescue_maps import find_rescue_maps

BG = '#111827'
PANEL = '#192337'
PANEL2 = '#202e45'
INK = '#eaf1fb'
MUTED = '#93a4b9'
TEAL = '#3bd3b5'
YELLOW = '#f4c866'

# Guardrails: Select-all across hundreds of custom models used to build thousands
# of checklist widgets and a multi-MB companions file, which stalls/crashes Tk.
MAX_AUTO_SELECT_SKINS = 48
MAX_SAVED_ROLE_MODELS = 64
MAX_SAVED_ROLE_SKINS = 256
MAX_COMPANIONS_STORED = 400


def read_loadouts_and_rescues(game_root: Path, mod: str) -> tuple[LoadoutDocument, set[str]]:
    """Read loadouts and which of those maps have prisoners. No Tk calls."""
    doc = LoadoutDocument()
    cfg = game_root / mod / 'loadouts.cfg'
    if cfg.is_file():
        doc = parse_loadouts(cfg.read_text(encoding='utf-8', errors='replace'))
    rescue: set[str] = set()
    maps = doc.all_maps()
    if maps:
        rescue = {name.casefold() for name in find_rescue_maps(game_root, mod, maps)}
    return doc, rescue


def read_mod_files(game_root: Path, mod: str) -> tuple[LoadoutDocument, set[str], list[str]]:
    """Read loadouts, rescue marks, and installed skins. No Tk calls."""
    doc, rescue = read_loadouts_and_rescues(game_root, mod)
    return doc, rescue, list_installed_skins(game_root, mod)


def is_ctf_skin(skin: str) -> bool:
    """True for team CTF skins (ctf_r / ctf_b / *ctf*)."""
    tail = str(skin).partition('/')[2] or str(skin)
    return 'ctf' in tail.casefold()


def spawn_count(text: str, *, fallback: int, upper: int) -> int:
    """Parse a spawn field the same way it is saved for launch."""
    try:
        raw = str(text).strip()
        value = int(raw) if raw else 0
    except ValueError:
        return fallback
    return max(0, min(upper, value))


def _clamp_role_pool(models, skins) -> tuple[set[str], set[str], bool]:
    """Return (models, skins, trimmed). Oversized pools collapse to male/grunt."""
    models = {str(m) for m in (models or []) if str(m).strip()}
    skins = {str(s) for s in (skins or []) if str(s).strip()}
    if len(models) <= MAX_SAVED_ROLE_MODELS and len(skins) <= MAX_SAVED_ROLE_SKINS:
        return models, skins, False
    return {'male'}, {'male/grunt'}, True


def controls_image_path() -> Path:
    if getattr(sys, 'frozen', False):
        return Path(getattr(sys, '_MEIPASS', Path(sys.executable).parent)) / 'default_controls.png'
    return Path(__file__).resolve().parent / 'default_controls.png'


def load_controls_photo():
    path = controls_image_path()
    if not path.is_file():
        return None
    try:
        photo = tk.PhotoImage(file=str(path))
    except tk.TclError:
        return None
    if photo.width() > 760:
        photo = photo.subsample(2, 2)
    return photo


class ControlsIntroDialog:
    """One-time explanation of the P key. Closing it lets the update offer run."""

    def __init__(self, app, on_close=None):
        self.app = app
        self.on_close = on_close
        self._closed = False
        win = tk.Toplevel(app)
        self.window = win
        win.title('Pocket Controls')
        win.configure(bg=BG)
        win.transient(app)
        win.grab_set()
        win.resizable(False, False)
        win.protocol('WM_DELETE_WINDOW', self._close)
        self._photo = load_controls_photo()
        if self._photo is not None:
            tk.Label(win, image=self._photo, bg=BG).pack(anchor='n', padx=18, pady=(16, 8))
        else:
            tk.Label(win, text='Default Controls', bg=BG, fg=INK,
                     font=('Segoe UI Semibold', 16)).pack(anchor='n', pady=(16, 8))
        tk.Label(
            win,
            text='You can enjoy PocketBot with only the P key. Press P to recall and deploy all of your bots.',
            bg=BG, fg=INK, justify='left', wraplength=680,
            font=('Segoe UI', 12),
        ).pack(anchor='w', padx=18, pady=(0, 8))
        tk.Label(
            win,
            text=(
                'Tether length is how far your bots will wander. Change it with the + and - keys.\n'
                'You can change these controls in the Pocket Controls tab.'
            ),
            bg=BG, fg=MUTED, justify='left', wraplength=680,
            font=('Segoe UI', 9),
        ).pack(anchor='w', padx=18, pady=(0, 12))
        ttk.Button(win, text='Got it', style='Accent.TButton', command=self._close).pack(
            anchor='e', padx=18, pady=(0, 16))
        win.update_idletasks()
        win.geometry(f'+{app.winfo_rootx() + 60}+{app.winfo_rooty() + 40}')

    def _close(self):
        if self._closed:
            return
        self._closed = True
        self.app.lib.state['controls_intro_seen'] = 1
        try:
            self.app.lib.save()
        except OSError:
            pass
        try:
            self.window.destroy()
        except tk.TclError:
            pass
        if self.on_close:
            self.on_close()


class PocketBotTab:
    def __init__(self, app, parent, *, show_chrome: bool = True):
        self.app = app
        self.parent = parent
        self.show_chrome = show_chrome
        self.data_dir = app.lib.state_path.parent
        self.prefs = load_prefs(self.data_dir)
        self._prefs_trimmed = self._sanitize_prefs_pools()
        self.loadouts = LoadoutDocument()
        self.companions: list[Bot] = []
        self.rescue_bots: list[Bot] = []
        self.enemy_bots: list[Bot] = []
        self.installed_skins: list[str] = []
        self.rescue_maps: set[str] = set()
        self._selected_map = ''
        self._icon_photo = None
        self._ready = False
        self._files_loading = False
        self._load_gen = 0
        self._skin_gen = 0
        self._skin_done = None
        self._file_callbacks: list = []
        self._save_prefs_after = None
        self._campaign_watch = None  # freeplay map-clear progress watch
        scope = normalize_scope_label(self.data_dir, self.prefs.get('companion_scope'), 'squad')
        self.prefs['companion_scope'] = scope
        self._last_scope = {
            'squad': scope,
            'rescue': normalize_scope_label(self.data_dir, self.prefs.get('rescue_scope'), 'rescue'),
            'enemy': normalize_scope_label(self.data_dir, self.prefs.get('enemy_scope'), 'enemy'),
        }
        self.mod_var = tk.StringVar(value='pocketbot')
        self._build()
        self._load_companions()
        # Defer PAK/skin scans until the window has painted / this tab is opened.
        self._apply_prefs_to_vars()
        self.refresh_companions()
        # Restored preset labels do not fire <<ComboboxSelected>> — load rosters now.
        self._ensure_role_presets_loaded()
        for role in ('squad', 'rescue', 'enemy'):
            self._update_role_visibility(role)
            self._refresh_role(role)
            panel = self.panels.get(role)
            if panel is not None:
                panel.begin_loading('Loading skins…')
        if self._prefs_trimmed:
            try:
                self.app.status(
                    'PocketBot: cleared oversized rescue/enemy Select-all pools '
                    '(they were freezing the UI). Re-pick a smaller set.')
            except Exception:
                pass

    def ensure_ready(self, on_done=None):
        """Read campaign maps and skins once the game path is known.

        Opening on Campaign Coop calls this while the window is still being
        built, before saved settings restore the game executable. Marking that
        attempt done left the campaign map list empty. The maps box keeps its
        spinner until a later call actually reads loadouts.cfg.
        """
        if self._ready:
            if on_done:
                on_done()
            return
        if self._files_loading:
            if on_done:
                self._file_callbacks.append(on_done)
            return
        exe = self.app.vars.get('exe')
        if exe is None or not Path(exe.get().strip()).is_file():
            if on_done:
                on_done()
            return
        if on_done:
            self._file_callbacks.append(on_done)
        self._start_file_load()

    def release_loading(self):
        """Drop the spinners when there is no game folder to read."""
        if self._files_loading:
            return
        self._maps_cover.hide()
        for panel in self.panels.values():
            panel.end_loading()

    def _build(self):
        self._init_vars()
        if isinstance(self.parent, ttk.Notebook):
            notebook = self.parent
            host = None
        else:
            host = ttk.Frame(self.parent)
            host.pack(fill='both', expand=True, padx=18, pady=14)
            if self.show_chrome:
                top = ttk.Frame(host)
                top.pack(fill='x', pady=(0, 10))
                tk.Label(top, text='POCKETBOT CAMPAIGN', bg=BG, fg=TEAL,
                         font=('Segoe UI Semibold', 18)).pack(side='left')
                ttk.Button(top, text='LAUNCH POCKETBOT  ▶', style='Accent.TButton',
                           command=self.launch).pack(side='right')
            tk.Label(host,
                     text='Config + launch only. Uses a separate PocketBot mod folder (not your Ultra DM mod). '
                          'Writes eu_pocketbot.cfg, and optionally loadouts.cfg / bots.cfg with backups. '
                          'Requires KMQuake2 (kmquake2.exe) — Yamagi/yquake2 usually crashes with this DLL.',
                     bg=BG, fg=MUTED, wraplength=1200, justify='left').pack(anchor='w', pady=(0, 10))
            if self.show_chrome:
                mod_row = ttk.Frame(host)
                mod_row.pack(fill='x', pady=(0, 10))
                ttk.Label(mod_row, text='MOD  pocketbot').pack(side='left')
            notebook = ttk.Notebook(host)
            notebook.pack(fill='both', expand=True)

        self.campaign_page = ttk.Frame(notebook)
        self.squad_page = ttk.Frame(notebook)
        self.rescue_page = ttk.Frame(notebook)
        self.enemy_page = ttk.Frame(notebook)
        self.controls_page = ttk.Frame(notebook)
        notebook.add(self.campaign_page, text='  CAMPAIGN  ')
        notebook.add(self.squad_page, text='  SQUAD COMPANIONS (0)  ')
        notebook.add(self.rescue_page, text='  RESCUE BOTS (0)  ')
        notebook.add(self.enemy_page, text='  ENEMY BOTS (0)  ')
        notebook.add(self.controls_page, text='  POCKET CONTROLS  ')
        self.notebook = notebook

        self._build_campaign_page(self.campaign_page)
        self._build_squad_page(self.squad_page)
        self._build_rescue_page(self.rescue_page)
        self._build_enemy_page(self.enemy_page)
        self._build_controls_page(self.controls_page)

    def _init_vars(self):
        skill_val = clamp_skill(self.prefs.get('skill', 1))
        self.skill_var = tk.StringVar(value=DIFFICULTY_LABELS[skill_val])
        self.squad_skill_var = tk.StringVar(
            value=DIFFICULTY_LABELS[clamp_skill(self.prefs.get('pb_squad_skill', skill_val))])
        self.rescue_skill_var = tk.StringVar(
            value=DIFFICULTY_LABELS[clamp_skill(self.prefs.get('pb_rescue_skill', skill_val))])
        self.enemy_skill_var = tk.StringVar(
            value=DIFFICULTY_LABELS[clamp_skill(self.prefs.get('pb_enemy_skill', 0), 0)])
        self.apply_loadouts_var = tk.IntVar(value=1 if int(self.prefs.get('apply_loadouts', 1)) else 0)
        self.friendly_fire_var = tk.IntVar(value=int(self.prefs.get('friendly_fire', 0)))
        self.no_falling_var = tk.IntVar(value=int(self.prefs.get('no_falling_damage', 0)))
        self.no_handgrenade_var = tk.IntVar(value=1 if int(self.prefs.get('pb_no_handgrenade', 0) or 0) else 0)
        self.maxclients_var = tk.StringVar(value=str(self.prefs.get('maxclients', 32)))
        self.free_clients_var = tk.StringVar(value=str(self.prefs.get('bot_free_clients', 1)))
        self.max_deployed_squad_var = tk.StringVar(
            value=str(self.prefs.get('pb_max_deployed_squad', 0)))
        self.max_deployed_rescue_var = tk.StringVar(
            value=str(self.prefs.get('pb_max_deployed_rescue', 10)))
        self.leash_var = tk.StringVar(value=str(self.prefs.get('pb_leash_level', 3)))
        self.breach_var = tk.StringVar(value=str(self.prefs.get('pb_tether_breach_time', 7)))
        self.rescue_enabled_var = tk.IntVar(value=1 if int(self.prefs.get('pb_rescue', 1) or 0) else 0)
        self.bot_rescue_var = tk.IntVar(value=1 if int(self.prefs.get('pb_bot_rescue', 0) or 0) else 0)
        self.lives_var = tk.StringVar(value=str(self.prefs.get('pb_rescue_lives', 1)))
        self.rhealth_var = tk.StringVar(value=str(self.prefs.get('pb_rescue_health', 100)))
        self.inject_min_var = tk.StringVar(value=str(self.prefs.get('pb_rescue_inject_min', 3)))
        self.bot_num_var = tk.StringVar(value=str(self.prefs.get('bot_num', 3)))
        self.enemy_num_var = tk.StringVar(value=str(self.prefs.get('pb_enemy_num', 10)))
        self.enemy_leash_var = tk.StringVar(value=str(self.prefs.get('pb_enemy_leash', 2)))
        self.enemy_lives_var = tk.StringVar(value=str(self.prefs.get('pb_enemy_lives', 3)))
        self.enemy_health_var = tk.StringVar(value=str(self.prefs.get('pb_enemy_health', 50)))
        self.enemy_pickup_var = tk.IntVar(value=1 if int(self.prefs.get('pb_enemy_pickup', 0) or 0) else 0)
        self.scope_var = tk.StringVar(
            value=normalize_scope_label(self.data_dir, self.prefs.get('companion_scope'), 'squad'))
        self.rescue_scope_var = tk.StringVar(
            value=normalize_scope_label(self.data_dir, self.prefs.get('rescue_scope'), 'rescue'))
        self.enemy_scope_var = tk.StringVar(
            value=normalize_scope_label(self.data_dir, self.prefs.get('enemy_scope'), 'enemy'))
        self.include_ctf_var = tk.IntVar(value=int(
            self.prefs.get('include_ctf_by_default', self.prefs.get('include_ctf_skins', 0))))
        self._bind_vars = {
            pref_key: tk.StringVar(value=normalize_bind_key(
                self.prefs.get(pref_key, default), default))
            for pref_key, default, _command, _section, _label in BIND_ACTIONS
        }
        retired = self.prefs.get('bind_keys_retired') or []
        self._bind_retired = set(retired) if isinstance(retired, (list, tuple)) else set()
        self._selected_models: set[str] = set(self.prefs.get('companion_models') or [])
        self._selected_skins: set[str] = set(self.prefs.get('companion_skins') or [])
        self._rescue_models: set[str] = set(self.prefs.get('rescue_models') or [])
        self._rescue_skins: set[str] = set(self.prefs.get('rescue_skins') or [])
        self._enemy_models: set[str] = set(self.prefs.get('enemy_models') or [])
        self._enemy_skins: set[str] = set(self.prefs.get('enemy_skins') or [])
        self.lo_health = tk.StringVar(value='100')
        self.lo_carry = tk.StringVar(value='')
        self.lo_enemy_global = tk.BooleanVar(value=True)
        self.lo_enemy_count = tk.StringVar(value='0')
        self.lo_enemy_leash = tk.StringVar(value='')
        self.lo_enemy_lives = tk.StringVar(value='')
        self.lo_enemy_health = tk.StringVar(value='')
        self.lo_enemy_pickup = tk.StringVar(value='Global')
        self._lo_enabled: dict[str, tk.BooleanVar] = {}
        self._lo_amounts: dict[str, tk.StringVar] = {}
        self._lo_extras: list[LoadoutItem] = []
        self._elo_enabled: dict[str, tk.BooleanVar] = {}
        self._elo_amounts: dict[str, tk.StringVar] = {}
        self._elo_extras: list[LoadoutItem] = []
        self._glo_enabled: dict[str, tk.BooleanVar] = {}
        self._glo_amounts: dict[str, tk.StringVar] = {}
        self._glo_extras: list[LoadoutItem] = []
        self._enemy_scenario_widgets: list = []
        self._lo_loading = False
        self._updating_skins = False
        self.panels: dict[str, BotSelectionPanel] = {}

    def _sanitize_prefs_pools(self) -> bool:
        """Drop Select-all mega-pools that previously crashed the checklist UI."""
        trimmed = False
        for model_key, skin_key in (
            ('companion_models', 'companion_skins'),
            ('rescue_models', 'rescue_skins'),
            ('enemy_models', 'enemy_skins'),
        ):
            models, skins, hit = _clamp_role_pool(
                self.prefs.get(model_key), self.prefs.get(skin_key))
            if hit:
                self.prefs[model_key] = sorted(models)
                self.prefs[skin_key] = sorted(skins)
                trimmed = True
        if trimmed:
            try:
                save_prefs(self.data_dir, self.prefs)
            except OSError:
                pass
        return trimmed

    def _skill_row(self, parent, label: str, var: tk.StringVar, *, hint: str = ''):
        tk.Label(parent, text=label, bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(10, 4))
        row = ttk.Frame(parent, style='Panel.TFrame')
        row.pack(fill='x', padx=12, pady=(0, 4))
        ttk.Combobox(row, textvariable=var, values=list(DIFFICULTY_LABELS),
                     state='readonly', width=18).pack(side='left')
        if hint:
            tk.Label(parent, text=hint, bg=PANEL, fg=MUTED, wraplength=420, justify='left').pack(
                anchor='w', padx=12, pady=(0, 8))

    def _load_controls_photo(self):
        return load_controls_photo()

    def _on_bind_key(self, event, pref_key: str):
        if getattr(event, 'keysym', '') == 'Escape':
            event.widget.master.focus_set()
            return 'break'
        name = quake_key_from_event(event)
        if not name:
            return 'break'
        var = self._bind_vars[pref_key]
        previous = normalize_bind_key(var.get(), '')
        if previous and previous != name:
            self._bind_retired.add(previous)
            if pref_key == 'bind_leash_up' and previous == '+':
                self._bind_retired.add('=')
        for other_key, other in self._bind_vars.items():
            if other_key != pref_key and normalize_bind_key(other.get(), '') == name:
                other.set('')
        var.set(name)
        self.save_prefs()
        return 'break'

    def _reset_binds(self):
        for pref_key, default, _command, _section, _label in BIND_ACTIONS:
            previous = normalize_bind_key(self._bind_vars[pref_key].get(), '')
            if previous and previous != default:
                self._bind_retired.add(previous)
            if pref_key == 'bind_leash_up' and previous == '+' and default != '+':
                self._bind_retired.add('=')
            self._bind_vars[pref_key].set(default)
        self.save_prefs()

    def _build_controls_page(self, page: ttk.Frame):
        outer = ttk.Frame(page)
        outer.pack(fill='both', expand=True, padx=14, pady=12)
        body = ttk.Frame(outer)
        body.pack(fill='both', expand=True)
        body.columnconfigure(0, weight=3)
        body.columnconfigure(1, weight=2, minsize=300)
        body.rowconfigure(0, weight=1)

        picture = ttk.Frame(body, style='Panel.TFrame')
        picture.grid(row=0, column=0, sticky='nsew', padx=(0, 10))
        self._controls_photo = self._load_controls_photo()
        if self._controls_photo is not None:
            tk.Label(picture, image=self._controls_photo, bg=PANEL).pack(anchor='n', pady=(12, 12))
        else:
            tk.Label(picture, text='Default Controls', bg=PANEL, fg=INK,
                     font=('Segoe UI Semibold', 16)).pack(anchor='n', pady=(14, 8))
            tk.Label(picture, text='The default-controls picture is not in the launcher folder.',
                     bg=PANEL, fg=MUTED, wraplength=420, justify='left').pack(anchor='n', padx=16)

        remap = ttk.Frame(body, style='Panel.TFrame')
        remap.grid(row=0, column=1, sticky='nsew')
        tk.Label(remap, text='Customize Pocket Controls', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(12, 4))
        tk.Label(remap, text='Click a field, then press the key you want. Escape cancels.',
                 bg=PANEL, fg=MUTED, wraplength=320, justify='left').pack(anchor='w', padx=12, pady=(0, 8))
        seen_section = ''
        for pref_key, _default, _command, section, label in BIND_ACTIONS:
            if section != seen_section:
                seen_section = section
                tk.Label(remap, text=section, bg=PANEL, fg=INK,
                         font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(10, 4))
            row = ttk.Frame(remap, style='Panel.TFrame')
            row.pack(fill='x', padx=12, pady=2)
            ttk.Label(row, text=label, style='PanelMuted.TLabel').pack(side='left')
            entry = ttk.Entry(row, textvariable=self._bind_vars[pref_key], width=14, justify='center')
            entry.pack(side='right')
            entry.bind('<KeyPress>', lambda event, key=pref_key: self._on_bind_key(event, key))
            entry.bind('<Button-2>', lambda event, key=pref_key: self._on_bind_key(event, key))
            entry.bind('<Button-3>', lambda event, key=pref_key: self._on_bind_key(event, key))
            entry.bind('<MouseWheel>', lambda event, key=pref_key: self._on_bind_key(event, key))
        ttk.Button(remap, text='Reset to defaults', command=self._reset_binds).pack(
            anchor='w', padx=12, pady=(16, 12))

    def _build_campaign_page(self, page: ttk.Frame):
        outer = ttk.Frame(page)
        outer.pack(fill='both', expand=True, padx=14, pady=12)
        body = ttk.Frame(outer)
        body.pack(fill='both', expand=True)
        body.columnconfigure(0, weight=2, minsize=280)
        body.columnconfigure(1, weight=3, minsize=320)
        body.columnconfigure(2, weight=2, minsize=240)
        body.rowconfigure(0, weight=1)

        maps_panel = ttk.Frame(body, style='Panel.TFrame')
        maps_panel.grid(row=0, column=0, sticky='nsew', padx=(0, 10))
        self._skill_row(
            maps_panel, 'CAMPAIGN DIFFICULTY', self.skill_var,
            hint='Strogg monsters / map spawn difficulty only. Bot combat skill lives on the Squad, Rescue, and Enemy tabs.')
        ttk.Checkbutton(
            maps_panel, text='Use map loadouts',
            variable=self.apply_loadouts_var,
            style='Panel.TCheckbutton',
            command=self.save_prefs,
        ).pack(anchor='w', padx=12, pady=(0, 2))
        tk.Label(
            maps_panel,
            text='On: each map starts from its kit, and a new gun stays on later maps. Off: start with the blaster and keep only weapons you pick up. Dying puts back the kit you entered the map with.',
            bg=PANEL, fg=MUTED, wraplength=420, justify='left',
        ).pack(anchor='w', padx=12, pady=(0, 8))
        tk.Label(maps_panel, text='CAMPAIGN MAPS', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(0, 4))
        tk.Label(maps_panel, text='★ chapter start (carry 0)   † has rescuable soldiers',
                 bg=PANEL, fg=MUTED).pack(anchor='w', padx=12, pady=(0, 6))
        tree_host = ttk.Frame(maps_panel, style='Panel.TFrame')
        tree_host.pack(fill='both', expand=True, padx=10, pady=(0, 10))
        self.map_tree = ttk.Treeview(tree_host, show='tree', selectmode='browse', height=18)
        self.map_tree.pack(fill='both', expand=True)
        self.map_tree.bind('<<TreeviewSelect>>', self._on_map_select)
        self._maps_cover = LoadingCover(tree_host, 'Loading maps…')
        self._maps_cover.show()

        lo_panel = ttk.Frame(body, style='Panel.TFrame')
        lo_panel.grid(row=0, column=1, sticky='nsew', padx=(0, 10))
        loadout_head = ttk.Frame(lo_panel, style='Panel.TFrame')
        loadout_head.pack(fill='x', padx=12, pady=(10, 4))
        tk.Label(loadout_head, text='MAP LOADOUT', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(side='left', anchor='w')
        ttk.Button(loadout_head, text='Save loadouts.cfg', command=self.save_loadouts).pack(side='right')
        ttk.Button(loadout_head, text='Load loadouts.cfg', command=self.reload_loadouts).pack(
            side='right', padx=(0, 6))
        self.loadout_map_label = tk.Label(lo_panel, text='(select a map)', bg=PANEL, fg=MUTED)
        self.loadout_map_label.pack(anchor='w', padx=12)
        form = ttk.Frame(lo_panel, style='Panel.TFrame')
        form.pack(fill='x', padx=12, pady=8)
        ttk.Label(form, text='Health', style='PanelMuted.TLabel').grid(row=0, column=0, sticky='w')
        ttk.Entry(form, textvariable=self.lo_health, width=8).grid(row=0, column=1, sticky='w', padx=6)
        ttk.Label(form, text='Carry / max bots (blank=inherit, 0=chapter)',
                  style='PanelMuted.TLabel').grid(row=1, column=0, sticky='w', pady=(6, 0))
        ttk.Entry(form, textvariable=self.lo_carry, width=8).grid(row=1, column=1, sticky='w', padx=6, pady=(6, 0))
        tk.Label(lo_panel,
                 text='Player kit and, optionally, an enemy scenario for this map. Blank enemy fields inherit the Enemy tab. loadouts.cfg writes on Launch or Save.',
                 bg=PANEL, fg=MUTED, wraplength=360, justify='left').pack(anchor='w', padx=12, pady=(2, 6))
        book = ttk.Notebook(lo_panel)
        book.pack(fill='both', expand=True, padx=8, pady=(0, 8))
        player_tab = ttk.Frame(book)
        enemy_tab = ttk.Frame(book)
        book.add(player_tab, text='Player kit')
        book.add(enemy_tab, text='Enemy bots')
        self._build_loadout_kit_editor(player_tab)
        self.lo_extras_label = tk.Label(player_tab, text='', bg=PANEL, fg=MUTED, wraplength=360, justify='left')
        self.lo_extras_label.pack(anchor='w', padx=12, pady=(4, 8))
        self._build_enemy_scenario_editor(enemy_tab)

        rules = ttk.Frame(body, style='Panel.TFrame')
        rules.grid(row=0, column=2, sticky='nsew')
        tk.Label(rules, text='MATCH RULES', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(10, 6))
        ttk.Checkbutton(rules, text='Friendly fire', variable=self.friendly_fire_var,
                        style='Panel.TCheckbutton').pack(anchor='w', padx=12, pady=3)
        ttk.Checkbutton(rules, text='No falling damage', variable=self.no_falling_var,
                        style='Panel.TCheckbutton').pack(anchor='w', padx=12, pady=3)
        ttk.Checkbutton(rules, text='No throwable grenades', variable=self.no_handgrenade_var,
                        style='Panel.TCheckbutton', command=self.save_prefs).pack(anchor='w', padx=12, pady=3)
        tk.Label(rules,
                 text='Hand grenades cannot be thrown. A kit that includes a grenade launcher still gets grenade ammo.',
                 bg=PANEL, fg=MUTED, wraplength=280, justify='left').pack(anchor='w', padx=12, pady=(0, 4))
        tk.Label(rules, text='CLIENT SLOTS', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(12, 6))
        slots = ttk.Frame(rules, style='Panel.TFrame')
        slots.pack(fill='x', padx=12, pady=(0, 4))
        for i, (label, var) in enumerate((
            ('Max clients (2–64)', self.maxclients_var),
            ('Reserved for humans', self.free_clients_var),
        )):
            ttk.Label(slots, text=label, style='PanelMuted.TLabel').grid(row=i, column=0, sticky='w', pady=3)
            ttk.Entry(slots, textvariable=var, width=8).grid(row=i, column=1, sticky='w', padx=8, pady=3)
        tk.Label(rules,
                 text='Hard bot limit = max clients − reserved seats. Stow does not free a slot.',
                 bg=PANEL, fg=MUTED, wraplength=220, justify='left').pack(anchor='w', padx=12, pady=(4, 8))
        tk.Label(rules, text='Allow-exit and instant items are always on for campaign play.',
                 bg=PANEL, fg=MUTED, wraplength=220, justify='left').pack(anchor='w', padx=12, pady=(0, 12))

    def _role_page_shell(self, page: ttk.Frame) -> tuple[ttk.Frame, ttk.Frame]:
        """Left settings column + right host for BotSelectionPanel."""
        outer = ttk.Frame(page)
        outer.pack(fill='both', expand=True, padx=14, pady=12)
        outer.columnconfigure(0, weight=0, minsize=230)
        outer.columnconfigure(1, weight=1, minsize=420)
        outer.rowconfigure(0, weight=1)
        settings = ttk.Frame(outer, style='Panel.TFrame')
        settings.grid(row=0, column=0, sticky='nsew', padx=(0, 10))
        right = ttk.Frame(outer)
        right.grid(row=0, column=1, sticky='nsew')
        right.columnconfigure(0, weight=1)
        right.rowconfigure(0, weight=1)
        return settings, right

    def _attach_selection_panel(
        self,
        host: ttk.Frame,
        role: str,
        *,
        scope_var: tk.StringVar,
        models: set[str],
        skins: set[str],
        expanded_pref: str,
    ) -> BotSelectionPanel:
        panel = BotSelectionPanel(
            host,
            scope_var=scope_var,
            include_ctf_var=self.include_ctf_var,
            selected_models=models,
            selected_skins=skins,
            on_scope_changed=lambda r=role: self._on_role_scope_changed(r),
            on_models_changed=lambda sel, r=role: self._on_role_models_changed(r, sel),
            on_skins_changed=lambda sel, r=role: self._on_role_skins_changed(r, sel),
            on_include_ctf_changed=self._on_include_ctf_changed,
            on_scan_skins=self.scan_skins,
            on_preset_save=lambda r=role: self._preset_save(r),
            on_preset_save_as=lambda r=role: self._preset_save_as(r),
            on_preset_rename=lambda r=role: self._preset_rename(r),
            on_preset_delete=lambda r=role: self._preset_delete(r),
            on_toggle_bot=lambda idx, r=role: self._toggle_role_bot(r, idx),
            on_select_bot=lambda r=role: self._preview_role_skin(r),
            on_select_all_bots=lambda r=role: self._set_role_bots_enabled(r, True),
            on_unselect_all_bots=lambda r=role: self._set_role_bots_enabled(r, False),
            on_roster_changed=lambda r=role: self._on_role_roster_changed(r),
            roster_expanded=bool(self.prefs.get(expanded_pref, 0)),
        )
        panel.grid(row=0, column=0, sticky='nsew')
        self.panels[role] = panel
        return panel

    def _role_intro(self, parent, title: str, description: str):
        tk.Label(parent, text=title, bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(10, 4))
        tk.Label(parent, text=description, bg=PANEL, fg=MUTED, wraplength=400,
                 justify='left').pack(anchor='w', padx=12, pady=(0, 8))

    def _tether_block(self, parent, level_var: tk.StringVar, note: str):
        """Level plus breach time, same fields on Squad and Enemy bots."""
        tk.Label(parent, text='TETHER', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(8, 6))
        grid = ttk.Frame(parent, style='Panel.TFrame')
        grid.pack(fill='x', padx=12, pady=(0, 10))
        for i, (label, var) in enumerate((
            ('Tether level (1–10)', level_var),
            ('Tether breach seconds', self.breach_var),
        )):
            ttk.Label(grid, text=label, style='PanelMuted.TLabel').grid(row=i, column=0, sticky='w', pady=3)
            ttk.Entry(grid, textvariable=var, width=8).grid(row=i, column=1, sticky='w', padx=8, pady=3)
        tk.Label(parent, text=note, bg=PANEL, fg=MUTED, wraplength=400,
                 justify='left').pack(anchor='w', padx=12, pady=(0, 12))

    def _build_squad_page(self, page: ttk.Frame):
        settings, right = self._role_page_shell(page)
        self._role_intro(
            settings, 'Squad',
            'These bots are your companions throughout the game. They spawn at the beginning '
            'of each level and have unlimited respawns.')
        count_row = ttk.Frame(settings, style='Panel.TFrame')
        count_row.pack(fill='x', padx=12, pady=(0, 8))
        ttk.Label(count_row, text='Bots to spawn', style='PanelMuted.TLabel').pack(anchor='w')
        bot_entry = tk.Entry(count_row, textvariable=self.bot_num_var, width=5,
                             bg=PANEL2, fg=INK, insertbackground=INK, relief='flat',
                             font=('Segoe UI', 12), justify='center')
        bot_entry.pack(anchor='w', pady=(4, 0), ipady=4)
        self.bot_num_var.trace_add('write', lambda *_: self.refresh_companions())
        self.bot_num_var.trace_add('write', lambda *_: self._update_role_tab('squad'))
        ttk.Label(count_row, text='Max deployed (0=unlimited)',
                  style='PanelMuted.TLabel').pack(anchor='w', pady=(10, 0))
        tk.Entry(count_row, textvariable=self.max_deployed_squad_var, width=5,
                 bg=PANEL2, fg=INK, insertbackground=INK, relief='flat',
                 font=('Segoe UI', 12), justify='center').pack(anchor='w', pady=(4, 0), ipady=4)
        tk.Label(settings,
                 text='Extras beyond the deploy cap auto-stow into the pocket.',
                 bg=PANEL, fg=MUTED, wraplength=400, justify='left').pack(anchor='w', padx=12, pady=(4, 4))
        self._skill_row(
            settings, 'Squad skill', self.squad_skill_var,
            hint='How hard your companions fight.')
        self._tether_block(
            settings, self.leash_var, '+ and - adjust the tether in-game.')

        panel = self._attach_selection_panel(
            right, 'squad', scope_var=self.scope_var,
            models=self._selected_models, skins=self._selected_skins,
            expanded_pref='companion_list_expanded')
        # Back-compat aliases used throughout this module.
        self.model_picker = panel.model_picker
        self.skin_picker = panel.skin_picker
        self.bot_list = panel.bot_list
        self.comp_summary = panel.summary
        self.icon_label = panel.icon_label
        self.scope_combo = panel.scope_combo
        self.expand_btn = panel.expand_btn
        self._scan_skins_btn = panel.scan_btn

    def _build_rescue_page(self, page: ttk.Frame):
        settings, right = self._role_page_shell(page)
        self._role_intro(
            settings, 'Rescue bots',
            'Allies you free from prisoners during the level. They fight with limited lives, '
            'and the launcher can add extra rescues on maps that need them.')
        ttk.Checkbutton(
            settings, text='Enable rescue bots', variable=self.rescue_enabled_var,
            style='Panel.TCheckbutton').pack(anchor='w', padx=12, pady=(2, 2))
        tk.Label(
            settings,
            text='Off plays straight squad coop. Map actors and prisoners stay as the '
                 'campaign placed them, and no extra prisoners are added.',
            bg=PANEL, fg=MUTED, wraplength=400, justify='left').pack(anchor='w', padx=12, pady=(0, 4))
        ttk.Checkbutton(
            settings, text='Allow bots to free prisoners', variable=self.bot_rescue_var,
            style='Panel.TCheckbutton').pack(anchor='w', padx=12, pady=(2, 2))
        tk.Label(
            settings,
            text='Companions and already-freed rescues walk to captives and free them. '
                 'You can still free prisoners yourself either way.',
            bg=PANEL, fg=MUTED, wraplength=400, justify='left').pack(anchor='w', padx=12, pady=(0, 4))
        top = ttk.Frame(settings, style='Panel.TFrame')
        top.pack(fill='x', padx=12, pady=(10, 4))
        ttk.Label(top, text='Min rescues per level', style='PanelMuted.TLabel').grid(
            row=0, column=0, sticky='w', pady=3)
        ttk.Entry(top, textvariable=self.inject_min_var, width=8).grid(
            row=0, column=1, sticky='w', padx=8, pady=3)
        self.inject_min_var.trace_add('write', lambda *_: self._update_role_tab('rescue'))
        self._skill_row(
            settings, 'Rescue skill', self.rescue_skill_var,
            hint='How hard freed prisoners fight once they join.')
        tk.Label(settings, text='RESCUE RULES', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(8, 6))
        grid = ttk.Frame(settings, style='Panel.TFrame')
        grid.pack(fill='x', padx=12, pady=(0, 8))
        for i, (label, var) in enumerate((
            ('Rescue lives (0=unlimited)', self.lives_var),
            ('Rescue health (0=invuln, max 9999)', self.rhealth_var),
            ('Max deployed (0=unlimited)', self.max_deployed_rescue_var),
        )):
            ttk.Label(grid, text=label, style='PanelMuted.TLabel').grid(row=i, column=0, sticky='w', pady=3)
            ttk.Entry(grid, textvariable=var, width=8).grid(row=i, column=1, sticky='w', padx=8, pady=3)
        tk.Label(settings,
                 text='Appearance comes from the preset menu: Quake2 defaults (stock soldier), '
                      'Select by model, or a saved *_bots.cfg.',
                 bg=PANEL, fg=MUTED, wraplength=400, justify='left').pack(anchor='w', padx=12, pady=(0, 12))

        panel = self._attach_selection_panel(
            right, 'rescue', scope_var=self.rescue_scope_var,
            models=self._rescue_models, skins=self._rescue_skins,
            expanded_pref='rescue_list_expanded')
        self.rescue_model_picker = panel.model_picker
        self.rescue_skin_picker = panel.skin_picker
        self.rescue_summary = panel.summary

    def _build_enemy_page(self, page: ttk.Frame):
        settings, right = self._role_page_shell(page)
        self._role_intro(
            settings, 'Enemy bots',
            'Hostile bots that fight you and your squad. Count, tether, lives, and health '
            'here apply when a map does not set its own enemy block.')
        grid = ttk.Frame(settings, style='Panel.TFrame')
        grid.pack(fill='x', padx=12, pady=(0, 8))
        for i, (label, var) in enumerate((
            ('Enemy count (0=none)', self.enemy_num_var),
            ('Lives (0=unlimited)', self.enemy_lives_var),
            ('Health (0=invuln, max 9999)', self.enemy_health_var),
        )):
            ttk.Label(grid, text=label, style='PanelMuted.TLabel').grid(row=i, column=0, sticky='w', pady=3)
            ttk.Entry(grid, textvariable=var, width=8).grid(row=i, column=1, sticky='w', padx=8, pady=3)
        self.enemy_num_var.trace_add('write', lambda *_: self._update_role_tab('enemy'))
        self._skill_row(
            settings, 'Enemy skill', self.enemy_skill_var,
            hint='How hard the hostile bots fight.')
        self._tether_block(
            settings, self.enemy_leash_var,
            'Breach seconds are the same timer as Squad. + and - in-game change the Squad tether.')
        ttk.Checkbutton(
            settings, text='Pick up weapons and items',
            variable=self.enemy_pickup_var, style='Panel.TCheckbutton',
        ).pack(anchor='w', padx=12, pady=(0, 4))
        tk.Label(settings,
                 text='Fallback when a map does not define its own enemy block. '
                      'The fallback weapon kit is the [enemy] section on the Campaign tab.',
                 bg=PANEL, fg=MUTED, wraplength=400, justify='left').pack(anchor='w', padx=12, pady=(0, 6))
        tk.Label(settings,
                 text='Spawns dormant in the last room before a far exit (near Strogg, '
                      'not inside elevators/portals). Same tether levels as squad '
                      '(level × 200). Wake when you or squad enter their tether or shoot them. '
                      'Allies with Strogg. Uses enemy_bots.cfg when enabled.',
                 bg=PANEL, fg=MUTED, wraplength=400, justify='left').pack(anchor='w', padx=12, pady=(0, 12))

        panel = self._attach_selection_panel(
            right, 'enemy', scope_var=self.enemy_scope_var,
            models=self._enemy_models, skins=self._enemy_skins,
            expanded_pref='enemy_list_expanded')
        self.enemy_model_picker = panel.model_picker
        self.enemy_skin_picker = panel.skin_picker
        self.enemy_summary = panel.summary

    def mod_choices(self) -> list[str]:
        return ['pocketbot']

    def _apply_prefs_to_vars(self):
        self.mod_var.set('pocketbot')
        skill_val = clamp_skill(self.prefs.get('skill', 1))
        self.skill_var.set(DIFFICULTY_LABELS[skill_val])
        self.squad_skill_var.set(DIFFICULTY_LABELS[clamp_skill(self.prefs.get('pb_squad_skill', skill_val))])
        self.rescue_skill_var.set(DIFFICULTY_LABELS[clamp_skill(self.prefs.get('pb_rescue_skill', skill_val))])
        self.enemy_skill_var.set(DIFFICULTY_LABELS[clamp_skill(self.prefs.get('pb_enemy_skill', 0), 0)])
        self.enemy_num_var.set(str(self.prefs.get('pb_enemy_num', 10)))
        self.enemy_leash_var.set(str(self.prefs.get('pb_enemy_leash', 2)))
        self.enemy_lives_var.set(str(self.prefs.get('pb_enemy_lives', 3)))
        self.enemy_health_var.set(str(self.prefs.get('pb_enemy_health', 50)))
        self.enemy_pickup_var.set(1 if int(self.prefs.get('pb_enemy_pickup', 0) or 0) else 0)
        self.apply_loadouts_var.set(1 if int(self.prefs.get('apply_loadouts', 1)) else 0)
        self.friendly_fire_var.set(int(self.prefs.get('friendly_fire', 0)))
        self.no_falling_var.set(int(self.prefs.get('no_falling_damage', 0)))
        self.no_handgrenade_var.set(1 if int(self.prefs.get('pb_no_handgrenade', 0) or 0) else 0)
        self.maxclients_var.set(str(self.prefs.get('maxclients', 32)))
        self.free_clients_var.set(str(self.prefs.get('bot_free_clients', 1)))
        self.max_deployed_squad_var.set(str(self.prefs.get('pb_max_deployed_squad', 0)))
        self.max_deployed_rescue_var.set(str(self.prefs.get('pb_max_deployed_rescue', 10)))
        self.bot_num_var.set(str(self.prefs.get('bot_num', 3)))
        self.leash_var.set(str(self.prefs.get('pb_leash_level', 3)))
        self.breach_var.set(str(self.prefs.get('pb_tether_breach_time', 7)))
        self.rescue_enabled_var.set(1 if int(self.prefs.get('pb_rescue', 1) or 0) else 0)
        self.bot_rescue_var.set(1 if int(self.prefs.get('pb_bot_rescue', 0) or 0) else 0)
        self.lives_var.set(str(self.prefs.get('pb_rescue_lives', 1)))
        self.rhealth_var.set(str(self.prefs.get('pb_rescue_health', 100)))
        self.inject_min_var.set(str(self.prefs.get('pb_rescue_inject_min', 3)))
        self.include_ctf_var.set(int(
            self.prefs.get('include_ctf_by_default', self.prefs.get('include_ctf_skins', 0))))
        for pref_key, default, _command, _section, _label in BIND_ACTIONS:
            self._bind_vars[pref_key].set(normalize_bind_key(
                self.prefs.get(pref_key, default), default))
        for role, key in (
            ('squad', 'companion_scope'),
            ('rescue', 'rescue_scope'),
            ('enemy', 'enemy_scope'),
        ):
            scope = normalize_scope_label(self.data_dir, self.prefs.get(key), role)
            self._role_scope_var(role).set(scope)
            self._last_scope[role] = scope
        self._selected_models = set(self.prefs.get('companion_models') or [])
        self._selected_skins = set(self.prefs.get('companion_skins') or [])
        self._rescue_models = set(self.prefs.get('rescue_models') or [])
        self._rescue_skins = set(self.prefs.get('rescue_skins') or [])
        self._enemy_models = set(self.prefs.get('enemy_models') or [])
        self._enemy_skins = set(self.prefs.get('enemy_skins') or [])
        for role, models, skins, exp_key in (
            ('squad', self._selected_models, self._selected_skins, 'companion_list_expanded'),
            ('rescue', self._rescue_models, self._rescue_skins, 'rescue_list_expanded'),
            ('enemy', self._enemy_models, self._enemy_skins, 'enemy_list_expanded'),
        ):
            panel = self.panels.get(role)
            if not panel:
                continue
            panel.model_picker.set_selected(models)
            panel.skin_picker.set_selected(skins)
            panel.bot_list.set_expanded(bool(self.prefs.get(exp_key, 0)))
            self._refresh_scope_choices(role)
            self._update_role_visibility(role)
        self._refresh_rescue_summary()
        self._refresh_enemy_summary()

    def requested_bot_num(self) -> int:
        return spawn_count(self.bot_num_var.get(), fallback=0, upper=32)

    def collect_prefs(self) -> dict:
        prefs = dict(DEFAULT_PREFS)
        prefs.update(self.prefs)
        prefs['pocketbot_mod'] = 'pocketbot'
        prefs['skill'] = skill_from_label(self.skill_var.get())
        prefs['pb_squad_skill'] = skill_from_label(self.squad_skill_var.get())
        prefs['pb_rescue_skill'] = skill_from_label(self.rescue_skill_var.get())
        prefs['pb_enemy_skill'] = skill_from_label(self.enemy_skill_var.get())
        prefs['pb_enemy_num'] = spawn_count(self.enemy_num_var.get(), fallback=0, upper=16)
        try:
            prefs['pb_enemy_leash'] = max(1, min(10, int(self.enemy_leash_var.get() or 3)))
        except ValueError:
            prefs['pb_enemy_leash'] = 3
        try:
            prefs['pb_enemy_lives'] = max(0, min(99, int(self.enemy_lives_var.get() or 1)))
        except ValueError:
            prefs['pb_enemy_lives'] = 1
        try:
            prefs['pb_enemy_health'] = max(0, min(9999, int(self.enemy_health_var.get() or 100)))
        except ValueError:
            prefs['pb_enemy_health'] = 100
        prefs['pb_enemy_pickup'] = 1 if self.enemy_pickup_var.get() else 0
        prefs['apply_loadouts'] = 1 if self.apply_loadouts_var.get() else 0
        prefs['friendly_fire'] = 1 if self.friendly_fire_var.get() else 0
        prefs['no_falling_damage'] = 1 if self.no_falling_var.get() else 0
        prefs['pb_no_handgrenade'] = 1 if self.no_handgrenade_var.get() else 0
        try:
            prefs['maxclients'] = max(2, min(64, int(self.maxclients_var.get() or 32)))
        except ValueError:
            prefs['maxclients'] = 32
        try:
            prefs['bot_free_clients'] = max(1, min(16, int(self.free_clients_var.get() or 1)))
        except ValueError:
            prefs['bot_free_clients'] = 1
        try:
            prefs['pb_max_deployed_squad'] = max(0, min(32, int(self.max_deployed_squad_var.get() or 0)))
        except ValueError:
            prefs['pb_max_deployed_squad'] = 0
        try:
            prefs['pb_max_deployed_rescue'] = max(0, min(32, int(self.max_deployed_rescue_var.get() or 10)))
        except ValueError:
            prefs['pb_max_deployed_rescue'] = 10
        prefs['bot_num'] = self.requested_bot_num()
        prefs['pb_leash_level'] = int(self.leash_var.get() or 3)
        prefs['pb_tether_breach_time'] = int(self.breach_var.get() or 7)
        prefs['pb_rescue'] = 1 if self.rescue_enabled_var.get() else 0
        prefs['pb_bot_rescue'] = 1 if self.bot_rescue_var.get() else 0
        prefs['pb_rescue_lives'] = int(self.lives_var.get() or 1)
        prefs['pb_rescue_health'] = max(0, min(9999, int(self.rhealth_var.get() or 100)))
        prefs['pb_rescue_inject_min'] = spawn_count(self.inject_min_var.get(), fallback=3, upper=16)
        rescue_scope = self.rescue_scope_var.get()
        if rescue_scope == SCOPE_Q2_DEFAULTS:
            prefs['pb_rescue_mode'] = 'soldier'
            prefs['pb_rescue_skins'] = 'male/grunt'
            prefs['pb_rescue_names'] = ''  # DLL built-in callsigns
        elif rescue_scope == SCOPE_BY_MODEL:
            prefs['pb_rescue_mode'] = 'fun'
            pool = sorted(self._rescue_skins)
            prefs['pb_rescue_skins'] = sanitize_skin_list(';'.join(pool) if pool else 'male/grunt')
            prefs['pb_rescue_names'] = ''  # skins only; DLL callsigns
        else:
            prefs['pb_rescue_mode'] = 'fun'
            enabled = [b for b in self.rescue_bots if b.enabled]
            pool = [b.skin for b in enabled]
            prefs['pb_rescue_skins'] = sanitize_skin_list(';'.join(pool) if pool else 'male/grunt')
            # Use roster names so we don't fall through to built-in "Blake"/etc.
            names = [b.name.strip() for b in enabled if b.name and b.name.strip()]
            prefs['pb_rescue_names'] = ';'.join(names[:48])
        # KMQuake2 falls back to male/grunt when pcx/icon/tris/weapon are missing
        # (e.g. preset row barny/barny — only pine.pcx exists). Repair the pool.
        try:
            exe = Path(self.app.vars['exe'].get().strip())
            mod = 'pocketbot'
            if exe.is_file() and prefs.get('pb_rescue_mode') == 'fun':
                raw_pool = [p for p in str(prefs.get('pb_rescue_skins', '')).split(';') if p.strip()]
                fixed = coerce_skin_list(exe.parent, mod, raw_pool)
                if fixed:
                    prefs['pb_rescue_skins'] = sanitize_skin_list(';'.join(fixed))
                elif raw_pool:
                    prefs['pb_rescue_skins'] = 'male/grunt'
        except (OSError, ValueError, TypeError, tk.TclError):
            pass
        if self._selected_map:
            prefs['map'] = self._selected_map
        prefs['companion_scope'] = self.scope_var.get()
        prefs['rescue_scope'] = rescue_scope
        prefs['enemy_scope'] = self.enemy_scope_var.get()
        prefs['companion_models'] = sorted(self._selected_models)
        prefs['companion_skins'] = sorted(self._selected_skins)
        prefs['rescue_models'] = sorted(self._rescue_models)
        prefs['rescue_skins'] = sorted(self._rescue_skins)
        prefs['enemy_models'] = sorted(self._enemy_models)
        prefs['enemy_skins'] = sorted(self._enemy_skins)
        prefs['companion_list_expanded'] = 1 if self.panels['squad'].bot_list.expanded else 0
        prefs['rescue_list_expanded'] = 1 if self.panels['rescue'].bot_list.expanded else 0
        prefs['enemy_list_expanded'] = 1 if self.panels['enemy'].bot_list.expanded else 0
        prefs['include_ctf_by_default'] = 1 if self.include_ctf_var.get() else 0
        current_keys = set()
        for pref_key, default, _command, _section, _label in BIND_ACTIONS:
            key = normalize_bind_key(self._bind_vars[pref_key].get(), default)
            prefs[pref_key] = key
            if key:
                current_keys.add(key)
        if prefs.get('bind_leash_up') == '+':
            current_keys.add('=')
        prefs['bind_keys_retired'] = sorted(
            key for key in self._bind_retired if key and key not in current_keys)
        return prefs

    def save_prefs(self, *, immediate: bool = False):
        """Debounced write — Select-all used to flush a multi-MB prefs file per click."""
        widget = self.parent
        try:
            if self._save_prefs_after is not None:
                widget.after_cancel(self._save_prefs_after)
        except Exception:
            pass
        self._save_prefs_after = None
        if immediate:
            self._flush_prefs()
            return
        try:
            self._save_prefs_after = widget.after(350, self._flush_prefs)
        except Exception:
            self._flush_prefs()

    def _flush_prefs(self):
        self._save_prefs_after = None
        self.prefs = self.collect_prefs()
        save_prefs(self.data_dir, self.prefs)
        self._save_companions()

    def mod_dir(self) -> Path | None:
        exe = Path(self.app.vars['exe'].get().strip())
        mod = self.mod_var.get().strip()
        if not exe.is_file() or not mod:
            return None
        path = exe.parent / mod
        return path if path.is_dir() else None

    def refresh_mod_choices(self, *, reload_files: bool = True):
        self.mod_var.set('pocketbot')
        if reload_files:
            self._ready = False
            self._start_file_load()

    def reload_loadouts(self):
        """Re-read loadouts.cfg. The maps box spins until the list is ready."""
        self._ready = False
        self._start_file_load()

    def _start_file_load(self):
        exe = Path(self.app.vars['exe'].get().strip())
        mod = self.mod_var.get().strip() or 'pocketbot'
        if not exe.is_file():
            self.loadouts = LoadoutDocument()
            self.rescue_maps = set()
            self._load_global_enemy_kit()
            self._rebuild_map_tree()
            self.release_loading()
            self._fire_file_callbacks()
            return
        self._load_gen += 1
        self._skin_gen += 1
        gen = self._load_gen
        skin_gen = self._skin_gen
        self._files_loading = True
        self._maps_cover.show('Loading maps…')
        for panel in self.panels.values():
            panel.begin_loading('Loading skins…')
        root = exe.parent
        data_dir = self.data_dir

        def work():
            error = None
            doc = LoadoutDocument()
            rescue: set[str] = set()
            skins: list[str] = []
            try:
                doc, rescue = read_loadouts_and_rescues(root, mod)
                cached = read_skin_cache(data_dir, root)
                if cached is None:
                    skins = list_installed_skins(root, mod)
                    write_skin_cache(data_dir, root, skins)
                else:
                    skins = cached
            except OSError as exc:
                error = str(exc)
            self.app.after(
                0,
                lambda g=gen, sg=skin_gen, d=doc, r=rescue, s=skins, e=error:
                    self._finish_file_load(g, sg, d, r, s, e),
            )

        threading.Thread(target=work, name='pocketbot-files', daemon=True).start()

    def _finish_file_load(self, gen, skin_gen, doc, rescue, skins, error):
        if gen != self._load_gen:
            return
        self._files_loading = False
        if error:
            messagebox.showerror('Loadouts', error)
            self._maps_cover.hide()
            for panel in self.panels.values():
                panel.end_loading()
            self._fire_file_callbacks()
            return
        self.loadouts = doc
        self.rescue_maps = rescue
        self._load_global_enemy_kit()
        self._rebuild_map_tree()
        self._maps_cover.hide()
        self._ready = True
        if skin_gen == self._skin_gen:
            self.installed_skins = skins
            self._apply_installed_skins()
            for panel in self.panels.values():
                panel.end_loading()
            self._publish_skins(skins)
            done = self._skin_done
            self._skin_done = None
            if done:
                done()
        self._fire_file_callbacks()

    def _fire_file_callbacks(self):
        callbacks = self._file_callbacks
        self._file_callbacks = []
        for callback in callbacks:
            if callback:
                callback()

    def _refresh_rescue_flags(self):
        exe = Path(self.app.vars['exe'].get().strip())
        mod = self.mod_var.get().strip() or 'pocketbot'
        maps = self.loadouts.all_maps()
        if not exe.is_file() or not maps:
            self.rescue_maps = set()
            return
        try:
            self.rescue_maps = {n.casefold() for n in find_rescue_maps(exe.parent, mod, maps)}
        except OSError:
            self.rescue_maps = set()

    def save_loadouts(self):
        self._apply_loadout_edits(silent=True)
        path = self.mod_dir()
        if not path:
            messagebox.showerror('Missing mod', 'Choose a valid PocketBot mod folder beside your Quake II executable.')
            return
        try:
            write_loadouts(path, self.loadouts)
            self.app.status(f'Saved loadouts.cfg in {path.name}')
        except (OSError, ValueError) as exc:
            messagebox.showerror('Save loadouts failed', str(exc))

    def _rebuild_map_tree(self):
        tree = self.map_tree
        tree.delete(*tree.get_children())
        progress = load_progress(self.data_dir)
        mod = self.mod_var.get().strip() or 'pocketbot'
        for i, unit in enumerate(self.loadouts.units):
            uid = f'unit-{i}'
            unit_id, _title = unit_key_for_map(
                self.loadouts, unit.maps[0] if unit.maps else '')
            if not unit.maps:
                unit_id = str(i + 1)
            cleared, total = unit_cleared_counts(progress, mod, unit_id, unit.maps)
            header = f'{unit.title}  ({cleared}/{total})' if total else unit.title
            tree.insert('', 'end', iid=uid, text=header, open=True)
            for name in unit.maps:
                sec = self.loadouts.section(name)
                marks = []
                if sec and sec.is_chapter_start:
                    marks.append('★')
                if name.casefold() in self.rescue_maps:
                    marks.append('†')
                suffix = (' ' + ' '.join(marks)) if marks else ''
                map_unit_id, _ = unit_key_for_map(self.loadouts, name)
                rec = map_record(progress, mod, map_unit_id, name)
                prefix = '✓ ' if rec and rec.get('cleared') else ''
                stats = format_best_stats(rec)
                tree.insert(
                    uid, 'end', iid=f'map:{name.casefold()}',
                    text=f'{prefix}{name}{suffix}{stats}')
        if self.prefs.get('map'):
            iid = f"map:{str(self.prefs['map']).casefold()}"
            if tree.exists(iid):
                tree.selection_set(iid)
                tree.see(iid)
                self._on_map_select()

    def _build_loadout_kit_editor(self, parent):
        """Scrollable weapons / ammo / armor checkboxes for the selected map."""
        self._build_kit_rows(
            parent, self._lo_enabled, self._lo_amounts,
            lambda token: self._on_kit_toggle(self._lo_enabled, token))

    def _build_kit_rows(self, parent, enabled_vars, amount_vars, on_toggle, widgets=None):
        wrap = ttk.Frame(parent, style='Panel.TFrame')
        wrap.pack(fill='both', expand=True, padx=8, pady=(0, 4))
        canvas = tk.Canvas(wrap, bg=PANEL, highlightthickness=0, borderwidth=0, height=220)
        scroll = ttk.Scrollbar(wrap, orient='vertical', command=canvas.yview)
        canvas.configure(yscrollcommand=scroll.set)
        scroll.pack(side='right', fill='y')
        canvas.pack(side='left', fill='both', expand=True)
        inner = ttk.Frame(canvas, style='Panel.TFrame')
        window = canvas.create_window((0, 0), window=inner, anchor='nw')

        def _sync_scroll(_event=None):
            canvas.configure(scrollregion=canvas.bbox('all'))
            canvas.itemconfigure(window, width=canvas.winfo_width())

        inner.bind('<Configure>', _sync_scroll)
        canvas.bind('<Configure>', _sync_scroll)

        def _wheel(event):
            if event.delta:
                canvas.yview_scroll(-1 if event.delta > 0 else 1, 'units')

        canvas.bind('<Enter>', lambda _e: canvas.bind_all('<MouseWheel>', _wheel))
        canvas.bind('<Leave>', lambda _e: canvas.unbind_all('<MouseWheel>'))

        groups = (
            ('WEAPONS', LOADOUT_WEAPONS),
            ('AMMO', LOADOUT_AMMO),
            ('ARMOR', LOADOUT_ARMOR),
        )
        for title, slots in groups:
            tk.Label(inner, text=title, bg=PANEL, fg=TEAL,
                     font=('Segoe UI Semibold', 10)).pack(anchor='w', pady=(8, 2))
            for slot in slots:
                row = ttk.Frame(inner, style='Panel.TFrame')
                row.pack(fill='x', pady=1)
                enabled = tk.BooleanVar(value=False)
                amount = tk.StringVar(value=str(slot.default_count))
                enabled_vars[slot.token] = enabled
                amount_vars[slot.token] = amount
                check = ttk.Checkbutton(
                    row, text=slot.label, variable=enabled,
                    style='Panel.TCheckbutton',
                    command=(lambda t=slot.token: on_toggle(t)),
                )
                check.pack(side='left')
                if widgets is not None:
                    widgets.append(check)
                if slot.has_amount:
                    entry = ttk.Entry(row, textvariable=amount, width=6)
                    entry.pack(side='right')
                    hint = '0=∞' if slot.kind == 'ammo' else 'qty'
                    tk.Label(row, text=hint, bg=PANEL, fg=MUTED).pack(side='right', padx=(0, 4))
                    if widgets is not None:
                        widgets.append(entry)

    def _build_enemy_scenario_editor(self, parent):
        """Per-map enemy override plus the [enemy] fallback kit."""
        top = ttk.Frame(parent, style='Panel.TFrame')
        top.pack(fill='x', padx=8, pady=(8, 4))
        ttk.Checkbutton(
            top, text='Use global enemy settings for this map',
            variable=self.lo_enemy_global, style='Panel.TCheckbutton',
            command=self._sync_enemy_scenario_state,
        ).pack(anchor='w')
        tk.Label(top,
                 text='Uncheck to set a count and kit just for this map. Blank leash, lives, or health inherit the Enemy tab.',
                 bg=PANEL, fg=MUTED, wraplength=340, justify='left').pack(anchor='w', pady=(4, 6))
        grid = ttk.Frame(top, style='Panel.TFrame')
        grid.pack(fill='x')
        fields = (
            ('Count (0=none, max 24)', self.lo_enemy_count),
            ('Tether level', self.lo_enemy_leash),
            ('Lives', self.lo_enemy_lives),
            ('Health', self.lo_enemy_health),
        )
        for i, (label, var) in enumerate(fields):
            ttk.Label(grid, text=label, style='PanelMuted.TLabel').grid(row=i, column=0, sticky='w', pady=2)
            entry = ttk.Entry(grid, textvariable=var, width=8)
            entry.grid(row=i, column=1, sticky='w', padx=6, pady=2)
            self._enemy_scenario_widgets.append(entry)
        ttk.Label(grid, text='Pickups', style='PanelMuted.TLabel').grid(row=4, column=0, sticky='w', pady=2)
        pickup = ttk.Combobox(
            grid, textvariable=self.lo_enemy_pickup, width=10, state='readonly',
            values=('Global', 'Yes', 'No'))
        pickup.grid(row=4, column=1, sticky='w', padx=6, pady=2)
        self._enemy_scenario_widgets.append(pickup)
        tk.Label(parent, text='THIS MAP\'S ENEMY KIT', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 10)).pack(anchor='w', padx=8, pady=(8, 0))
        self._build_kit_rows(
            parent, self._elo_enabled, self._elo_amounts,
            lambda token: self._on_kit_toggle(self._elo_enabled, token),
            widgets=self._enemy_scenario_widgets)
        tk.Label(parent, text='FALLBACK KIT  [enemy]', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 10)).pack(anchor='w', padx=8, pady=(6, 0))
        tk.Label(parent,
                 text='Used when a map does not list its own enemy weapons. Count, tether, lives, health, and pickups still come from the Enemy tab unless this map overrides them.',
                 bg=PANEL, fg=MUTED, wraplength=340, justify='left').pack(anchor='w', padx=8)
        self._build_kit_rows(
            parent, self._glo_enabled, self._glo_amounts,
            lambda token: self._on_kit_toggle(self._glo_enabled, token))

    def _on_kit_toggle(self, enabled_vars: dict, token: str):
        """Checking a gun auto-enables its ammo so Use_Weapon won't refuse it."""
        if self._lo_loading:
            return
        ammo = WEAPON_AMMO.get(token)
        if not ammo:
            return
        enabled = enabled_vars.get(token)
        if not enabled or not enabled.get():
            return
        ammo_var = enabled_vars.get(ammo)
        if ammo_var and not ammo_var.get():
            ammo_var.set(True)

    def _sync_enemy_scenario_state(self):
        state = 'disabled' if self.lo_enemy_global.get() else 'normal'
        for widget in self._enemy_scenario_widgets:
            try:
                if isinstance(widget, ttk.Combobox):
                    widget.configure(state='disabled' if state == 'disabled' else 'readonly')
                else:
                    widget.configure(state=state)
            except tk.TclError:
                pass

    def _load_kit_vars(self, items: list[LoadoutItem], enabled_vars, amount_vars):
        enabled, amounts, extras = kit_from_items(items)
        self._lo_loading = True
        try:
            for token, var in enabled_vars.items():
                var.set(bool(enabled.get(token)))
            for token, var in amount_vars.items():
                var.set(str(amounts.get(token, 1)))
        finally:
            self._lo_loading = False
        return extras

    def _kit_from_vars(self, enabled_vars, amount_vars, extras) -> list[LoadoutItem]:
        enabled = {token: bool(var.get()) for token, var in enabled_vars.items()}
        ammo_tokens = {slot.token for slot in LOADOUT_AMMO}
        amounts: dict[str, int] = {}
        for token, var in amount_vars.items():
            raw = var.get().strip()
            try:
                value = int(raw if raw != '' else ('0' if token in ammo_tokens else '1'))
            except ValueError:
                value = 0 if token in ammo_tokens else 1
            amounts[token] = max(0, value) if token in ammo_tokens else max(1, value)
        return items_from_kit(enabled, amounts, extras)

    def _load_kit_into_ui(self, items: list[LoadoutItem]):
        extras = self._load_kit_vars(items, self._lo_enabled, self._lo_amounts)
        self._lo_extras = list(extras)
        if extras:
            preview = ', '.join(item.line() for item in extras[:4])
            more = '' if len(extras) <= 4 else f' (+{len(extras) - 4} more)'
            self.lo_extras_label.configure(
                text=f'Preserved custom lines: {preview}{more}')
        else:
            self.lo_extras_label.configure(text='')

    def _load_global_enemy_kit(self):
        if not self._glo_enabled:
            return
        sec = self.loadouts.section('enemy')
        items = sec.items if sec else []
        self._glo_extras = list(self._load_kit_vars(items, self._glo_enabled, self._glo_amounts))

    def _apply_global_enemy_kit(self):
        if not self._glo_enabled:
            return
        items = self._kit_from_vars(self._glo_enabled, self._glo_amounts, self._glo_extras)
        if not items:
            key = 'enemy'
            if key in self.loadouts.sections:
                del self.loadouts.sections[key]
                self.loadouts.order = [k for k in self.loadouts.order if k != key]
            return
        sec = self.loadouts.ensure_section('enemy')
        sec.items = items

    def _on_map_select(self, _event=None):
        items = self.map_tree.selection()
        if not items or not str(items[0]).startswith('map:'):
            return
        name = str(items[0])[4:]
        # Persist edits for the map we are leaving before loading the next.
        if self._selected_map and self._selected_map.casefold() != name.casefold():
            self._apply_loadout_edits(silent=True, refresh_tree=False)
        sec = self.loadouts.section(name)
        if not sec:
            return
        self._selected_map = sec.map
        notes = []
        if sec.is_chapter_start:
            notes.append('chapter start')
        if sec.map.casefold() in self.rescue_maps:
            notes.append('has rescues')
        self.loadout_map_label.configure(text=sec.map + (f'  ({", ".join(notes)})' if notes else ''))
        self.lo_health.set(str(sec.health))
        self.lo_carry.set('' if sec.carry is None else str(sec.carry))
        self._load_kit_into_ui(sec.items)
        self.lo_enemy_global.set(not sec.defines_enemy_scenario())
        self.lo_enemy_count.set('' if sec.enemy is None else str(sec.enemy))
        self.lo_enemy_leash.set('' if sec.enemy_leash is None else str(sec.enemy_leash))
        self.lo_enemy_lives.set('' if sec.enemy_lives is None else str(sec.enemy_lives))
        self.lo_enemy_health.set('' if sec.enemy_health is None else str(sec.enemy_health))
        if sec.enemy_pickup is None:
            self.lo_enemy_pickup.set('Global')
        elif sec.enemy_pickup:
            self.lo_enemy_pickup.set('Yes')
        else:
            self.lo_enemy_pickup.set('No')
        self._elo_extras = list(self._load_kit_vars(sec.enemy_items, self._elo_enabled, self._elo_amounts))
        self._sync_enemy_scenario_state()

    def _optional_int(self, raw: str, lo: int, hi: int) -> int | None:
        text = raw.strip()
        if text == '':
            return None
        return max(lo, min(hi, int(text)))

    def _apply_enemy_scenario(self, sec):
        if self.lo_enemy_global.get():
            sec.enemy = None
            sec.enemy_leash = None
            sec.enemy_lives = None
            sec.enemy_health = None
            sec.enemy_pickup = None
            sec.enemy_items = []
            self._elo_extras = []
            return
        try:
            sec.enemy = max(0, min(24, int(self.lo_enemy_count.get().strip() or 0)))
        except ValueError:
            sec.enemy = 0
        try:
            sec.enemy_leash = self._optional_int(self.lo_enemy_leash.get(), 1, 10)
        except ValueError:
            sec.enemy_leash = None
        try:
            sec.enemy_lives = self._optional_int(self.lo_enemy_lives.get(), 0, 99)
        except ValueError:
            sec.enemy_lives = None
        try:
            sec.enemy_health = self._optional_int(self.lo_enemy_health.get(), 0, 9999)
        except ValueError:
            sec.enemy_health = None
        pickup = (self.lo_enemy_pickup.get() or 'Global').strip()
        if pickup == 'Yes':
            sec.enemy_pickup = 1
        elif pickup == 'No':
            sec.enemy_pickup = 0
        else:
            sec.enemy_pickup = None
        sec.enemy_items = self._kit_from_vars(self._elo_enabled, self._elo_amounts, self._elo_extras)

    def _apply_loadout_edits(self, silent=False, refresh_tree=True):
        self._apply_global_enemy_kit()
        if not self._selected_map:
            if not silent:
                messagebox.showinfo('No map', 'Select a campaign map first.')
            return
        sec = self.loadouts.ensure_section(self._selected_map)
        try:
            sec.health = int(self.lo_health.get().strip() or 100)
        except ValueError:
            if not silent:
                messagebox.showerror('Invalid health', 'Health must be an integer.')
            return
        carry_raw = self.lo_carry.get().strip()
        if carry_raw == '':
            sec.carry = None
        else:
            try:
                sec.carry = max(0, int(carry_raw))
            except ValueError:
                if not silent:
                    messagebox.showerror('Invalid carry', 'Carry must be blank or a non-negative integer.')
                return
        sec.items = self._kit_from_vars(self._lo_enabled, self._lo_amounts, self._lo_extras)
        self._apply_enemy_scenario(sec)
        self._apply_global_enemy_kit()
        if refresh_tree:
            self._rebuild_map_tree()
            iid = f'map:{sec.map.casefold()}'
            if self.map_tree.exists(iid):
                self.map_tree.selection_set(iid)

    def campaign_maps(self) -> list[str]:
        return self.loadouts.all_maps()

    def spawn_pool_bots(self) -> list[Bot]:
        """Bots eligible for bots.cfg / spawn count (respects model/skin filters)."""
        bots = [self.companions[i] for i in self._visible_companion_indices()]
        if self.scope_var.get() == SCOPE_BY_MODEL:
            # Roster checkboxes are hidden in this mode — selected skins are the pool.
            return [Bot(b.name, b.skin, b.attrs, True, b.ping) for b in bots]
        return bots

    def enabled_companion_count(self) -> int:
        return sum(1 for b in self.spawn_pool_bots() if b.enabled)

    def _load_companions(self):
        ensure_q2_official_preset(self.data_dir)
        path = companions_path(self.data_dir)
        try:
            raw = json.loads(path.read_text(encoding='utf-8'))
            self.companions = [Bot.from_record(r) for r in raw]
        except (OSError, ValueError, TypeError, KeyError):
            self.companions = []
        if self._prune_bloated_companions():
            try:
                self.app.status(
                    f'PocketBot: trimmed companion roster to {len(self.companions)} '
                    '(was bloated by a prior Select-all).')
            except Exception:
                pass
        for role in ('squad', 'rescue', 'enemy'):
            self._refresh_scope_choices(role)
        # If empty, seed from current scope (usually Q2 Official).
        if not self.companions:
            self._load_role_preset('squad', force=True)
        self.refresh_companions()

    def _prune_bloated_companions(self) -> bool:
        """Keep companions tied to current/official skins when the file exploded."""
        if len(self.companions) <= MAX_COMPANIONS_STORED:
            return False
        keep = {str(s).casefold() for s in (self.prefs.get('companion_skins') or [])}
        if not keep:
            keep = {s.casefold() for s in OFFICIAL_Q2_SKINS}
        pruned = [b for b in self.companions if b.skin.casefold() in keep]
        if len(pruned) < 1:
            pruned = [b for b in self.companions if b.model.casefold() in {m.casefold() for m in STOCK}]
        if len(pruned) < 1:
            pruned = self.companions[:MAX_COMPANIONS_STORED]
        if len(pruned) >= len(self.companions):
            return False
        self.companions = pruned
        self._save_companions()
        return True

    def _save_companions(self):
        path = companions_path(self.data_dir)
        path.parent.mkdir(parents=True, exist_ok=True)
        payload = [b.to_record() for b in self.companions]
        tmp = path.with_suffix('.tmp')
        tmp.write_text(json.dumps(payload, indent=2), encoding='utf-8')
        tmp.replace(path)

    def _role_scope_var(self, role: str) -> tk.StringVar:
        return {
            'squad': self.scope_var,
            'rescue': self.rescue_scope_var,
            'enemy': self.enemy_scope_var,
        }[role]

    def _role_models(self, role: str) -> set[str]:
        return {
            'squad': self._selected_models,
            'rescue': self._rescue_models,
            'enemy': self._enemy_models,
        }[role]

    def _set_role_models(self, role: str, models: set[str]):
        if role == 'squad':
            self._selected_models = models
        elif role == 'rescue':
            self._rescue_models = models
        else:
            self._enemy_models = models

    def _role_skins(self, role: str) -> set[str]:
        return {
            'squad': self._selected_skins,
            'rescue': self._rescue_skins,
            'enemy': self._enemy_skins,
        }[role]

    def _set_role_skins(self, role: str, skins: set[str]):
        if role == 'squad':
            self._selected_skins = skins
        elif role == 'rescue':
            self._rescue_skins = skins
        else:
            self._enemy_skins = skins

    def _role_bots(self, role: str) -> list[Bot]:
        return {
            'squad': self.companions,
            'rescue': self.rescue_bots,
            'enemy': self.enemy_bots,
        }[role]

    def _set_role_bots(self, role: str, bots: list[Bot]):
        if role == 'squad':
            self.companions = bots
        elif role == 'rescue':
            self.rescue_bots = bots
        else:
            self.enemy_bots = bots

    def _refresh_scope_choices(self, role: str = 'squad'):
        panel = self.panels.get(role)
        if not panel:
            return
        choices = scope_choices(self.data_dir, role)
        panel.set_scope_choices(choices)
        var = self._role_scope_var(role)
        current = normalize_scope_label(self.data_dir, var.get(), role)
        if current not in choices:
            current = choices[0]
        var.set(current)

    def _update_role_visibility(self, role: str):
        panel = self.panels.get(role)
        if panel:
            panel.update_mode_visibility()

    def _update_squad_mode_visibility(self):
        self._update_role_visibility('squad')

    def _available_models(self) -> list[str]:
        return sorted(
            {s.split('/')[0] for s in self.installed_skins}
            | {b.model for b in self.companions}
            | set(STOCK),
            key=str.casefold,
        )

    def _include_ctf_by_default(self) -> bool:
        try:
            return bool(self.include_ctf_var.get())
        except Exception:
            return bool(int(self.prefs.get(
                'include_ctf_by_default', self.prefs.get('include_ctf_skins', 0))))

    def _skins_for_models(self, models: set[str]) -> list[str]:
        """All skins for the models, including CTF — listing is never filtered."""
        if not models:
            return []
        wanted = {m.casefold() for m in models}
        return sorted(
            (s for s in self.installed_skins if s.split('/')[0].casefold() in wanted),
            key=str.casefold,
        )

    def _auto_skins_for_models(self, models: set[str]) -> set[str]:
        """Skins to auto-check when models are selected (CTF only if default is on)."""
        skins = self._skins_for_models(models)
        if self._include_ctf_by_default():
            return set(skins)
        return {s for s in skins if not is_ctf_skin(s)}

    def _apply_model_skin_selection(
        self,
        picker: CheckListPanel | None,
        prev_models: set[str],
        new_models: set[str],
        selected_skins: set[str],
    ) -> set[str]:
        """Drop skins for unchecked models; auto-check skins for newly checked models."""
        added = {m for m in new_models if m.casefold() not in {p.casefold() for p in prev_models}}
        removed = {m for m in prev_models if m.casefold() not in {n.casefold() for n in new_models}}
        kept = set(selected_skins)
        if removed:
            rem = {m.casefold() for m in removed}
            kept = {s for s in kept if s.split('/')[0].casefold() not in rem}
        if added:
            kept |= self._auto_skins_for_models(added)
        return self._sync_skin_picker(
            picker, new_models, kept, select_all_if_empty=False) if picker else kept

    def _sync_skin_picker(self, picker: CheckListPanel | None, models: set[str], selected: set[str],
                          *, select_all_if_empty: bool = True) -> set[str]:
        skins = self._skins_for_models(models)
        allowed = {s.casefold(): s for s in skins}
        kept = {allowed[s.casefold()] for s in selected if s.casefold() in allowed}
        # Empty selection + small model set: check every listed skin.
        # (Large Select-all-models is still capped so we don't auto-spawn thousands.)
        # Always fill when empty — CTF skins only if "Include CTF by default".
        if select_all_if_empty and skins and not kept:
            kept = self._auto_skins_for_models(models)
        if picker is None:
            return kept
        self._updating_skins = True
        try:
            picker.set_items(skins, keep_selection=True)
            picker.set_selected(kept)
        finally:
            self._updating_skins = False
        return set(picker.selected_items())

    def _visible_companion_indices(self) -> list[int]:
        # Preset mode: entire cfg roster. Select-by-model: skins/models filters only.
        if self.scope_var.get() != SCOPE_BY_MODEL:
            return list(range(len(self.companions)))
        if self._selected_skins:
            wanted = {s.casefold() for s in self._selected_skins}
            return [i for i, bot in enumerate(self.companions) if bot.skin.casefold() in wanted]
        if self._selected_models:
            wanted = {m.casefold() for m in self._selected_models}
            return [i for i, bot in enumerate(self.companions) if bot.model.casefold() in wanted]
        return []

    def scan_skins(self, on_done=None):
        """Re-read installed skins. Model lists spin until that read finishes."""
        self._skin_done = on_done
        exe = Path(self.app.vars['exe'].get().strip())
        mod = self.mod_var.get().strip() or 'pocketbot'
        if not exe.is_file():
            self.installed_skins = []
            self._apply_installed_skins()
            for panel in self.panels.values():
                panel.end_loading()
            done = self._skin_done
            self._skin_done = None
            if done:
                done()
            return
        self._skin_gen += 1
        gen = self._skin_gen
        for panel in self.panels.values():
            panel.begin_loading('Loading skins…')
        root = exe.parent

        data_dir = self.data_dir

        def work():
            error = None
            skins: list[str] = []
            try:
                skins = list_installed_skins(root, mod)
                write_skin_cache(data_dir, root, skins)
            except OSError as exc:
                error = str(exc)
            self.app.after(0, lambda g=gen, s=skins, e=error: self._finish_skin_load(g, s, e))

        threading.Thread(target=work, name='pocketbot-skins', daemon=True).start()

    def _finish_skin_load(self, gen, skins, error):
        if gen != self._skin_gen:
            return
        if error:
            messagebox.showerror('Scan skins', error)
        self.installed_skins = skins
        self._apply_installed_skins()
        for panel in self.panels.values():
            panel.end_loading()
        self._publish_skins(skins)
        done = self._skin_done
        self._skin_done = None
        if done:
            done()

    def _publish_skins(self, skins: list[str]):
        app = self.app
        app.installed_skins = list(skins)
        app._skins_scanned = True
        app._match_skins_dirty = True
        if app._bots_tab_visible():
            app._refresh_match_panel()

    def _apply_installed_skins(self):
        models = self._available_models()
        stock = {m for m in models if m.casefold() in {s.casefold() for s in STOCK}}
        for role in ('squad', 'rescue', 'enemy'):
            panel = self.panels.get(role)
            if not panel:
                continue
            current = self._role_models(role)
            # Never auto-check hundreds of custom models — default to stock only.
            if not current:
                current = set(stock) if stock else set()
            panel.model_picker.set_items(models, keep_selection=True)
            panel.model_picker.set_selected(current)
            self._set_role_models(role, set(panel.model_picker.selected_items()))
            skins = self._sync_skin_picker(
                panel.skin_picker, self._role_models(role), self._role_skins(role))
            self._set_role_skins(role, skins)
            self._refresh_scope_choices(role)
            self._update_role_visibility(role)
        self.refresh_companions()
        self._refresh_rescue_summary()
        self._refresh_enemy_summary()
        for role in ('squad', 'rescue', 'enemy'):
            self._update_role_tab(role)

    def refresh_companions(self):
        if not hasattr(self, 'bot_list'):
            return
        visible = self._visible_companion_indices()
        gen_note = ''
        if self._selected_skins:
            if len(self._selected_skins) > MAX_COMPANIONS_STORED:
                gen_note = (f'Skin selection ({len(self._selected_skins)}) is huge — '
                            f'not auto-adding roster rows (cap {MAX_COMPANIONS_STORED}). '
                            'Narrow the selection or use a preset.')
            else:
                created = generate_for_skins(sorted(self._selected_skins), self.companions)
                if created:
                    self.companions.extend(created)
                    visible = self._visible_companion_indices()
        elif self.scope_var.get() == SCOPE_BY_MODEL and self._selected_models and self.installed_skins:
            skins = self._skins_for_models(self._selected_models)
            if len(skins) > MAX_COMPANIONS_STORED:
                gen_note = (f'{len(skins)} skins under selected models — '
                            f'not auto-adding roster rows (cap {MAX_COMPANIONS_STORED}).')
            else:
                created = generate_for_skins(skins, self.companions)
                if created:
                    self.companions.extend(created)
                    visible = self._visible_companion_indices()
        # Select-by-model: names follow the skin file (astro/astro → Astro; dupes → Astro2).
        if self.scope_var.get() == SCOPE_BY_MODEL and visible:
            renamed = apply_skin_names([self.companions[i] for i in visible])
            for i, bot in zip(visible, renamed):
                self.companions[i] = bot
        panel = self.panels.get('squad')
        if panel:
            panel.set_roster(
                self.companions,
                installed_skins=self.installed_skins,
                visible_indices=visible,
            )
        shown = len(visible)
        active = sum(1 for i in visible if self.companions[i].enabled)
        pool = self.enabled_companion_count()
        want = self.requested_bot_num()
        if pool < 1:
            note = 'Enable at least one companion for the spawn pool.'
        elif want <= pool:
            note = f'Spawn {want} of {pool} (Eraser picks at random from the pool).'
        else:
            note = (f'Spawn {want} from {pool} — bots.cfg will include '
                    f'{want - pool} uniquely named clone(s) so Eraser can fill the count.')
        if gen_note:
            note = gen_note
        if panel:
            panel.set_summary(
                f'{pool} in pool / {len(self.companions)} listed · {shown} shown · '
                f'{active} checked in view · {len(self.installed_skins)} skins\n{note}')

    def _on_role_scope_changed(self, role: str):
        var = self._role_scope_var(role)
        label = var.get()
        panel = self.panels.get(role)
        if label == SCOPE_Q2_DEFAULTS:
            self._last_scope[role] = label
            self._update_role_visibility(role)
            self._refresh_role(role)
            self.save_prefs()
            return
        if label == SCOPE_BY_MODEL:
            self._last_scope[role] = label
            self._update_role_visibility(role)
            self.ensure_ready()
            models = self._role_models(role)
            skins = self._role_skins(role)
            if panel:
                panel.model_picker.set_selected(models)
                skins = self._sync_skin_picker(
                    panel.skin_picker, models, skins, select_all_if_empty=False)
                self._set_role_skins(role, skins)
            self._refresh_role(role)
            self.save_prefs()
            return
        if not self._load_role_preset(role, force=True):
            fallback = SCOPE_Q2_DEFAULTS if role == 'rescue' else SCOPE_BY_MODEL
            var.set(self._last_scope.get(role, fallback))
            self._update_role_visibility(role)
            return
        self._last_scope[role] = label
        self._update_role_visibility(role)
        self._refresh_role(role)
        if role == 'squad':
            self._save_companions()
        self.save_prefs()

    def _on_include_ctf_changed(self):
        """Global CTF-default toggle: when enabled, add CTF skins for selected models.

        Turning it off does not clear manually checked CTF skins.
        """
        add_ctf = self._include_ctf_by_default()
        for role in ('squad', 'rescue', 'enemy'):
            panel = self.panels.get(role)
            if not panel:
                continue
            models = self._role_models(role)
            kept = set(self._role_skins(role))
            if add_ctf and models:
                kept |= {s for s in self._skins_for_models(models) if is_ctf_skin(s)}
            skins = self._sync_skin_picker(
                panel.skin_picker, models, kept, select_all_if_empty=False)
            self._set_role_skins(role, skins)
            self._refresh_role(role)
        self.save_prefs()

    def _on_role_models_changed(self, role: str, selected: set[str]):
        prev = set(self._role_models(role))
        self._set_role_models(role, set(selected))
        panel = self.panels.get(role)
        skins = self._apply_model_skin_selection(
            panel.skin_picker if panel else None,
            prev, self._role_models(role), self._role_skins(role))
        self._set_role_skins(role, skins)
        self._refresh_role(role)
        self.save_prefs()

    def _on_role_skins_changed(self, role: str, selected: set[str]):
        if self._updating_skins:
            self._set_role_skins(role, set(selected))
            return
        self._set_role_skins(role, set(selected))
        self._refresh_role(role)
        self.save_prefs()

    def _role_spawn_count(self, role: str) -> int:
        if role == 'squad':
            return self.requested_bot_num()
        if role == 'rescue':
            return spawn_count(self.inject_min_var.get(), fallback=1, upper=16)
        return spawn_count(self.enemy_num_var.get(), fallback=0, upper=16)

    def _update_role_tab(self, role: str) -> None:
        titles = {
            'squad': 'SQUAD COMPANIONS',
            'rescue': 'RESCUE BOTS',
            'enemy': 'ENEMY BOTS',
        }
        pages = {
            'squad': getattr(self, 'squad_page', None),
            'rescue': getattr(self, 'rescue_page', None),
            'enemy': getattr(self, 'enemy_page', None),
        }
        page = pages.get(role)
        notebook = getattr(self, 'notebook', None)
        if notebook is None or page is None:
            return
        text = f'  {titles[role]} ({self._role_spawn_count(role)})  '
        try:
            notebook.tab(page, text=text)
        except tk.TclError:
            pass

    def _refresh_role(self, role: str):
        if role == 'squad':
            self.refresh_companions()
        elif role == 'rescue':
            self._refresh_rescue_summary()
        else:
            self._refresh_enemy_summary()
        self._update_role_tab(role)

    def _refresh_rescue_summary(self):
        panel = self.panels.get('rescue')
        if not panel:
            return
        scope = self.rescue_scope_var.get()
        if scope == SCOPE_Q2_DEFAULTS:
            panel.set_summary(
                'Quake2 defaults — rescued bots use the stock soldier skin (male/grunt).')
            return
        if scope != SCOPE_BY_MODEL:
            n = len(self.rescue_bots)
            on = sum(1 for b in self.rescue_bots if b.enabled)
            text = (f'Rescue preset roster: {on} enabled / {n} listed. '
                    'Appearance uses skins from enabled preset bots.')
            panel.set_roster(self.rescue_bots, installed_skins=self.installed_skins)
            panel.set_summary(text)
            return
        if self._rescue_skins:
            panel.set_summary(
                f'Appearance pool: {len(self._rescue_skins)} skin(s) selected.')
        else:
            panel.set_summary('Select at least one rescue skin for custom appearances.')

    def _refresh_enemy_summary(self):
        panel = self.panels.get('enemy')
        if not panel:
            return
        if self.enemy_scope_var.get() != SCOPE_BY_MODEL:
            n = len(self.enemy_bots)
            on = sum(1 for b in self.enemy_bots if b.enabled)
            panel.set_roster(self.enemy_bots, installed_skins=self.installed_skins)
            panel.set_summary(
                f'Enemy preset roster: {on} enabled / {n} listed '
                f'(spawn count uses Enemy count / pb_enemy_num).')
            return
        panel.set_summary(
            f'Prepared {len(self._enemy_models)} model(s) / {len(self._enemy_skins)} skin(s) '
            'for hostile spawn (written to enemy_bots.cfg on launch).')

    def _load_role_preset(self, role: str, *, force: bool = True) -> bool:
        """Load the selected *_bots.cfg into the role roster (no confirm dialog)."""
        label = self._role_scope_var(role).get()
        if is_builtin_scope(label):
            return True
        stem = stem_for_scope_label(self.data_dir, label, role)
        if not stem:
            return False
        try:
            loaded = load_preset(self.data_dir, stem, role)
        except (OSError, ValueError, FileNotFoundError):
            return False
        # Enabled flags in the file are the checkboxes. Both tabs share this cfg.
        self._set_role_bots(role, loaded)
        if force and role == 'squad':
            self._save_companions()
        return True

    def _ensure_role_presets_loaded(self):
        """Load each role's selected *_bots.cfg.

        ComboboxSelected only fires on user clicks, so a saved label would
        otherwise leave the roster empty. The cfg is the shared checklist.
        """
        for role in ('squad', 'rescue', 'enemy'):
            label = self._role_scope_var(role).get()
            if is_builtin_scope(label):
                continue
            self._load_role_preset(role, force=False)

    def reload_shared_presets(self):
        """Re-read preset files so this tab matches edits made on the other one."""
        self._ensure_role_presets_loaded()
        for role in ('squad', 'rescue', 'enemy'):
            self._refresh_role(role)

    def _persist_role_file(self, role: str):
        stem = self._current_preset_stem(role)
        if not stem:
            return
        try:
            save_preset(self.data_dir, stem, self._role_bots(role), role)
        except (OSError, ValueError):
            return
        if role == 'squad':
            try:
                self._save_companions()
            except (OSError, ValueError, TypeError):
                pass

    def _set_role_bots_enabled(self, role: str, enabled: bool):
        bots = self._role_bots(role)
        if not bots:
            return
        want = bool(enabled)
        changed = False
        for bot in bots:
            if bot.enabled != want:
                bot.enabled = want
                changed = True
        if not changed:
            return
        self._refresh_role(role)
        self._persist_role_file(role)

    def _on_role_roster_changed(self, role: str):
        self._refresh_role(role)
        self._persist_role_file(role)

    def _toggle_role_bot(self, role: str, idx: int):
        bots = self._role_bots(role)
        if 0 <= idx < len(bots):
            bots[idx].enabled = not bots[idx].enabled
            self._refresh_role(role)
            self._persist_role_file(role)

    def _preview_role_skin(self, role: str):
        panel = self.panels.get(role)
        if not panel:
            return
        items = panel.bot_list.selected_indices()
        bots = self._role_bots(role)
        if not items or not (0 <= items[0] < len(bots)):
            panel.set_icon(text='No\nicon')
            return
        bot = bots[items[0]]
        exe = Path(self.app.vars['exe'].get().strip())
        mod = self.mod_var.get().strip() or 'pocketbot'
        ppm = find_skin_icon_ppm(exe.parent, mod, bot.skin) if exe.is_file() else None
        if not ppm:
            panel.set_icon(text=bot.skin.split('/')[-1])
            return
        try:
            photo = tk.PhotoImage(data=ppm, format='PPM')
            panel.set_icon(photo=photo)
            if role == 'squad':
                self._icon_photo = photo
        except tk.TclError:
            panel.set_icon(text=bot.skin.split('/')[-1])

    def _current_preset_stem(self, role: str = 'squad') -> str | None:
        return stem_for_scope_label(self.data_dir, self._role_scope_var(role).get(), role)

    def _preset_save(self, role: str = 'squad'):
        stem = self._current_preset_stem(role)
        if not stem:
            self._preset_save_as(role)
            return
        try:
            path = save_preset(self.data_dir, stem, self._role_bots(role), role)
        except (OSError, ValueError) as exc:
            messagebox.showerror('Save failed', str(exc))
            return
        if role == 'squad':
            self._save_companions()
        self.app.status(f'Saved {role} preset {path.name}')

    def _preset_save_as(self, role: str = 'squad'):
        name = simpledialog.askstring(
            f'Save {role} preset',
            f'Preset file name (saved as *{PRESET_SUFFIX}):',
            parent=self.parent)
        if not name:
            return
        try:
            stem = stem_from_display(name)
            scope = self._role_scope_var(role).get()
            if scope == SCOPE_Q2_DEFAULTS:
                raise ValueError(
                    'Quake2 defaults has no custom roster to save. '
                    'Switch to Select by model or a preset first.')
            if scope == SCOPE_BY_MODEL:
                if role == 'squad':
                    bots = self.spawn_pool_bots()
                else:
                    skins = sorted(self._role_skins(role))
                    bots = generate_for_skins(skins, [])
            else:
                bots = list(self._role_bots(role))
            if not bots:
                raise ValueError('Nothing to save — select models/skins or enable bots first.')
            path = save_preset(self.data_dir, stem, bots, role)
        except (OSError, ValueError) as exc:
            messagebox.showerror('Save failed', str(exc))
            return
        self._refresh_scope_choices(role)
        self._role_scope_var(role).set(display_name_for_stem(stem))
        self._last_scope[role] = self._role_scope_var(role).get()
        self._load_role_preset(role, force=True)
        self._update_role_visibility(role)
        self.app.status(f'Saved {role} preset {path.name}')
        self._refresh_role(role)

    def _preset_rename(self, role: str = 'squad'):
        stem = self._current_preset_stem(role)
        if not stem:
            messagebox.showinfo(
                'Rename',
                f'Select a saved *{PRESET_SUFFIX} preset first '
                '(not Quake2 defaults / Select by model).')
            return
        if role == 'squad' and stem.casefold() == Q2_OFFICIAL_STEM.casefold():
            if not messagebox.askyesno(
                'Rename Q2 Official',
                f'Rename {display_name_for_stem(stem)}? A fresh {display_name_for_stem(Q2_OFFICIAL_STEM)} '
                'will be recreated next time it is needed.',
            ):
                return
        new_name = simpledialog.askstring(
            'Rename preset', f'New file name (*{PRESET_SUFFIX}):',
            initialvalue=display_name_for_stem(stem), parent=self.parent)
        if not new_name:
            return
        try:
            new_stem = stem_from_display(new_name)
            rename_preset(self.data_dir, stem, new_stem, role)
            if role == 'squad' and stem.casefold() == Q2_OFFICIAL_STEM.casefold():
                ensure_q2_official_preset(self.data_dir, role)
        except (OSError, ValueError) as exc:
            messagebox.showerror('Rename failed', str(exc))
            return
        self._refresh_scope_choices(role)
        self._role_scope_var(role).set(display_name_for_stem(new_stem))
        self._update_role_visibility(role)
        self.app.status(f'Renamed {role} preset to {display_name_for_stem(new_stem)}')

    def _preset_delete(self, role: str = 'squad'):
        stem = self._current_preset_stem(role)
        if not stem:
            messagebox.showinfo(
                'Delete',
                f'Select a saved *{PRESET_SUFFIX} preset first '
                '(not Quake2 defaults / Select by model).')
            return
        label = display_name_for_stem(stem)
        if not messagebox.askyesno('Delete preset', f'Delete {label}?'):
            return
        try:
            delete_preset(self.data_dir, stem, role)
            if role == 'squad' and stem.casefold() == Q2_OFFICIAL_STEM.casefold():
                ensure_q2_official_preset(self.data_dir, role)
        except OSError as exc:
            messagebox.showerror('Delete failed', str(exc))
            return
        self._refresh_scope_choices(role)
        if role == 'squad':
            fallback = display_name_for_stem(Q2_OFFICIAL_STEM)
        elif role == 'rescue':
            fallback = SCOPE_Q2_DEFAULTS
        else:
            fallback = SCOPE_BY_MODEL
        self._role_scope_var(role).set(fallback)
        self._load_role_preset(role, force=True)
        self._update_role_visibility(role)
        self._refresh_role(role)
        self.app.status(f'Deleted {role} preset {label}')

    def _resolve_pocketbot_exe(self, exe: Path) -> Path | None:
        """Prefer kmquake2.exe beside the selected engine when Yamagi was chosen."""
        exe = Path(exe)
        if exe.name.casefold() == 'kmquake2_x64.exe':
            mod = exe.parent / 'pocketbot'
            if not (mod / 'kmq2gamex64.dll').is_file():
                win32 = exe.parent / 'kmquake2.exe'
                if win32.is_file() and (mod / 'kmq2gamex86.dll').is_file():
                    self.app.status('kmquake2_x64.exe needs kmq2gamex64.dll. Launching kmquake2.exe so PocketBot loads.')
                    return win32
        if looks_like_kmquake2(exe):
            return exe
        sibling = exe.parent / 'kmquake2.exe'
        if sibling.is_file():
            if messagebox.askyesno(
                'Use KMQuake2?',
                'PocketBot needs KMQuake2. Your launcher is set to:\n'
                f'  {exe.name}\n\n'
                f'Found {sibling.name} in the same folder.\n\n'
                'Launch with kmquake2.exe for this PocketBot session?\n'
                '(Your saved GAME EXE setting is left unchanged.)',
            ):
                return sibling
            return None
        messagebox.showerror(
            'Wrong engine for PocketBot',
            'PocketBot is a KMQuake2 game module. Launching with Yamagi (yquake2.exe) '
            'or other engines usually crashes on start.\n\n'
            'Set GAME EXE to kmquake2.exe (same Quake 2 folder), then try again.',
        )
        return None

    def _challenge_awaiting(self) -> bool:
        cc = getattr(self.app, 'challenge_campaign', None)
        return bool(cc is not None and getattr(cc, 'awaiting_result', False))

    def _write_campaign_brief(self, mod_dir: Path, map_name: str, bot_num: int) -> dict:
        """Clear stale result and write a freeplay map_clear brief for the DLL."""
        clear_result(mod_dir)
        unit_id, unit_title = unit_key_for_map(self.loadouts, map_name)
        challenge_id = make_challenge_id(0, f'pb-{map_name}')
        brief = build_brief(
            challenge_id=challenge_id,
            kind='pocketbot',
            map=map_name,
            fraglimit=0,
            timelimit=0,
            bot_num=bot_num,
            objectives=[{'id': 'map_clear', 'type': 'map_clear'}],
        )
        brief['metadata'] = {'unit': unit_id, 'map': map_name, 'unit_title': unit_title}
        write_brief(mod_dir, brief)
        return brief

    def _apply_campaign_result(self, result: dict) -> bool:
        """Merge a matching map_clear into AppData progress; refresh tree. Returns True if merged."""
        watch = self._campaign_watch
        if not watch or not isinstance(result, dict):
            return False
        progress = load_progress(self.data_dir)
        progress = merge_map_clear(
            progress,
            mod=watch.get('mod') or 'pocketbot',
            unit_id=watch.get('unit_id') or '1',
            unit_title=watch.get('unit_title') or 'Unit 1',
            mapname=watch.get('mapname') or '',
            result=result,
        )
        save_progress(self.data_dir, progress)
        watch['merged'] = True
        self._rebuild_map_tree()
        mapname = watch.get('mapname') or result.get('map') or 'map'
        try:
            self.app.status(f'PocketBot campaign: cleared {mapname} — progress saved.')
        except Exception:
            pass
        return True

    def poll_campaign_result(self):
        """Poll pb_match_result.json for freeplay campaign progress (no auto-exit)."""
        watch = self._campaign_watch
        if not watch:
            return
        if self._challenge_awaiting():
            return
        if watch.get('merged'):
            self._campaign_watch = None
            return

        mod_dir = watch.get('mod_dir')
        brief = watch.get('brief')
        if not mod_dir or not brief:
            self._campaign_watch = None
            return

        process = getattr(self.app, 'process', None)
        process_exited = process is None or process.poll() is not None
        result = read_result(mod_dir)

        if result and result_matches(brief, result):
            if is_successful_map_clear(result):
                self._apply_campaign_result(result)
            if process_exited or watch.get('merged'):
                self._campaign_watch = None
            return

        if process_exited:
            # Final chance: DLL may have written result as the process exited.
            result = read_result(mod_dir)
            if result and result_matches(brief, result) and is_successful_map_clear(result):
                self._apply_campaign_result(result)
            self._campaign_watch = None

    def launch(self):
        exe = Path(self.app.vars['exe'].get().strip())
        if not exe.is_file():
            messagebox.showerror('Missing executable', 'Choose the Quake II engine executable first.')
            return
        if self.app.process and self.app.process.poll() is None:
            messagebox.showinfo('Already running', 'Close the previously launched Quake II instance first.')
            return
        exe = self._resolve_pocketbot_exe(exe)
        if exe is None:
            return
        try:
            # Prefs restore does not fire ComboboxSelected — make sure cfg
            # rosters are in memory before collect_prefs builds skin pools.
            self._ensure_role_presets_loaded()
            prefs = self.collect_prefs()
            map_name = safe_map_token(prefs.get('map') or self._selected_map or 'base1')
            mod = prefs['pocketbot_mod']
            mod_dir = exe.parent / mod
            if not mod_dir.is_dir():
                raise FileNotFoundError(f'PocketBot mod folder not found: {mod}')
            self._apply_loadout_edits(silent=True, refresh_tree=False)
            bot_num = int(prefs.get('bot_num', self.requested_bot_num()))
            write_pocketbot_config(mod_dir, prefs, bot_num, lithium=self.app.get_settings())
            if prefs.get('apply_loadouts', 1):
                write_loadouts(mod_dir, self.loadouts)
            if prefs.get('apply_companions', 1) and bot_num > 0:
                self.refresh_companions()
                pool = self.spawn_pool_bots()
                roster = build_spawn_roster(pool, bot_num)
                if not roster:
                    if self.scope_var.get() == SCOPE_BY_MODEL:
                        raise ValueError(
                            'No companions in the spawn pool.\n\n'
                            'Select by model: check at least one model/skin, or switch the '
                            f'Preset dropdown to {display_name_for_stem(Q2_OFFICIAL_STEM)}.')
                    raise ValueError(
                        'No companions in the spawn pool.\n\n'
                        'Open the preset roster and enable at least one bot (checkbox), '
                        'or pick another *_bots.cfg preset.')
                write_bot_config(mod_dir, roster)
            enemy_num = int(prefs.get('pb_enemy_num', 0) or 0)
            if enemy_num > 0:
                enemy_roster: list[Bot] = []
                if self.enemy_scope_var.get() == SCOPE_BY_MODEL and self._enemy_skins:
                    enemy_roster = generate_for_skins(sorted(self._enemy_skins), [])
                    for b in enemy_roster:
                        b.enabled = True
                else:
                    enemy_roster = [b for b in self.enemy_bots if b.enabled]
                if enemy_roster:
                    write_bot_config(mod_dir, enemy_roster, filename='enemy_bots.cfg')
            args = pocketbot_args(
                exe, mod, map_name,
                skill=int(prefs['skill']),
                bot_num=bot_num,
                prefs=prefs,
            )
            self.save_prefs(immediate=True)
            # Campaign progress mailbox: always write brief so DLL echoes challenge_id.
            # Only arm the tab watch when Challenge is not already awaiting a result.
            brief = self._write_campaign_brief(mod_dir, map_name, bot_num)
            unit_id, unit_title = unit_key_for_map(self.loadouts, map_name)
            if not self._challenge_awaiting():
                self._campaign_watch = {
                    'mod_dir': Path(mod_dir),
                    'brief': brief,
                    'mod': mod,
                    'unit_id': unit_id,
                    'unit_title': unit_title,
                    'mapname': map_name,
                    'merged': False,
                }
            else:
                self._campaign_watch = None
            self.app.log_interpreter = None
            self.app.log_positions = {}
            self.app.log_remainders = {}
            if hasattr(self.app, 'route_sync'):
                self.app.route_sync.prepare([map_name], mod_dir / 'routes')
            self.app.process = subprocess.Popen(args, cwd=exe.parent)
            self.app.status('PocketBot launched: ' + subprocess.list2cmdline(args))
        except (OSError, ValueError) as exc:
            messagebox.showerror('PocketBot launch failed', str(exc))
