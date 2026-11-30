# v0.5.7 — Respawn defaults and inline pellets

- Confirms and displays original Quake II weapon pickup respawn: 30 seconds. Current chosen weapon time remains unchanged (7 seconds in balanced preset).
- Adds **Use Quake II defaults** checkbox to other-item respawn. When checked, it disables its seconds field and omits the custom `item_respawn` cvar, allowing the game/mod to use its own per-item behavior. Existing saved item timer configurations are preserved on upgrade.
- Moves Shotgun **Pellets** inputs beside player and bot damage steppers, removing the second row that cluttered the roster.
- Replaces confusing **default unknown / blank** labels with an explicit **Use game value** checkbox. When checked no damage cvar is exported for that weapon; uncheck to provide custom absolute damage. Numbers are retained when toggling.
- Backward-compatible handling of existing `extra_damage_*` values. Presets reset optional custom fields to Use game value; existing custom choices remain intact otherwise.
- Keeps relative +/- damage controls for settings with verified 0.48 source references. Does not make up a baseline for older classic-only damage settings.
- Updates explanatory copy; no more claims that original weapon respawn defaults are unverified.

## Testing

51 automated tests cover version profiles, map queues, weapon loadouts, timer export, item-defaults opt-out, saved optional damage values and GUI-related config logic. A live Tk GUI smoke test verifies the item timing toggle, balanced starter preset, optional damage checkbox, and renders both tabs. This does not constitute a live-game compatibility test.
