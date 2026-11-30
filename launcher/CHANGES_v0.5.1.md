# Eraser Ultra Launcher v0.5.1 — emergency weapon safety fix

This release addresses the defenseless-player issue observed in v0.5.

- The held-at-spawn selector can no longer point at a gun that is absent from the starting inventory. If the selection is inconsistent, the launcher resolves it to a granted weapon and updates the visible selection.
- A starting kit with no checked weapons is blocked at launch with a clear error.
- **Restore safe weapons** resets the weapon roster to shotgun + machinegun starters, blaster off, and all weapon pickups enabled. It also provides bullets and shells, without changing the weapon-damage balance or respawn timers.
- The generated config explicitly sets `use_onegun 0`, matching Paul's historic Error Ultra settings. This avoids inheriting one-gun mode from older configuration files.
- The renderer still translates classic `start_*` and `no_*` cvars separately from 0.48 `sk_*` names.

**What is confirmed:** The v0.5 GUI could produce a non-existent held-at-spawn gun relative to its starting inventory. **What is not yet confirmed:** Whether one-gun mode or a different server/mod interaction caused the failure to pick up world weapons. This fix does not claim that the pickup issue has been verified in game.

**To test:** Close Quake II. Open v0.5.1, select 0.47b, choose Gameplay Balance > Restore safe weapons, then Preview generated config and Launch. You should see `set start_shotgun "1"`, `set start_machinegun "1"`, `set start_weapon "4"`, `set no_shotgun "0"`, `set no_machinegun "0"`, and `set use_onegun "0"`.

Your saved settings remain in the Windows AppData directory. The launcher creates backups of generated files before changes. If pickups are still blocked, compare the generated `eu_launcher.cfg` with console cvars and the game DLL; don't install an unverified replacement DLL.
