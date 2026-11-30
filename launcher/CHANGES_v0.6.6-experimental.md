# Eraser Ultra Launcher v0.6.6 experimental — Challenge Campaign

Built directly on the supplied v0.6.5 Python launcher.

- Adds **CHALLENGE CAMPAIGN** tab.
- Create, edit, delete, and reorder an arbitrary sequence of challenges.
- Per challenge: title, installed map name, number of bots (0–32), skill (0–3), and either frag limit or time limit.
- Saves challenges to `%APPDATA%\EraserUltraLauncher\challenge_campaign.json` on Windows.
- **Launch selected challenge** uses the existing selected engine and mod folder, creates a standalone `eu_challenge.cfg` in the mod folder, and launches the selected map. Regular launcher queue and saved match preferences remain unchanged.
- Disables automatic map queue for challenge launches; sets FFA, bot count, skill, and frag/time limits for that launch.
- Does not yet detect victory/defeat, automatically close the game, or move to the next tile. Match-end reporting is an unverified integration point; this is an honest first-stage UI and launch prototype.

## Testing

- Existing 92 tests pass.
- Python source compiles.
- Tkinter GUI instantiated and challenge creation/delete exercised in a virtual display.
- Actual KMQuake2 / Eraser Ultra gameplay not tested.

Install by extracting to a **new** folder and running `Start Launcher.bat`. Existing AppData launcher preferences are retained.
