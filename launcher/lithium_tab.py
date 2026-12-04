"""Shared Lithium tab, shown on Arena and Campaign Coop."""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk

from lithium import (
    BOOL_KEYS, GRENADE_MDL, HOOK_MODES, HOOK_NUMBERS, HOOK_TOGGLES,
    LITHIUM_DEFAULTS, OTHER_NUMBERS, OTHER_TOGGLES, ROPE_MDL, RUNE_NUMBERS,
    RUNE_TOGGLES, SWING_NUMBERS, SWING_TOGGLES,
)

BG = '#111827'
PANEL = '#192337'
INK = '#eaf1fb'
MUTED = '#93a4b9'


def _var(app, key: str):
    existing = app.vars.get(key)
    if existing is not None:
        return existing
    if key in BOOL_KEYS:
        var = tk.IntVar()
    else:
        var = tk.StringVar()
    app.vars[key] = var
    return var


def _panel(parent, title: str, subtitle: str):
    outer = ttk.Frame(parent, style='Panel.TFrame')
    if title:
        tk.Label(outer, text=title, bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 13)).pack(anchor='w', padx=14, pady=(12, 3))
    if subtitle:
        tk.Label(outer, text=subtitle, bg=PANEL, fg=MUTED, font=('Segoe UI', 9),
                 wraplength=340, justify='left').pack(
            anchor='w', padx=14, pady=(12 if not title else 0, 8))
    return outer


def _check(parent, app, key: str, label: str):
    ttk.Checkbutton(parent, text=label, variable=_var(app, key),
                    style='Panel.TCheckbutton').pack(anchor='w', padx=15, pady=3)


def _number(parent, app, key: str, label: str):
    tk.Label(parent, text=label.upper(), bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).pack(anchor='w', padx=15, pady=(8, 2))
    ttk.Entry(parent, textvariable=_var(app, key)).pack(fill='x', padx=15, pady=(0, 2))


def _checks(parent, app, rows):
    for key, label, _default in rows:
        _check(parent, app, key, label)


def _numbers(parent, app, rows):
    for key, label, _default, _low, _high in rows:
        _number(parent, app, key, label)


def _scroll_page(parent) -> ttk.Frame:
    """A page that scrolls vertically and returns the frame to fill."""
    canvas = tk.Canvas(parent, bg=BG, borderwidth=0, highlightthickness=0)
    ybar = ttk.Scrollbar(parent, orient='vertical', command=canvas.yview)
    canvas.configure(yscrollcommand=ybar.set)
    ybar.pack(side='right', fill='y')
    canvas.pack(side='left', fill='both', expand=True)
    scroll = ttk.Frame(canvas)
    window = canvas.create_window((0, 0), window=scroll, anchor='nw')
    scroll.bind('<Configure>', lambda _e: canvas.configure(scrollregion=canvas.bbox('all')))
    canvas.bind('<Configure>', lambda e: canvas.itemconfigure(window, width=e.width))
    canvas.bind('<Enter>', lambda _e: canvas.bind_all(
        '<MouseWheel>', lambda ev: canvas.yview_scroll(-int(ev.delta / 120), 'units')))
    canvas.bind('<Leave>', lambda _e: canvas.unbind_all('<MouseWheel>'))
    return scroll


def _hook_head(parent, app) -> None:
    """Grenade or rope. Both pages share grapple_mdl, so the menus stay together."""
    tk.Label(parent, text='HOOK HEAD', bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).pack(anchor='w', padx=15, pady=(8, 2))
    path = _var(app, 'grapple_mdl')
    followers = getattr(app, '_grapple_head_vars', None)
    if followers is None:
        followers = []
        app._grapple_head_vars = followers

        def follow(*_args):
            label = 'Rope' if path.get().strip() == ROPE_MDL else 'Grenade'
            for var in followers:
                if var.get() != label:
                    var.set(label)

        path.trace_add('write', follow)
    head = tk.StringVar(value='Rope' if path.get().strip() == ROPE_MDL else 'Grenade')
    followers.append(head)
    box = ttk.Combobox(parent, textvariable=head, values=('Grenade', 'Rope'),
                       state='readonly')
    box.pack(fill='x', padx=15, pady=(0, 10))

    def chosen(_event=None):
        path.set(ROPE_MDL if head.get() == 'Rope' else GRENADE_MDL)

    box.bind('<<ComboboxSelected>>', chosen)


