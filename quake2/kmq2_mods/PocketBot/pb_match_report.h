/*
 * PocketBot → launcher match report (pb_challenge.json / pb_match_result.json).
 * See EraserUltraLauncher/docs/pb_match_report.md
 */
#ifndef PB_MATCH_REPORT_H
#define PB_MATCH_REPORT_H

struct edict_s;
typedef struct edict_s edict_t;

void	PB_MatchReport_LevelStart (void);
void	PB_MatchReport_PlayerKilled (edict_t *victim, edict_t *attacker, int mod);
void	PB_MatchReport_Damage (edict_t *targ, edict_t *attacker, int take);
/* end_reason: fraglimit|timelimit|ctf|map_clear|abort|… — open string. */
void	PB_MatchReport_Finish (const char *end_reason);

#endif
