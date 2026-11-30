# v0.6.13 — Diagnostic real-time scoreboard

Adds a live per-participant scoring ledger to the Challenge Campaign tab, updated as new obituary lines are appended to the already-verified YamagiQ2 Ultra console log. Shows **estimated** net frags, kills and deaths for human and bot names. Freezes at `Fraglimit hit.` or `Timelimit hit.` and saves diagnostic data to campaign results history.

**Caution:** only unambiguous, tested obituary formats are currently parsed; unfamiliar possible obituary messages are counted and stored for review. Server polling remains unchanged and official scores remain primary. The ledger does **not** award automatic campaign victories, because scoring messages can be incomplete, delayed, or mod-specific and may omit penalties. Manual confirmation remains available.

No game DLL modifications. Ordinary match launching unchanged.
