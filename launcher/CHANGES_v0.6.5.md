# Eraser Ultra Launcher v0.6.5

- Bot Roster now displays named, left-aligned columns for firing accuracy, aggressiveness, combat skill, favorite weapon numeric ID, Quad Freak, Camper, and cosmetic ping.
- Bot editor has validated 1–5 ratings, weapon ID selection, two behavior checkboxes, and cosmetic ping.
- Supports historical `bots.cfg` records with **six** or **seven** numeric fields. The optional seventh field is displayed ping, documented as cosmetic; examples include values above the stated 400 range.
- Old six-field records remain six-field records until explicitly edited; imports and exports preserve non-bot sections and take backups when writing.
- Exact names for all ten numeric favorite-weapon IDs require source verification, so the UI distinguishes confirmed labels from unknown values.
- Retains v0.6.4 experimental co-op diagnostic screen, left-aligned table headers and isolated launch configurations. No game DLL modifications.
- 92 Python tests passing; Tkinter GUI and editor startup checked. Not tested inside Quake II.
