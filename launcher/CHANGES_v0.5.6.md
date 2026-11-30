# Eraser Ultra Launcher v0.5.6

## Gameplay Balance usability

- Removed redundant WEAPON DAMAGE tab; player/bot `shotgun_count` controls now appear directly beneath Shotgun in Weapon Roster.
- Changed "custom / optional" to "default unknown · blank = unchanged". If the original game's damage default is unknown, there is intentionally no misleading buff/nerf baseline.
- Streamlined Respawn Timers to independent numeric seconds inputs. Old import and preview controls and per-timer override boxes are gone. The launcher internally exports `weapon_respawn` and `item_respawn` if global gameplay customization is enabled. Historical Paul.cfg values: both 6 seconds. Source defaults in the installed 0.47b/0.48 DLL remain unverified.
- Kept the *global* enable switch as an intentional way to let the installed mod control weapon/loadout/damage/health/timing. It does not actively reset values already loaded into a Quake II process.
- Relabeled three presets and added short descriptions: My balanced starters (full), Repair weapon roster (starting weapons/pickups only), Reset balance to 0.48 reference (0.48 source reference, not verified 0.47b defaults; preserves timer values).
- Removed outdated respawn-timing verification notice.
- Existing absolute damage values, history, settings and map queue remain in the same library state format.

## Map families

- Added a Family column to the Map Library, a separate family filter, and an editable Map Details family assignment.
- Auto inference: stock `q2dm1`..`q2dm8`, `js*` Jester candidate, `chaosdm*` ChaosDM prefix. Everything else initially remains ungrouped. A user-entered family takes precedence.
- Jester authorship is confirmed from available original readmes for `jschzm`, `jstress`, and `jslug`; the `js*` heuristic is only a candidate, and some other names may be unrelated.
- Family overrides are stored in the existing JSON map records; no game files are modified by assigning families.

## Tests and limitations

- 45 automated tests passing, plus GUI and config generation smoke tests using a virtual display.
- Not yet live-tested with the user's local installed Eraser Ultra binary. Map author inference beyond cited readmes is not verified. No route-folder discovery expansion in this version.
