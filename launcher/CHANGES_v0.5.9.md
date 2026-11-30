# Eraser Ultra Launcher v0.5.9 — weapon roster and route discovery

## Weapon Roster

- The Shotgun's **Pellets** label and entry now appear side-by-side, not stacked, alongside player and bot damage steppers on the same row.
- The formerly awkward `Use game value` checkboxes on optional classic damage settings are replaced with the same **− / relative value / +** display style and a **↺** reset control. When untouched or reset, the display says **Game** and **no damage override is emitted**. Pressing + or − applies a custom absolute value relative to a historical reference.
- For settings whose **factory defaults have not been verified**, the baseline is clearly labeled **Paul preset**. These numerical reference values are transcribed from `ErrorUltra/configs/Paul.cfg`: bot blaster 35, bot chaingun 8, rocket 100, bot rocket 100, hyperblaster 12, bot hyperblaster 17, bot railgun 120, BFG 200, bot BFG 200. **These are prior custom settings, not necessarily AnthonyJ's default values**. The old 0.48 reference steppers are unchanged. These optional cvars remain classic-profile-only.
- Existing absolute damage settings and `use_game` opt-outs remain stored and respected; the generator still emits only enabled custom overrides.

## Route discovery — important fix

Previous builds inspected only loose route files in `baseq2` or the selected mod folder. v0.5.9 now searches:

- `baseq2`, the selected mod folder, *and other sibling mod folders* beneath your Quake II install (including historical `eraser/routes`).
- Nested `route` / `routes` directories, including existing user-maintained collections.
- Route entries within Quake II **PAK** and **PK3/PKZ** archives, without extracting or modifying them.
- When Yamagi Quake II (`yquake2.exe`) is installed: `%USERPROFILE%\Documents\YamagiQ2` (and common OneDrive Documents location), including each mod's route folders. Yamagi's Windows documentation confirms this separate user-data location unless started `-portable`.
- Additional route libraries added using **Map Library → Route folders…** (editable, one folder per line).

In the Map Library, **In active mod** indicates found in the selected mod or baseq2, including Yamagi's corresponding user-data folder. **Elsewhere** means a matching route exists in another mod/library, but the running game may not load it automatically. New **Routes elsewhere** filter. Selecting a map then **Show route file locations** shows full paths and archive entries.

The scanner does NOT copy or overwrite any routes. A route's presence is not proof of complete bot navigation. If a route is found elsewhere, you'll need to install it into a route path that the current Eraser Ultra build recognizes. After Quake II exits, the launcher rescans to discover newly saved routes.

## Verification

- **61 automated tests** pass, including synthetic `.pak`, `.pk3`, legacy mod routes, nested route directories, custom external folders, missing-route rescans, Yamagi's user-data directory, and optional damage export behavior.
- Tkinter GUI smoke-tested under a virtual desktop, including optional damage adjustments, reset/pass-through, and both tabs.
- **Not yet tested against your actual Windows game installation.** In particular, discovering a route does not certify its game-side accessibility or completeness.

As always, extract this version into a fresh folder, and run `Start Launcher.bat`. Saved preferences live under `%APPDATA%\EraserUltraLauncher\library.json` and are preserved across upgrades.
