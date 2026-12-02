"""Edit one bot, or add bots from the model and skin lists."""
from __future__ import annotations

import tkinter as tk
from tkinter import messagebox, ttk

from bot_roster import SKIN_OK, Bot, safe_random_bot

BG = '#111827'
PANEL = '#192337'
INK = '#eaf1fb'
MUTED = '#93a4b9'

# Eraser's favorite-weapon number. 1 is rewritten to the rocket launcher on load.
WEAPON_CHOICES = (
    (0, '0  BFG'),
    (1, '1  Rocket launcher'),
    (2, '2  Shotgun'),
    (3, '3  Super shotgun'),
    (4, '4  Machinegun'),
    (5, '5  Chaingun'),
    (6, '6  Grenade launcher'),
    (7, '7  Rocket launcher'),
    (8, '8  Railgun'),
    (9, '9  Hyperblaster'),
)


def new_bots_for_skins(skins: list[str], existing: list[Bot]) -> list[Bot]:
    """One enabled bot per skin, with a name that is not already in the roster."""
    used = {bot.name.casefold() for bot in existing}
    created: list[Bot] = []
    for skin in skins:
        if not SKIN_OK.fullmatch(skin):
            continue
        bot = safe_random_bot(skin, used)
        bot.enabled = True
        used.add(bot.name.casefold())
        created.append(bot)
    return created


def apply_bot_fields(
    bot: Bot,
    others: list[Bot],
    *,
    name: str,
    attrs: tuple[int, int, int, int, int, int],
    ping: int | None,
) -> None:
    """Write a validated name, stats, and ping onto bot. Raises ValueError."""
    trial = Bot(name.strip(), bot.skin, tuple(attrs), bot.enabled, ping)
    trial.validated()
    folded = trial.name.casefold()
    if any(other is not bot and other.name.casefold() == folded for other in others):
        raise ValueError('Another bot already uses that name.')
    bot.name = trial.name
    bot.attrs = trial.attrs
    bot.ping = trial.ping