def _build_rules_page(app, parent) -> None:
    scroll = _scroll_page(parent)
    scroll.columnconfigure(0, weight=1)
    app._fill_game_rules(scroll)


def _build_hook_page(app, parent) -> None:
    scroll = _scroll_page(parent)
    for i in range(3):
        scroll.columnconfigure(i, weight=1)

    hook = _panel(scroll, '',
                  'Off fires nothing. Lithium laser is the red beam. '
                  'CTF rope is the Grapple weapon. Off-hand throws it from the USE key.')
    hook.grid(row=0, column=0, sticky='nsew', padx=(0, 12), pady=(8, 0))
    choice = ttk.Combobox(hook, textvariable=_var(app, 'hook_mode'),
                          values=list(HOOK_MODES), state='readonly')
    choice.pack(fill='x', padx=15, pady=(0, 6))
    _checks(hook, app, HOOK_TOGGLES)
    _hook_head(hook, app)

    tune = _panel(scroll, 'Hook tuning',
                  'Used by both the laser and the rope.')
    tune.grid(row=0, column=1, sticky='nsew', padx=(0, 12), pady=(8, 0))
    _numbers(tune, app, HOOK_NUMBERS)

    swing = _panel(scroll, 'Swinging hook',
                   'The funhook command. Homing, chain length, and vampirism.')
    swing.grid(row=0, column=2, sticky='nsew', pady=(8, 8))
    _checks(swing, app, SWING_TOGGLES)
    _numbers(swing, app, SWING_NUMBERS)


# Rune checkbox, then the tuning that belongs to that rune only.
# Each field is ('num', key, label) or ('bool', key, label).
_RUNE_ROWS = (
    ('rune_on_resist', 'Resist', (
        ('num', 'rune_resist', 'Damage divisor'),
    )),
    ('rune_on_strength', 'Strength', (
        ('num', 'rune_strength', 'Damage multiplier'),
    )),
    ('rune_on_haste', 'Haste', ()),
    ('rune_on_regen', 'Regen', (
        ('num', 'rune_regen', 'Health per tick'),
        ('num', 'rune_regen_health_max', 'Health cap'),
        ('num', 'rune_regen_armor_max', 'Armor cap'),
        ('bool', 'rune_regen_armor', 'Restores armor'),
        ('bool', 'rune_regen_armor_always', 'Armor even when none is held'),
    )),
    ('rune_on_vampire', 'Vampire', (
        ('num', 'rune_vampire', 'Fraction of damage'),
        ('num', 'rune_vampiremax', 'Health cap'),
    )),
    ('rune_on_ammogen', 'AmmoGen', ()),
)

_RUNE_OWNED = {field[1] for _key, _label, fields in _RUNE_ROWS for field in fields}


def _inline_number(parent, app, key: str, label: str):
    box = tk.Frame(parent, bg=PANEL)
    tk.Label(box, text=label, bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).pack(side='left')
    ttk.Entry(box, textvariable=_var(app, key), width=7).pack(side='left', padx=(6, 16))
    return box


def _rune_table(parent, app) -> None:
    """One row per rune: the checkbox, then that rune's own settings."""
    table = tk.Frame(parent, bg=PANEL)
    table.pack(fill='x', padx=8, pady=(6, 12))
    table.columnconfigure(1, weight=1)
    tk.Label(table, text='RUNE', bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).grid(row=0, column=0, sticky='w', padx=(6, 18), pady=(0, 4))
    tk.Label(table, text='TUNING', bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).grid(row=0, column=1, sticky='w', pady=(0, 4))
    for index, (key, label, fields) in enumerate(_RUNE_ROWS, start=1):
        ttk.Checkbutton(table, text=label, variable=_var(app, key),
                        style='Panel.TCheckbutton').grid(
            row=index, column=0, sticky='nw', padx=(6, 18), pady=5)
        cell = tk.Frame(table, bg=PANEL)
        cell.grid(row=index, column=1, sticky='ew', pady=5)
        numbers = tk.Frame(cell, bg=PANEL)
        numbers.pack(anchor='w')
        flags = tk.Frame(cell, bg=PANEL)
        for kind, field_key, field_label in fields:
            if kind == 'num':
                _inline_number(numbers, app, field_key, field_label).pack(side='left')
            else:
                ttk.Checkbutton(flags, text=field_label, variable=_var(app, field_key),
                                style='Panel.TCheckbutton').pack(side='left', padx=(0, 14))
        if flags.winfo_children():
            flags.pack(anchor='w', pady=(4, 0))


