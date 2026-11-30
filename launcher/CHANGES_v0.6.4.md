# v0.6.4 — Experimental co-op probe and table alignment

- Added **EXPERIMENTAL CO-OP** tab with minimal Eraser Ultra vs. vanilla `baseq2` test launches, campaign map input (default `base1`) and one named bot for F7 spawn / F8 drop. F9 sets target bot population to 1, F10 to 0 and F11 runs `status`.
- The probe uses **separate** `eu_coop_probe.cfg`, with automatic backup on edits; it deliberately does not invoke normal game balance, map queue, roster application, etc. Existing `bots.cfg`, `autoexec.cfg` and other game files are untouched.
- Warning: command-line `coop 1` and `deathmatch 0` **do not** force Eraser Ultra's DLL to support campaign AI; current observed gameplay suggests a game DLL change may be needed. The vanilla launch serves as a control. Key bindings can persist into game controls depending on the engine.
- All ttk table headings now align left. Bot data columns also align left, as do the weapon matrix headers and their control columns.
- Bot editor text clarifies that the exact meanings of the six stored personality integers have not been verified. Global `skill` (0–3) adjusts starting difficulty on top of per-bot personality; `bot_auto_skill` adjusts dynamically when enabled (per original Eraser documentation).
- Six regression tests cover isolated probe generation, validation, backups and control launch arguments; original tests continue to pass.
