# v0.6.12 — Campaign score reconciliation (experimental)

- Retains the verified log-based auto-exit and sequential challenge progression from 0.6.10/0.6.11.
- Records supported Eraser Ultra obituary events occurring after the most recent *accepted* live status snapshot. When the match ends, shows both the raw snapshot and a **log-adjusted ESTIMATE**, not an asserted final scoreboard. This may explain the observed 2-versus-3 final-frag mismatch.
- The match-results prompt includes partial observed log kills even when a status reply exists.
- Prevents automatic win/loss when the server reports fewer names than the configured bot count plus the player. In particular a human-only status result is not treated as a full scoreboard.
- Leaves result confirmation manual for estimated or incomplete results. Full-roster, unadjusted snapshots may still be used for automatic results, subject to usual engine timings.
- Saves raw status scores, estimated scores, and observed event counts separately in campaign history.
- No engine or game DLL changes. Regular non-campaign launches are unchanged.

## Important limitation

Status packets and console output are asynchronous. A kill printed after the last accepted status snapshot may already have been incorporated into that snapshot, or log lines may be delayed. Other obituary formats and score penalties are not exhaustively tracked. **Log-adjusted results are estimates, not authoritative statistics and never grant an automatic victory.** The actual game scoreboard is needed for reliable results.

## Test

Create a challenge with a three-frag limit. After auto-exit, compare `Last server snapshot`, `Log-adjusted ESTIMATE`, and `Observed log kills` with the in-game scoreboard. If the live status lists only the human, the app should explicitly flag an incomplete roster and ask for manual confirmation.
