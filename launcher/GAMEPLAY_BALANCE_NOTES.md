# Important v0.4 correction

Version-specific balance cvar mapping is now implemented. **Select `Error Ultra / classic (Paul.cfg)` for the historical unprefixed commands** (e.g., `start_shotgun`) and `KMQuake2 Ultra 0.48 (sk_ names)` for the later source format (`sk_start_shotgun`). The previous statement that all balance settings necessarily use `sk_` names is outdated. The editor defaults still originate in the 0.48 source; the one-click balanced starters preset explicitly uses the historical 9-damage shotgun pellets and keeps BFG/invulnerability pickups enabled. See [CHANGES_v0.4.md](CHANGES_v0.4.md).

# Gameplay Balance / Cvar Reference — v0.3

**Scope:** Eraser Ultra gameplay settings only; Lithium runes and special Lithium configuration are intentionally excluded.

**Primary technical reference:** [Eraser Ultra source `aj_cvar.c`](https://code.nephatrine.net/QuakeArchive/kmquake2/src/commit/c5d671327544ade9b914535dfa945490ba1058ea/ultra/aj_cvar.c) from the 2022 Knightmare KMQuake2 source tree (Ultra 0.48 adaptation). These cvar names and default values are **registered in this source tree**, not yet independently tested on your installed build, which could be Ultra 0.47b or an earlier fork.

## What is functional through config settings

The launcher adds a new **Gameplay Balance** tab:

- **Starting kit:** choose which weapons players receive at spawn: Blaster (pistol), Shotgun, Machinegun, Super Shotgun, Chaingun, Rocket Launcher, Railgun, BFG. Configure starting bullets and shells.
- **Weapon damage:** change per-shot or per-pellet damage for Blaster, Machinegun, Chaingun, Shotgun, Super Shotgun and Railgun. The bot-specific Shotgun, Super Shotgun and Machinegun damage/pellet count have separate cvars and are represented independently.
- **Pickup rules:** prohibit weapons or Quad Damage/Invulnerability from appearing in map pickups. A ban value of `1` means **disabled**. `sk_no_bfg` and `sk_no_pent` default to `1` in the examined source, unlike most other bans.
- **Health & safety:** configure start health, health cap, armor, `use_safety`, and `safety_time` (spawn protection duration).

Enabling the checkbox **Apply these balance overrides** causes the tool to write source-confirmed `set <cvar> "<number>"` statements to `eu_launcher.cfg` at launch. The setting is disabled by default to preserve the behavior of the earlier launcher and any existing mod configuration. When enabled, the tab's values override the mod config at game start; the original `default.cfg` / `autoexec.cfg` remain untouched. Source defaults are offered by **Restore Ultra defaults**.

## One-click preset: Balanced starters

**Applied as real cvars:**

```cfg
set sk_start_blaster "0"
set sk_start_shotgun "1"
set sk_start_machinegun "1"
set sk_start_bullets "60"
set sk_start_shells "15"
set sk_machinegun_damage "7"
set sk_bot_machinegun_damage "7"
set sk_start_health "150"
set sk_max_health "150"
set use_safety "1"
set safety_time "3"
```

Other recognized balance cvars are written at their referenced 0.48 defaults unless edited. The setting `sk_start_blaster 0` **removes starting Blaster inventory**; the mod's weapon-selection fallback and all initial spawn paths need in-game verification to confirm the Blaster is never auto-equipped. The original game generally does not spawn Blasters as map pickups, and `sk_no_blaster` is **not** a registered option.

**Confirmed historical Error Ultra respawn configuration:**

```cfg
set weapon_respawn 7
set item_respawn 6
```

These two server options were verified by the Error Ultra author from `ErrorUltra/configs/Paul.cfg`; the original file contained `6` for both. They are exported when the corresponding Respawn Timers overrides and global balance overrides are enabled; 7 and 6 are the values set by the balanced preset. This **supersedes the prior assumption** that all weapon pickup respawn changes require a custom DLL. They still require a compatible mod build. The examined KMQuake2 0.48 adaptation may behave differently from this historical Error Ultra binary.

**Important:** `Paul.cfg` uses older unprefixed names such as `start_health`, `start_shotgun`, `machinegun_damage`; the 0.48 fork instead registers `sk_start_health`, `sk_start_shotgun`, `sk_machinegun_damage`. The launcher's other v0.2 controls still use the 0.48 naming scheme. Do not expect those controls to affect an older Error Ultra build until a version-specific adapter is implemented.

**Not yet delivered by the original game DLL:**

| Goal | Target | Why this needs modified game source |
| --- | --- | --- |
| Regular Shotgun fires faster | 115% of stock rate | [`p_weapon.c`: `Weapon_Shotgun`](https://code.nephatrine.net/QuakeArchive/kmquake2/src/commit/c5d671327544ade9b914535dfa945490ba1058ea/ultra/p_weapon.c) uses fixed frame transitions through `Weapon_Generic`; damage and pellet count are cvar-controlled, *fire cadence is not*. |
| Spawn overshield decays to 100 | Start 150, drain 1 HP/s to 100 | `sk_start_health` initializes health but there is no source-confirmed general spawn-overhealth decay rule. `sk_max_health` defines a cap, not a time-based drain. |

The **Experimental Goals** controls store desired values in `%APPDATA%\EraserUltraLauncher\library.json` alongside other settings. **They are deliberately NOT exported to cfg**, because adding arbitrary unrecognized cvars to the Quake II console would not implement the requested gameplay.

### Future 0.48 DLL patch design

To support the complete target, modify the **game DLL source**, then rebuild a DLL compatible with the user's exact Quake II engine/Ultra version:

1. Implement `eu_shotgun_fire_rate` on the weapon firing state machine while preserving animation transitions, ammo consumption, weapon switching and bot firing behavior. Independent human and bot timing may require additional work.
2. Add a spawn-only overheal timer that subtracts HP over time until the player reaches an adjustable floor, and resets properly on death, respawn, damage, and healing. Handle bots and players consistently. Spawn safety `use_safety` is separately available already.
3. Integrate version-checked DLL support in the launcher only after the rebuilt DLL is tested in game. Do **not** ship a modified game DLL without understanding source license and binary compatibility.

The current launcher does not inject DLLs, patch game binaries, download executable content, or purport to have compiled these changes.

## Validation and safety

- 14 Python unit tests cover opt-in behavior, correct named cvars, preset values, numeric validation, unchanged legacy behavior, library persistence, and map backup behavior.
- Tkinter GUI smoke-tested under a virtual Linux display; **real Windows/Quake II integration is not tested**.
- Source cvars are allowlisted, numeric values are validated, and arbitrary console-command injection is rejected rather than emitted.
- Remember that large health or weapon-damage settings can substantially change game balance; the 150 HP preset has **no decay** until a custom DLL exists.
