"""Shared bot roster tree used by the Bots tab and PocketBot companion panel."""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk
from typing import Callable

from bot_roster import Bot

PANEL = '#192337'
PANEL2 = '#202e45'
INK = '#eaf1fb'
BORDER = '#324156'

# Full names for the short column titles. The narrow stat columns clip.
HEADING_TIPS = {
    'name': 'Name shown in the game. Quake II displays the first 15 characters.',
    'model': 'Player model folder.',
    'skin': 'Skin on that model.',
    'accuracy': 'Accuracy, from 1 to 5.',
    'aggression': 'Aggression, from 1 to 5.',
    'combat': 'Combat skill, from 1 to 5.',
    'weapon': (
        'Favorite weapon.\n'
        '0 BFG\n'
        '1 Rocket launcher\n'
        '2 Shotgun\n'
        '3 Super shotgun\n'
        '4 Machinegun\n'
        '5 Chaingun\n'
        '6 Grenade launcher\n'
        '7 Rocket launcher\n'
        '8 Railgun\n'
        '9 Hyperblaster'
    ),
    'quad': 'Quad freak. 1 seeks Quad Damage. 0 does not.',
    'camper': 'Camper. 1 holds a corner with the favorite weapon. 0 does not.',
    'ping': 'Displayed ping. A dash means this row has no ping.',
    'installed': 'Installed means this model and skin are in the game folder.',
}

# Unicode checkboxes — Treeview cannot host real ttk.Checkbutton widgets at scale.
CHECK_ON = '☑'
CHECK_OFF = '☐'

FULL_COLUMNS = (
    'use', 'name', 'model', 'skin', 'accuracy', 'aggression', 'combat',
    'weapon', 'quad', 'camper', 'ping', 'installed',
)
FULL_HEADINGS = [
    ('use', '', 36),
    ('name', 'NAME', 140),
    ('model', 'MODEL', 90),
    ('skin', 'SKIN', 110),
    ('accuracy', 'AIM', 48),
    ('aggression', 'AGGR.', 52),
    ('combat', 'COMBAT', 84),
    ('weapon', 'WEAPON ID', 78),
    ('quad', 'QUAD', 48),
    ('camper', 'CAMP', 48),
    ('ping', 'PING', 55),
    ('installed', 'ASSET', 90),
]

COMPACT_COLUMNS = ('use', 'name', 'skin')
COMPACT_HEADINGS = [
    ('use', '', 36),
    ('name', 'NAME', 120),
    ('skin', 'SKIN', 140),
]


class BotListView:
    """Treeview roster with checkbox toggle and optional full personality columns."""

    def __init__(
        self,
        parent,
        *,
        height: int = 12,
        expanded: bool = True,
        on_toggle: Callable[[int], None] | None = None,
        on_select: Callable[[], None] | None = None,
        on_activate: Callable[[], None] | None = None,
        selectmode: str = 'extended',
    ):
        self.on_toggle = on_toggle
        self.on_select = on_select
        self.on_activate = on_activate
        self._bots: list[Bot] = []
        self._installed: set[str] = set()
        self._visible_indices: list[int] = []
        self._expanded = bool(expanded)

        self.frame = ttk.Frame(parent)
        listing = ttk.Frame(self.frame)
        listing.pack(fill='both', expand=True)

        install_roster_style(listing)
        self.tree = ttk.Treeview(
            listing, style='Roster.Treeview', show='headings',
            selectmode=selectmode, height=height)
        self._tip = _HeadingTip(self.tree)
        self.tree.tag_configure('even', background=PANEL)
        self.tree.tag_configure('odd', background=PANEL2)
        self._apply_columns()

        bar = ttk.Scrollbar(listing, orient='vertical', command=self.tree.yview)
        self.tree.configure(yscrollcommand=bar.set)
        bar.pack(side='right', fill='y')
        self.tree.pack(side='left', fill='both', expand=True)
        horizontal = ttk.Scrollbar(listing, orient='horizontal', command=self.tree.xview)
        self.tree.configure(xscrollcommand=horizontal.set)
        horizontal.pack(side='bottom', fill='x')

        self.tree.bind('<Button-1>', self._on_click)
        self.tree.bind('<<TreeviewSelect>>', self._on_select)
        self.tree.bind('<Double-1>', self._on_activate)

    def pack(self, **kwargs):
        self.frame.pack(**kwargs)
        return self

    def grid(self, **kwargs):
        self.frame.grid(**kwargs)
        return self

    @property
    def expanded(self) -> bool:
        return self._expanded

    def set_expanded(self, expanded: bool):
        expanded = bool(expanded)
        if expanded == self._expanded:
            return
        self._expanded = expanded
        self._apply_columns()
        self.refresh()

    def toggle_expanded(self):
        self.set_expanded(not self._expanded)

    def set_bots(self, bots: list[Bot], *, installed_skins: list[str] | None = None,
                 visible_indices: list[int] | None = None):
        self._bots = bots
        if installed_skins is not None:
            self._installed = set(installed_skins)
        if visible_indices is None:
            self._visible_indices = list(range(len(bots)))
        else:
            self._visible_indices = [i for i in visible_indices if 0 <= i < len(bots)]
        self.refresh()

    def set_installed_skins(self, skins: list[str]):
        self._installed = set(skins)
        self.refresh()

    def refresh(self):
        tree = self.tree
        tree.delete(*tree.get_children())
        for count, idx in enumerate(self._visible_indices):
            bot = self._bots[idx]
            tree.insert(
                '', 'end', iid=str(idx),
                values=self._row_values(bot),
                tags=('even' if count % 2 == 0 else 'odd',),
            )

    def selected_indices(self) -> list[int]:
        out = []
        for iid in self.tree.selection():
            if iid.isdigit():
                idx = int(iid)
                if 0 <= idx < len(self._bots):
                    out.append(idx)
        return out

    def selection_set(self, idx: int):
        iid = str(idx)
        if self.tree.exists(iid):
            self.tree.selection_set(iid)
            self.tree.see(iid)

    def _apply_columns(self):
        headings = FULL_HEADINGS if self._expanded else COMPACT_HEADINGS
        cols = FULL_COLUMNS if self._expanded else COMPACT_COLUMNS
        self.tree.configure(columns=cols)
        for key, title, width in headings:
            self.tree.heading(key, text=title, anchor='w')
            stretch = key in ('name', 'skin')
            self.tree.column(key, width=width, minwidth=28, anchor='w', stretch=stretch)

    def _row_values(self, bot: Bot) -> tuple:
        check = CHECK_ON if bot.enabled else CHECK_OFF
        if not self._expanded:
            return (check, bot.name, bot.skin)
        skin_tail = bot.skin.partition('/')[2] or bot.skin
        asset = 'Installed' if bot.skin in self._installed else 'Not found'
        ping = '—' if bot.ping is None else bot.ping
        return (
            check, bot.name, bot.model, skin_tail,
            *bot.attrs, ping, asset,
        )

    def _on_click(self, event):
        row = self.tree.identify_row(event.y)
        col = self.tree.identify_column(event.x)
        if row and col == '#1' and self.on_toggle:
            idx = int(row)
            self.on_toggle(idx)
            # Refresh just this row's checkbox if still present.
            if self.tree.exists(row) and 0 <= idx < len(self._bots):
                self.tree.item(row, values=self._row_values(self._bots[idx]))
            return 'break'
        return None

    def _on_select(self, _event=None):
        if self.on_select:
            self.on_select()

    def _on_activate(self, event=None):
        if event is not None:
            if self.tree.identify_region(event.x, event.y) != 'cell':
                return
            if self.tree.identify_column(event.x) == '#1':
                return
        if self.on_activate:
            self.on_activate()


