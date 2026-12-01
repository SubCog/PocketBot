"""Text fields used to search or filter, with a magnifying glass inside."""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk

PANEL2 = '#202e45'
INK = '#eaf1fb'
MUTED = '#93a4b9'
# Segoe MDL2 Assets search glyph, the same one Windows uses in search boxes.
_ICON = '\uE721'
_FONT = ('Segoe MDL2 Assets', 11)


def install_search_styles(style: ttk.Style) -> None:
    """Entry styles with room on the left for the magnifying glass."""
    style.configure(
        'Search.TEntry', fieldbackground=PANEL2, foreground=INK,
        insertcolor=INK, padding=(24, 6, 6, 6),
    )
    style.configure(
        'SearchHint.TEntry', fieldbackground=PANEL2, foreground=MUTED,
        insertcolor=INK, padding=(24, 6, 6, 6),
    )


def search_entry(parent, **kwargs) -> ttk.Entry:
    """A ttk entry with a magnifying glass drawn inside the left edge."""
    style_name = kwargs.pop('style', 'Search.TEntry')
    entry = ttk.Entry(parent, style=style_name, **kwargs)
    icon = tk.Label(
        parent, text=_ICON, font=_FONT, bg=PANEL2, fg=MUTED,
        bd=0, padx=0, pady=0, takefocus=0,
    )

    def place_icon(_event=None):
        if not entry.winfo_exists():
            return
        icon.place(in_=entry, x=8, rely=0.5, anchor='w')
        icon.lift()

    entry.bind('<Map>', place_icon, add='+')
    entry.bind('<Configure>', place_icon, add='+')
    icon.bind('<Button-1>', lambda _e: entry.focus_set())
    return entry
