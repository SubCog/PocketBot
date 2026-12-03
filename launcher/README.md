# Eraser Ultra Launcher 0.7.0

**v0.7.0 — PocketBot campaign launcher:** Left-rail modes (**Eraser Ultra** / **PocketBot** / **Challenge Campaign**) with per-mode top tabs. Exe, version, and mod folders sit under **⚙ Setup** (prompted if unset); Launch is on the mode toolbar. PocketBot has its own mod folder, campaign editor, companions, rescue/tether cvars, and `eu_pocketbot.cfg` launches. Challenge tiles can be Deathmatch or PocketBot coop. See [v0.7.0 changes](CHANGES_v0.7.0.md).

**v0.6.5 — Bot personality editor:** Documented Eraser accuracy, aggression, combat skill, favorite weapon, Quad Freak, Camper and optional cosmetic ping are editable; both six- and seven-field bots.cfg rows supported.

**v0.6.4 — Experimental co-op lab & table header alignment:** Added an isolated co-op test tab to compare Eraser Ultra against vanilla `baseq2`, with bound F7/F8 bot spawning/dropping. All tabular headings are left-aligned. See [v0.6.4 changes](CHANGES_v0.6.4.md). The lab does **not** make the existing DLL co-op capable.

**v0.6.3 — Fix for existing `.rt3` bot routes:** The route scanner now recognizes `.rt3` files such as `ultra/routes/0fear.rt3`. Previously, a path could be correctly scanned while every `.rt3` file inside it was ignored. Applies to active and external route folders, and to route entries inside PAK/PK3 archives. The fix does not rename, copy, or modify your route files; click **Scan maps** to refresh their status.

**v0.6.2 — BOTS tab + random opening map:** Create one new bot with randomized, moderate six-field attributes; bulk-create **inactive** bots for every installed player model/skin from loose files or PAK/PK3/PKZ archives; filter/batch-enable by stock/custom/model; edit bot names, skins and six raw attributes; import existing `bots.cfg`. The launcher saves your bot pool in AppData and does **not** alter game files unless you explicitly check **Apply selected bot pool on launch**. Applying backs up `bots.cfg` and preserves non-bot sections, with version-specific caveats described in the [v0.6.2 changelog](CHANGES_v0.6.2.md). Walking-only and restricted-weapons bots **are not implemented**: those behaviors require confirmed Eraser Ultra game-side support or a DLL modification. Random Order now also randomizes the first map launched, while leaving the ordered queue intact.

![Bot Roster screenshot](screenshot_bot_roster_v062.png)

**v0.6.1:** Removed the redundant Gameplay Balance **Save balance settings** button. Balance settings are retained on Launch Quake II or when closing the launcher normally. No changes to author discovery: local readmes and explicit BSP metadata are checked during scanning; Tastyspleen author lookup is user-initiated per map, not a full catalog sync. See [v0.6.1 changes](CHANGES_v0.6.1.md).

**New in v0.6.0:** Weapon rows have a **Same as player** checkbox that hides separate bot damage controls. For explicit numeric player settings, config generation mirrors those values (and Shotgun pellets) to the bot settings while preserving your saved independent bot tuning. **Important:** if Player Damage says **Game**, both player and bot are left to game-side defaults; equality cannot be guaranteed without a known numeric value. The Map Library now detects credited authors from readmes/BSP metadata, allows searching/filtering by author, manual corrections, and an optional single-map **Find author online** lookup using Tastyspleen `.txt` readmes. Tastyspleen does not provide a verified structured author API. See [v0.6.0 changelog](CHANGES_v0.6.0.md) and the [weapon roster](screenshot_roster_v060.png) and [author browser](screenshot_authors_v060.png) screenshots. Map Details now scrolls so author data does not hide your notes.

