/*
 * PocketBot: session-only kill/rescue persistence for backtracking within a run.
 * Cleared on fresh InitGame and chapter (*) boundaries — never survives a full restart.
 */
#ifndef PB_MAPSTATE_H
#define PB_MAPSTATE_H

void	PocketBotMapStateInit (void);
void	PocketBotMapStateLoad (const char *mapname);
void	PocketBotMapStateSave (const char *mapname);
void	PocketBotMapStateClearAll (void);
void	PocketBotWipeLevelSaves (const char *mapname);
void	PocketBotMapStateRememberSpawn (edict_t *ent);
void	PocketBotMapStateRecordKill (edict_t *monster);
void	PocketBotMapStateCullKilled (void);

#endif
