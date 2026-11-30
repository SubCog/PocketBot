# Eraser Ultra Launcher v0.6.2

## New BOTS tab

- **New random bot:** Adds a new profile using an installed model/skin and restrained randomized numeric personality values. Opens an editor to change the name, skin, six attributes, and active/inactive state.
- **Generate for every installed skin:** Scans model assets in `baseq2` and the selected mod from loose files and `.pak`, `.pk3`, or `.pkz` archives. Creates one **inactive** bot per model/skin not already represented in the roster, without duplicating existing ones. A confirmation summarizes the number before creation.
- **Filter and bulk control:** Search by bot name or model/skin. Filter by stock model (`male`, `female`, `cyborg`), custom models, or a named model. Enable/disable all visible bots, selected bots, or the selected model families. The active/inactive pool is represented by active records versus `#`-prefixed disabled records in `bots.cfg`.
- **Import current bots.cfg:** Imports recognized six-integer `[bots]` entries from the selected mod; initial scan imports it only if the launcher has never saved a bot roster. Manual re-import asks before replacing the launcher's saved collection.
- **Preservation and backups:** New bots and selection changes only update the launcher's AppData library until **Apply selected bot pool on launch** is enabled. When applying, the launcher backs up the original `bots.cfg` and preserves unrelated sections (such as `[teams]` and `[view weapons]`). It requires at least one active bot and refuses to apply a saved pool to an unrelated mod directory.

### Important compatibility limits

The six original numerical fields are presented as attributes 1–6 until their precise meanings in the selected Eraser Ultra version are verified. The launcher does **not** claim to configure walking-only, weapon-specific restrictions, or other DLL-dependent behavior. It does not patch a DLL. Player skin references must already be available in the game installation. The new UI has been smoke-tested with synthetic skins and bots, **not** with your installed Eraser Ultra binary.

## Random opening map fix

When **Random order** is selected, the launcher now randomly chooses its **initial** map as well. Eraser Ultra continues to choose subsequent random maps from the same saved queue. The visible queue and its saved order remain unchanged. When random mode is off, the opening map is always queue item one.

## Testing

77 automated tests passed; the Bot Roster GUI passed an Xvfb smoke test. Tests cover bot parsing, generation, uniqueness, stock/custom skin discovery from loose folders, PAK and PK3 files, backup/preservation, opening-map randomization, and more. Real gameplay has not been tested.
