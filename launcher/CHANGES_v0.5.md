# Eraser Ultra Launcher v0.5 — Live-test update

This version responds to a live test of v0.4 in which the *first* queued map loaded, but the mod reloaded that map after each match.

## Rotation fix to test

v0.4 wrote `maps.txt` and explicitly launched the first map using `+map`, but did not tell Eraser Ultra to enable and read the rotation file. The historical `Paul.cfg` includes `use_mapqueue`, `mapqueue`, and `mapmod_random`.

v0.5 generates a private `eu-mapqueue.txt` (one map per line) alongside `eu_launcher.cfg`. The generated config explicitly includes:

```cfg
set use_mapqueue "1"
set mapqueue "eu-mapqueue.txt"
set mapmod_random "0"
```

Ordered map cycling is the default; **Random order** on the Map Queue panel changes `mapmod_random` to `1`. The launcher still starts on the first queued map; Eraser Ultra should then advance using its own map-queue mechanism when a match ends. This is based on the user's historical cvars and must be tested against the installed mod. The original `maps.txt` is no longer changed. On future queue edits, `eu-mapqueue.txt` receives a timestamped backup.

## Version selector — now at the top

- `0.47b — Classic Eraser Ultra` generates historical cvars such as `start_shotgun`, `no_shotgun`, `machinegun_damage`.
- `0.48 — KMQuake2 adaptation` generates corresponding `sk_` cvars such as `sk_start_shotgun` and `sk_no_shotgun`.

The version selection is manually chosen; no binary detection is performed. The classic cvar names are verified against the supplied **Error Ultra** `Paul.cfg`, **not yet independently against 0.47b**. For two additional start weapon options (Grenade Launcher and Hyperblaster), the source of truth is `Paul.cfg`; support for their `sk_` equivalents in 0.48 is unverified and those lines are skipped.

## Consolidated Weapon Roster

The `Weapon Roster` tab has one row per classic weapon and two independent switches:

- **Available as pickup**: inverse mapping to `no_<weapon>` (or `sk_no_<weapon>` in 0.48). If no reliable pickup-ban cvar is known (Blaster), this column shows `N/A`.
- **Start with**: `start_<weapon>` (or corresponding `sk_start_<weapon>`).

The **Held at spawn** dropdown is a separate control (classic `start_weapon`). Starting bullets and shells are in a small **Start Ammo** tab. The original preset is preserved, including 7-second weapon respawn and 6-second item respawn.

## Existing weapon-replacement file reference

Based on `Paul.cfg`, v0.5 can optionally output:

```cfg
set use_replacelist "1"
set replace_file "replace.lst"
```

This only works when an **existing** `.lst` is located in the mod directory, and is currently limited to the classic profile. The app rejects missing or unsafe filenames. We have **not** confirmed the replacement list's row syntax and therefore do not create or edit replacement rules in this version. The weapon roster has no pretend "replace with" selector.

## Lithium scope

Existing `use_runes` and spawn-safety options remain supported. The historical Paul.cfg also mentions `use_hook`, `hook_style`, `hook_offhand`, rune probabilities, rune effects, spectator settings and HUD controls. v0.5 deliberately does not add full Lithium settings because the user wants to discuss which features to include and source support differs by mod.

## Testing

22 Python unittests passed, including real file writes to temp directories, private map-queue preservation, version-specific output, independent weapon pickup/start settings and replacement-list sanitization. A virtual-display Tk GUI smoke test passed, including switching version at the top. **No live Quake II gameplay test was possible in the build environment.**

### Suggested live test

1. Extract the ZIP and run `Start Launcher.bat`.
2. Select your installed version in the **GAME VERSION** menu at the top.
3. Choose at least 3 maps; turn **Random order** off.
4. Click **Preview generated config** to confirm the three map-rotation lines above.
5. Launch, then reach the frag/time limit on map 1. Check whether map 2 loads. If not, capture the last portion of the console log and the installed mod's rotation config/list; we'll diagnose the remaining incompatibility.
6. If you have an existing replacement file, you can enable it in **Weapon Roster**, but leave this off for an initial rotation test.
