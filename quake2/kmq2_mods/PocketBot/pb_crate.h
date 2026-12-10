/*
 * Crate deathmatch. Everyone uses the crate player model.
 * Bots camp among the boxes. They shoot from the spot when someone
 * nearby moves or shoots, and only run when that player is on top of them.
 */
#ifndef PB_CRATE_H
#define PB_CRATE_H

extern cvar_t	*pb_cratedm;
extern cvar_t	*pb_crate_min;

void		CrateDMInit (void);
qboolean	CrateDMEnabled (void);
void		CrateDMLevelStart (void);
void		CrateDMPopulate (void);
void		CrateDMApplySkin (edict_t *ent);
void		CrateDMFrame (void);
qboolean	CrateDMTargetNoticeable (edict_t *self, edict_t *targ);
qboolean	CrateDMBotPlanted (edict_t *self);

#endif
