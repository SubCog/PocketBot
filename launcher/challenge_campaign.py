"""Challenge editor and single-match launcher for PocketBot."""
import copy
import json
import re
import os
import secrets
import subprocess
import threading
import queue
import time
import tkinter as tk
from tkinter import ttk, messagebox, simpledialog
from search_field import search_entry
from pathlib import Path
from tkinter.scrolledtext import ScrolledText

# Only a completed log line is accepted. Neither scoreboard lines nor launching
# a map are proof that the match is over.
MATCH_END_RE = re.compile(r"^\s*(?:\d+:\d+\s+)?(?P<reason>fraglimit|timelimit) hit\.\s*$", re.IGNORECASE)

def match_end_signal(line):
    """Return match end reason only for an explicit engine message."""
    match = MATCH_END_RE.fullmatch(line.strip())
    return match.group("reason").lower() if match else None


def clip_dialog(text, limit=2800):
    """Keep result text inside what the Windows message box can show."""
    text = str(text).replace('\x00', '')
    if len(text) <= limit:
        return text
    return text[:limit].rstrip() + '\n…'

def game_log_candidates(exe, mod_name, home=None, documents=None):
    """Locate console logs for both portable engines and Yamagi's per-user home.

    Yamagi Quake II on Windows places logs under Documents/YamagiQ2/<mod>/
    rather than next to the executable. Only monitor the selected mod.
    """
    exe=Path(exe)
    home=Path(home) if home is not None else Path.home()
    docs=Path(documents) if documents is not None else home / 'Documents'
    roots=[exe.parent / mod_name, exe.parent / 'baseq2', exe.parent]
    roots.extend([docs / 'YamagiQ2' / mod_name,
                  home / 'OneDrive' / 'Documents' / 'YamagiQ2' / mod_name,
                  home / 'OneDrive' / 'Documents' / 'My Games' / 'YamagiQ2' / mod_name])
    # Respect redirected OneDrive Documents installations, if known.
    for var in ('OneDrive', 'OneDriveCommercial', 'OneDriveConsumer'):
        if os.environ.get(var):
            roots.append(Path(os.environ[var]) / 'Documents' / 'YamagiQ2' / mod_name)
    result=[]
    seen=set()
    for root in roots:
        path=root / 'qconsole.log'
        if str(path).casefold() not in seen:
            seen.add(str(path).casefold())
            result.append(path)
    return result


def initial_log_positions(paths):
    """Read appended content only; don't replay match ends from earlier games."""
    positions={}
    for path in paths:
        try:
            positions[str(path)]=path.stat().st_size
        except OSError:
            positions[str(path)]=0
    return positions


def request_window_close(pid):
    """Post WM_CLOSE only to top-level windows owned by the launched PID."""
    if os.name != "nt":
        return False
    import ctypes
    from ctypes import wintypes
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    cb_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    found = []
    def enum_window(hwnd, _):
        process_id = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(process_id))
        if process_id.value == pid and user32.IsWindowVisible(hwnd):
            if user32.PostMessageW(hwnd, 0x0010, 0, 0):  # WM_CLOSE
                found.append(hwnd)
        return True
    callback = cb_type(enum_window)
    user32.EnumWindows(callback, 0)
    return bool(found)


from score_probe import (query_quake2_status, assess_result, obituary_attacker,
                         estimated_scores, has_complete_roster, assess_ledger_fraglimit)
from event_ledger import LiveFragLedger, parse_obituary
from score_diagnostics import ScoreDiagnostics
from core import make_launch_args, make_launch_config, safe_map_name, map_family, map_author
from match_report import (
    build_brief,
    clear_result,
    grade_objectives,
    make_challenge_id,
    objectives_for_cz_tile,
    read_result,
    result_matches,
    summarize_match_result,
    write_brief,
)
from bot_selection_panel import BotSelectionPanel
from campaign_catalog import default_campaign, editor_pool
from challenge_medals import (
    best_record,
    cell_text,
    criteria_for,
    default_raw_rules,
    describe_stars,
    DIFFICULTIES,
    difficulty_key,
    difficulty_label,
    evaluate_run,
    format_time,
    loosest_death_cap,
    parse_rules,
    raw_rules,
    record_best,
    skill_for_difficulty,
    star_glyphs,
    star_rules_document,
)

# Match the launcher palette without importing launcher (it imports this module).
_BG = '#111827'
_PANEL = '#192337'
_PANEL_SEL = '#24344d'
_INK = '#eaf1fb'
_MUTED = '#93a4b9'
_GOLD = '#f4c866'
_TEAL = '#3bd3b5'

def _campaign_slug(name, taken) -> str:
    """File name for a campaign. Taken slugs get a numeric suffix."""
    raw = re.sub(r'[^a-z0-9]+', '-', str(name or '').casefold()).strip('-')[:40]
    base = raw or 'campaign'
    candidate = base
    number = 2
    while candidate in taken:
        suffix = f'-{number}'
        candidate = f'{base[:max(1, 40 - len(suffix))]}{suffix}'.strip('-')
        number += 1
        if number > 500:
            return f'{base[:20]}-{secrets.token_hex(3)}'
    return candidate


