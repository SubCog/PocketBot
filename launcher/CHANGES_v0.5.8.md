# Eraser Ultra Launcher v0.5.8 — original Quake II DM damage references

- Cross-referenced the Quake Wiki weapon overview against original id Software multiplayer game code; the Wiki's overview lists single-player damage, which differs from deathmatch for several weapons.
- The Weapon Roster's existing buff/nerf steppers retain their source-specific Ultra 0.48 baselines. They now show `Q2 DM` beside the Ultra reference for player damage, so the user can see both values.
- Optional player damage entries now show an original Q2 DM comparison number while preserving the `Use game value` choice. In particular, `rocket_damage` is not assumed to be a universal fixed 100 because vanilla rocket damage is randomized.
- Added `WEAPON_REFERENCES.md` with the deathmatch values and citations. Bots intentionally do not receive hypothetical vanilla baselines.
- **No game cvars, saved values, or weapon balancing changed in this release**; reference labels only.
