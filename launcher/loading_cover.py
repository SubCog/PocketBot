"""Cover a list until the read that fills it has finished."""
from __future__ import annotations

import math
import tkinter as tk

PANEL = '#192337'
MUTED = '#93a4b9'
TEAL = '#3bd3b5'
DIM = '#24344d'
MID = '#1f665f'


class LoadingCover:
    """Spinner and label placed over a parent widget.

    Show it before a file or library read, and hide it once the list underneath
    is ready to display. A second show() while it is already up only changes
    the label.
    """

    def __init__(self, parent, text: str = 'Loading…'):
        self._phase = 0
        self._after: str | None = None
        self._shown = False
        self.frame = tk.Frame(parent, bg=PANEL, highlightthickness=0)
        inner = tk.Frame(self.frame, bg=PANEL)
        inner.place(relx=0.5, rely=0.5, anchor='center')
        self._canvas = tk.Canvas(
            inner, width=36, height=36, bg=PANEL, highlightthickness=0, bd=0)
        self._canvas.pack()
        self._label = tk.Label(
            inner, text=text, bg=PANEL, fg=MUTED, font=('Segoe UI', 10))
        self._label.pack(pady=(6, 0))
        self._draw()

    def show(self, text: str | None = None) -> None:
        if text:
            self._label.configure(text=text)
        self.frame.place(relx=0, rely=0, relwidth=1, relheight=1)
        try:
            self.frame.lift()
        except tk.TclError:
            return
        self._shown = True
        if self._after is None:
            self._tick()

    def hide(self) -> None:
        self._shown = False
        if self._after is not None:
            try:
                self.frame.after_cancel(self._after)
            except tk.TclError:
                pass
            self._after = None
        try:
            self.frame.place_forget()
        except tk.TclError:
            pass

    def _tick(self) -> None:
        self._after = None
        if not self._shown:
            return
        try:
            if not self.frame.winfo_exists():
                return
        except tk.TclError:
            return
        self._phase = (self._phase + 1) % 8
        self._draw()
        self._after = self.frame.after(90, self._tick)

    def _draw(self) -> None:
        canvas = self._canvas
        canvas.delete('all')
        cx = cy = 18
        orbit = 11
        radius = 3.2
        for index in range(8):
            angle = (index / 8) * math.tau - math.pi / 2
            x = cx + orbit * math.cos(angle)
            y = cy + orbit * math.sin(angle)
            age = (self._phase - index) % 8
            if age == 0:
                color = TEAL
            elif age < 3:
                color = MID
            else:
                color = DIM
            canvas.create_oval(
                x - radius, y - radius, x + radius, y + radius,
                fill=color, outline=color)