**New in v0.5.9:** The weapon roster now displays the Shotgun's Pellets label and field on one horizontal line. Optional damage fields use relative +/− controls anchored to the **historical Paul.cfg preset** instead of `Use game value` checkboxes; the new `Game`/↺ state preserves the game's own value unless you actively set an override. We do not misrepresent the historical preset as the original DLL default. Route detection now searches sibling mods (e.g. `eraser/routes`), nested route folders, PAK/PK3 archives, and Yamagi Quake II's separate `Documents/YamagiQ2` data directory. The Map Library adds a `Routes elsewhere` filter and **Route folders…** library manager, while Map Details can display the actual paths. Scanning is read-only. See [v0.5.9 changelog](CHANGES_v0.5.9.md).

**Historical v0.5.7 behavior:** The Weapon Roster now shows shotgun pellet counts inline, to the right of the player and bot damage steppers. Weapons without a verified damage baseline have an explicit **Use game value** checkbox: checked means the launcher sends no damage command for that weapon; unchecked enables a custom absolute damage input. The setting is not zero, and changing it does not modify the game's files until launch. Previously entered custom values are preserved when switching back to the game value.

**Respawn Timers:** The original Quake II weapon pickup respawn was **30 seconds**. Your preferred value remains 7 seconds, and the launcher displays the reference. For nonweapon items, Quake II has item-specific respawn timings. **Use Quake II defaults** disables the custom item seconds field and omits `item_respawn` from the generated config; unchecking it enables your custom field. Your previously saved custom item timer is preserved when upgrading. The My balanced starters preset explicitly requests weapons 7 s and items 6 s.

**Compatibility:** The on-screen damage buff/nerf references still come from the available Eraser Ultra 0.48 source. They are not necessarily the original defaults in every classic 0.47b build. The optional custom fields are available only in classic mode. If you switch between custom and game setting, saved custom numbers remain in the launcher, but are not exported while Use game value is checked.

**Run:** Extract the ZIP to a folder and run `Start Launcher.bat` on Windows. Python 3 and Tkinter are required. Launcher preferences and map data persist in AppData, not in the extracted folder. This build has been tested in a virtual GUI and with automated config tests, but not in the running Quake II engine.

---

# Eraser Ultra Launcher v0.5.6

**New in v0.5.6 — Gameplay Balance simplification and map families:**

- **Weapon Roster** now includes both remaining shotgun **pellets per shot** fields (player and bot). The redundant Weapon Damage tab has been removed.
- Damage fields with unknown original defaults now say **"Use game value" (checked = do not override)**. Other relative damage controls continue to use the 0.48 source as a reference, even under classic mode; those should not be confused with verified 0.47b defaults.
- **Respawn Timers** now have only editable seconds fields. There are no per-timer checkboxes, imports, preview buttons, or exposed cvar names. When custom gameplay is enabled the entered times are emitted as `weapon_respawn` and `item_respawn`. Default *installed DLL* times are not verified; Paul.cfg's historic values were 6 and 6 seconds.
- The global checkbox is renamed **Enable custom gameplay settings**. Off means the launcher does not write the loadout/damage/health/respawn cvars; this does not guarantee resetting values already present in the running game.
- Preset buttons are clearer: **My balanced starters** changes the full balance setup, **Repair weapon roster** changes only starts and pickups, and **Reset balance to 0.48 reference** uses 0.48 source references (not necessarily original 0.47b defaults) and leaves respawn times unchanged.
- The Map Library can **filter by family**, shows a new Family column, and allows manual custom family names on Map Details. Inferences recognize `q2dm1`–`q2dm8` (stock), `js*` (Jester candidate), and `chaosdm*` (ChaosDM prefix); filename detection is intentionally conservative and not an authorship guarantee. Manual families persist with map notes.

[See v0.5.6 changelog](CHANGES_v0.5.6.md) and [updated Weapon Roster screenshot](screenshot_roster_v056.png).

**New in v0.5.5:** Weapon Roster is now a compact, zebra-striped table with dividing lines, and **Player/Bot Damage** appear as buff/nerf deltas plus absolute values (`+3 (9)`, `-1 (7)`) with `−` and `+` buttons. Each field shows a reference baseline below. Map library, map queue, and session history also use subtle alternating rows. A latent "Apply balanced starters" missing-variable crash was fixed. See [CHANGES_v0.5.5.md](CHANGES_v0.5.5.md).

