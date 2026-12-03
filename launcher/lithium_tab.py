"""Shared Lithium tab, shown on Arena and Campaign Coop."""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk

from lithium import (
    BOOL_KEYS, HOOK_MODES, HOOK_NUMBERS, HOOK_TOGGLES, LITHIUM_DEFAULTS,
    OTHER_NUMBERS, OTHER_TOGGLES, RUNE_BITS, RUNE_NUMBERS, RUNE_TOGGLES,
    SWING_NUMBERS, SWING_TOGGLES,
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


def build_lithium_page(app, parent) -> None:
    """Fill parent with the Lithium controls. Safe to call twice; both copies share vars."""
    for key in LITHIUM_DEFAULTS:
        _var(app, key)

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

    for i in range(3):
        scroll.columnconfigure(i, weight=1)

    hook = _panel(scroll, 'Grappling hook',
                  'Lithium laser is the red beam. CTF rope is the Grapple weapon. '
                  'Off-hand throws the chosen hook from the USE key.')
    hook.grid(row=0, column=0, sticky='nsew', padx=(0, 12), pady=(8, 0))
    tk.Label(hook, text='HOOK', bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).pack(anchor='w', padx=15, pady=(4, 2))
    choice = ttk.Combobox(hook, textvariable=_var(app, 'hook_mode'),
                          values=list(HOOK_MODES), state='readonly')
    choice.pack(fill='x', padx=15, pady=(0, 6))
    _checks(hook, app, HOOK_TOGGLES)
    tk.Label(hook, text='GRAPPLE MODEL', bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).pack(anchor='w', padx=15, pady=(8, 2))
    ttk.Entry(hook, textvariable=_var(app, 'grapple_mdl')).pack(fill='x', padx=15, pady=(0, 10))

    tune = _panel(scroll, 'Hook tuning',
                  'Used by both the laser and the rope.')
    tune.grid(row=0, column=1, sticky='nsew', padx=(0, 12), pady=(8, 0))
    _numbers(tune, app, HOOK_NUMBERS)

    swing = _panel(scroll, 'Swinging hook',
                   'The funhook command. Homing, chain length, and vampirism.')
    swing.grid(row=0, column=2, sticky='nsew', pady=(8, 0))
    _checks(swing, app, SWING_TOGGLES)
    _numbers(swing, app, SWING_NUMBERS)

    runes = _panel(scroll, 'Runes',
                   'Which runes can appear. Flags are added together for rune_flags.')
    runes.grid(row=1, column=0, sticky='nsew', padx=(0, 12), pady=(12, 0))
    _checks(runes, app, RUNE_TOGGLES)
    tk.Label(runes, text='RUNES IN ROTATION', bg=PANEL, fg=MUTED,
             font=('Segoe UI', 9)).pack(anchor='w', padx=15, pady=(10, 2))
    for key, label, _default, _bit in RUNE_BITS:
        _check(runes, app, key, label)

    rune_tune = _panel(scroll, 'Rune tuning',
                       'How often runes show up, and how strong they are.')
    rune_tune.grid(row=1, column=1, sticky='nsew', padx=(0, 12), pady=(12, 0))
    _numbers(rune_tune, app, RUNE_NUMBERS)

    other = _panel(scroll, 'Other Lithium options',
                   'Packs, view models, and respawn pace. Weapon damage stays on Gameplay Balance.')
    other.grid(row=1, column=2, sticky='nsew', pady=(12, 0))
    _checks(other, app, OTHER_TOGGLES)
    _numbers(other, app, OTHER_NUMBERS)

    footer = ttk.Frame(scroll)
    footer.grid(row=2, column=0, columnspan=3, sticky='ew', pady=16)
    tk.Label(footer, text='Shared by Arena and Campaign Coop. Launch writes these into the mod config.',
             bg=BG, fg=MUTED).pack(side='left', padx=(4, 0))
    ttk.Button(footer, text='Save settings', command=app.save_settings).pack(side='right')
