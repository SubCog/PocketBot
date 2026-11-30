# Eraser Ultra Launcher v0.6.10 — Campaign log-location fix

- Fixes challenge auto-exit monitoring for Yamagi Quake II, whose active console log may be at `Documents\YamagiQ2\ultra\qconsole.log` (or the corresponding selected mod folder), not next to the executable.
- Searches portable and Yamagi user-Documents locations, including common OneDrive Documents locations.
- Shows log monitor status in the Challenge Campaign tab, including the actual path observed and match-end signal detection.
- Preserves automatic shutdown after `Fraglimit hit.` / `Timelimit hit.` and manual winner confirmation. Regular matches are unchanged.
- Does not implement match score extraction. Actual Windows game testing is still required.