![v0.5.5 Weapon Roster](screenshot_weapon_roster_v055.png)

**Baseline accuracy:** Known base damage references come from KMQuake2 Eraser Ultra **0.48** source defaults, even when editing a 0.47b/classic profile. Those are **not verified 0.47b defaults**. Where the old `Paul.cfg` confirms a damage command but not its original default, the launcher deliberately keeps a blank optional absolute input instead of pretending the user's historical customized number is the default.

**New in v0.5.4:** Added a **Game Settings** tab with automatic `+mlook`, FOV, FPS cap (engine-specific command), sensitivity, player preferences, and a config preview. Consolidated Player/Bot Damage into the Weapon Roster table, retaining advanced pellet-count settings. See [CHANGES_v0.5.4.md](CHANGES_v0.5.4.md).

![v0.5.4 Game Settings](screenshot_game_settings_v054.png)

![v0.5.4 Weapon Roster](screenshot_weapon_damage_v054.png)

**New in v0.5.3:** Fixed a crash when launching with the classic balance profile enabled (`UnboundLocalError: PROFILE_CLASSIC`). See [CHANGES_v0.5.3.md](CHANGES_v0.5.3.md). No game configuration changes were needed.

**New in v0.5.2:** The Weapon Roster has a third **Held at spawn** radio column. Selecting it automatically includes that gun in the starter kit. A match-wide **One-gun challenge** option appears under Game Rules with a dropdown for which gun to use; normal roster settings remain saved, gray out temporarily, and return when the mode is disabled. The One-Gun Mode game integration is **experimental and classic-only** pending actual testing. The Game Rules tab is scrollable. See [CHANGES_v0.5.2.md](CHANGES_v0.5.2.md).

**New in v0.5:** The launcher now explicitly activates Eraser Ultra map rotation and points the mod to its own `eu-mapqueue.txt` file. It no longer alters your existing `maps.txt`. Select **0.47b** or **0.48** at the **top** of the window; this chooses historical (unprefixed) versus 0.48 (`sk_`) cvar output for game balance. Gameplay Balance includes a consolidated **Weapon Roster** with **Available as pickup** and **Start with** switches. You can also reference an existing `replace.lst` in the classic profile, but the launcher does not generate replacement rules until the file grammar is verified. **See [CHANGES_v0.5.md](CHANGES_v0.5.md) for full details and a recommended live test.**

A standalone **desktop GUI source project** for managing maps, bot routes, play history, and launch settings for the *classic Quake II Eraser Ultra* mod. It was built without relying on a copy of your Quake II installation. **It is an unvalidated integration prototype, not a guaranteed turnkey release.**

![New v0.4 Starting Kit controls](screenshot_v04.png)

![v0.4 Match & Server Options](screenshot_rules_v04.png)

![v0.3 Respawn Timers controls](screenshot_respawn.png)

![Gameplay Balance tab, using the balanced starters preset](screenshot_balance.png)

[Original map library screenshot](screenshot.png)

## Quick start on Windows

1. You need your own installed **classic Quake II-compatible engine and Eraser Ultra mod**. This download does *not* include any copyrighted game assets or Eraser Ultra DLLs.
2. Install **Python 3.10 or newer**, with `tkinter` (included in the standard Windows installer from python.org). You do **not** need pip packages for the GUI.
3. Unzip this project and double-click **`Start Launcher.bat`** (or run `py -3 launcher.py`).
4. Choose **Eraser Ultra** in the left rail. Open **⚙ Setup** (or accept the first-visit prompt) and browse to your Quake II executable, e.g. `C:\Games\Quake2\quake2.exe`.
5. Set the mod folder beside the executable (often `eraser` or `ultra`). Hit **Scan maps**.
6. Build your map queue under **Map Library & Queue**. Match options live under **Match & Server**.
7. Open **Gameplay Balance**, press **★ My balanced starters**, and check **Weapon Roster** (including shotgun pellet counts), **Start Ammo**, **Health & Safety**, and **Respawn Timers**. Press **Preview generated config** to inspect the actual cvars that will be emitted.
8. Hit **Launch Quake II** on the Eraser Ultra toolbar.

