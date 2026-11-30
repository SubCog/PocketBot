# v0.6.16 — Automatic FFA victory/loss (experimental)
- Recognizes Eraser Ultra `almost dodged ... rocket` obituary kills.
- Automatically decides a frag-limit free-for-all if a unique event-ledger leader exactly reaches the configured frag limit and the ledger is complete enough.
- Verifies no suspicious missed obituary lines and no conflicting human server snapshot.
- Timelimit games, ties, uncertain scores, and missing human identity still request manual result confirmation.
- Maintains existing auto-exit, campaign sequencing, diagnostics, and result history.
- Experimental: the console stream is not authoritative; validate against the in-game scoreboard before relying on hands-off progression.