def _build_runes_page(app, parent) -> None:
    scroll = _scroll_page(parent)
    scroll.columnconfigure(0, weight=1)

    runes = _panel(scroll, '',
                   'Each rune is a row. Tuning beside the checkmark belongs to that rune. '
                   'The settings below apply to every rune.')
    runes.grid(row=0, column=0, sticky='nsew', padx=(0, 12), pady=(8, 8))
    _checks(runes, app, [row for row in RUNE_TOGGLES if row[0] not in _RUNE_OWNED])
    _rune_table(runes, app)
    tk.Label(runes, text='ALL RUNES', bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).pack(anchor='w', padx=15, pady=(4, 2))
    _numbers(runes, app, [row for row in RUNE_NUMBERS if row[0] not in _RUNE_OWNED])


def _build_weapons_page(app, parent) -> None:
    app._balance_layout(parent)


def _build_other_page(app, parent, *, arena: bool = False) -> None:
    scroll = _scroll_page(parent)
    scroll.columnconfigure(0, weight=1)
    scroll.columnconfigure(1, weight=1)

    other = ttk.Frame(scroll, style='Panel.TFrame')
    other.grid(row=0, column=0, sticky='nsew', padx=(0, 12), pady=(8, 8))
    _checks(other, app, OTHER_TOGGLES)
    _numbers(other, app, OTHER_NUMBERS)
    # Arena match health and respawn live here. Campaign keeps the shared Lithium block only.
    if arena:
        match = ttk.Frame(scroll)
        match.grid(row=1, column=0, columnspan=2, sticky='nsew', padx=(0, 12), pady=(0, 8))
        app._build_arena_match_rules(match)


def build_lithium_page(app, parent, *, game_rules: bool = False) -> None:
    """Fill parent with the Lithium controls. Safe to call twice; both copies share vars.

    Arena passes game_rules so match rules are the first page. Campaign Coop does not.
    """
    for key in LITHIUM_DEFAULTS:
        _var(app, key)

    body = ttk.Frame(parent)
    body.pack(fill='both', expand=True)
    body.columnconfigure(1, weight=1)
    body.rowconfigure(0, weight=1)

    rail = ttk.Frame(body, style='Panel.TFrame')
    rail.grid(row=0, column=0, sticky='nsw', padx=(0, 12), pady=(8, 0))

    pages: dict[str, ttk.Frame] = {}
    buttons: dict[str, ttk.Button] = {}

    def show(key: str) -> None:
        for name, page in pages.items():
            if name == key:
                page.grid(row=0, column=1, sticky='nsew')
            else:
                page.grid_forget()
        for name, btn in buttons.items():
            btn.configure(style='NavSelected.TButton' if name == key else 'Nav.TButton')

    def _other_page(app, parent, arena=game_rules):
        _build_other_page(app, parent, arena=arena)

    pages_spec = []
    if game_rules:
        pages_spec.append(('rules', 'Game rules', _build_rules_page))
        pages_spec.append(('weapons', 'Weapons Balance', _build_weapons_page))
    pages_spec.extend((
        ('hook', 'Grappling hook', _build_hook_page),
        ('runes', 'Runes', _build_runes_page),
        ('other', 'Other', _other_page),
    ))
    for index, (key, label, builder) in enumerate(pages_spec):
        btn = ttk.Button(rail, text=label, style='Nav.TButton',
                         command=lambda k=key: show(k))
        btn.pack(fill='x', padx=8, pady=(14, 3) if index == 0 else 3)
        buttons[key] = btn
        page = ttk.Frame(body)
        pages[key] = page
        builder(app, page)

    show('rules' if game_rules else 'hook')

    footer = ttk.Frame(body)
    footer.grid(row=1, column=0, columnspan=2, sticky='ew', pady=(8, 4))
    note = 'Shared by Arena and Campaign Coop. Launch writes these into the mod config.'
    if game_rules:
        note = ('Arena match rules and weapon balance live here. '
                'Grapple, runes, and the other options are shared with Campaign Coop.')
    tk.Label(footer, text=note, bg=BG, fg=MUTED).pack(side='left', padx=(4, 0))
    ttk.Button(footer, text='Save settings', command=app.save_settings).pack(side='right')