**Upgrading from v0.1:** Unzip the new project to a new folder and launch `Start Launcher.bat`. Your map library, favorites, queues and previous settings are preserved in `%APPDATA%\EraserUltraLauncher\library.json` (not stored alongside `launcher.py`). No migration step is needed.

To build a single `EraserUltraLauncher.exe` *on Windows*, run **`Build Windows EXE.bat`**. This requires Python and installs PyInstaller through pip, producing the EXE in the `dist` folder. You can then use the EXE without Python installed (the result is not code-signed). The Linux-based build environment used for this prototype cannot build or validate a Windows EXE.

## New in v0.4: Starting kit, runes, game modes, and map types

Following the first live-game test, the launcher now defaults to the **classic Error Ultra / Paul.cfg config naming profile** instead of KMQuake2 0.48 `sk_*` cvars. The starting loadout uses checkboxes; the classic start-held weapon uses a radio column. Additional controls let you enable runes, select explicit DM/CTF or automatic game mode, set CTF score limits, and filter or manually classify maps by mode. Frag and time limits remain available in Match & Server Options.

**Read [CHANGES_v0.4.md](CHANGES_v0.4.md)** for the concrete settings, how to verify `start_shotgun 1` in config preview, warnings about map heuristics and weapon replacement, and explicit limits. No change to gameplay DLLs is included.

## v0.3: Configurable weapon and item respawn timers (Error Ultra)

Based on the original `ErrorUltra/configs/Paul.cfg` provided by the author of Error Ultra, the actual server variables are:

```cfg
set weapon_respawn 7
set item_respawn 6
```

The historical `Paul.cfg` uses **6 seconds for both**. The **Balanced starters** preset now sets weapon pickups to **7 seconds** (requested value) and other items to **6 seconds** (Paul.cfg value). Both timers are independent and have directly editable seconds under **Gameplay Balance → Respawn Timers**. The cvar names are handled internally; no import or per-timer checkbox is necessary in v0.5.6.

These two lines are **real supported configuration settings in the historical Error Ultra build identified by Paul.cfg**, not proposed game-DLL features. As with all historical mods, compatibility with a different version of the DLL must be checked in game. Enable **Enable custom gameplay settings** before expecting the launcher to export them; or click **My balanced starters** to set and enable the complete preset, including timers. You can confirm the exported lines with **Preview generated config**. Original game configs are not edited.

**v0.4 compatibility:** In v0.4, the Gameplay Balance config profile switched between the historical Error Ultra/Paul.cfg unprefixed variables (`start_health`, `machinegun_damage`, etc.) and later KMQuake2 Ultra 0.48 `sk_`-prefixed names. The classic profile is selected by default; always verify exported config before launching a new installation.

## v0.2: Gameplay Balance editor

- A dedicated **Gameplay Balance** tab with 37 named and source-verified Ultra settings, grouped into four sub-tabs.
- One-click **Balanced starters** preset: removes the Blaster from starting inventory, grants the Machinegun and Shotgun, reduces player and bot Machinegun bullet damage from 8 to 7, spawns with 150 HP, and enables a 3-second spawn protection shield.
- Starting ammo, weapon damage and pellet counts (including bot values), pickups/weapon restrictions, spawn health and safety can be adjusted separately.
- Overrides are **opt-in** and do not change the behavior of existing v0.1 setups unless enabled. Click **Preview generated config** to see exactly what will change.
- The **Respawn Timers** sub-tab exports user-confirmed Error Ultra weapon/item respawn configuration settings. Shotgun firing rate (115%) and starting-health decay remain *design preferences only* under **Experimental Goals**, not emitted as fake configuration options.
- See [GAMEPLAY_BALANCE_NOTES.md](GAMEPLAY_BALANCE_NOTES.md) for compatibility information and remaining DLL work.

