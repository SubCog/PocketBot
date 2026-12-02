"""Inline multi-select checklist (models, skins, etc.).

Uses a Treeview with checkbox glyphs instead of one ttk.Checkbutton per
row — thousands of real Checkbutton widgets stall/crash Tk on Windows.
"""
from __future__ import annotations

import tkinter as tk
from tkinter import ttk

from loading_cover import LoadingCover
from search_field import search_entry
from typing import Callable

PANEL = '#192337'
PANEL2 = '#202e45'
MUTED = '#93a4b9'

CHECK_ON = '☑'
CHECK_OFF = '☐'


class CheckListPanel(ttk.Frame):
    """Checkbox list with Select all / Unselect all; selection applies immediately."""

    def __init__(
        self,
        parent,
        *,
        items: list[str] | None = None,
        selected: set[str] | None = None,
        on_change: Callable[[set[str]], None] | None = None,
        list_height: int = 10,
        empty_text: str = 'Nothing to show yet.',
        item_noun: str = 'items',
        filterable: bool = True,
    ):
        super().__init__(parent)
        self._items = list(items or [])
        self._selected = {m for m in (selected or set())}
        self._on_change = on_change
        self._suppress = False
        self._list_height = max(4, int(list_height))
        self._empty_text = empty_text
        self._item_noun = item_noun
        self._filter = ''
        self._visible: list[str] = list(self._items)

        header = ttk.Frame(self, style='Panel.TFrame')
        header.pack(fill='x')
        self._summary = tk.StringVar(value=self._summary_text())
        tk.Label(header, textvariable=self._summary, bg=PANEL, fg=MUTED,
                 anchor='w', wraplength=220, justify='left').pack(
            side='left', fill='x', expand=True)
        ttk.Button(header, text='Select all', command=self._select_all).pack(side='right')
        ttk.Button(header, text='Unselect all', command=self._clear_all).pack(side='right', padx=(0, 6))

        if filterable:
            filter_row = ttk.Frame(self, style='Panel.TFrame')
            filter_row.pack(fill='x', pady=(6, 0))
            tk.Label(filter_row, text='Filter', bg=PANEL, fg=MUTED).pack(side='left', padx=(0, 6))
            self._filter_var = tk.StringVar()
            self._filter_var.trace_add('write', lambda *_: self._on_filter_changed())
            self._filter_entry = search_entry(filter_row, textvariable=self._filter_var)
            self._filter_entry.pack(side='left', fill='x', expand=True)
            ttk.Button(filter_row, text='Clear', width=6,
                       command=self._clear_filter).pack(side='left', padx=(6, 0))
        else:
            self._filter_var = None
            self._filter_entry = None

        body = ttk.Frame(self, style='Panel.TFrame')
        body.pack(fill='both', expand=True, pady=(6, 0))
        self._list_body = body
        self._loading_cover = LoadingCover(body, 'Loading…')
        # show='' hides the empty column-header band; data columns still render.
        self._tree = ttk.Treeview(
            body, columns=('mark', 'name'), show='',
            selectmode='browse', height=self._list_height)
        self._tree.column('mark', width=28, minwidth=28, stretch=False, anchor='center')
        self._tree.column('name', width=160, minwidth=80, stretch=True, anchor='w')
        self._tree.tag_configure('even', background=PANEL)
        self._tree.tag_configure('odd', background=PANEL2)
        scroll = ttk.Scrollbar(body, orient='vertical', command=self._tree.yview)
        self._tree.configure(yscrollcommand=scroll.set)
        scroll.pack(side='right', fill='y')
        self._tree.pack(side='left', fill='both', expand=True)
        self._tree.bind('<Button-1>', self._on_click)
        self._tree.bind('<space>', self._on_space)
        self._rebuild_list()

    def begin_loading(self, text: str = 'Loading…') -> None:
        """Cover this list until the read that fills it has finished."""
        self._loading_cover.show(text)

    def end_loading(self) -> None:
        self._loading_cover.hide()

    def set_items(self, items: list[str], *, keep_selection: bool = True):
        self._items = list(items)
        if keep_selection:
            allowed = {m.casefold(): m for m in self._items}
            kept = set()
            for name in self._selected:
                key = name.casefold()
                if key in allowed:
                    kept.add(allowed[key])
            self._selected = kept
        else:
            # Caller supplies selection via set_selected; do not auto-check everything.
            self._selected = set()
        self._rebuild_list()

    # Back-compat aliases used by older squad code paths.
    def set_models(self, models: list[str], *, keep_selection: bool = True):
        self.set_items(models, keep_selection=keep_selection)

    def selected_models(self) -> set[str]:
        return self.selected_items()

    def selected_items(self) -> set[str]:
        return set(self._selected)

    def set_selected(self, items: set[str]):
        allowed = {m.casefold(): m for m in self._items}
        self._selected = {allowed[m.casefold()] for m in items if m.casefold() in allowed}
        self._rebuild_list()

    def _filter_query(self) -> str:
        return (self._filter or '').strip().casefold()

    def _apply_filter(self):
        q = self._filter_query()
        if not q:
            self._visible = list(self._items)
        else:
            self._visible = [item for item in self._items if q in item.casefold()]

    def _on_filter_changed(self):
        if self._filter_var is None:
            return
        self._filter = self._filter_var.get()
        self._rebuild_list()

    def _clear_filter(self):
        if self._filter_var is None:
            return
        self._filter_var.set('')

    def _summary_text(self) -> str:
        if not self._items:
            return self._empty_text
        filtered = bool(self._filter_query())
        shown = len(self._visible)
        if not self._selected:
            base = f'No {self._item_noun} selected'
        elif len(self._selected) == len(self._items):
            base = f'All {self._item_noun} ({len(self._items)})'
        elif len(self._selected) == 1:
            base = next(iter(self._selected))
        else:
            base = f'{len(self._selected)} of {len(self._items)} {self._item_noun} selected'
        if filtered:
            if shown == 0:
                return f'{base} · no matches'
            return f'{base} · showing {shown}'
        return base

    def _iid_for(self, index: int) -> str:
        return f'i{index}'

    def _rebuild_list(self):
        self._apply_filter()
        tree = self._tree
        tree.delete(*tree.get_children())
        selected_fold = {m.casefold() for m in self._selected}
        for i, item in enumerate(self._visible):
            mark = CHECK_ON if item.casefold() in selected_fold else CHECK_OFF
            tree.insert(
                '', 'end', iid=self._iid_for(i),
                values=(mark, item),
                tags=('even' if i % 2 == 0 else 'odd',),
            )
        self._summary.set(self._summary_text())

    def _index_from_iid(self, iid: str) -> int | None:
        if not iid or not iid.startswith('i'):
            return None
        try:
            idx = int(iid[1:])
        except ValueError:
            return None
        if 0 <= idx < len(self._visible):
            return idx
        return None

    def _toggle_index(self, idx: int):
        if self._suppress:
            return
        item = self._visible[idx]
        fold = {m.casefold() for m in self._selected}
        key = item.casefold()
        if key in fold:
            self._selected = {m for m in self._selected if m.casefold() != key}
            mark = CHECK_OFF
        else:
            self._selected.add(item)
            mark = CHECK_ON
        iid = self._iid_for(idx)
        if self._tree.exists(iid):
            self._tree.item(iid, values=(mark, item))
        self._emit_change()

    def _on_click(self, event):
        row = self._tree.identify_row(event.y)
        col = self._tree.identify_column(event.x)
        if not row:
            return None
        # Toggle on checkbox column or the name column (whole-row click).
        if col in ('#1', '#2'):
            idx = self._index_from_iid(row)
            if idx is not None:
                self._toggle_index(idx)
                return 'break'
        return None

    def _on_space(self, _event=None):
        sel = self._tree.selection()
        if not sel:
            return 'break'
        idx = self._index_from_iid(sel[0])
        if idx is not None:
            self._toggle_index(idx)
        return 'break'

    def _emit_change(self):
        self._summary.set(self._summary_text())
        if self._on_change and not self._suppress:
            self._on_change(set(self._selected))

    def _select_all(self):
        """Select all currently visible (filtered) items; keep hidden selections."""
        self._suppress = True
        try:
            self._selected |= set(self._visible)
            self._rebuild_list()
        finally:
            self._suppress = False
        self._emit_change()

    def _clear_all(self):
        """Unselect all currently visible (filtered) items; keep hidden selections."""
        self._suppress = True
        try:
            drop = {m.casefold() for m in self._visible}
            self._selected = {m for m in self._selected if m.casefold() not in drop}
            self._rebuild_list()
        finally:
            self._suppress = False
        self._emit_change()


# Back-compat name.
ModelPickerButton = CheckListPanel
