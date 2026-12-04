"""Reusable bot selection UI: presets + models/skins or roster table."""
from __future__ import annotations

import tkinter as tk
from tkinter import messagebox, ttk
from typing import Callable

from bot_editor import AddBotsDialog, EditBotDialog
from bot_list_view import BotListView
from bot_presets import SCOPE_BY_MODEL, SCOPE_Q2_DEFAULTS
from bot_roster import Bot
from model_picker import CheckListPanel

BG = '#111827'
PANEL = '#192337'
PANEL2 = '#202e45'
INK = '#eaf1fb'
MUTED = '#93a4b9'


class BotSelectionPanel(ttk.Frame):
    """Preset bar + (models/skins | roster). Left-side settings stay with the host tab."""

    def __init__(
        self,
        parent,
        *,
        scope_var: tk.StringVar,
        include_ctf_var: tk.IntVar,
        selected_models: set[str],
        selected_skins: set[str],
        on_scope_changed: Callable[[], None],
        on_models_changed: Callable[[set[str]], None],
        on_skins_changed: Callable[[set[str]], None],
        on_include_ctf_changed: Callable[[], None],
        on_scan_skins: Callable[[], None],
        on_preset_save: Callable[[], None],
        on_preset_save_as: Callable[[], None],
        on_preset_rename: Callable[[], None],
        on_preset_delete: Callable[[], None],
        on_toggle_bot: Callable[[int], None],
        on_select_bot: Callable[[], None],
        on_select_all_bots: Callable[[], None] | None = None,
        on_unselect_all_bots: Callable[[], None] | None = None,
        on_roster_changed: Callable[[], None] | None = None,
        roster_expanded: bool = False,
        hint: str | None = None,
        roster_only: bool = False,
    ):
        super().__init__(parent)
        self.scope_var = scope_var
        self.include_ctf_var = include_ctf_var
        self._on_scope_changed = on_scope_changed
        self._on_roster_changed = on_roster_changed
        self._on_scan_skins = on_scan_skins
        self._installed_skins: list[str] = []
        self._icon_photo = None

        self.columnconfigure(0, weight=1)
        self.rowconfigure(1, weight=1)

        preset_panel = ttk.Frame(self, style='Panel.TFrame')
        preset_panel.grid(row=0, column=0, sticky='ew', pady=(0, 10))
        bar = ttk.Frame(preset_panel, style='Panel.TFrame')
        bar.pack(fill='x', padx=10, pady=10)
        ttk.Label(bar, text='Preset', style='PanelMuted.TLabel').pack(side='left')
        self.scope_combo = ttk.Combobox(bar, textvariable=scope_var, width=28, state='readonly')
        self.scope_combo.pack(side='left', padx=(8, 8))
        self.scope_combo.bind('<<ComboboxSelected>>', lambda _e: on_scope_changed())
        ttk.Button(bar, text='Save', command=on_preset_save).pack(side='left')
        ttk.Button(bar, text='Save as…', command=on_preset_save_as).pack(side='left', padx=4)
        ttk.Button(bar, text='Rename…', command=on_preset_rename).pack(side='left', padx=4)
        ttk.Button(bar, text='Delete', command=on_preset_delete).pack(side='left', padx=4)
        self.scan_btn = ttk.Button(bar, text='Scan skins', command=on_scan_skins)
        self.scan_btn.pack(side='left', padx=4)
        self.expand_btn = ttk.Button(bar, text='Show stats', command=self.toggle_expanded)
        self.expand_btn.pack(side='right')
        self.hint_label = tk.Label(
            preset_panel,
            text=hint or (
                'Check the bots who enter this mission.'
                if roster_only else
                'Presets are *_bots.cfg files. “Select by model” builds a pool from checked models '
                '(skins auto-check). Model picks stay in memory when you switch presets.'
            ),
            bg=PANEL, fg=MUTED, wraplength=420 if roster_only else 700, justify='left',
        )
        self.hint_label.pack(anchor='w', padx=12, pady=(0, 10))
        self._roster_only = bool(roster_only)
        if self._roster_only:
            for child in bar.winfo_children():
                if child is not self.expand_btn:
                    child.pack_forget()

        content = ttk.Frame(self)
        content.grid(row=1, column=0, sticky='nsew')
        content.columnconfigure(0, weight=1)
        content.columnconfigure(1, weight=1)
        content.rowconfigure(0, weight=1)
        self._content = content

        self._models_host = ttk.Frame(content)
        models_panel = ttk.Frame(self._models_host, style='Panel.TFrame')
        models_panel.pack(fill='both', expand=True)
        tk.Label(models_panel, text='MODELS', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(anchor='w', padx=12, pady=(10, 4))
        self.model_picker = CheckListPanel(
            models_panel, items=[], selected=set(selected_models),
            on_change=on_models_changed, list_height=12, item_noun='models',
            empty_text='Scan skins to discover models.')
        self.model_picker.pack(fill='both', expand=True, padx=10, pady=(0, 10))

        self._skins_host = ttk.Frame(content)
        skins_panel = ttk.Frame(self._skins_host, style='Panel.TFrame')
        skins_panel.pack(fill='both', expand=True)
        skins_header = ttk.Frame(skins_panel, style='Panel.TFrame')
        skins_header.pack(fill='x', padx=12, pady=(10, 4))
        tk.Label(skins_header, text='SKINS', bg=PANEL, fg=INK,
                 font=('Segoe UI Semibold', 12)).pack(side='left')
        ttk.Checkbutton(
            skins_header, text='Include CTF by default',
            variable=include_ctf_var, style='Panel.TCheckbutton',
            command=on_include_ctf_changed,
        ).pack(side='right')
        self.skin_picker = CheckListPanel(
            skins_panel, items=[], selected=set(selected_skins),
            on_change=on_skins_changed, list_height=12, item_noun='skins',
            empty_text='Select one or more models to list skins.')
        self.skin_picker.pack(fill='both', expand=True, padx=10, pady=(0, 10))

        self._roster_host = ttk.Frame(content, style='Panel.TFrame')
        mid = ttk.Frame(self._roster_host, style='Panel.TFrame')
        mid.pack(fill='both', expand=True, padx=10, pady=10)
        list_host = ttk.Frame(mid, style='Panel.TFrame')
        list_host.pack(side='left', fill='both', expand=True)
        roster_tools = ttk.Frame(list_host, style='Panel.TFrame')
        roster_tools.pack(fill='x', pady=(0, 6))
        ttk.Label(roster_tools, text='BOTS IN PRESET', style='PanelMuted.TLabel').pack(side='left')
        if on_unselect_all_bots is not None:
            ttk.Button(roster_tools, text='Unselect all', command=on_unselect_all_bots).pack(side='right')
        if on_select_all_bots is not None:
            ttk.Button(roster_tools, text='Select all', command=on_select_all_bots).pack(
                side='right', padx=(0, 6))
        ttk.Button(roster_tools, text='Delete', command=self._delete_selected).pack(side='right', padx=(0, 6))
        ttk.Button(roster_tools, text='Edit…', command=self._edit_selected).pack(side='right', padx=(0, 6))
        ttk.Button(roster_tools, text='Add…', command=self._add_bots).pack(side='right', padx=(0, 6))
        self.bot_list = BotListView(
            list_host, height=14, expanded=bool(roster_expanded),
            on_toggle=on_toggle_bot, on_select=on_select_bot,
            on_activate=self._edit_selected, selectmode='browse')
        self.bot_list.pack(fill='both', expand=True)
        self.icon_label = tk.Label(mid, text='No\nicon', bg=PANEL2, fg=MUTED, width=10, height=6)
        self.icon_label.pack(side='left', padx=(8, 0), anchor='n')

        self._defaults_host = ttk.Frame(content, style='Panel.TFrame')
        tk.Label(
            self._defaults_host,
            text='Quake2 defaults\n\n'
                 'Rescued bots keep the stock soldier look (male/grunt). '
                 'No custom model or skin pool is applied.\n\n'
                 'Choose “Select by model” or a preset cfg to pick appearances.',
            bg=PANEL, fg=MUTED, wraplength=520, justify='left',
        ).pack(anchor='nw', padx=16, pady=16)

        self.summary = tk.Label(self, text='', bg=BG, fg=MUTED, wraplength=700, justify='left')
        self.summary.grid(row=2, column=0, sticky='ew', pady=(8, 0))

        self._update_expand_button()
        self.update_mode_visibility()

    @property
    def by_model(self) -> bool:
        return self.scope_var.get() == SCOPE_BY_MODEL

    @property
    def q2_defaults(self) -> bool:
        return self.scope_var.get() == SCOPE_Q2_DEFAULTS

    def begin_loading(self, text: str = 'Loading…') -> None:
        """Cover the model list while installed skins are still being read."""
        self.model_picker.begin_loading(text)

    def end_loading(self) -> None:
        self.model_picker.end_loading()

    def set_scope_choices(self, choices: list[str]):
        self.scope_combo.configure(values=choices)

    def update_mode_visibility(self):
        self._models_host.grid_forget()
        self._skins_host.grid_forget()
        self._roster_host.grid_forget()
        self._defaults_host.grid_forget()
        try:
            self.expand_btn.pack_forget()
        except tk.TclError:
            pass
        try:
            self.scan_btn.pack_forget()
        except tk.TclError:
            pass

        if self.q2_defaults:
            self._defaults_host.grid(row=0, column=0, columnspan=2, sticky='nsew')
            return

        if self.by_model:
            self._models_host.grid(row=0, column=0, sticky='nsew', padx=(0, 10))
            self._skins_host.grid(row=0, column=1, sticky='nsew')
            try:
                self.scan_btn.pack(side='left', padx=4)
            except tk.TclError:
                pass
            return

        self._roster_host.grid(row=0, column=0, columnspan=2, sticky='nsew')
        try:
            self.expand_btn.pack(side='right')
        except tk.TclError:
            pass
        self._update_expand_button()

    def set_summary(self, text: str):
        self.summary.configure(text=text)

    def set_roster(self, bots: list[Bot], *, installed_skins: list[str] | None = None,
                   visible_indices: list[int] | None = None):
        if installed_skins is not None:
            self._installed_skins = list(installed_skins)
        self.bot_list.set_bots(bots, installed_skins=installed_skins, visible_indices=visible_indices)

    def _selected_bot(self) -> tuple[int, Bot] | None:
        indices = self.bot_list.selected_indices()
        bots = self.bot_list._bots
        if not indices or not (0 <= indices[0] < len(bots)):
            return None
        return indices[0], bots[indices[0]]

    def _publish(self):
        if self._on_roster_changed is not None:
            self._on_roster_changed()
            return
        self.bot_list.set_bots(self.bot_list._bots, installed_skins=self._installed_skins)

    def _edit_selected(self):
        picked = self._selected_bot()
        if picked is None:
            messagebox.showinfo('Edit bot', 'Select a bot in the list first.', parent=self.winfo_toplevel())
            return
        _index, bot = picked
        dialog = EditBotDialog(self.winfo_toplevel(), bot, self.bot_list._bots)
        self.wait_window(dialog.window)
        if dialog.saved:
            self._publish()

    def _delete_selected(self):
        picked = self._selected_bot()
        if picked is None:
            messagebox.showinfo('Delete bot', 'Select a bot in the list first.', parent=self.winfo_toplevel())
            return
        index, bot = picked
        if not messagebox.askyesno('Delete bot', f'Delete {bot.name}?', parent=self.winfo_toplevel()):
            return
        del self.bot_list._bots[index]
        self._publish()

    def _add_bots(self):
        dialog = AddBotsDialog(
            self.winfo_toplevel(), self._installed_skins, self.bot_list._bots,
            on_scan=self._scan_for_add,
        )
        self._add_dialog = dialog
        try:
            self.wait_window(dialog.window)
        finally:
            self._add_dialog = None
        if not dialog.created:
            return
        self.bot_list._bots.extend(dialog.created)
        self._publish()

    def _scan_for_add(self):
        dialog = getattr(self, '_add_dialog', None)
        if dialog is not None and dialog.window.winfo_exists():
            dialog.models.begin_loading('Loading skins…')

        def finished():
            current = getattr(self, '_add_dialog', None)
            if current is not None and current.window.winfo_exists():
                current.models.end_loading()
                current.set_skins(self._installed_skins)

        self._on_scan_skins(finished)

    def set_icon(self, photo=None, text: str = 'No\nicon'):
        self._icon_photo = photo
        if photo is not None:
            self.icon_label.configure(image=photo, text='')
        else:
            self.icon_label.configure(image='', text=text)

    def toggle_expanded(self):
        self.bot_list.toggle_expanded()
        self._update_expand_button()

    def _update_expand_button(self):
        self.expand_btn.configure(
            text='Hide stats' if self.bot_list.expanded else 'Show stats')