class ChallengeCampaign:
    def __init__(self, app, parent):
        self.app, self.parent = app, parent
        self.data_dir = app_data_dir(app)
        self.path = self.data_dir / 'challenge_campaign.json'
        self.campaign_id = ''
        self.campaign_path = None
        self.challenges = []
        self.progress = {}
        self._campaign_name_text = 'Arena Circuit'
        self._enemy_photos = []
        self._icon_cache = {}
        self._editor = None
        self._editor_index = None
        self._editor_id = None
        self.selected_index = None
        self.active_index = None
        self.awaiting_result = False
        self.end_signal = None
        self._close_after_id = None
        self._force_after_id = None
        self._match_brief = None
        self._match_mod_dir = None
        self._match_result = None
        options = self._read_options()
        self.auto_exit = tk.BooleanVar(value=bool(options.get('auto_exit', True)))
        self.difficulty = tk.StringVar(value=difficulty_label(options.get('difficulty', 'normal')))
        self.campaign_name = tk.StringVar(value='')
        self._open_library()
        self.log_status = tk.StringVar(value='Log monitor: not running')
        self.log_paths = []
        self.score_status = tk.StringVar(value='Scores: not monitoring')
        self.live_scores = {}
        self.final_scores = {}
        self.score_port = 27910
        self.score_player_name = ''
        self.score_generation = 0
        self.score_pending = False
        self.score_last_poll = 0.0
        self.score_results = queue.SimpleQueue()
        self.ledger = LiveFragLedger()
        self.diagnostics = ScoreDiagnostics()
        self.logged_kills = {}
        self.kills_since_snapshot = {}
        self.final_estimate = {}
        self.score_estimate_changed = False
        self.observed_first_client = None
        self._last_log_seen = None

        self.title = tk.StringVar()
        self.map = tk.StringVar()
        self.bots = tk.StringVar(value='3')
        self.skill = tk.StringVar(value='1')
        self.condition = tk.StringVar(value='Frag limit')
        self.target = tk.StringVar(value='5')
        self.max_deaths = tk.StringVar(value='5')
        self.kind = tk.StringVar(value='Deathmatch')
        self.star_p1 = tk.StringVar(value='3')
        self.star_p2 = tk.StringVar(value='2')
        self.star_p3 = tk.StringVar(value='1')
        self.star2_deaths = tk.StringVar(value='2')
        self.star3_deaths = tk.StringVar(value='0')
        self._build()
        self.refresh()

    @staticmethod
    def normalize_challenge(raw):
        """Ensure legacy tiles default to deathmatch kind; support objectives."""
        c = dict(raw) if isinstance(raw, dict) else {}
        kind = str(c.get('kind', 'deathmatch')).casefold()
        if kind in ('pocketbot', 'coop', 'co-op'):
            c['kind'] = 'pocketbot'
        elif kind in ('objectives', 'objective', 'cz', 'objectives (cz)', 'objectives(cz)'):
            c['kind'] = 'objectives'
        else:
            c['kind'] = 'deathmatch'
        c.setdefault('title', 'Challenge')
        if c['kind'] == 'pocketbot':
            c.setdefault('map', 'base1')
        else:
            c.setdefault('map', 'q2dm1')
        c.setdefault('bots', 3)
        c.setdefault('skill', 1)
        c.setdefault('condition', 'Frag limit')
        if c['kind'] == 'objectives':
            c.setdefault('target', 10)
            c.setdefault('max_deaths', 5)
            try:
                frag = int(c.get('target', 10))
            except (TypeError, ValueError):
                frag = 10
                c['target'] = frag
            try:
                deaths = int(c.get('max_deaths', 5))
            except (TypeError, ValueError):
                deaths = 5
                c['max_deaths'] = deaths
            objs = c.get('objectives')
            if not isinstance(objs, list) or not objs:
                c['objectives'] = objectives_for_cz_tile(frag, deaths)
            c['condition'] = 'Frag limit'
        else:
            c.setdefault('target', 5)
        c.setdefault('story', '')
        if not isinstance(c.get('story'), str):
            c['story'] = str(c.get('story') or '')
        c['story'] = c['story'][:2000]
        return c

    def _campaigns_dir(self):
        return self.data_dir / 'campaigns'

    def _campaign_file(self, campaign_id):
        return self._campaigns_dir() / f'{campaign_id}.json'

    def _list_campaigns(self):
        folder = self._campaigns_dir()
        if not folder.is_dir():
            return []
        rows = []
        for path in folder.glob('*.json'):
            try:
                data = json.loads(path.read_text(encoding='utf-8'))
            except (OSError, ValueError):
                continue
            if not isinstance(data, dict):
                continue
            name = str(data.get('name') or path.stem).strip() or path.stem
            missions = data.get('challenges')
            rows.append({
                'id': path.stem,
                'name': name[:80],
                'missions': len(missions) if isinstance(missions, list) else 0,
            })
        rows.sort(key=lambda row: (row['name'].casefold(), row['id']))
        return rows

    def _read_legacy_progress(self):
        try:
            value = json.loads((self.data_dir / 'challenge_progress.json').read_text(encoding='utf-8'))
        except (OSError, ValueError):
            return {}
        return value if isinstance(value, dict) else {}

    def _migrate_legacy_campaign(self):
        """Copy the old single campaign file into campaigns/ once."""
        if self._list_campaigns():
            return
        try:
            value = json.loads(self.path.read_text(encoding='utf-8'))
        except (OSError, ValueError):
            return
        if not isinstance(value, list) or not value:
            return
        challenges = [self.normalize_challenge(row) for row in value if isinstance(row, dict)]
        if not challenges:
            return
        circuit = any(str(row.get('id') or '').startswith('circuit-') for row in challenges)
        name = 'Arena Circuit' if circuit else 'Campaign'
        self._create_campaign(
            name, challenges, self._read_legacy_progress(), self.difficulty.get(), switch=False)

    def _open_library(self):
        self._migrate_legacy_campaign()
        rows = self._list_campaigns()
        active = str(self._read_options().get('active_campaign') or '')
        ordered = sorted(rows, key=lambda row: row['id'] != active)
        for row in ordered:
            try:
                self._load_campaign(row['id'], persist_current=False)
                return
            except OSError:
                continue
        self._create_campaign(
            'Arena Circuit', default_campaign(), {}, self.difficulty.get(), switch=True)

    def _create_campaign(self, name, challenges, progress, difficulty, switch=True):
        name = str(name or '').strip()[:80] or 'Campaign'
        taken = {row['id'] for row in self._list_campaigns()}
        campaign_id = _campaign_slug(name, taken)
        payload = {
            'id': campaign_id,
            'name': name,
            'difficulty': difficulty_key(difficulty),
            'challenges': copy.deepcopy(list(challenges or [])),
            'progress': copy.deepcopy(progress if isinstance(progress, dict) else {}),
        }
        self._write_payload(self._campaign_file(campaign_id), payload)
        if switch:
            self._load_campaign(campaign_id, persist_current=False)
        return campaign_id

    def _load_campaign(self, campaign_id, persist_current=True):
        campaign_id = str(campaign_id or '').strip()
        path = self._campaign_file(campaign_id)
        if persist_current and self.campaign_path is not None and campaign_id != self.campaign_id:
            try:
                self._write_document()
            except OSError:
                pass
        try:
            data = json.loads(path.read_text(encoding='utf-8'))
        except (OSError, ValueError):
            data = None
        if not isinstance(data, dict):
            raise OSError(f'Could not read {path.name}.')
        self.campaign_id = campaign_id
        self.campaign_path = path
        name = str(data.get('name') or campaign_id).strip()[:80] or campaign_id
        self._campaign_name_text = name
        try:
            self.campaign_name.set(name)
        except tk.TclError:
            pass
        try:
            self.difficulty.set(difficulty_label(data.get('difficulty', 'normal')))
        except tk.TclError:
            pass
        dirty = False
        rows = []
        raw_rows = data.get('challenges')
        if not isinstance(raw_rows, list):
            raw_rows = []
        for raw in raw_rows:
            if not isinstance(raw, dict):
                continue
            row = self.normalize_challenge(raw)
            if not str(row.get('id') or '').strip():
                row['id'] = secrets.token_hex(6)
                dirty = True
            rows.append(row)
        self.challenges = rows
        progress = data.get('progress')
        self.progress = progress if isinstance(progress, dict) else {}
        self.selected_index = None
        if dirty:
            self._write_document()
        else:
            self._remember_active()
        if self._ui_ready():
            self.refresh()

    def _campaign_name(self):
        var = getattr(self, 'campaign_name', None)
        if var is not None:
            try:
                text = var.get().strip()
            except tk.TclError:
                text = ''
            if text:
                self._campaign_name_text = text[:80]
                return self._campaign_name_text
            fallback = getattr(self, '_campaign_name_text', '') or 'Campaign'
            try:
                var.set(fallback)
            except tk.TclError:
                pass
            return fallback
        return getattr(self, '_campaign_name_text', '') or 'Campaign'

    def _write_payload(self, path, payload):
        path.parent.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix('.tmp')
        tmp.write_text(json.dumps(payload, indent=2), encoding='utf-8')
        tmp.replace(path)

    def _write_document(self):
        """Write the open campaign, and rename its file when the name changes."""
        if not self.campaign_id or self.campaign_path is None:
            return
        name = self._campaign_name()
        taken = {row['id'] for row in self._list_campaigns() if row['id'] != self.campaign_id}
        desired = _campaign_slug(name, taken)
        path = self._campaign_file(desired)
        payload = {
            'id': desired,
            'name': name,
            'difficulty': difficulty_key(self.difficulty.get()),
            'challenges': self.challenges,
            'progress': self.progress if isinstance(self.progress, dict) else {},
        }
        self._write_payload(path, payload)
        previous = self.campaign_path
        self.campaign_id = desired
        self.campaign_path = path
        if previous != path and previous.is_file():
            try:
                previous.unlink()
            except OSError:
                pass
        self._remember_active()

    def _write_progress(self):
        self._write_document()

    def _ui_ready(self):
        inner = getattr(self, 'list_inner', None)
        if inner is None:
            return False
        try:
            return bool(inner.winfo_exists())
        except tk.TclError:
            return False

    def _match_busy(self):
        if self.awaiting_result:
            messagebox.showwarning(
                'Match in progress', 'Finish or close the match before switching campaigns.')
            return True
        proc = getattr(self.app, 'process', None)
        if proc is not None and proc.poll() is None:
            messagebox.showwarning(
                'Match in progress', 'Finish or close the match before switching campaigns.')
            return True
        return False

    def save_campaign(self):
        try:
            self._write_document()
        except OSError as exc:
            messagebox.showerror('Save failed', str(exc))
            return
        self._status(f'Saved campaign "{self._campaign_name()}".')

    def save_campaign_as(self):
        if self._match_busy():
            return
        name = simpledialog.askstring(
            'Save campaign as', 'Name for the copy:',
            parent=self.parent.winfo_toplevel(), initialvalue=self._campaign_name())
        if name is None:
            return
        name = name.strip()[:80]
        if not name:
            return
        try:
            self._write_document()
            self._create_campaign(
                name, self.challenges, self.progress, self.difficulty.get(), switch=True)
        except OSError as exc:
            messagebox.showerror('Save failed', str(exc))
            return
        self._status(f'Saved campaign "{self._campaign_name()}".')

    def new_campaign(self):
        if self._match_busy():
            return
        name = simpledialog.askstring(
            'New campaign', 'Name for the new campaign:',
            parent=self.parent.winfo_toplevel())
        if name is None:
            return
        name = name.strip()[:80]
        if not name:
            return
        try:
            self._write_document()
            self._create_campaign(name, [], {}, self.difficulty.get(), switch=True)
        except OSError as exc:
            messagebox.showerror('New campaign failed', str(exc))
            return
        self._status(f'Created campaign "{self._campaign_name()}".')

    def load_campaign_dialog(self):
        if self._match_busy():
            return
        rows = self._list_campaigns()
        if not rows:
            messagebox.showinfo('No campaigns', 'Save a campaign first.')
            return
        dialog = tk.Toplevel(self.parent)
        dialog.title('Load campaign')
        dialog.transient(self.parent.winfo_toplevel())
        dialog.geometry('420x360')
        dialog.minsize(320, 240)
        dialog.grab_set()
        ttk.Label(dialog, text='Choose a campaign', font=('Segoe UI Semibold', 12)).pack(
            anchor='w', padx=16, pady=(16, 4))
        ttk.Label(dialog, text=str(self._campaigns_dir()), style='Muted.TLabel', wraplength=380).pack(
            anchor='w', padx=16)
        frame = ttk.Frame(dialog, padding=(16, 8, 16, 8))
        frame.pack(fill='both', expand=True)
        listing = tk.Listbox(frame, activestyle='none', font=('Segoe UI', 10), height=10)
        listing.pack(side='left', fill='both', expand=True)
        scroll = ttk.Scrollbar(frame, orient='vertical', command=listing.yview)
        scroll.pack(side='right', fill='y')
        listing.configure(yscrollcommand=scroll.set)
        current = self.campaign_id
        selected_at = 0
        for index, row in enumerate(rows):
            listing.insert('end', f'{row["name"]}    {row["missions"]} missions')
            if row['id'] == current:
                selected_at = index
        listing.selection_set(selected_at)
        listing.see(selected_at)

        def choose(_event=None):
            picked = listing.curselection()
            if not picked:
                return
            campaign_id = rows[picked[0]]['id']
            dialog.grab_release()
            dialog.destroy()
            try:
                self._load_campaign(campaign_id)
            except OSError as exc:
                messagebox.showerror('Load failed', str(exc))
                return
            self._status(f'Loaded campaign "{self._campaign_name()}".')

        listing.bind('<Double-Button-1>', choose)
        buttons = ttk.Frame(dialog, padding=(16, 0, 16, 16))
        buttons.pack(fill='x')
        ttk.Button(buttons, text='Cancel', command=dialog.destroy).pack(side='right')
        ttk.Button(buttons, text='Load', command=choose).pack(side='right', padx=(0, 8))

    def _status(self, text):
        fn = getattr(self.app, 'status', None)
        if callable(fn):
            fn(text)

    def _read_options(self):
        try:
            data=json.loads(self.path.with_name('challenge_options.json').read_text(encoding='utf-8'))
        except (OSError, ValueError, AttributeError):
            return {}
        return data if isinstance(data, dict) else {}

    def _save_options(self):
        options=self.path.with_name('challenge_options.json')
        options.parent.mkdir(parents=True,exist_ok=True)
        data=self._read_options()
        data['auto_exit']=bool(self.auto_exit.get())
        data['difficulty']=difficulty_key(self.difficulty.get())
        if self.campaign_id:
            data['active_campaign']=self.campaign_id
        options.write_text(json.dumps(data,indent=2),encoding='utf-8')

    def _remember_active(self):
        try:
            self._save_options()
        except OSError:
            pass

    def _save_auto_exit(self):
        self._save_options()

    def _on_difficulty(self, _event=None):
        self.difficulty.set(difficulty_label(self.difficulty.get()))
        self._save_options()
        try:
            self._write_document()
        except OSError:
            pass
        try:
            self.refresh()
        except tk.TclError:
            pass

    def _save(self):
        try:
            self._write_document()
        except tk.TclError:
            pass

    def _build(self):
        intro=ttk.Frame(self.parent)
        intro.pack(fill='x', padx=20, pady=(16, 6))
        ttk.Label(intro, text='MISSION SELECT', font=('Segoe UI Semibold', 17)).pack(anchor='w')
        ttk.Label(intro, text='Pick a mission and launch. Stars record how well you finished. Edit when you want to change the rules or add a story.',
                  style='Muted.TLabel').pack(anchor='w', pady=(4, 0))
        camp_row = ttk.Frame(intro)
        camp_row.pack(anchor='w', fill='x', pady=(10, 0))
        ttk.Label(camp_row, text='Campaign').pack(side='left')
        name_entry = ttk.Entry(camp_row, textvariable=self.campaign_name, width=28)
        name_entry.pack(side='left', padx=(8, 0))
        name_entry.bind('<Return>', lambda _e: self.save_campaign())
        name_entry.bind('<FocusOut>', lambda _e: self._save())
        ttk.Button(camp_row, text='Save', command=self.save_campaign).pack(side='left', padx=(8, 0))
        ttk.Button(camp_row, text='Save as', command=self.save_campaign_as).pack(side='left', padx=(6, 0))
        ttk.Button(camp_row, text='New', command=self.new_campaign).pack(side='left', padx=(6, 0))
        ttk.Button(camp_row, text='Load', command=self.load_campaign_dialog).pack(side='left', padx=(6, 0))
        diff_row = ttk.Frame(intro)
        diff_row.pack(anchor='w', pady=(8, 0))
        ttk.Label(diff_row, text='Difficulty').pack(side='left')
        self.difficulty_combo = ttk.Combobox(
            diff_row, textvariable=self.difficulty, state='readonly', width=12,
            values=[label for _key, label, _skill in DIFFICULTIES])
        self.difficulty_combo.pack(side='left', padx=(8, 0))
        self.difficulty_combo.bind('<<ComboboxSelected>>', self._on_difficulty)
        ttk.Label(diff_row, text='Stars and best times are saved separately for each difficulty.',
                  style='Muted.TLabel').pack(side='left', padx=(12, 0))
        body=ttk.Frame(self.parent)
        body.pack(fill='both', expand=True, padx=20, pady=8)
        body.columnconfigure(0, weight=2, minsize=320)
        body.columnconfigure(1, weight=3, minsize=420)
        body.rowconfigure(0, weight=1)
        left=ttk.Frame(body)
        left.grid(row=0, column=0, sticky='nsew', padx=(0, 16))
        ttk.Label(left, text='MISSIONS', font=('Segoe UI Semibold', 11)).pack(anchor='w')
        list_wrap=ttk.Frame(left)
        list_wrap.pack(fill='both', expand=True, pady=(8, 0))
        self.list_canvas=tk.Canvas(list_wrap, bg=_BG, highlightthickness=0, bd=0)
        scroll=ttk.Scrollbar(list_wrap, orient='vertical', command=self.list_canvas.yview)
        self.list_canvas.configure(yscrollcommand=scroll.set)
        self.list_canvas.pack(side='left', fill='both', expand=True)
        scroll.pack(side='right', fill='y')
        self.list_inner=tk.Frame(self.list_canvas, bg=_BG)
        self.list_window=self.list_canvas.create_window((0, 0), window=self.list_inner, anchor='nw')
        self.list_inner.bind('<Configure>', lambda _e: self.list_canvas.configure(scrollregion=self.list_canvas.bbox('all')))
        self.list_canvas.bind('<Configure>', lambda e: self.list_canvas.itemconfigure(self.list_window, width=e.width))
        self.list_canvas.bind('<MouseWheel>', self._on_mission_wheel)
        bar=ttk.Frame(left)
        bar.pack(fill='x', pady=(8, 0))
        ttk.Button(bar, text='New mission', command=self.new).pack(side='left')
        ttk.Button(bar, text='Move up', command=lambda: self.move(-1)).pack(side='left', padx=(8, 0))
        ttk.Button(bar, text='Move down', command=lambda: self.move(1)).pack(side='left', padx=(6, 0))

        right=ttk.Frame(body)
        right.grid(row=0, column=1, sticky='nsew')
        self.brief_kicker=ttk.Label(right, text='MISSION', style='Muted.TLabel')
        self.brief_kicker.pack(anchor='w')
        self.brief_title=ttk.Label(right, text='Select a mission', font=('Segoe UI Semibold', 20), wraplength=560)
        self.brief_title.pack(anchor='w', pady=(2, 0))
        self.brief_meta=ttk.Label(right, text='', style='Muted.TLabel', wraplength=560)
        self.brief_meta.pack(anchor='w', pady=(4, 0))
        self.brief_medal=tk.Label(right, text='', bg=_BG, fg=_GOLD, font=('Segoe UI Semibold', 16), anchor='w')
        self.brief_medal.pack(anchor='w', pady=(12, 0))
        self.brief_story=tk.Label(right, text='', bg=_BG, fg=_INK, justify='left', anchor='w', wraplength=560, font=('Segoe UI', 11))
        self.brief_story.pack(anchor='w', pady=(12, 0))
        ttk.Label(right, text='HOW TO EARN STARS', style='Muted.TLabel').pack(anchor='w', pady=(16, 4))
        self.brief_rules=tk.Label(right, text='', bg=_BG, fg=_INK, justify='left', anchor='w', wraplength=560, font=('Segoe UI', 10))
        self.brief_rules.pack(anchor='w')
        self.enemy_heading=ttk.Label(right, text='ENEMIES', style='Muted.TLabel')
        self.enemy_heading.pack(anchor='w', pady=(16, 4))
        self.enemy_row=tk.Frame(right, bg=_BG)
        self.enemy_row.pack(anchor='w', fill='x')
        self.enemy_note=ttk.Label(right, text='', style='Muted.TLabel', wraplength=560)
        self.enemy_note.pack(anchor='w', pady=(4, 0))
        ttk.Button(right, text='Launch mission  ▶', style='Accent.TButton', command=self.launch).pack(fill='x', pady=(18, 6))
        ttk.Button(right, text='Launch next mission  ▶', command=self.launch_next).pack(fill='x')
        self.auto_exit_check=ttk.Checkbutton(right, text='Close the game when the match ends',
                        variable=self.auto_exit, command=self._save_auto_exit)
        self.auto_exit_check.pack(anchor='w', pady=(10, 0))
        right.bind('<Configure>', self._on_brief_resize)

        self.match_strip=ttk.Frame(right)
        ttk.Label(self.match_strip, textvariable=self.score_status, wraplength=520, style='Muted.TLabel').pack(anchor='w')
        ttk.Label(self.match_strip, textvariable=self.log_status, wraplength=520, style='Muted.TLabel').pack(anchor='w', pady=(2, 4))
        self.ledger_tree=ttk.Treeview(self.match_strip, columns=('frags', 'kills', 'deaths'), show='tree headings', height=4)
        self.ledger_tree.heading('#0', text='Participant')
        self.ledger_tree.column('#0', width=160, stretch=True)
        for col, label in [('frags', 'Net frags'), ('kills', 'Kills'), ('deaths', 'Deaths')]:
            self.ledger_tree.heading(col, text=label)
            self.ledger_tree.column(col, width=70, anchor='center', stretch=False)
        self.ledger_tree.pack(fill='x')
        self.ledger_warning=tk.StringVar(value='Waiting for a challenge match')
        ttk.Label(self.match_strip, textvariable=self.ledger_warning, style='Muted.TLabel', wraplength=520).pack(anchor='w', pady=(3, 0))

    def _is_pocketbot_kind(self):
        return self.kind.get().casefold().startswith('pocket')

    def _is_objectives_kind(self):
        return self.kind.get().casefold().startswith('obj')

    def _kind_from_ui(self):
        if self._is_pocketbot_kind():
            return 'pocketbot'
        if self._is_objectives_kind():
            return 'objectives'
        return 'deathmatch'

    def _kind_label_for_ui(self, kind):
        if kind == 'pocketbot':
            return 'PocketBot coop'
        if kind == 'objectives':
            return 'Objectives (CZ)'
        return 'Deathmatch'

    def _dialog_parent(self):
        dialog = getattr(self, '_editor', None)
        if dialog is not None:
            try:
                if dialog.winfo_exists():
                    return dialog
            except tk.TclError:
                pass
        return self.parent

    def _editor_alive(self):
        combo = getattr(self, 'condition_combo', None)
        if combo is None:
            return False
        try:
            return bool(combo.winfo_exists())
        except tk.TclError:
            return False

    def _sync_kind_ui(self):
        if not self._editor_alive():
            return
        coop = self._is_pocketbot_kind()
        objectives = self._is_objectives_kind()
        self.map_label.configure(text='Campaign map' if coop else 'Map from library')
        self.map_browse_btn.configure(text='Browse campaign maps…' if coop else 'Browse map library…')
        self.bots_label.configure(text='Opponents selected' if not coop else 'Hostile bots selected')
        state = 'disabled' if coop else 'readonly'
        self.condition_combo.configure(state=state)
        entry_state = 'disabled' if coop else 'normal'
        self.target_entry.configure(state=entry_state)
        if coop:
            self.condition.set('Manual (map clear)')
            self.rule_hint.configure(
                text='Clear the map, the time to finish, the percent of monsters killed, and bots rescued can each earn a star.')
        elif objectives:
            self.condition.set('Frag limit')
            self.target_label.configure(text='Frag target (ends the match)')
            self.rule_hint.configure(
                text='The frag target ends the match. Gold is the full star bar. Silver and bronze copy the next star up until you change them.')
        else:
            if self.condition.get() == 'Manual (map clear)':
                self.condition.set('Frag limit')
            self.target_label.configure(text='Target (frags or minutes)')
            self.rule_hint.configure(
                text='Finish place is the usual split. Kills, deaths, and time are optional.')
        kind = self._kind_from_ui()
        if kind != getattr(self, '_star_kind', kind):
            self._star_kind = kind
            try:
                target = int(self.target.get())
            except (TypeError, ValueError):
                target = 10
            self._star_draft = default_raw_rules(kind, target)
        self._rebuild_star_grid()

    def _rebuild_star_grid(self):
        box = getattr(self, 'star_box', None)
        if box is None:
            return
        try:
            if not box.winfo_exists():
                return
            for child in box.winfo_children():
                child.destroy()
        except tk.TclError:
            return
        kind = self._kind_from_ui()
        draft = getattr(self, '_star_draft', None) or default_raw_rules(kind)
        self._rule_vars = {}
        headers = ((3, 'Gold'), (2, 'Silver'), (1, 'Bronze'))
        ttk.Label(box, text='').grid(row=0, column=0, sticky='w')
        for col, (_level, name) in enumerate(headers, start=1):
            ttk.Label(box, text=name).grid(row=0, column=col, padx=(8, 0), sticky='w')
        for row, (key, label) in enumerate(criteria_for(kind), start=1):
            ttk.Label(box, text=label).grid(row=row, column=0, sticky='w', pady=2)
            for col, (level, _name) in enumerate(headers, start=1):
                var = tk.StringVar(value=cell_text(level, key, draft.get(level) or {}))
                self._rule_vars[(level, key)] = var
                if key == 'clear':
                    values = ['Yes', 'Off'] if level == 3 else ['Inherit', 'Yes', 'Off']
                    widget = ttk.Combobox(box, textvariable=var, values=values, state='readonly', width=10)
                elif level == 3:
                    widget = ttk.Entry(box, textvariable=var, width=12)
                else:
                    widget = ttk.Combobox(box, textvariable=var, values=['Inherit', 'Off'], width=10)
                widget.grid(row=row, column=col, padx=(8, 0), pady=2, sticky='w')

    def browse_maps(self):
        if self._is_pocketbot_kind():
            self._browse_campaign_maps()
        else:
            self._browse_library_maps()

    def _browse_campaign_maps(self):
        pb = getattr(self.app, 'pocketbot_tab', None)
        maps = pb.campaign_maps() if pb else []
        if not maps:
            messagebox.showinfo('No campaign maps',
                                'Open the PocketBot tab, choose the PocketBot mod folder, and load loadouts.cfg first.')
            return
        dialog = tk.Toplevel(self._dialog_parent())
        dialog.title('Choose campaign map — PocketBot')
        dialog.transient(self.parent.winfo_toplevel())
        dialog.geometry('480x520')
        dialog.grab_set()
        panel = ttk.Frame(dialog, padding=12)
        panel.pack(fill='both', expand=True)
        ttk.Label(panel, text='PocketBot campaign maps from loadouts.cfg',
                  font=('Segoe UI Semibold', 12)).pack(anchor='w')
        table = ttk.Treeview(panel, columns=('map',), show='tree headings', selectmode='browse')
        table.heading('#0', text='Unit / map')
        table.column('#0', width=320)
        table.heading('map', text='MAP')
        table.column('map', width=100)
        table.pack(fill='both', expand=True, pady=10)
        if pb and pb.loadouts.units:
            for i, unit in enumerate(pb.loadouts.units):
                uid = f'u{i}'
                table.insert('', 'end', iid=uid, text=unit.title, open=True)
                for name in unit.maps:
                    sec = pb.loadouts.section(name)
                    mark = ' ★' if sec and sec.is_chapter_start else ''
                    table.insert(uid, 'end', iid=name, text=f'{name}{mark}', values=(name,))
        else:
            for name in maps:
                table.insert('', 'end', iid=name, text=name, values=(name,))
        def choose(_=None):
            sel = table.selection()
            if not sel:
                return
            iid = sel[0]
            if iid.startswith('u'):
                return
            self.map.set(iid)
            dialog.destroy()
        table.bind('<Double-1>', choose)
        bar = ttk.Frame(panel)
        bar.pack(fill='x')
        ttk.Button(bar, text='Cancel', command=dialog.destroy).pack(side='right')
        ttk.Button(bar, text='Use selected map', command=choose).pack(side='right', padx=(0, 8))

    def _browse_library_maps(self):
        """Select a map using the main library's scanned records and metadata."""
        dialog=tk.Toplevel(self._dialog_parent())
        dialog.title('Choose map — Map Library')
        dialog.transient(self.parent.winfo_toplevel())
        dialog.geometry('920x560')
        dialog.minsize(680,380)
        dialog.grab_set()
        panel=ttk.Frame(dialog,padding=12);panel.pack(fill='both',expand=True)
        ttk.Label(panel,text='Select a map from the scanned Map Library',
                  font=('Segoe UI Semibold',13)).pack(anchor='w')
        filters=ttk.Frame(panel);filters.pack(fill='x',pady=(10,8))
        query=tk.StringVar()
        ttk.Label(filters,text='Search').pack(side='left',padx=(0,7))
        entry=search_entry(filters,textvariable=query)
        entry.pack(side='left',fill='x',expand=True)
        family=tk.StringVar(value='All families')
        families=sorted({map_family(r.name,r.family_override) for r in self.app.records})
        ttk.Combobox(filters,textvariable=family,state='readonly',
                     values=['All families',*families],width=24).pack(side='left',padx=(10,0))
        frame=ttk.Frame(panel);frame.pack(fill='both',expand=True)
        columns=('map','family','type','route','played','star')
        table=ttk.Treeview(frame,columns=columns,show='headings',selectmode='browse')
        for col,label,width in [('map','MAP',150),('family','FAMILY',180),
                                ('type','TYPE',115),('route','ROUTES',130),
                                ('played','PLAYS',55),('star','★',40)]:
            table.heading(col,text=label)
            table.column(col,width=width,minwidth=35,stretch=(col in ('map','family')))
        scroll=ttk.Scrollbar(frame,orient='vertical',command=table.yview)
        table.configure(yscrollcommand=scroll.set)
        table.pack(side='left',fill='both',expand=True)
        scroll.pack(side='right',fill='y')
        count=ttk.Label(panel,text='')
        count.pack(anchor='w',pady=(7,0))
        def populate(*_):
            previous=table.selection()
            table.delete(*table.get_children())
            term=query.get().strip().casefold()
            shown=0
            for r0 in self.app.records:
                r=self.app.lib.record(r0.name)
                if r.obsolete and not r.keep_version:
                    continue
                fam=map_family(r.name,r.family_override)
                if family.get()!='All families' and fam!=family.get(): continue
                if term and not any(term in value.casefold() for value in
                                    (r.name,r.notes,map_author(r),fam)): continue
                effective=r.map_type if r.mode_override=='Auto' else r.mode_override
                route=('In active mod' if r.route_active_files else
                       'Elsewhere' if r.route_files else 'Missing')
                table.insert('', 'end',iid=r.name,
                             values=(r.name,fam,effective,route,r.played_count,
                                     '★' if r.favorite else ''))
                shown+=1
            if previous and table.exists(previous[0]):
                table.selection_set(previous[0])
            elif self.map.get() and table.exists(self.map.get()):
                table.selection_set(self.map.get())
                table.see(self.map.get())
            count.configure(text=f'{shown} of {len(self.app.records)} scanned maps')
        def choose(_=None):
            selection=table.selection()
            if not selection:return
            self.map.set(selection[0])
            dialog.destroy()
        query.trace_add('write',populate)
        family.trace_add('write',populate)
        table.bind('<Double-1>',choose)
        bar=ttk.Frame(panel);bar.pack(fill='x',pady=(10,0))
        ttk.Button(bar,text='Cancel',command=dialog.destroy).pack(side='right')
        ttk.Button(bar,text='Use selected map',command=choose).pack(side='right',padx=(0,8))
        populate()
        entry.focus_set()

    def _on_mission_wheel(self, event):
        self.list_canvas.yview_scroll(int(-event.delta / 120), 'units')

    def _on_brief_resize(self, event):
        wrap = max(280, event.width - 8)
        for widget in (self.brief_title, self.brief_meta, self.brief_story, self.brief_rules, self.enemy_note):
            try:
                widget.configure(wraplength=wrap)
            except tk.TclError:
                pass

    def _kind_blurb(self, challenge):
        kind = challenge.get('kind')
        if kind == 'pocketbot':
            return 'PocketBot coop'
        if kind == 'objectives':
            return 'Objectives'
        condition = challenge.get('condition') or 'Frag limit'
        return f'Deathmatch · {condition}'

    def refresh(self):
        if self.challenges and (self.selected_index is None or self.selected_index >= len(self.challenges)):
            self.selected_index = 0 if self.selected_index is None else len(self.challenges) - 1
        if not self.challenges:
            self.selected_index = None
        for child in self.list_inner.winfo_children():
            child.destroy()
        if not self.challenges:
            tk.Label(self.list_inner, text='No missions yet.', bg=_BG, fg=_MUTED,
                     font=('Segoe UI', 10)).pack(anchor='w', padx=8, pady=12)
        dirty = False
        for i, raw in enumerate(self.challenges):
            challenge = self.normalize_challenge(raw)
            if not str(challenge.get('id') or '').strip():
                challenge['id'] = secrets.token_hex(6)
                dirty = True
            self.challenges[i] = challenge
            self._mission_row(i, challenge)
        if dirty:
            try:
                self._save()
            except OSError:
                pass
        self.show_mission()

    def _mission_row(self, index, challenge):
        selected = index == self.selected_index
        bg = _PANEL_SEL if selected else _PANEL
        row = tk.Frame(self.list_inner, bg=bg, highlightthickness=1,
                       highlightbackground=_TEAL if selected else '#324156')
        row.pack(fill='x', pady=4)
        stars, best = best_record(self.progress, challenge.get('id'), self.difficulty.get())
        head = tk.Frame(row, bg=bg)
        head.pack(fill='x', padx=4, pady=(6, 0))
        title = tk.Label(head, text=f'{index + 1:02d}   {challenge["title"]}', bg=bg, fg=_INK,
                         font=('Segoe UI Semibold', 11), anchor='w')
        title.pack(side='left', fill='x', expand=True, padx=(6, 0))
        kebab = tk.Label(head, text='⋮', bg=bg, fg=_MUTED, font=('Segoe UI', 14), padx=8)
        kebab.pack(side='right')
        kebab.bind('<Button-1>', lambda e, i=index: self._open_row_menu(e, i))
        kebab.bind('<Enter>', lambda _e, w=kebab: w.configure(fg=_INK))
        kebab.bind('<Leave>', lambda _e, w=kebab: w.configure(fg=_MUTED))
        meta = tk.Label(row, text=f'{self._kind_blurb(challenge)}  ·  {challenge["map"]}',
                        bg=bg, fg=_MUTED, font=('Segoe UI', 9), anchor='w')
        meta.pack(fill='x', padx=10)
        foot = tk.Frame(row, bg=bg)
        foot.pack(fill='x', padx=8, pady=(4, 8))
        medal = tk.Label(foot, text=star_glyphs(stars, ' '), bg=bg,
                         fg=_GOLD if stars else _MUTED, font=('Segoe UI Semibold', 12))
        medal.pack(side='left')
        clock = tk.Label(foot, text=format_time(best), bg=bg, fg=_MUTED, font=('Segoe UI', 9))
        clock.pack(side='left', padx=(10, 0))
        for widget in (row, head, title, meta, medal, clock):
            widget.bind('<Button-1>', lambda _e, i=index: self.select(i))
            widget.bind('<Double-Button-1>', lambda _e, i=index: self._launch_index(i))
            widget.bind('<MouseWheel>', self._on_mission_wheel)

    def _open_row_menu(self, event, index):
        menu = tk.Menu(self.parent, tearoff=0)
        menu.add_command(label='Edit', command=lambda: self.edit(index))
        menu.add_command(label='Delete', command=lambda: self.delete(index))
        try:
            menu.tk_popup(event.x_root, event.y_root)
        finally:
            menu.grab_release()

    def select(self, index):
        if not 0 <= index < len(self.challenges):
            return
        self.selected_index = index
        self.refresh()

    def show_mission(self):
        index = self.selected_index
        if index is None or not (0 <= index < len(self.challenges)):
            self.brief_kicker.configure(text='MISSION')
            self.brief_title.configure(text='Select a mission')
            self.brief_meta.configure(text='')
            self.brief_medal.configure(text='')
            self.brief_story.configure(text='Create a mission to start the campaign.', fg=_MUTED)
            self.brief_rules.configure(text='')
            self._show_opponents(None)
            return
        challenge = self.normalize_challenge(self.challenges[index])
        stars, best = best_record(self.progress, challenge.get('id'), self.difficulty.get())
        self.brief_kicker.configure(text=f'MISSION {index + 1:02d}')
        self.brief_title.configure(text=challenge['title'])
        self.brief_meta.configure(text=(
            f'{self._kind_blurb(challenge)}  ·  {challenge["map"]}  ·  '
            f'{challenge["bots"]} bots  ·  {difficulty_label(self.difficulty.get())}'))
        self.brief_medal.configure(
            text=f'{star_glyphs(stars, "  ")}     Best  {format_time(best)}',
            fg=_GOLD if stars else _MUTED)
        story = str(challenge.get('story') or '').strip()
        self.brief_story.configure(
            text=story or 'No story yet. Edit this mission to add one.',
            fg=_INK if story else _MUTED)
        self.brief_rules.configure(text='\n'.join(describe_stars(challenge)))
        self._show_opponents(challenge)

    def _selected(self, event=None):
        self.show_mission()

    def _show_opponents(self, challenge):
        for child in self.enemy_row.winfo_children():
            child.destroy()
        self._enemy_photos = []
        if not challenge:
            self.enemy_heading.configure(text='')
            self.enemy_note.configure(text='')
            return
        opponents, heading, note = self._mission_opponents(challenge)
        self.enemy_heading.configure(text=heading)
        self.enemy_note.configure(text=note)
        if not opponents:
            return
        root, mod = self._icon_root(challenge)
        for name, skin in opponents[:8]:
            cell = tk.Frame(self.enemy_row, bg=_BG)
            cell.pack(side='left', padx=(0, 10), pady=4)
            photo = self._skin_photo(root, mod, skin)
            if photo is not None:
                self._enemy_photos.append(photo)
                tk.Label(cell, image=photo, bg=_PANEL).pack()
            else:
                tk.Label(cell, text=(name[:2] or '?'), bg=_PANEL, fg=_MUTED,
                         width=4, font=('Segoe UI Semibold', 12)).pack()
            tk.Label(cell, text=name[:16], bg=_BG, fg=_INK, font=('Segoe UI', 8)).pack(pady=(3, 0))
        extra = len(opponents) - 8
        if extra > 0:
            tk.Label(self.enemy_row, text=f'+{extra}', bg=_BG, fg=_MUTED).pack(side='left', padx=4)

    def _icon_root(self, challenge):
        exe = Path(str(self.app.vars['exe'].get()).strip()) if getattr(self.app, 'vars', None) else Path()
        root = exe.parent if exe.is_file() else Path()
        kind = challenge.get('kind')
        mod = ''
        if kind in ('pocketbot', 'objectives'):
            pb = getattr(self.app, 'pocketbot_tab', None)
            if pb is not None:
                mod = str(pb.mod_var.get() or '').strip()
        if not mod and getattr(self.app, 'vars', None):
            mod = str(self.app.vars['mod'].get() or '').strip()
        return root, mod

    def _skin_photo(self, root, mod, skin):
        key = (str(root), mod, skin)
        if key in self._icon_cache:
            return self._icon_cache[key]
        photo = None
        try:
            from pcx_preview import find_skin_icon_ppm
            ppm = find_skin_icon_ppm(root, mod, skin) if root else None
            if ppm:
                photo = tk.PhotoImage(data=ppm, format='PPM')
                if photo.width() > 40:
                    photo = photo.subsample(max(1, photo.width() // 32))
        except (tk.TclError, OSError, ValueError):
            photo = None
        self._icon_cache[key] = photo
        return photo

    def _mission_opponents(self, challenge):
        stored = self._stored_opponents(challenge)
        if stored is not None:
            note = 'These bots enter the match.' if stored else 'No bots are checked for this mission yet.'
            return stored, 'ENEMIES', note
        kind = challenge.get('kind')
        try:
            count = max(0, int(challenge.get('bots') or 0))
        except (TypeError, ValueError):
            count = 0
        if kind == 'pocketbot':
            bots, limit = self._pocketbot_enemies(challenge)
            shown = bots[:limit] if limit else []
            note = 'Hostile bots from the Enemy page.' if shown else 'No hostile bots. You fight the map\'s monsters.'
            return [(b.name, b.skin) for b in shown], 'ENEMIES', note
        roster = [b for b in (getattr(self.app, 'bot_roster', None) or []) if getattr(b, 'enabled', True)]
        shown = roster[:count] if count else []
        if shown:
            note = 'Opponents from the launcher bot roster.'
        else:
            note = 'No opponents are selected in the bot roster yet.'
        return [(b.name, b.skin) for b in shown], 'ENEMIES', note

    def _stored_opponents(self, challenge):
        rows = challenge.get('opponents') if isinstance(challenge, dict) else None
        if not isinstance(rows, list):
            return None
        pairs = []
        for row in rows:
            if not isinstance(row, dict) or row.get('enabled') is False:
                continue
            name = str(row.get('name') or '').strip()
            skin = str(row.get('skin') or '').strip()
            if name and skin:
                pairs.append((name, skin))
        return pairs

    def _opponent_bots(self, challenge):
        from bot_roster import Bot
        rows = challenge.get('opponents') if isinstance(challenge, dict) else None
        if not isinstance(rows, list):
            return []
        bots = []
        for row in rows:
            if not isinstance(row, dict) or row.get('enabled') is False:
                continue
            try:
                bots.append(Bot.from_record(row))
            except (TypeError, ValueError, KeyError):
                continue
        return bots

    def _write_mission_bots(self, mod_dir, challenge, filename='bots.cfg'):
        from bot_roster import write_bot_config
        bots = self._opponent_bots(challenge)
        if not bots:
            return
        write_bot_config(mod_dir, bots, filename=filename)

    def _pocketbot_enemies(self, challenge):
        pb = getattr(self.app, 'pocketbot_tab', None)
        if pb is None:
            return [], 0
        bots = [b for b in getattr(pb, 'enemy_bots', []) if getattr(b, 'enabled', False)]
        limit = 0
        try:
            limit = max(0, int(pb.enemy_num_var.get() or 0))
        except (AttributeError, TypeError, ValueError, tk.TclError):
            limit = 0
        try:
            section = pb.loadouts.section(challenge.get('map') or '')
        except (AttributeError, TypeError):
            section = None
        if section is not None and getattr(section, 'enemy', None) is not None:
            try:
                limit = max(0, int(section.enemy))
            except (TypeError, ValueError):
                pass
        return bots, limit

    def _set_match_strip(self, visible):
        strip = getattr(self, 'match_strip', None)
        if strip is None:
            return
        try:
            if visible:
                if not strip.winfo_ismapped():
                    strip.pack(fill='x', pady=(14, 0))
            else:
                strip.pack_forget()
        except tk.TclError:
            pass

    def new(self):
        draft = self.normalize_challenge({
            'title': f'Mission {len(self.challenges) + 1}',
            'kind': 'objectives',
            'map': 'q2dm1',
            'bots': 3,
            'skill': 1,
            'condition': 'Frag limit',
            'target': 10,
            'max_deaths': 5,
            'star_rules': star_rules_document(default_raw_rules('objectives', 10)),
            'id': secrets.token_hex(6),
        })
        self._open_editor(draft, index=None)

    def edit(self, index):
        if not 0 <= index < len(self.challenges):
            return
        self.selected_index = index
        self.show_mission()
        self._open_editor(self.normalize_challenge(self.challenges[index]), index=index)

    def _open_editor(self, challenge, index):
        self._close_editor()
        self._editor_index = index
        self._editor_id = str(challenge.get('id') or secrets.token_hex(6))
        self._load_editor_vars(challenge)
        dialog = tk.Toplevel(self.parent)
        dialog.title('New mission' if index is None else 'Edit mission')
        dialog.transient(self.parent.winfo_toplevel())
        dialog.geometry('1080x800')
        dialog.minsize(880, 640)
        dialog.grab_set()
        self._editor = dialog
        dialog.protocol('WM_DELETE_WINDOW', self._close_editor)
        buttons = ttk.Frame(dialog, padding=(16, 0, 16, 16))
        buttons.pack(side='bottom', fill='x')
        ttk.Button(buttons, text='Cancel', command=self._close_editor).pack(side='right')
        ttk.Button(buttons, text='Save mission', command=self._commit_editor).pack(side='right', padx=(0, 8))
        body = ttk.Frame(dialog)
        body.pack(fill='both', expand=True)
        body.columnconfigure(1, weight=1)
        body.rowconfigure(0, weight=1)
        form = ttk.Frame(body, padding=16)
        form.grid(row=0, column=0, sticky='nsew')
        picker_host = ttk.Frame(body, padding=(0, 12, 12, 8))
        picker_host.grid(row=0, column=1, sticky='nsew')
        picker_host.rowconfigure(0, weight=1)
        picker_host.columnconfigure(0, weight=1)
        self._editor_picker_host = picker_host
        ttk.Label(form, text='Title').pack(anchor='w')
        ttk.Entry(form, textvariable=self.title).pack(fill='x', pady=(2, 8))
        ttk.Label(form, text='Story').pack(anchor='w')
        self.story_box = ScrolledText(form, height=3, wrap='word', font=('Segoe UI', 10))
        self.story_box.pack(fill='x', pady=(2, 8))
        self.story_box.insert('1.0', str(challenge.get('story') or ''))
        ttk.Label(form, text='Kind').pack(anchor='w')
        self.kind_combo = ttk.Combobox(form, textvariable=self.kind,
                                       values=['Deathmatch', 'PocketBot coop', 'Objectives (CZ)'], state='readonly')
        self.kind_combo.pack(fill='x', pady=(2, 8))
        self.kind_combo.bind('<<ComboboxSelected>>', lambda _e: self._sync_kind_ui())
        self.map_label = ttk.Label(form, text='Map from library')
        self.map_label.pack(anchor='w')
        map_row = ttk.Frame(form)
        map_row.pack(fill='x', pady=(2, 8))
        ttk.Entry(map_row, textvariable=self.map, state='readonly').pack(side='left', fill='x', expand=True)
        self.map_browse_btn = ttk.Button(map_row, text='Browse map library…', command=self.browse_maps)
        self.map_browse_btn.pack(side='left', padx=(6, 0))
        self.bots_label = ttk.Label(form, text='Opponents selected')
        self.bots_label.pack(anchor='w')
        ttk.Entry(form, textvariable=self.bots, state='readonly').pack(fill='x', pady=(2, 2))
        ttk.Label(form, text='Check the bots on the right. This count follows that list.',
                  style='Muted.TLabel', wraplength=360).pack(anchor='w', pady=(0, 8))
        ttk.Label(form, text='Bot skill and monster difficulty come from the campaign difficulty selector.',
                  style='Muted.TLabel', wraplength=360).pack(anchor='w', pady=(0, 8))
        self.win_label = ttk.Label(form, text='Clear condition')
        self.win_label.pack(anchor='w')
        self.condition_combo = ttk.Combobox(form, textvariable=self.condition, values=['Frag limit', 'Time limit'], state='readonly')
        self.condition_combo.pack(fill='x', pady=(2, 8))
        self.target_label = ttk.Label(form, text='Target (frags or minutes)')
        self.target_label.pack(anchor='w')
        self.target_entry = ttk.Entry(form, textvariable=self.target)
        self.target_entry.pack(fill='x', pady=(2, 8))
        ttk.Label(form, text='Stars').pack(anchor='w')
        self.star_box = ttk.Frame(form)
        self.star_box.pack(fill='x', pady=(4, 0))
        self.rule_hint = ttk.Label(form, text='', wraplength=360, style='Muted.TLabel')
        self.rule_hint.pack(anchor='w', pady=(6, 0))
        self._editor_scope = tk.StringVar(value='Mission bots')
        self._editor_ctf = tk.IntVar(value=0)
        self._editor_bots = editor_pool(getattr(self.app, 'bot_roster', None), challenge.get('opponents'))
        self._editor_bot_panel = BotSelectionPanel(
            self._editor_picker_host,
            scope_var=self._editor_scope,
            include_ctf_var=self._editor_ctf,
            selected_models=set(),
            selected_skins=set(),
            on_scope_changed=lambda: None,
            on_models_changed=lambda _sel: None,
            on_skins_changed=lambda _sel: None,
            on_include_ctf_changed=lambda: None,
            on_scan_skins=lambda done=None: done() if done else None,
            on_preset_save=lambda: None,
            on_preset_save_as=lambda: None,
            on_preset_rename=lambda: None,
            on_preset_delete=lambda: None,
            on_toggle_bot=self._toggle_editor_bot,
            on_select_bot=self._preview_editor_bot,
            on_select_all_bots=lambda: self._set_editor_bots_enabled(True),
            on_unselect_all_bots=lambda: self._set_editor_bots_enabled(False),
            on_roster_changed=self._refresh_editor_bots,
            roster_only=True,
        )
        self._editor_bot_panel.grid(row=0, column=0, sticky='nsew')
        self._refresh_editor_bots()
        self._sync_kind_ui()

    def _load_editor_vars(self, challenge):
        self.kind.set(self._kind_label_for_ui(challenge['kind']))
        for key, var in [('title', self.title), ('map', self.map), ('bots', self.bots),
                         ('skill', self.skill), ('condition', self.condition), ('target', self.target)]:
            var.set(str(challenge.get(key, '')))
        self.max_deaths.set(str(challenge.get('max_deaths', 5)))
        self._star_kind = challenge['kind']
        self._star_draft = raw_rules(challenge)
        if challenge['kind'] == 'pocketbot':
            self.condition.set('Manual (map clear)')

    def _refresh_editor_bots(self):
        bots = self._editor_bots or []
        panel = getattr(self, '_editor_bot_panel', None)
        if panel is None:
            return
        skins = list(getattr(self.app, 'installed_skins', None) or [])
        panel.set_roster(bots, installed_skins=skins)
        checked = sum(1 for bot in bots if bot.enabled)
        self.bots.set(str(checked))
        noun = 'opponent' if checked == 1 else 'opponents'
        panel.set_summary(f'{checked} {noun} selected.')

    def _toggle_editor_bot(self, idx):
        bots = self._editor_bots or []
        if 0 <= idx < len(bots):
            bots[idx].enabled = not bots[idx].enabled
            self._refresh_editor_bots()

    def _set_editor_bots_enabled(self, enabled):
        for bot in self._editor_bots or []:
            bot.enabled = bool(enabled)
        self._refresh_editor_bots()

    def _preview_editor_bot(self):
        panel = getattr(self, '_editor_bot_panel', None)
        bots = self._editor_bots or []
        if panel is None:
            return
        indices = panel.bot_list.selected_indices()
        if not indices or not (0 <= indices[0] < len(bots)):
            panel.set_icon(text='No\nicon')
            return
        bot = bots[indices[0]]
        photo = self._skin_photo(*self._icon_root({'kind': self._kind_from_ui()}), bot.skin)
        if photo is None:
            panel.set_icon(text=bot.skin.split('/')[-1][:10])
        else:
            panel.set_icon(photo=photo)

    def _close_editor(self):
        dialog = getattr(self, '_editor', None)
        self._editor = None
        self._editor_bots = None
        self._editor_bot_panel = None
        if dialog is not None:
            try:
                dialog.destroy()
            except tk.TclError:
                pass

    def _editor_story(self):
        box = getattr(self, 'story_box', None)
        if box is None:
            return ''
        try:
            if not box.winfo_exists():
                return ''
            return box.get('1.0', 'end').strip()[:2000]
        except tk.TclError:
            return ''

    def _commit_editor(self):
        try:
            challenge = self._validated()
        except (ValueError, TypeError) as exc:
            messagebox.showerror('Invalid mission', str(exc), parent=self._editor or self.parent)
            return
        challenge['id'] = self._editor_id or secrets.token_hex(6)
        if self._editor_index is None:
            self.challenges.append(challenge)
            self.selected_index = len(self.challenges) - 1
        else:
            self.challenges[self._editor_index] = challenge
            self.selected_index = self._editor_index
        self._save()
        self._close_editor()
        self.refresh()

    def _validated(self):
        title=self.title.get().strip()[:100]
        if not title: raise ValueError('Enter a challenge title.')
        mapname=safe_map_name(self.map.get().strip())
        if self._editor_bots is not None:
            bots=sum(1 for bot in self._editor_bots if bot.enabled)
        else:
            bots=int(self.bots.get())
        try:
            skill=int(self.skill.get())
        except (TypeError, ValueError):
            skill=1
        if not 0<=bots<=32:raise ValueError('Bots must be between 0 and 32.')
        if not 0<=skill<=3:raise ValueError('Skill must be between 0 and 3.')
        kind=self._kind_from_ui()
        story=self._editor_story()
        texts={key: var.get() for key, var in getattr(self, '_rule_vars', {}).items()}
        rules=star_rules_document(parse_rules(kind, texts))
        base={'title':title,'kind':kind,'map':mapname,'bots':bots,'skill':skill,
              'story':story,'star_rules':rules}
        if kind=='pocketbot':
            base['condition']='Manual (map clear)'
            base['target']=0
            return self._with_opponents(base)
        target=int(self.target.get())
        if kind=='objectives':
            if not 1<=target<=9999:raise ValueError('Invalid frag target.')
            cap=loosest_death_cap({'kind':kind,'star_rules':rules,'target':target})
            base['condition']='Frag limit'
            base['target']=target
            base['max_deaths']=999 if cap is None else int(cap)
            objectives=[{'id':'kill','type':'kill','value':target}]
            if cap is not None:
                objectives.append({'id':'death_limit','type':'death_limit','value':int(cap)})
            base['objectives']=objectives
            return self._with_opponents(base)
        limit=9999 if self.condition.get()=='Frag limit' else 999
        if not 1<=target<=limit:raise ValueError('Invalid win target.')
        condition=self.condition.get()
        if condition not in ('Frag limit', 'Time limit'):
            condition='Frag limit'
        base['condition']=condition
        base['target']=target
        return self._with_opponents(base)

    def _with_opponents(self, challenge):
        bots = getattr(self, '_editor_bots', None)
        if bots is None:
            return challenge
        selected = [bot.to_record() for bot in bots if bot.enabled]
        challenge['bots'] = len(selected)
        challenge['opponents'] = selected
        return challenge

    def save(self):
        self._commit_editor()

    def delete(self, index=None):
        i = self.selected_index if index is None else index
        if i is None or not 0 <= i < len(self.challenges):
            return
        title = self.normalize_challenge(self.challenges[i]).get('title') or 'this mission'
        if not messagebox.askyesno('Delete mission', f'Delete "{title}"?'):
            return
        self.challenges.pop(i)
        if not self.challenges:
            self.selected_index = None
        else:
            self.selected_index = min(i, len(self.challenges) - 1)
        self._save()
        self.refresh()

    def move(self, offset):
        i=self.selected_index
        if i is None or not 0<=i+offset<len(self.challenges):return
        self.challenges[i],self.challenges[i+offset]=self.challenges[i+offset],self.challenges[i]
        self.selected_index=i+offset;self._save();self.refresh()

    def _launch_index(self, index):
        self.selected_index = index
        self.launch()

    def launch_next(self):
        if self.active_index is None:
            messagebox.showinfo('No active campaign', 'Launch a mission first.'); return
        next_index = self.active_index + 1
        if next_index >= len(self.challenges):
            messagebox.showinfo('Campaign finished','There are no more missions.');return
        if self.app.process and self.app.process.poll() is None:
            messagebox.showwarning('Game running','Exit the current KMQuake2 match first.');return
        self.selected_index=next_index
        self.refresh()
        self._selected()
        self.launch()

    def poll_live_scores(self):
        """Nonblocking score updates, called from existing Tk poll loop."""
        while True:
            try: generation, result=self.score_results.get_nowait()
            except queue.Empty: break
            if generation != self.score_generation: continue
            self.score_pending=False
            if result and self.awaiting_result and not self.end_signal:
                self.live_scores=result
                self.diagnostics.snapshot(result,self.ledger)
                # Subsequent log obituaries may represent kills not reflected
                # in this live status snapshot. Use them for an estimate only.
                self.kills_since_snapshot={}

                def _score_sort(item):
                    try:
                        return -float(item[1])
                    except (TypeError, ValueError):
                        return 0.0
                top=sorted(result.items(), key=_score_sort)[:4]
                self.score_status.set('Live server scores: ' + ', '.join(f'{n} {v}' for n,v in top))
        if not self.awaiting_result or self.end_signal or self.score_pending:
            return
        now=time.monotonic()
        if now-self.score_last_poll < .5:
            return
        self.score_last_poll=now
        self.score_pending=True
        generation=self.score_generation
        port=self.score_port
        def worker():
            try: result=query_quake2_status(port)
            except (OSError, ValueError): result={}
            self.score_results.put((generation,result))
        threading.Thread(target=worker,daemon=True,name='campaign-status-probe').start()

    def poll_match_result(self):
        """Poll PocketBot mod-dir result file for match end (primary for PB path)."""
        if not self.awaiting_result or self.end_signal:
            return
        mod_dir = self._match_mod_dir
        brief = self._match_brief
        if not mod_dir or not brief:
            return
        result = read_result(mod_dir)
        if not result or not result_matches(brief, result):
            return
        if not self.auto_exit.get():
            # Still capture for grading on exit, but do not force-close.
            self._match_result = result
            reason = str(result.get('end_reason') or 'match_end')
            self.end_signal = reason
            self.ledger.freeze()
            self.refresh_ledger()
            self.final_scores = dict(self.live_scores)
            self.final_estimate = estimated_scores(self.final_scores, self.kills_since_snapshot)
            self.score_estimate_changed = (self.final_estimate != self.final_scores)
            self.log_status.set(f'Match result file: {reason} — waiting for game exit…')
            return
        if not self.app.process or self.app.process.poll() is not None:
            self._match_result = result
            self.end_signal = str(result.get('end_reason') or 'match_end')
            return
        self._match_result = result
        reason = str(result.get('end_reason') or 'match_end')
        self.end_signal = reason
        self.ledger.freeze()
        self.refresh_ledger()
        self.final_scores = dict(self.live_scores)
        self.final_estimate = estimated_scores(self.final_scores, self.kills_since_snapshot)
        self.score_estimate_changed = (self.final_estimate != self.final_scores)
        self.log_status.set(f'Match result file: {reason} — closing game…')
        self.app.status(f'Challenge result file ({reason}). Closing KMQuake2 after a short delay…')
        self._close_after_id = self.parent.after(1800, self._close_game)

    @staticmethod
    def format_scores(scores):
        rows = []
        for name, value in scores.items():
            if isinstance(value, bool) or isinstance(value, (dict, list)):
                continue
            try:
                number = float(value)
            except (TypeError, ValueError):
                continue
            rows.append((str(name).replace('\x00', '')[:64], number))
        rows.sort(key=lambda kv: (-kv[1], kv[0].casefold()))
        return '\n'.join(f'{name}: {number:g}' for name, number in rows)

    def refresh_ledger(self):
        if not hasattr(self,'ledger_tree'): return
        tree=self.ledger_tree
        tree.delete(*tree.get_children())
        for name,frag,kills,deaths in self.ledger.standings():
            tree.insert('', 'end', text=name, values=(frag,kills,deaths))
        self.ledger_warning.set(
            f'{len(self.ledger.events)} parsed events; {len(self.ledger.unrecognized)} unrecognized messages. '
            'Estimates only — may miss scoring rules or events.')

    def on_log_activity(self, path):
        if not self.awaiting_result:
            return
        path=str(path)
        if path == self._last_log_seen:
            return
        self._last_log_seen=path
        self.log_status.set(f'Log active: {path} | waiting for match end')
        self.app.status(f'Campaign log active: {path}')

    def on_game_log_line(self, line):
        """Called with freshly appended complete game-log lines only."""
        if not self.awaiting_result:
            return
        # Obituaries are only a diagnostic fallback, never official scores.
        # Capture the first human connection when no explicit player name is set.
        match=re.fullmatch(r'(.{1,64}) connected', line.strip())
        if match and self.observed_first_client is None:
            self.observed_first_client=match.group(1)
        # A small, conservative selection of Eraser Ultra obituary phrases.
        # These counts are NOT net frags and must never drive progression.
        # Every received complete line is retained for diagnosis, including
        # messages the current obituary grammar does not understand.
        parsed = parse_obituary(line) if not self.end_signal else None
        self.diagnostics.line(line,parsed,self._last_log_seen)
        if not self.end_signal and self.ledger.feed(line):
            self.refresh_ledger()
        attacker=obituary_attacker(line)
        if attacker:
            self.logged_kills[attacker]=self.logged_kills.get(attacker,0)+1
            if self.live_scores:
                self.kills_since_snapshot[attacker]=self.kills_since_snapshot.get(attacker,0)+1
        if not self.auto_exit.get() or self.end_signal:
            return
        # PocketBot coop tiles do not use frag/time end detection.
        if self.active_index is not None and self.active_index < len(self.challenges):
            if self.normalize_challenge(self.challenges[self.active_index])['kind'] == 'pocketbot':
                return
        if not self.app.process or self.app.process.poll() is not None:
            return
        reason=match_end_signal(line)
        if not reason:
            return
        self.end_signal=reason
        self.ledger.freeze()
        self.refresh_ledger()
        # Preserve the most recent snapshot before the map rotation resets scores.
        self.final_scores=dict(self.live_scores)
        self.final_estimate=estimated_scores(self.final_scores,self.kills_since_snapshot)
        self.score_estimate_changed=(self.final_estimate != self.final_scores)
        self.log_status.set(f'Match ended: {reason} — closing game…')
        self.app.status(f'Challenge {reason} detected. Closing KMQuake2 after a short log-flush delay…')
        # Wait briefly so the game's intermission and log writes can complete.
        self._close_after_id=self.parent.after(1800,self._close_game)

    def _close_game(self):
        self._close_after_id=None
        process=self.app.process
        if not self.awaiting_result or process is None or process.poll() is not None:
            return
        try:
            graceful=request_window_close(process.pid)
            if graceful:
                self.app.status('Match finished. Requested graceful KMQuake2 window close.')
            else:
                # No externally exposed 'quit' console transport has been verified.
                # Terminate only the subprocess launched by this application.
                process.terminate()
                self.app.status('Match finished. Closing launched KMQuake2 process.')
            # Windows may ignore WM_CLOSE in exclusive fullscreen: retry cleanly.
            self._force_after_id=self.parent.after(5000,lambda p=process:self._ensure_closed(p))
        except (OSError, ValueError) as exc:
            self.app.status(f'Could not close KMQuake2 automatically: {exc}. Please exit manually.')

    def _ensure_closed(self, process):
        self._force_after_id=None
        if not self.awaiting_result or self.app.process is not process or process.poll() is not None:
            return
        try:
            process.terminate()
            self.app.status('Game window did not close; terminating the launched process.')
        except OSError as exc:
            self.app.status(f'Automatic exit failed: {exc}. Please close the game manually.')

    def on_game_exit(self, returncode):
        if not self.awaiting_result: return
        self.awaiting_result=False
        self._set_match_strip(False)
        for callback_id in (self._close_after_id,self._force_after_id):
            if callback_id is not None:
                try:self.parent.after_cancel(callback_id)
                except tk.TclError:pass
        self._close_after_id=self._force_after_id=None
        reason=self.end_signal
        scores=dict(self.final_scores or self.live_scores)
        try:
            estimate=dict(self.final_estimate or estimated_scores(scores,self.kills_since_snapshot))
        except (TypeError, ValueError):
            estimate=dict(scores)
        human=self.score_player_name or self.observed_first_client or ''
        self.score_generation+=1
        self.end_signal=None
        try:
            self.log_status.set('Game exited. Results captured.')
        except tk.TclError:
            pass
        index=self.active_index
        brief=self._match_brief
        mod_dir=self._match_mod_dir
        match_result=self._match_result
        self._match_brief=None
        self._match_mod_dir=None
        self._match_result=None
        if index is None or index>=len(self.challenges): return
        challenge=self.normalize_challenge(self.challenges[index])
        title=challenge['title']
        try:
            expected_bots=int(challenge['bots'])
        except (TypeError, ValueError):
            expected_bots=0
        is_coop=challenge['kind']=='pocketbot'
        # Prefer PocketBot match-result grading when a matching file exists.
        if match_result is None and mod_dir is not None:
            match_result=read_result(mod_dir)
        file_objectives=None
        automated=None
        ledger_automatic=False
        source=None
        if match_result and brief and result_matches(brief, match_result):
            if not reason:
                reason=str(match_result.get('end_reason') or '') or None
            file_objectives=match_result.get('objectives')
            graded=grade_objectives(match_result, brief)
            if graded in ('Win', 'Loss'):
                automated=graded
                source='pb_match_result'
        # PocketBot coop: never auto-grade from frag/time or ledger.
        if automated is None and not is_coop and challenge['kind'] != 'objectives':
            complete=has_complete_roster(scores,expected_bots,human)
            automated=(assess_result(scores,human,reason or '',
                        int(challenge['target']) if challenge['condition']=='Frag limit' else 0,
                        expected_bots) if complete and estimate==scores else None)
            if automated is None and challenge['condition']=='Frag limit':
                automated=assess_ledger_fraglimit(self.ledger,human,reason or '',
                    int(challenge['target']),scores)
                ledger_automatic=(automated is not None)
        file_summary=summarize_match_result(match_result) if match_result else ''
        if file_summary:
            scoreboard=file_summary
        elif scores:
            scoreboard='Last server snapshot (may be stale):\n'+self.format_scores(scores)
            if estimate!=scores:
                scoreboard+='\n\nLog-adjusted estimate (not verified):\n'+self.format_scores(estimate)
            if not is_coop and not has_complete_roster(scores,expected_bots,human):
                scoreboard+=f'\n\nIncomplete roster: {len(scores)} reported; expected at least {expected_bots+1}.'
        else:
            scoreboard='No server scoreboard available.'
        if not file_summary and (self.ledger.events or self.ledger.unrecognized):
            scoreboard+=(f'\n\nObituary ledger: {len(self.ledger.events)} events, '
                         f'{len(self.ledger.unrecognized)} unrecognized.')
        scoreboard+='\n\nA diagnostic log was saved in the launcher data folder.'

        def persist(label, source):
            history_path=self.path.with_name('challenge_results.json')
            try:
                history=json.loads(history_path.read_text(encoding='utf-8'))
                if not isinstance(history,list):history=[]
            except (OSError,ValueError):history=[]
            from datetime import datetime,timezone
            diagnostic_name = f'challenge_diagnostic_{int(time.time()*1000)}.json'
            diagnostic_path = self.path.with_name(diagnostic_name)
            diagnostic_error = None
            try:
                self.diagnostics.save(diagnostic_path,reason,human,expected_bots)
            except (OSError, TypeError, ValueError) as exc:
                diagnostic_error = str(exc)
            entry={'challenge_index':index,'title':title,'map':challenge['map'],
                   'kind':challenge['kind'],
                   'campaign_id':self.campaign_id,
                   'campaign':self._campaign_name(),
                   'difficulty':difficulty_key(self.difficulty.get()),
                   'result':label,'ended':datetime.now(timezone.utc).isoformat(),
                   'source':source,'scores':scores,'estimated_scores':estimate,
                   'observed_kills':dict(self.logged_kills),'live_ledger':self.ledger.summary(),
                   'diagnostic_file':diagnostic_name if diagnostic_error is None else None,
                   'diagnostic_error':diagnostic_error,'player_name':human,'end_reason':reason,
                   'exit_code':returncode}
            if file_objectives is not None:
                entry['objectives']=file_objectives
            if brief is not None:
                entry['challenge_id']=brief.get('challenge_id')
            history.append(entry)
            try:
                history_path.write_text(json.dumps(history[-1000:],indent=2),encoding='utf-8')
            except (OSError, TypeError, ValueError):
                pass

        if automated is None:
            kind_note=('PocketBot coop mission — confirm manually whether you cleared the map.\n\n'
                       if is_coop else
                       ('Objectives mission — match result missing or inconclusive; confirm manually.\n\n'
                        if challenge['kind']=='objectives' else ''))
            prompt=clip_dialog(
                f'KMQuake2 closed after "{title}".\n\n{kind_note}'
                f'{scoreboard}\n\n'
                f'Player identity: {human or "unknown"}\n'
                'Did you WIN this match?\nYes = Win, No = Loss, Cancel = Aborted.')
            try:
                result=messagebox.askyesnocancel('Challenge result', prompt)
            except tk.TclError:
                result=None
            label='Win' if result is True else ('Loss' if result is False else 'Aborted')
            source='manual_confirmation'
            stars_this_run, star_note=self._apply_run(challenge, label, match_result, scores, human)
            persist(label, source)
        else:
            label=automated
            result=(label=='Win')
            if source is None:
                source='live_obituary_ledger' if ledger_automatic else 'server_status'
            detail=('Graded from PocketBot pb_match_result.json.'
                    if source=='pb_match_result' else
                    ('Result inferred from the live obituary ledger and the frag-limit event.'
                     if ledger_automatic else 'Scores were captured from the local Quake II server.'))
            # Save before the dialog. A failed message box must not drop the grade.
            stars_this_run, star_note=self._apply_run(challenge, label, match_result, scores, human)
            persist(label, source)
            try:
                messagebox.showinfo('Challenge results', clip_dialog(
                    f'{title}: {label.upper()}\n\n{scoreboard}{star_note}\n\n{detail}'))
            except tk.TclError as exc:
                self.app.status(f'{title}: {label} (saved). Results window failed: {exc}')
        self.app.status(f'Challenge {index+1} "{title}": {label} ({source}).{star_note.replace(chr(10), " ")}')
        try:
            self.refresh()
        except tk.TclError:
            pass
        # Any medal advances the campaign. A deathmatch loss in 2nd or 3rd still counts.
        try:
            if stars_this_run >= 1 and index+1<len(self.challenges):
                next_title=self.challenges[index+1].get('title','the next mission')
                if messagebox.askyesno('Next mission', f'Medal earned.\n\nLaunch mission {index+2}: "{next_title}" now?'):
                    self.launch_next()
            elif stars_this_run >= 1:
                messagebox.showinfo('Campaign complete','That was the final mission!')
        except tk.TclError:
            pass

    def _apply_run(self, challenge, label, match_result, scores, human):
        """Record stars and best time. Returns (stars this run, results-window line)."""
        if str(label) == 'Aborted':
            return 0, ''
        cid = str((challenge or {}).get('id') or '').strip()
        if not cid:
            return 0, ''
        stars, duration = evaluate_run(
            challenge, label=label, match_result=match_result, scores=scores, human=human)
        difficulty = difficulty_key(self.difficulty.get())
        try:
            self.progress = record_best(
                self.progress, cid, stars=stars, duration_sec=duration, difficulty=difficulty)
            self._write_progress()
        except OSError:
            pass
        if stars <= 0:
            return 0, ''
        return stars, f'\n\n{difficulty_label(difficulty)}: {star_glyphs(stars, " ")}'

    def launch(self):
        if self.selected_index is None:
            messagebox.showwarning('Select a mission','Select a mission first.');return
        c=self.normalize_challenge(self.challenges[self.selected_index])
        a=self.app
        if a.process and a.process.poll() is None:
            messagebox.showwarning('Already running','Close the active Quake II session first.');return
        if c.get('kind')=='pocketbot':
            self._launch_pocketbot(c)
        else:
            self._launch_deathmatch(c)
        self._set_match_strip(bool(self.awaiting_result))

    def _begin_watch(self, exe, mod_name, map_name, settings):
        from core import LogInterpreter
        possible_logs=game_log_candidates(exe,mod_name)
        a=self.app
        a.log_positions=initial_log_positions(possible_logs)
        self.log_paths=possible_logs
        self._last_log_seen=None
        self.score_generation+=1
        self.live_scores={}
        self.final_scores={}
        self.ledger=LiveFragLedger()
        self.diagnostics=ScoreDiagnostics()
        self.refresh_ledger()
        self.logged_kills={}
        self.kills_since_snapshot={}
        self.final_estimate={}
        self.score_estimate_changed=False
        self.score_player_name=str(settings.get('game_player_name','')).strip()
        self.observed_first_client=None
        self.score_port=int(settings.get('port',27910))
        self.score_pending=False
        self.score_last_poll=0.0
        found=[p for p in possible_logs if p.is_file()]
        self.log_status.set('Watching ' + str(found[0] if found else possible_logs[0]) +
                            (' (+ other locations)' if len(possible_logs)>1 else ''))
        a.log_remainders={}
        known={r.name for r in a.records}
        known.add(map_name)
        a.log_interpreter=LogInterpreter(known,map_name)
        a.seen_maps=set()

    def _prepare_match_brief(self, mod_dir, challenge, *, kind, fraglimit, timelimit, objectives):
        """Clear stale result and write pb_challenge.json; remember for polling."""
        clear_result(mod_dir)
        challenge_id = make_challenge_id(self.selected_index if self.selected_index is not None else 0,
                                         challenge.get('title', 'Challenge'))
        brief = build_brief(
            challenge_id=challenge_id,
            kind=kind,
            map=challenge.get('map', ''),
            fraglimit=fraglimit,
            timelimit=timelimit,
            bot_num=int(challenge.get('bots', 0)),
            objectives=objectives,
        )
        write_brief(mod_dir, brief)
        self._match_brief = brief
        self._match_mod_dir = Path(mod_dir)
        self._match_result = None
        return brief

    def _prepare_launch_bots(self, challenge):
        """Use the mission's checked bots. Deathmatch count follows that list."""
        bots = self._opponent_bots(challenge)
        if not bots or challenge.get('kind') == 'pocketbot':
            return challenge, bots
        challenge = dict(challenge)
        challenge['bots'] = len(bots)
        return challenge, bots

    def _apply_campaign_difficulty(self, challenge):
        tuned = dict(challenge)
        tuned['skill'] = skill_for_difficulty(self.difficulty.get())
        return tuned

    def _launch_pocketbot(self, c):
        from pocketbot_launch import pocketbot_args, write_pocketbot_config
        c, mission_bots = self._prepare_launch_bots(c)
        c = self._apply_campaign_difficulty(c)
        from loadouts_cfg import write_loadouts
        from bot_roster import write_bot_config
        a=self.app
        pb=getattr(a,'pocketbot_tab',None)
        if pb is None:
            messagebox.showerror('PocketBot unavailable','The PocketBot tab failed to initialize.');return
        a.save_settings()
        try:
            prefs=pb.collect_prefs()
            exe=Path(a.vars['exe'].get().strip())
            if not exe.is_file():
                messagebox.showerror('Missing executable','Choose the Quake II engine executable first.');return
            exe=pb._resolve_pocketbot_exe(exe)
            if exe is None:
                return
            mod=prefs.get('pocketbot_mod','pocketbot')
            if not (exe.parent/mod).is_dir():
                messagebox.showerror('Missing PocketBot mod',
                    'Set the PocketBot mod folder on the PocketBot tab.');return
            mod_dir=exe.parent/mod
            from pocketbot_launch import build_spawn_roster
            bot_num=int(c['bots'])
            write_pocketbot_config(mod_dir,prefs,bot_num,lithium=a.get_settings())
            if prefs.get('apply_loadouts',1) and pb.loadouts.sections:
                pb._apply_loadout_edits(silent=True, refresh_tree=False)
                write_loadouts(mod_dir,pb.loadouts)
            if prefs.get('apply_companions',1) and bot_num>0:
                roster=build_spawn_roster(pb.spawn_pool_bots(),bot_num)
                if not roster:
                    messagebox.showerror('No companion pool',
                        'Enable at least one companion on the PocketBot tab before launching a coop challenge with bots.');return
                write_bot_config(mod_dir,roster)
            enemy_num=int(prefs.get('pb_enemy_num',0) or 0)
            if mission_bots:
                prefs['pb_enemy_num'] = min(16, len(mission_bots))
                write_bot_config(mod_dir, mission_bots, filename='enemy_bots.cfg')
            elif enemy_num>0 and getattr(pb,'enemy_bots',None):
                enabled=[b for b in pb.enemy_bots if b.enabled]
                if enabled:
                    write_bot_config(mod_dir,enabled,filename='enemy_bots.cfg')
            self._prepare_match_brief(
                mod_dir, c, kind='pocketbot', fraglimit=0, timelimit=0,
                objectives=[{'id': 'map_clear', 'type': 'map_clear'}],
            )
            args=pocketbot_args(exe,mod,c['map'],skill=int(c['skill']),bot_num=bot_num,prefs=prefs)
            if hasattr(a, 'route_sync'):
                a.route_sync.prepare([c['map']], mod_dir / 'routes')
            settings=a.get_settings()
            self._begin_watch(exe,mod,c['map'],settings)
            self.score_status.set('Scores: PocketBot coop — polling pb_match_result.json')
            a.process=subprocess.Popen(args,cwd=exe.parent)
            self.active_index=self.selected_index
            self.end_signal=None
            self.awaiting_result=True
            a.status(
                f'PocketBot challenge launched: {c["title"]} — {c["map"]} '
                f'({difficulty_label(self.difficulty.get())}).')
        except (OSError,ValueError) as e:
            messagebox.showerror('Challenge launch failed',str(e))

    def _launch_deathmatch(self, c):
        c, mission_bots = self._prepare_launch_bots(c)
        c = self._apply_campaign_difficulty(c)
        a=self.app
        a.save_settings();settings=dict(a.get_settings())
        exe=Path(settings['exe'].strip())
        objectives_kind = c.get('kind') == 'objectives'
        # Objectives always use PocketBot match mode even if Setup VERSION is Ultra.
        if objectives_kind:
            settings['eraser_dll'] = 'pocketbot_match'
        match_mode = str(settings.get('eraser_dll', '')).strip() == 'pocketbot_match'
        use_result_file = match_mode or objectives_kind
        if hasattr(a, '_resolve_eraser_launch_mod'):
            mod_name = a._resolve_eraser_launch_mod(settings)
        else:
            mod_name = settings['mod'].strip()
        if objectives_kind and not mod_name and hasattr(a, '_pocketbot_match_mod_name'):
            mod_name = a._pocketbot_match_mod_name()
        if not exe.is_file():
            messagebox.showerror('Missing installation','Choose a valid executable in the launcher.');return
        if match_mode or objectives_kind:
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
        if not mod_name or Path(mod_name).name != mod_name or not (exe.parent/mod_name).is_dir():
            messagebox.showerror(
                'Missing installation',
                'Choose a valid PocketBot mod folder in the launcher.'
                if (match_mode or objectives_kind) else
                'Choose a valid executable and mod folder in the launcher.',
            )
            return
        if c['map'] not in {r.name for r in a.records}:
            messagebox.showerror('Missing map','Scan maps in the launcher and choose an installed map.');return
        fraglimit = int(c['target']) if c.get('condition') == 'Frag limit' else 0
        timelimit = int(c['target']) if c.get('condition') == 'Time limit' else 0
        if objectives_kind:
            fraglimit = int(c.get('target', 10))
            timelimit = 0
        settings.update({'mode':'Local / LAN','game_type':'Free-for-all deathmatch','queue_random':0,
                         'bot_num':c['bots'],'skill':c['skill'],'bot_auto_skill':0,
                         'fraglimit':fraglimit,'timelimit':timelimit,
                         'maxclients':max(int(settings.get('maxclients',64)),c['bots']+1,2)})
        # eraser_dll=pocketbot_match → make_launch_config/args force pocketbots 0.
        try:
            cfg=make_launch_config(settings).replace('set use_mapqueue "1"','set use_mapqueue "0"')
            mod_dir=exe.parent/mod_name
            (mod_dir/'eu_challenge.cfg').write_text(cfg,encoding='ascii',errors='replace')
            if mission_bots:
                from bot_roster import write_bot_config
                write_bot_config(mod_dir, mission_bots)
            if use_result_file:
                if objectives_kind:
                    frag_target = int(c.get('target', 10))
                    cap = loosest_death_cap(c)
                    objs = [{'id': 'kill', 'type': 'kill', 'value': frag_target}]
                    if cap is not None:
                        objs.append({'id': 'death_limit', 'type': 'death_limit', 'value': int(cap)})
                    brief_kind = 'objectives'
                else:
                    objs = [{'id': 'win_ffa', 'type': 'win_ffa'}] if fraglimit else []
                    brief_kind = 'deathmatch'
                self._prepare_match_brief(
                    mod_dir, c, kind=brief_kind, fraglimit=fraglimit, timelimit=timelimit,
                    objectives=objs,
                )
            else:
                self._match_brief = None
                self._match_mod_dir = None
                self._match_result = None
            args=make_launch_args(exe,mod_name,settings,[c['map']])
            pos=args.index('eu_launcher.cfg');args[pos]='eu_challenge.cfg'
            self._begin_watch(exe,mod_name,c['map'],settings)
            if use_result_file:
                self.score_status.set(
                    f'Scores: probing UDP {self.score_port}; polling pb_match_result.json')
            else:
                self.score_status.set(f'Scores: probing localhost UDP port {self.score_port} (experimental)')
            if hasattr(a, 'route_sync'):
                a.route_sync.prepare([c['map']], mod_dir / 'routes')
            a.process=subprocess.Popen(args,cwd=exe.parent)
            self.active_index=self.selected_index
            self.end_signal=None
            self.awaiting_result=True
            a.status(
                f'Challenge launched: {c["title"]} — {c["map"]} '
                f'({difficulty_label(self.difficulty.get())}). '
                f'Auto-exit: {"on" if self.auto_exit.get() else "off"}.')
        except (OSError,ValueError) as e:
            messagebox.showerror('Challenge launch failed',str(e))


def app_data_dir(app):
    return app.lib.state_path.parent
