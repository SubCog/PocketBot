# Eraser Ultra Launcher v0.6.1 — streamlined saving

- Removed **Save balance settings** from the Gameplay Balance footer.
- The launcher still saves all current settings when **Launch Quake II** is clicked and when the window closes normally. Removing the button does not immediately autosave each keystroke or protect against an abrupt application crash.
- No changes to map author detection: Scan Maps inspects adjacent local map readmes, explicit BSP `worldspawn` author metadata, and matching PK3 readmes. The optional **Find author online** button looks for an individual map readme on Tastyspleen; it does not bulk-query the entire map library.
- Version updated to 0.6.1. No game configuration commands were changed.