class EditBotDialog:
    """Change one bot's name and stats. The model and skin stay put."""

    def __init__(self, parent, bot: Bot, others: list[Bot]):
        self.bot = bot
        self.others = others
        self.saved = False
        window = tk.Toplevel(parent)
        window.title(f'Edit {bot.name}')
        window.transient(parent)
        window.configure(bg=BG)
        window.resizable(False, False)
        window.grab_set()
        self.window = window

        form = ttk.Frame(window, padding=16)
        form.pack(fill='both', expand=True)
        ttk.Label(form, text=bot.skin, style='Muted.TLabel').grid(
            row=0, column=0, columnspan=2, sticky='w', pady=(0, 10))

        self.name = tk.StringVar(value=bot.name)
        self._label(form, 1, 'Name')
        ttk.Entry(form, textvariable=self.name, width=28).grid(row=1, column=1, sticky='ew', pady=3)
        ttk.Label(
            form, text='Quake II shows the first 15 characters.', style='Muted.TLabel',
        ).grid(row=2, column=1, sticky='w', pady=(0, 6))

        accuracy, aggression, combat, weapon, quad, camper = bot.attrs
        self.accuracy = tk.IntVar(value=accuracy)
        self.aggression = tk.IntVar(value=aggression)
        self.combat = tk.IntVar(value=combat)
        self.weapon = tk.StringVar(value=self._weapon_label(weapon))
        self.quad = tk.IntVar(value=1 if quad else 0)
        self.camper = tk.IntVar(value=1 if camper else 0)
        self.ping = tk.StringVar(value='' if bot.ping is None else str(bot.ping))

        self._spin(form, 3, 'Accuracy (1–5)', self.accuracy)
        self._spin(form, 4, 'Aggression (1–5)', self.aggression)
        self._spin(form, 5, 'Combat skill (1–5)', self.combat)
        self._label(form, 6, 'Favorite weapon')
        ttk.Combobox(
            form, textvariable=self.weapon, state='readonly', width=26,
            values=[label for _number, label in WEAPON_CHOICES],
        ).grid(row=6, column=1, sticky='ew', pady=3)
        ttk.Checkbutton(form, text='Quad freak', variable=self.quad).grid(
            row=7, column=1, sticky='w', pady=(6, 0))
        ttk.Checkbutton(form, text='Camper', variable=self.camper).grid(
            row=8, column=1, sticky='w')
        self._label(form, 9, 'Displayed ping')
        ttk.Entry(form, textvariable=self.ping, width=8).grid(row=9, column=1, sticky='w', pady=3)
        ttk.Label(form, text='Blank leaves the ping off this row.', style='Muted.TLabel').grid(
            row=10, column=1, sticky='w')

        buttons = ttk.Frame(form)
        buttons.grid(row=11, column=0, columnspan=2, sticky='e', pady=(14, 0))
        ttk.Button(buttons, text='Cancel', command=window.destroy).pack(side='right')
        ttk.Button(buttons, text='Save', command=self._save).pack(side='right', padx=(0, 8))
        form.columnconfigure(1, weight=1)
        window.bind('<Escape>', lambda _e: window.destroy())
        window.bind('<Return>', lambda _e: self._save())

    def _label(self, form, row: int, text: str):
        ttk.Label(form, text=text).grid(row=row, column=0, sticky='w', padx=(0, 12), pady=3)

    def _spin(self, form, row: int, text: str, var: tk.IntVar):
        self._label(form, row, text)
        ttk.Spinbox(form, from_=1, to=5, textvariable=var, width=6).grid(
            row=row, column=1, sticky='w', pady=3)

    def _weapon_label(self, number: int) -> str:
        for value, label in WEAPON_CHOICES:
            if value == number:
                return label
        return WEAPON_CHOICES[2][1]

    def _save(self):
        try:
            weapon = next(number for number, label in WEAPON_CHOICES if label == self.weapon.get())
            ping_text = self.ping.get().strip()
            ping = None if not ping_text else int(ping_text)
            apply_bot_fields(
                self.bot, self.others,
                name=self.name.get(),
                attrs=(
                    int(self.accuracy.get()), int(self.aggression.get()), int(self.combat.get()),
                    weapon, 1 if self.quad.get() else 0, 1 if self.camper.get() else 0,
                ),
                ping=ping,
            )
        except (ValueError, StopIteration, tk.TclError) as err:
            messagebox.showerror('Edit bot', str(err) or 'Check the name and the stats.', parent=self.window)
            return
        self.saved = True
        self.window.destroy()


