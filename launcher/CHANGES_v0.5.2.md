# Eraser Ultra Launcher v0.5.2 — starting gun radio + One-Gun Mode

## Design

**Weapon Roster** now has three controls per weapon:

- **Available as pickup** (checkbox): mapped to inverse `no_<weapon>` cvar.
- **Start with** (checkbox): mapped to `start_<weapon>`.
- **Held at spawn** (radio): one starting weapon is equipped. In the classic profile, `start_weapon <id>` selects it.

Selecting a radio automatically checks that gun under **Start with**, preventing the mismatch that previously caused defenseless spawns. If the held gun is removed from the starting kit, the launcher selects another granted weapon. For the 0.48 adaptation, the held-weapon radio is disabled because we have not verified the corresponding cvar.

**Match & Server Options → Game rules** now has **Weapon rules**:

- Normal arsenal (default): the Weapon Roster works exactly as before.
- One-gun challenge (experimental): choose a single gun from an adjacent dropdown. The launcher saves all your normal roster selections but **temporarily disables the weapon-roster controls** and shows a prominent banner at the top of that section. Returning to Normal arsenal immediately restores your existing choices.

To isolate this mode from custom weapon availability, the classic-profile config sets `use_onegun 1`, `start_weapon` to the chosen gun's known numeric ID, the selected `start_<weapon>` to 1 and all other starting guns to 0. It sets other `no_<weapon>` pickup flags to 1 and the selected pickup (if supported) to 0. It also adds some initial ammo so the selected gun is usable, even if normal balance overrides are disabled. Existing `replace.lst` settings are preserved but not exported while in the one-gun mode.

The ordinary kit, pickup, and ammo settings remain stored, and normal gameplay returns to them after switching back. Other non-weapon balance overrides (e.g., spawn HP and damage) still apply when enabled.

The **Match & Server Options tab is now vertically scrollable** so frag limits and later controls do not disappear below the window at smaller resolutions.

## Compatibility warning

`use_onegun` is present in the original `Paul.cfg` as an off switch, and `start_weapon`/`start_*`/`no_*` are grounded in that configuration. However, **the exact game-DLL behavior of `use_onegun 1` has not been verified**. The new single-gun mode is **experimental** and only emits for the classic 0.47b / Error Ultra profile. The launcher will prevent one-gun launches under the 0.48 adaptation rather than pretending the feature is supported there. This release does not modify any game binary.

## Suggested test

1. Set game version **0.47b**; choose **Normal arsenal**. In Weapon Roster, start with Shotgun and Machinegun; click Machinegun's **Held at spawn** radio. Verify those lines in **Preview generated config**.
2. Under Match & Server Options, switch **Weapon rules** to **One-gun challenge**, choose **Shotgun**. Return to Weapon Roster: its checkboxes and radios should be disabled but preserve their checked states.
3. **Preview generated config**: check for `use_onegun 1`, `start_weapon 2`, `start_shotgun 1`, `start_machinegun 0`, `no_machinegun 1`, and `start_shells 30`. Start a match and verify actual game behavior.
4. Switch back to **Normal arsenal** and preview again: `use_onegun 0` and your original shotgun + machinegun starting loadout should return.

Tests: 30 automated tests passed, including one-gun code generation, preserved settings, invalid gun handling, and v0.48 guard. GUI smoke-tested in a virtual display with mode switching, disabled controls, warning banner, and the starting-gun radio button. **Actual in-game one-gun behavior remains untested.**
