# Eraser Ultra Launcher v0.6.9 — Experimental challenge auto-exit

- Adds a **Challenge Campaign** checkbox to auto-close the launched KMQuake2 window when the launcher detects a complete `Fraglimit hit.` or `Timelimit hit.` line in a newly appended `qconsole.log`.
- Waits 1.8 seconds to allow log/intermission writes, tries a Windows WM_CLOSE message for the exact game PID, and falls back to terminating that game process. Normal launcher matches are untouched.
- Win/loss is still manually confirmed; no automatic winner inference or true score reporting is claimed.
- On game builds that do not emit match-end messages to `qconsole.log`, the feature cannot trigger. The existing manual-exit workflow still works.
- Toggle stored alongside campaign data in `challenge_options.json` under the normal launcher AppData folder.
- Windows in-game test remains outstanding; back up the previous launcher release if desired.
