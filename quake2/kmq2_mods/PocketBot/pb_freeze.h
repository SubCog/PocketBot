/*
 * Arena freeze tag. Two teams, no respawn until a teammate thaws you.
 * A round ends when one team is entirely frozen.
 */
#ifndef PB_FREEZE_H
#define PB_FREEZE_H

extern cvar_t	*pb_freezetag;
extern cvar_t	*pb_freeze_rounds;

qboolean	FreezeTagEnabled (void);
qboolean	FreezeTagFrozen (edict_t *ent);
qboolean	FreezeTagSameTeam (edict_t *a, edict_t *b);
void		FreezeTagAssign (edict_t *ent);
void		FreezeTagNoteDeath (edict_t *ent);
void		FreezeTagHold (edict_t *ent);
void		FreezeTagApplySkin (edict_t *ent);
edict_t		*FreezeTagThawTarget (edict_t *self);
void		FreezeTagFrame (void);
void		FreezeTagScoreboardMessage (edict_t *ent, edict_t *killer);
void		PB_NoteDMEnd (const char *reason);

#endif
