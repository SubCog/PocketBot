# v0.6.15 — scoring parser fixes from real diagnostics

- Recognize Eraser Ultra `was gunned down by` and `was blown away by` as kills, including possessive weapon descriptions.
- Handle the observed Yamagi `NET_GetPacket: WSAECONNRESET ...` prefix being concatenated immediately before an obituary. Avoid treating the diagnostic as a participant.
- Use the same parser for live obituary ledger and the ancillary observed-kills counter.
- Added a regression test based on the seven actual scoring obituaries from the supplied v0.6.14 diagnostic. Expected score estimates: Recruit-436 3, Player 2, Recruit-2719 2, Recruit-2115 0.
- Results remain **estimates**, with manual victory confirmation; no DLL changes.
