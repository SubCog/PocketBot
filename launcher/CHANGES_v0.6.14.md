# v0.6.14 — scoring diagnostics

- Captures all newly appended console lines during a challenge in arrival order, with elapsed time and source log path, up to 12,000 lines (truncation indicated). Does not replay historical log content.
- Records status-query score changes with current ledger scores and differences. These snapshots can help isolate missing/late kill messages.
- Marks parsed obituary events and retains all other console lines; suspicious unparsed death-like lines are indexed in the JSON export.
- Saves `challenge_diagnostic_<timestamp>.json` next to `challenge_campaign.json` in the launcher's AppData directory at result confirmation, and references it in `challenge_results.json`.
- Retains manual win/loss confirmation; does not treat estimates as official results.
- Does not modify game DLL or engine. No real-game verification yet.
