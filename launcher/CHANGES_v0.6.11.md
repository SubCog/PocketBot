# v0.6.11 — Experimental campaign score capture

- Queries the LOCAL Quake II server using UDP `status` every ~0.75 seconds while a campaign challenge runs. The probe runs on a daemon thread, so Tk does not freeze.
- Displays the available scores in the Challenge Campaign tab. Captures the latest pre-transition scoreboard when `Fraglimit hit.` or `Timelimit hit.` is found in the working log monitor.
- If the player's identity is known and standings show a unique winner (and the frag limit was reached), automatically records Win or Loss. Otherwise prompts for manual confirmation, showing any captured scores.
- Preserves v0.6.10 game-auto-exit logic, existing JSON campaign history, and non-campaign game launches.
- **Compatibility caveat:** local/listen servers may not respond to status requests or may omit bots. Test on the actual installed Ultra version. No result is automatically awarded when the server snapshot is unavailable, stale, or ambiguous.
- For dependable identification, set **Game settings → Player name** to your Quake II player name. If blank, the launcher tries the first `connected` log entry, which may be unreliable depending on mod behavior.
- A limited obituary parser shows observed kills when no server scoreboard is available. The counts are explicitly labeled incomplete and are never used to award a win automatically. Manual confirmation remains the fallback.
