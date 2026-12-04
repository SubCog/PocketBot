"""Shared Lithium tab, shown on Arena and Campaign Coop."""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk

from lithium import (
    BOOL_KEYS, GRENADE_MDL, HOOK_LASER, HOOK_MODES, HOOK_NUMBERS, HOOK_ROPE,
    HOOK_TOGGLES, LITHIUM_DEFAULTS, OTHER_NUMBERS, OTHER_TOGGLES, ROPE_MDL,
    RUNE_BITS, RUNE_NUMBERS, RUNE_TOGGLES, SWING_NUMBERS, SWING_TOGGLES,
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
    tk.Label(outer, text=title, bg=PANEL, fg=INK,
             font=('Segoe UI Semibold', 13)).pack(anchor='w', padx=14, pady=(12, 3))
    tk.Label(outer, text=subtitle, bg=PANEL, fg=MUTED, font=('Segoe UI', 9),
             wraplength=340, justify='left').pack(anchor='w', padx=14, pady=(0, 8))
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


def _build_hook_page(app, parent) -> None:
    scroll = _scroll_page(parent)
    for i in range(3):
        scroll.columnconfigure(i, weight=1)

    hook = _panel(scroll, 'Grappling hook',
                  'Off fires nothing. Lithium laser is the red beam. '
                  'CTF rope is the Grapple weapon. Off-hand throws it from the USE key.')
    hook.grid(row=0, column=0, sticky='nsew', padx=(0, 12), pady=(8, 0))
    tk.Label(hook, text='HOOK', bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).pack(anchor='w', padx=15, pady=(4, 2))
    choice = ttk.Combobox(hook, textvariable=_var(app, 'hook_mode'),
                          values=list(HOOK_MODES), state='readonly')
    choice.pack(fill='x', padx=15, pady=(0, 6))

    def _match_hook_model(_event=None):
        mode = app.vars['hook_mode'].get()
        current = app.vars['grapple_mdl'].get().strip()
        if mode == HOOK_ROPE and current in ('', GRENADE_MDL):
            app.vars['grapple_mdl'].set(ROPE_MDL)
        elif mode == HOOK_LASER and current in ('', ROPE_MDL):
            app.vars['grapple_mdl'].set(GRENADE_MDL)

    choice.bind('<<ComboboxSelected>>', _match_hook_model)
    _checks(hook, app, HOOK_TOGGLES)
    tk.Label(hook, text='GRAPPLE MODEL', bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).pack(anchor='w', padx=15, pady=(8, 2))
    tk.Label(hook, text='Grenade head, or the CTF rope: ' + ROPE_MDL,
             bg=PANEL, fg=MUTED, font=('Segoe UI', 8), wraplength=280,
             justify='left').pack(anchor='w', padx=15, pady=(0, 2))
    ttk.Entry(hook, textvariable=_var(app, 'grapple_mdl')).pack(fill='x', padx=15, pady=(0, 10))

    tune = _panel(scroll, 'Hook tuning',
                  'Used by both the laser and the rope.')
    tune.grid(row=0, column=1, sticky='nsew', padx=(0, 12), pady=(8, 0))
    _numbers(tune, app, HOOK_NUMBERS)

    swing = _panel(scroll, 'Swinging hook',
                   'The funhook command. Homing, chain length, and vampirism.')
    swing.grid(row=0, column=2, sticky='nsew', pady=(8, 8))
    _checks(swing, app, SWING_TOGGLES)
    _numbers(swing, app, SWING_NUMBERS)


def _build_runes_page(app, parent) -> None:
    scroll = _scroll_page(parent)
    scroll.columnconfigure(0, weight=1)
    scroll.columnconfigure(1, weight=1)

    runes = _panel(scroll, 'Runes',
                   'Which runes can appear. Flags are added together for rune_flags.')
    runes.grid(row=0, column=0, sticky='nsew', padx=(0, 12), pady=(8, 8))
    _checks(runes, app, RUNE_TOGGLES)
    tk.Label(runes, text='RUNES IN ROTATION', bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).pack(anchor='w', padx=15, pady=(10, 2))
    for key, label, _default, _bit in RUNE_BITS:
        _check(runes, app, key, label)

    rune_tune = _panel(scroll, 'Rune tuning',
                       'How often runes show up, and how strong they are.')
    rune_tune.grid(row=0, column=1, sticky='nsew', pady=(8, 8))
    _numbers(rune_tune, app, RUNE_NUMBERS)


def _build_other_page(app, parent) -> None:
    scroll = _scroll_page(parent)
    scroll.columnconfigure(0, weight=1)
    scroll.columnconfigure(1, weight=1)

    other = _panel(scroll, 'Other Lithium options',
                   'Packs, view models, and respawn pace. Weapon damage stays on Gameplay Balance.')
    other.grid(row=0, column=0, sticky='nsew', padx=(0, 12), pady=(8, 8))
    _checks(other, app, OTHER_TOGGLES)
    _numbers(other, app, OTHER_NUMBERS)


def build_lithium_page(app, parent) -> None:
    """Fill parent with the Lithium controls. Safe to call twice; both copies share vars."""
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

    for index, (key, label, builder) in enumerate((
        ('hook', 'Grappling hook', _build_hook_page),
        ('runes', 'Runes', _build_runes_page),
        ('other', 'Other', _build_other_page),
    )):
        btn = ttk.Button(rail, text=label, style='Nav.TButton',
                         command=lambda k=key: show(k))
        btn.pack(fill='x', padx=8, pady=(14, 3) if index == 0 else 3)
        buttons[key] = btn
        page = ttk.Frame(body)
        pages[key] = page
        builder(app, page)

    show('hook')

    footer = ttk.Frame(body)
    footer.grid(row=1, column=0, columnspan=2, sticky='ew', pady=(8, 4))
    tk.Label(footer, text='Shared by Arena and Campaign Coop. Launch writes these into the mod config.',
             bg=BG, fg=MUTED).pack(side='left', padx=(4, 0))
    ttk.Button(footer, text='Save settings', command=app.save_settings).pack(side='right')
