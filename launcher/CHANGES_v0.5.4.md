# Eraser Ultra Launcher v0.5.4

## New Game Settings tab

This release separates player/client preferences from server match settings.

- **Always enable mouse look:** `set freelook "1"`, `set lookspring "0"`, and the `+mlook` console command are always emitted in `eu_launcher.cfg`. There is no checkbox to forget.
- **Field of view:** Optional 60–140 degree override using `fov`.
- **FPS cap:** Optional 30–1000. The FPS command can be selected independently of the Eraser Ultra mod version because the **engine** dictates it: original Quake II `cl_maxfps`, KMQuake2 `r_maxfps`, Yamagi Quake II `vid_maxfps`. Auto uses `cl_maxfps` for classic and `r_maxfps` for 0.48; change the selector for other engines (especially `yquake2.exe`). Classic physics may behave unexpectedly at high caps.
- **Mouse sensitivity:** Optional numeric override.
- **Always run, crosshair, weapon hand, hide/show first-person weapon model:** optional selectors that keep your existing game setting until explicitly changed.
- **Player name:** optional override; no change if blank.
- **Preview client config** displays precisely what is generated.

User settings live in `%APPDATA%\\EraserUltraLauncher\\library.json`. Only the launcher's `eu_launcher.cfg` is generated inside the mod directory. Existing Quake II `config.cfg` and `autoexec.cfg` are not modified.

## Player/bot damage integrated into Weapon Roster

- Per-weapon **Player damage** and **Bot damage** columns now live beside **Map pickup**, **Start with**, and **Held**.
- Existing supported `sk_*` damage overrides use exactly the same saved values and export rules as before. No duplicate controls are created.
- Some additional *classic* damage commands found in the original `Paul.cfg` (e.g., `rocket_damage` and `bot_rocket_damage`) can be entered optionally; empty cells have no effect. Those classic-only fields are disabled for 0.48 and not exported there.
- Pellet counts remain in the advanced Weapon Damage sub-tab. Grenade Launcher damage is intentionally not represented as a simple scalar until its underlying weapon/grenade coupling is verified.

## Quality checks

- 37 automated tests pass, including frame-rate command selection, validation, and damage controls.
- Actual tkinter GUI startup and both new tab layouts were checked under a headless display. Game-side behavior still needs verification on the user's installed Quake II executable and Eraser Ultra DLL.
- This release **does not** change route-file discovery or map-queue behavior.