## Current capabilities

- Map inventory discovers loose `maps/*.bsp` files and `.bsp` map entries within classic Quake II **PAK** packages and **PK3/PKZ** ZIP archives. Scans `baseq2` and your configured mod folder.
- Per-map notes, 0–5 rating, manual favorites, play count, and last-played date, saved across launches.
- Route-file presence detection for loose `routes/<map>.rt2` / `.rt3` (and other recognized variants) in your game and mod folder. An existing route **does not imply it works well**; use the manual `Verified`, `Needs work`, or `Broken` review field. Route filenames inside PAK/PK3/PKZ archives are also detected; route content and navigation quality are not validated.
- Persistent ordered map queue, move up/down, shuffle, filters (favorites, played, routes), and export to launcher-owned `eu-mapqueue.txt` and automatic enabling of `use_mapqueue` at launch.
- Configurable local/LAN listen server or public dedicated server, hostname, port, bot count, skill, skill adjustment, bot chat, teamplay, DM flags, max clients, frag/time limits, and more.
- Creates a generated `eu_launcher.cfg` that is executed on game startup. The original `default.cfg` and `autoexec.cfg` are not changed.
- `eu-mapqueue.txt` is backed up to `eu-mapqueue.txt.backup-<timestamp>` before any modified write (existing `maps.txt` stays untouched); similarly a pre-existing conflicting `eu_launcher.cfg` is backed up. The app asks before replacing an existing map rotation.
- Best-effort session history via the game console's `qconsole.log`: with Quake II's developer output and logging enabled, the app parses `SpawnServer: <map>` map-load messages. If an engine/mod doesn't emit them, use the **Mark played** control manually. Distinct maps are counted once per launch, not once per match round.
- Experimental in-game favorite hotkey: opt in via **Match & Server Options → In-game favorite hotkey**. It binds F9 by default to an `echo EU_LAUNCHER_FAVORITE` marker and watches `qconsole.log` for that marker. When map-load messages have established the current map, it favorites that map. **Not guaranteed** across Quake II engine builds, custom logfile directories, or mods. It takes ownership of that specific keybind while your generated cfg is applied. This feature is off by default and does not modify the game DLL.

## Files the launcher writes

Outside your Quake II folder: `%APPDATA%\EraserUltraLauncher\library.json` (on non-Windows development systems, `~/.config/EraserUltraLauncher/library.json`). This is your personal map library/settings.

Inside the configured mod directory, **only when launching**:

- `eu_launcher.cfg` — generated cvars and optional favorite-key binding. A changed pre-existing file is backed up.
- `eu-mapqueue.txt` — queued map names, one per line. A changed existing launcher-owned queue file is backed up. Existing `maps.txt` is untouched.

The app starts the executable with command-line arguments resembling:

```text
quake2.exe +set game eraser +set dedicated 0 +set public 0 +set port 27910 +set logfile 2 +set developer 1 +exec eu_launcher.cfg +map q2dm1
```

Public mode changes `dedicated` and `public` to `1`. You must configure your own **UDP router forwarding / Windows Firewall** as necessary; a launcher cannot guarantee your server will be visible to people on the internet. A classic Quake II-compatible build is required: the **2023 remaster is not necessarily binary-compatible with old Eraser Ultra game DLLs**.

## Compatibility caveats to validate on your actual install

This is an **initial working codebase** using documented behavior from the old Eraser Bot ecosystem. Eraser Ultra extended Eraser, but I could not download and execute the historical 0.47b files in this environment to verify all Ultra-specific cvars or its exact map cycling behavior. The presence of `maps.txt` and commands below is supported by original Eraser documentation, **not directly validated against every Eraser Ultra build**. If a setting does not apply, check the Ultra readme distributed with your mod and we can extend the settings model. Do not assume a generic modern Quake II remaster bot tutorial is describing Eraser Ultra.

Two particular things require your live game to verify:

