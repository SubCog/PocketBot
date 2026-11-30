# Quake II original deathmatch damage reference

The `Q2 DM` labels in the Weapon Roster are taken from the original id Software multiplayer weapon code. The 0.48 source baselines remain the stepper's primary buff/nerf reference. **These are two different things.** A number from original Quake II cannot safely stand in for a mod's default, and does not by itself prove a particular Eraser Ultra version uses it.

| Weapon | Original Quake II deathmatch | Notes |
|---|---|---|
| Blaster | 15 | 10 in original single-player |
| Shotgun | 4 damage × 12 pellets = 48 max | Damage controls are per pellet |
| Super Shotgun | 6 × 20 pellets = 120 max | The mod's pellet count may be customized |
| Machinegun | 8 per bullet |  |
| Chaingun | 6 per bullet | 8 in original single-player |
| Grenade Launcher | 120 | Grenades have separate radius/spread rules |
| Rocket Launcher | 100–119 direct; 120 splash damage parameter | Original source picks a random base 100 + 0..19; do not treat 100 as a universal fixed value |
| HyperBlaster | 15 per bolt | 20 in original single-player |
| Railgun | 100 | 150 in original single-player |
| BFG | 200 base parameter | Multi-stage effect; not total effective damage |

Sources:
- https://github.com/id-Software/Quake-2/blob/master/game/p_weapon.c
- https://github.com/id-Software/Quake-2/blob/master/game/g_local.h
- https://quake.fandom.com/wiki/Weapons_(Q2) (single-player values, **not** deathmatch)
- http://www.quake2.com/q2wfaq/faq_weapontables.html (historical FAQ; unavailable during verification)

The launcher does not alter stored balance values or weapon cvars in this update. Q2 DM reference text is educational only. Eraser Ultra bot damage must come from Eraser Ultra-specific code, not from these vanilla player defaults.
