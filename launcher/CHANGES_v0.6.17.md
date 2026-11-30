# v0.6.17 — Complete known Quake II obituary patterns

- Expands the live frag ledger to recognize the original Quake II weapon-obituary phrases: blaster, shotgun, super shotgun, machinegun, chaingun, grenade direct and splash, rocket direct and splash, HyperBlaster, railgun, three BFG variants, hand grenade direct and splash, held grenade and telefrag.
- Adds explicit environmental deaths, self-inflicted explosives, grenade accidents and the generic "died." fallback, counting the usual -1 frag penalty rather than a kill.
- Preserves live bot/human scores, log diagnostics, session freeze, the existing automatic-win safeguards, and manual confirmation when unknown obituary-like text occurs.
- Avoids treating Winsock console diagnostics as player names.
- Includes 4 new parser/replay regression tests (125 test cases total, all passing). Three real saved match diagnostics replay with the expected event-derived scores.

Source reference: id Software's original Quake II `game/p_client.c`, `ClientObituary()` (original game behavior). Mod-specific unverified messages remain deliberately outside the parser. Console events are not authoritative and friendly-fire penalties/custom modes may require a DLL-level scoring feed in a later update.