1. Does your build of Eraser Ultra honor `use_mapqueue 1`, `mapqueue eu-mapqueue.txt`, and `mapmod_random 0` after a match ends? The historical Paul.cfg contains these cvars; v0.5 now emits them, but a live test of a second map is still needed.
2. Does your engine write map-load messages to `qconsole.log` under the mod directory or `baseq2`? If not, automatic played-map detection and the F-key feature will need a different integration method. Existing map history and manual favorites will still work.

For safety, the launcher **does not open firewall ports, fetch or run third-party game downloads, edit Eraser Ultra binaries, or promise that bot route-file presence indicates quality.**

## Tests

Run `py -3 -m unittest discover -s tests -v` in the project directory. Tests cover loose maps, PAK and PK3 indexing, route detection, map rotation backup, config sanitization, launch args, session log parsing, and persistent favorites. The GUI has been smoke-tested under a virtual display (including the Gameplay Balance tab); launching the real game has not been tested.

## Research references

- [Jason2Brownlee's Quake 2 Bot Archive](https://github.com/Jason2Brownlee/Quake2BotArchive) hosts Eraser Ultra releases including `EraserUltra-0.47b.zip`, plus older source releases.
- [Original Eraser documentation mirrored in Usenet](https://groups.google.com/g/relcom.games/c/gAv0MAKtcCE): `maps.txt` map rotation, `bot_num`, `skill`, `bot_chat`, `bot_auto_skill`, and route support.
- [Quake II / Eraser Ultra code discussion](https://www.celephais.net/board/view_thread.php?id=62117): discusses a later Eraser Ultra 0.48 source adaptation for KMQuake2.
- [Existing older Eraser Bot GUI](https://github.com/sethballantyne/eraser-bot-frontend): separate older frontend for ordinary Eraser; useful for follow-up compatibility research.

This project is a new implementation; it does not embed or redistribute the archived mod or game files.

- [KMQuake2 Eraser Ultra 0.48 adaptation — source `aj_cvar.c`](https://code.nephatrine.net/QuakeArchive/kmquake2/src/commit/c5d671327544ade9b914535dfa945490ba1058ea/ultra/aj_cvar.c): verified cvar names and default values.
- [KMQuake2 Eraser Ultra source `p_weapon.c`](https://code.nephatrine.net/QuakeArchive/kmquake2/src/commit/c5d671327544ade9b914535dfa945490ba1058ea/ultra/p_weapon.c): confirms hard-coded pickup respawn time and shotgun timing.


### v0.5.1 starting weapon recovery
Use the **Restore safe weapons** button in Gameplay Balance if you spawn unarmed or can't pick up guns. It restores machinegun+shotgun starters and allows all weapon pickups. See `CHANGES_v0.5.1.md` for limitations.

## Weapon reference labels (v0.5.8)
The roster distinguishes **Ultra 0.48 source base** from **original Quake II deathmatch (Q2 DM)**. The latter is a comparison, not a proven 0.47b/0.48 default, and has no effect on exported cvars. See `WEAPON_REFERENCES.md`.

## PocketBot campaign (v0.7.0)

Select **PocketBot** in the left rail. Under **⚙ Setup**, choose the game exe and a **PocketBot mod folder** (separate from the Ultra DM mod). Secondary tabs: **Campaign** (maps, loadouts, campaign difficulty, match rules), **Squad Companions** (roster, squad skill, tether), **Rescued bots** (rescue skill/lives/appearance), and **Enemy bots** (enemy skill placeholder for upcoming hostiles).

**Launch PocketBot** on the mode toolbar writes launcher-owned `eu_pocketbot.cfg` (backed up on change), optionally updates `loadouts.cfg` and `bots.cfg` with backups, and starts the engine with `pocketbots 1` and `deathmatch 1`. In-game binds: F5 pokeball, F6 deploy, F7/F8 leash, F11 status.

**Challenge Campaign** (left rail) tiles can be **Deathmatch** or **PocketBot coop**. Coop tiles reuse PocketBot Setup prefs; after the game exits you confirm win/loss manually.
