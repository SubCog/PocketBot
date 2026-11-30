"""Damage control widgets. Stored config values remain ABSOLUTE for backwards compatibility."""
from __future__ import annotations
import tkinter as tk

MUTED = '#93a4b9'
TEAL = '#3bd3b5'
ORANGE = '#ffad69'
INK = '#eaf1fb'
BUTTON_BG = '#304158'


def damage_label(absolute: int, baseline: int) -> str:
    """Relative amount with a secondary absolute value, e.g. '+3 (9)'."""
    delta = absolute - baseline
    return f'{delta:+d} ({absolute})' if delta else f'0 ({absolute})'


def step_damage(current: object, baseline: int, direction: int, minimum: int = 0, maximum: int = 500) -> int:
    """A blank or invalid legacy value starts at the verified reference baseline."""
    try:
        n = int(str(current))
    except (ValueError, TypeError):
        n = baseline
    return max(minimum, min(maximum, n + direction))


class DamageStepper(tk.Frame):
    """Mouse/keyboard-friendly +/- controls exposing default and resulting damage.

    Binds directly to the existing absolute-value StringVar: saved configs and
    presets do not need migration or changed cvars.
    """
    def __init__(self, master, *, variable, baseline: int, maximum: int,
                 background: str, on_change=None, q2_dm_reference: int | None = None):
        super().__init__(master, bg=background)
        self.variable = variable
        self.baseline = int(baseline)
        self.maximum = int(maximum)
        self.on_change = on_change
        self.buttons = []
        strip = tk.Frame(self, bg=background)
        strip.pack(anchor='w')
        minus = tk.Button(strip, text='−', width=2, font=('Segoe UI Semibold', 10),
                          bg=BUTTON_BG, fg=INK, activebackground='#465977', activeforeground=INK,
                          relief='flat', bd=0, cursor='hand2', takefocus=True,
                          command=lambda: self.adjust(-1))
        minus.pack(side='left', padx=(0,4))
        self.display = tk.Label(strip, bg=background, fg=INK, font=('Consolas', 10, 'bold'),
                                width=9, anchor='center')
        self.display.pack(side='left')
        plus = tk.Button(strip, text='+', width=2, font=('Segoe UI Semibold', 10),
                         bg=BUTTON_BG, fg=INK, activebackground='#465977', activeforeground=INK,
                         relief='flat', bd=0, cursor='hand2', takefocus=True,
                         command=lambda: self.adjust(1))
        plus.pack(side='left', padx=(4,0))
        self.buttons = [minus, plus]
        reference_text = f'Ultra 0.48 base {self.baseline}'
        if q2_dm_reference is not None:
            reference_text += f' · Q2 DM {q2_dm_reference}'
        self.reference = tk.Label(self, text=reference_text, bg=background,
                                  fg=MUTED, font=('Segoe UI', 8))
        self.reference.pack(anchor='center', pady=(2,0))
        self.variable.trace_add('write', self._refresh)
        self._refresh()

    def _refresh(self, *_unused):
        try:
            n = int(str(self.variable.get()))
        except (TypeError, ValueError):
            self.display.configure(text='—', fg=MUTED)
            return
        difference = n - self.baseline
        fg = TEAL if difference > 0 else ORANGE if difference < 0 else INK
        self.display.configure(text=damage_label(n, self.baseline), fg=fg)

    def adjust(self, direction: int):
        before = self.variable.get()
        updated = step_damage(before, self.baseline, direction, 0, self.maximum)
        if str(updated) != str(before):
            self.variable.set(str(updated))
            if self.on_change is not None:
                self.on_change()


class OptionalDamageStepper(tk.Frame):
    """Relative stepper for classic-only optional cvars with historical baseline.

    A non-verified game default remains untouched until the first interaction;
    reset restores the pass-through behavior without erasing the chosen value.
    """
    def __init__(self, master, *, variable, use_game, baseline, background, on_change=None,
                 reference_name='Paul preset', maximum=2000):
        super().__init__(master, bg=background)
        self.variable=variable
        self.use_game=use_game
        self.baseline=int(baseline)
        self.maximum=maximum
        self.on_change=on_change
        self.buttons=[]
        line=tk.Frame(self,bg=background)
        line.pack(anchor='w')
        def button(label, action):
            b=tk.Button(line,text=label,width=2,fg=INK,bg=BUTTON_BG,relief='flat',bd=0,
                    font=('Segoe UI Semibold',10),command=action)
            b.pack(side='left',padx=(0,3))
            self.buttons.append(b)
        button('−',lambda:self.adjust(-1))
        self.display=tk.Label(line,text='Game',width=10,anchor='center',
                              bg=background,fg=MUTED,font=('Consolas',10,'bold'))
        self.display.pack(side='left')
        button('+',lambda:self.adjust(+1))
        reset=tk.Button(line,text='↺',width=2,fg=MUTED,bg=BUTTON_BG,relief='flat',bd=0,
                        font=('Segoe UI',10),command=self.reset)
        reset.pack(side='left',padx=(4,0))
        self.buttons.append(reset)
        tk.Label(self,text=f'{reference_name} {self.baseline}',fg=MUTED,bg=background,
             font=('Segoe UI',8)).pack(anchor='center',pady=(2,0))
        self.variable.trace_add('write',self._refresh)
        self.use_game.trace_add('write',self._refresh)
        self._refresh()
    def _refresh(self,*_):
        if self.use_game.get():
            self.display.configure(text='Game',fg=MUTED)
            return
        try:n=int(str(self.variable.get()))
        except (ValueError, TypeError):
            self.display.configure(text='—',fg=MUTED);return
        self.display.configure(text=damage_label(n,self.baseline),
                       fg=TEAL if n>self.baseline else ORANGE if n<self.baseline else INK)
    def adjust(self,direction):
        try:current=int(str(self.variable.get())) if not self.use_game.get() else self.baseline
        except (ValueError,TypeError):current=self.baseline
        self.variable.set(str(max(0,min(self.maximum,current+direction))))
        self.use_game.set(0)
        if self.on_change: self.on_change()
    def reset(self):
        self.use_game.set(1)
        if self.on_change: self.on_change()