class AddBotsDialog:
    """Pick models and skins. Each checked skin becomes a bot."""

    def __init__(self, parent, skins: list[str], existing: list[Bot], *, on_scan=None):
        from model_picker import CheckListPanel

        self._on_scan = on_scan
        self._existing = existing
        self._all_skins = list(skins)
        self._models: set[str] = set()
        self._skin_sel: set[str] = set()
        self._include_ctf = tk.IntVar(value=0)
        self._suppress = False
        self.created: list[Bot] = []

        window = tk.Toplevel(parent)
        window.title('Add bots')
        window.transient(parent)
        window.configure(bg=BG)
        window.geometry('860x520')
        window.minsize(640, 400)
        window.grab_set()
        self.window = window

        outer = ttk.Frame(window, padding=12)
        outer.pack(fill='both', expand=True)
        outer.columnconfigure(0, weight=1)
        outer.columnconfigure(1, weight=1)
        outer.rowconfigure(1, weight=1)

        head = ttk.Frame(outer)
        head.grid(row=0, column=0, columnspan=2, sticky='ew', pady=(0, 8))
        ttk.Label(
            head,
            text='Check the models and skins to add. Each checked skin becomes a bot in this preset.',
            wraplength=620,
        ).pack(side='left', fill='x', expand=True)
        if on_scan is not None:
            ttk.Button(head, text='Scan skins', command=self._scan).pack(side='right')

        models_host = ttk.Frame(outer, style='Panel.TFrame')
        models_host.grid(row=1, column=0, sticky='nsew', padx=(0, 8))
        tk.Label(models_host, text='MODELS', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(10, 4))
        self.models = CheckListPanel(
            models_host, items=self._model_names(), selected=set(),
            on_change=self._on_models, list_height=14, item_noun='models',
            empty_text='No player models found. Scan skins first.')
        self.models.pack(fill='both', expand=True, padx=10, pady=(0, 10))

        skins_host = ttk.Frame(outer, style='Panel.TFrame')
        skins_host.grid(row=1, column=1, sticky='nsew')
        skins_head = ttk.Frame(skins_host, style='Panel.TFrame')
        skins_head.pack(fill='x', padx=12, pady=(10, 4))
        tk.Label(skins_head, text='SKINS', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(side='left')
        ttk.Checkbutton(
            skins_head, text='Include CTF', variable=self._include_ctf,
            command=self._on_ctf,
        ).pack(side='right')
        self.skins = CheckListPanel(
            skins_host, items=[], selected=set(),
            on_change=self._on_skins, list_height=14, item_noun='skins',
            empty_text='Select one or more models to list skins.')
        self.skins.pack(fill='both', expand=True, padx=10, pady=(0, 10))

        buttons = ttk.Frame(outer)
        buttons.grid(row=2, column=0, columnspan=2, sticky='e', pady=(10, 0))
        ttk.Button(buttons, text='Cancel', command=window.destroy).pack(side='right')
        ttk.Button(buttons, text='Add selected', command=self._add).pack(side='right', padx=(0, 8))
        window.bind('<Escape>', lambda _e: window.destroy())

    def set_skins(self, skins: list[str]):
        """Replace the catalog after a scan, keeping checks that still exist."""
        self._all_skins = list(skins)
        allowed_models = {name.casefold() for name in self._model_names()}
        self._models = {name for name in self._models if name.casefold() in allowed_models}
        self.models.set_items(self._model_names(), keep_selection=False)
        self.models.set_selected(self._models)
        self._refresh_skins()

    def _model_names(self) -> list[str]:
        return sorted({skin.split('/')[0] for skin in self._all_skins if '/' in skin}, key=str.casefold)

    def _skins_for(self, models: set[str]) -> list[str]:
        wanted = {name.casefold() for name in models}
        skins = [skin for skin in self._all_skins if skin.split('/')[0].casefold() in wanted]
        if not self._include_ctf.get():
            skins = [skin for skin in skins if 'ctf' not in skin.partition('/')[2].casefold()]
        return skins

    def _on_models(self, selected: set[str]):
        if self._suppress:
            return
        prev = {name.casefold() for name in self._models}
        now = set(selected)
        added = {name.casefold() for name in now} - prev
        removed = prev - {name.casefold() for name in now}
        self._models = now
        visible = self._skins_for(now)
        kept = {skin for skin in self._skin_sel if skin.split('/')[0].casefold() not in removed}
        if added:
            kept |= {skin for skin in visible if skin.split('/')[0].casefold() in added}
        self._skin_sel = kept
        self._suppress = True
        try:
            self.skins.set_items(visible, keep_selection=False)
            self.skins.set_selected(kept)
        finally:
            self._suppress = False

    def _on_skins(self, selected: set[str]):
        if self._suppress:
            return
        self._skin_sel = set(selected)

    def _on_ctf(self):
        self._refresh_skins()

    def _refresh_skins(self):
        visible = self._skins_for(self._models)
        allowed = {skin.casefold() for skin in visible}
        self._skin_sel = {skin for skin in self._skin_sel if skin.casefold() in allowed}
        self._suppress = True
        try:
            self.skins.set_items(visible, keep_selection=False)
            self.skins.set_selected(self._skin_sel)
        finally:
            self._suppress = False

    def _scan(self):
        if self._on_scan is None:
            return
        self._on_scan()

    def _add(self):
        chosen = sorted(self.skins.selected_items(), key=str.casefold)
        created = new_bots_for_skins(chosen, self._existing)
        if not created:
            messagebox.showinfo('Add bots', 'Check at least one skin.', parent=self.window)
            return
        self.created = created
        self.window.destroy()
