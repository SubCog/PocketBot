# v0.4 — First live-test follow-up

User-confirmed facts: the v0.3 launcher starts Quake II, loads the first queued map, and successfully sets both `weapon_respawn` and `item_respawn`. The v0.3 Starting Kit settings were ignored.

## Fix: Starting equipment cvar naming

v0.3 used the KMQuake2 Ultra 0.48 source's `sk_start_shotgun`, `sk_start_machinegun`, etc. The historical Error Ultra `configs/Paul.cfg` uses unprefixed names (`start_shotgun`, `start_machinegun`, `start_blaster`, `start_weapon`). It also uses `start_health`, `no_rocketlauncher`, `machinegun_damage`, and others.

v0.4 **defaults to the classic/Error Ultra profile** so the generated cvars match the historical config. The alternative source-derived 0.48 profile remains available in the Gameplay Balance tab. This is a configuration syntax choice, *not* an automatic binary/version detector. Confirm that you are using the matching game DLL. If your existing installation has the `sk_` names, choose the 0.48 profile.

The start kit uses checkboxes rather than text boxes containing 0 and 1. Classic profile adds a `start_weapon` dropdown (default 4: Machinegun). You can start with both Shotgun and Machinegun but spawn holding Machinegun. v0.48's equivalent spawn-selected-weapon cvar is not confirmed, so the dropdown does not export there. Some settings such as `start_armor` are skipped on classic when absent from Paul.cfg.

## New game rules

- **Game type:** Automatic/mod default (doesn't override ctf), Free-for-all deathmatch (`ctf 0`, `lmctf 0`), Capture the Flag (`ctf 1`, `lmctf 0`). Do not mix DM and CTF maps in a rotation without checking suitability. CTF mode is still dependent on a compatible mod/game assets.
- **Runes toggle:** `use_runes 0` / `use_runes 1`, independently of the gameplay balance override. Lithium runes are not modified.
- **Score and time:** Frag limit and time limit already existed; their controls remain in Match & Server Options. Adds `ctffraglimit` for CTF's own score limit, as found in Paul.cfg. No unsupported `capturelimit` assumption.
- **Map browser:** Reads Quake II BSP entity metadata for installed loose BSP, PAK, PK3/PKZ maps. Maps with both `item_flag_team1` and `item_flag_team2` are classified CTF; maps containing `info_player_deathmatch` but not flags are classified Deathmatch; others Unknown. This is an educated hint, not a definitive check. You can override a map's category in Map details. Filter by *Compatible with game type*, and the launcher warns before launching with recognized mismatches in the queue. Unknown maps remain available.
- **Map weapons:** Existing Pickup Rules checkboxes (e.g. `no_rocketlauncher`) now export classic unprefixed cvars. `use_replacelist 1` and `replace_file replace.lst` are known from Paul.cfg but replacement-list grammar/semantics are not verified, so the launcher does not edit or activate replacement lists yet.

## Upgrade and test

1. Extract v0.4. Previous settings and favorites remain in `%APPDATA%\EraserUltraLauncher\library.json`.
2. Select **Gameplay Balance → Error Ultra / classic (Paul.cfg)**, check the shotgun and machinegun, uncheck Blaster, set selected weapon to `4: Machinegun`, and ensure **Apply these balance overrides when launching** is checked.
3. Use **Preview generated config** to verify `start_shotgun "1"`, `start_machinegun "1"`, `start_blaster "0"`, `start_weapon "4"`. Apply any other desired options.
4. Select **Match & Server Options → Game type** and adjust Frag limit, Time limit, CTF score limit, and Enable runes.
5. Scan installed maps again to classify them. If a map is misclassified, choose its type manually in Map details. Filter by game type before adding maps to a queue.
6. Launch and verify starting equipment in *your* installed binary. The app remains a configuration-only tool; it does not replace or patch the game DLL.

## Known limitations

- The game-mode selector is global across the whole session/rotation; it does not switch from CTF to FFA automatically on each map.
- CTF classification is best-effort and cannot detect special scripts, map-specific mods, or all custom flag variants; `2fort` is not classified solely because of its name.
- The historical Error Ultra profile is based on the supplied `Paul.cfg` and cannot be guaranteed to match every Eraser Ultra release.
- `start_weapon` values are based on historical Quake II weapon slot numbers and the user's known `start_weapon 4` machinegun setting. Not every installed mod necessarily implements the same values.
- Existing balance defaults inherited from v0.3 are based on the 0.48 source, so inspect damage and pickup values before enabling all 37 overrides. In particular, the historical `Paul.cfg` used shotgun damage 9, whereas the editor's base default still shows 6; the **Balanced starters** preset sets shotgun and bot-shotgun damage to 9 to preserve Paul.cfg balance. Inspect settings before enabling all overrides.
- Weapon replacement files need syntax verification. The launcher does not enable or generate `replace.lst`.
- Gameplay Balance is still opt-in, aside from explicit runes and match rule settings. Changing code profile does not change the installed DLL.

## Tests

18 `unittest` checks pass, including classic/0.48 config outputs and synthetic BSP map classification. Tk GUI smoke test passes under an X virtual display. Quake II gameplay tests still require a real installation; only the user has confirmed v0.3 launching/respawns so far.
