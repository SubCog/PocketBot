# Eraser Ultra Launcher v0.6.0 — per-weapon bot tuning and map authors

## Weapon Roster: Same as player

For the weapons where we have actual bot-damage cvars, the **Bot Damage** column now begins with a **Same as player** checkbox.

- **Checked**: hides the separate bot-damage control. When the player has a known numeric damage setting, the generated config copies that *effective absolute value* to the corresponding bot damage cvar. For Shotgun, the bot pellet count follows the player pellet count as well. This is an export-time transformation: the saved custom bot values are not erased.
- **Unchecked**: reveals the separate bot damage controls and (for Shotgun) pellet count. Their prior values are restored immediately.
- **Upgrading existing preferences**: where an old user profile clearly had different player and bot damage, the new checkbox starts unchecked, preserving the custom bot setting. Otherwise it starts checked.
- **Game-controlled damage exception**: the optional classic-only Player Damage control can say **Game**, which means the actual engine damage isn't known to the launcher. In this case, the paired bot override is also omitted; the launcher cannot guarantee that the game's own bot and player defaults are equal. Adjust Player Damage with +/− first to force a numeric equality. This avoids guessing and silently altering game balance.
- **Profile compatibility**: several optional bot cvars are only confirmed in classic Error Ultra / `Paul.cfg`. Those paired controls remain unavailable for KMQuake2 Ultra 0.48 unless their equivalent settings are verified. Grenade Launcher remains unverified because `grenade_damage` may also affect other thrown grenades; it does not have a falsely labeled Bot Damage checkbox.

## Map author discovery and browsing

- The map scanner can now identify **explicit author credits** from matching **local `.txt` readmes** and from a BSP's `worldspawn` **author** metadata when present. It also searches small matching `.txt` files inside map PK3 archives. A loose readme takes priority over less informative BSP metadata.
- **All authors** is a searchable filter beside the map-family filter. The main map search also matches authors.
- **Map Details** shows the detected author and the metadata source, and lets the user correct or manually enter the credit without touching map files. Author edits, like favorites and ratings, persist in the AppData library.
- **Find author online** (single-map, opt-in) checks known public Tastyspleen readme paths: `~quake2/baseq2/maps/<map>.txt` and `~p1/quake2/weapons/maps/<map>.txt`. This only downloads the selected map's text credit file, never a map/executable or the full map archive; it uses HTTPS, timeouts, and response size limits, and does not block the UI.
- File naming conventions like `js*` are **not** used as proof of authorship. Authorship and map families are independent dimensions.
- **Limits:** Many older maps have no embedded creator metadata and no local readme. Tastyspleen provides extensive public file directories but we did not find a stable, structured author API. External lookup is best-effort and manual, not an automatic 3,800-map crawler. Readme layouts vary; not all credits can be parsed automatically.

## Verification

- **69 automated unit tests passed**: existing 61 tests plus 8 new tests covering export-time bot mirroring, independence and saved-value preservation, legacy cvar compatibility, local readmes, BSP worldspawn author metadata, PK3 credits, and a stubbed safe per-map Tastyspleen lookup.
- Tkinter GUI smoke-tested under a virtual desktop, including checking/unchecking Same as player and verifying generated configs.
- No actual game DLL or Tastyspleen server requests are executed by the automated tests. The external per-map author lookup and game-side effects should be tried on your Windows install.

Upgrade by extracting the ZIP to a new folder and running `Start Launcher.bat`. Your saved maps, settings, and weapon balance remain in `%APPDATA%\EraserUltraLauncher\library.json`.
