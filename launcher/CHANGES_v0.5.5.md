# Eraser Ultra Launcher v0.5.5 — Weapon balance table polish

## Interface

- The **Weapon Roster** now has full-width zebra-stripe rows, thin horizontal dividers, and compact column widths so weapons align visually with their own settings.
- **Player Damage** and **Bot Damage** use independent `−`/`+` steppers and show a change relative to the baseline followed by the game value in parentheses. Examples: `+3 (9)` and `-1 (7)`. The small `base 6` annotation makes the numeric reference obvious. Green indicates a buff, orange indicates a nerf, white indicates no change.
- Clicks move **one damage point per press**, clamp to the same limits as the existing game setting, enable game-balance overrides, and keep all stored config values **absolute**, so existing settings and presets remain compatible.
- Map Library and Session History Treeviews use alternating row tags. Map Queue list entries are zebra-striped, too.

## Default baselines — important caveat

The known values (`Shotgun 6`, `Machinegun 8`, etc.) come from the existing Eraser Ultra **0.48 source reference** used by the launcher. **These are comparison references, not verified 0.47b defaults.** Exact classic defaults are still an open research item. For classic-only damage keys found in the user's `Paul.cfg` but not covered by source-reference defaults, optional absolute fields remain, initially blank. We do not treat the author's customized `Paul.cfg` values as factory defaults.

Grenade launcher damage remains unsupported as a simple scalar until its rules are verified. The specialized pellet count controls remain in Weapon Damage.

## Compatibility and safety

- Saved settings still contain **absolute** `balance_...damage` values. Configuration exports remain unchanged: e.g. `set shotgun_damage "9"` (classic) or `set sk_shotgun_damage "9"` (0.48), never delta cvars.
- In One-Gun Mode, the steppers gray out along with the rest of the normal roster and recover unchanged when exiting the mode.
- Fixed an older issue where some balance specs without visible fields (notably `no_quad` and `no_pent`) were not initialized in the Tkinter variable registry, breaking `Apply balanced starters` and potentially `Restore Ultra defaults`. Their values are now saved and restored alongside the rest.
- Kept saved state in `%APPDATA%\EraserUltraLauncher\library.json`; the launcher does not overwrite existing Quake II configs.

## Verification

- 41 automated tests pass (prior tests plus new tests for relative values, clamping, and absolute-value exports in both profiles).
- GUI tested under Xvfb, including preset application, `−` button updating the underlying config, One-Gun disabled state, restoration, and tab rendering.
- The live game still needs a user test for behavior; this release does **not** change map rotation or route-file discovery.