def install_roster_style(widget) -> None:
    """Heading padding matches the row text. The shared Treeview style does not."""
    style = ttk.Style(widget)
    style.configure(
        'Roster.Treeview',
        background=PANEL, foreground=INK, fieldbackground=PANEL,
        borderwidth=0, rowheight=29,
    )
    style.configure(
        'Roster.Treeview.Heading',
        background=PANEL2, foreground=INK, relief='flat',
        padding=(4, 5),
    )
    style.map(
        'Roster.Treeview',
        background=[('selected', '#1f665f')],
        foreground=[('selected', '#ffffff')],
    )


class _HeadingTip:
    """Hover text for a roster column heading."""

    def __init__(self, tree: ttk.Treeview):
        self.tree = tree
        self._win: tk.Toplevel | None = None
        self._label: tk.Label | None = None
        self._after: str | None = None
        self._key = ''
        tree.bind('<Motion>', self._motion, add='+')
        tree.bind('<Leave>', self._hide, add='+')
        tree.bind('<Destroy>', self._hide, add='+')

    def _motion(self, event):
        if self.tree.identify_region(event.x, event.y) != 'heading':
            self._hide()
            return
        col = self.tree.identify_column(event.x)
        columns = self.tree['columns']
        try:
            index = int(str(col).lstrip('#')) - 1
            key = columns[index]
        except (ValueError, IndexError):
            self._hide()
            return
        text = HEADING_TIPS.get(key, '')
        if not text:
            self._hide()
            return
        if key != self._key:
            self._hide()
            self._key = key
            x = self.tree.winfo_rootx() + event.x + 14
            y = self.tree.winfo_rooty() + event.y + 18
            self._after = self.tree.after(350, lambda: self._show(text, x, y))

    def _show(self, text: str, x: int, y: int):
        self._after = None
        if not self.tree.winfo_exists():
            return
        if self._win is None or not self._win.winfo_exists():
            self._win = tk.Toplevel(self.tree)
            self._win.wm_overrideredirect(True)
            try:
                self._win.attributes('-topmost', True)
            except tk.TclError:
                pass
            self._label = tk.Label(
                self._win, text=text, bg=PANEL2, fg=INK, justify='left',
                font=('Segoe UI', 9), padx=8, pady=5, wraplength=280,
                highlightthickness=1, highlightbackground=BORDER,
            )
            self._label.pack()
        else:
            self._label.configure(text=text)
        self._win.geometry(f'+{x}+{y}')
        self._win.deiconify()

    def _hide(self, _event=None):
        self._key = ''
        if self._after is not None:
            try:
                self.tree.after_cancel(self._after)
            except tk.TclError:
                pass
            self._after = None
        if self._win is not None and self._win.winfo_exists():
            self._win.withdraw()
