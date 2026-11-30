/*
 * PocketBot companion tether + pokeball stow/deploy.
 * Follow uses Eraser target_ent; leash level is PocketBot-tunable.
 */
#ifndef PB_TETHER_H
#define PB_TETHER_H

void		PocketBotTetherInit (void);
edict_t		*PocketBotHuman (void);
qboolean	PocketBotBotIsOut (edict_t *bot);
/* Per-bot: if bot->pb_tether_radius > 0 use it; else global human leash.
   Pass NULL for the F7/F8 ring / UI (always global). */
float		PocketBotTetherRadius (edict_t *bot);
int			PocketBotTetherLevel (void);
/* Same math as squad tether: level (1–10) × pb_leash_step (default 200). */
float		PocketBotRadiusForLevel (int level);
void		PocketBotAssertFollow (edict_t *bot);
void		PocketBotOnBotSpawned (edict_t *bot);
void		PocketBotForceStow (edict_t *bot);
void		PocketBotForceDeploy (edict_t *bot);
/* Soft deploy caps (pb_max_deployed_*); stows extras into the pocket. */
void		PocketBotEnforceDeployCaps (void);
void		PocketBotRefreshBallEmpty (void);
void		PocketBotTetherUpdate (edict_t *bot);
qboolean	PocketBotTetherAllowsGoal (edict_t *bot, edict_t *goal);
/* Weapon/ammo comfort: bots yield pickups when a living human is nearby. */
qboolean	PocketBotBotYieldsItem (edict_t *bot, edict_t *item);
void		PocketBotCountPocketed (int *companions, int *rescues);
void		PocketBotUpdateHud (edict_t *ent);
void		PocketBotAnnouncePocket (edict_t *ent, const char *action);

/* Spawn spread helpers: never leave a companion stacked on the human / squad. */
qboolean	PocketBotFindClearSpotNearHuman (edict_t *bot, vec3_t out);
/* Clear-spot ring centered on an origin (enemy exit spawn / tether recall). */
qboolean	PocketBotFindClearSpotNearOrigin (edict_t *bot, vec3_t center, int slot, vec3_t out);
/* True when the waist or head is in water, slime, or lava. */
qboolean	PocketBotOriginSubmerged (vec3_t origin);
qboolean	PocketBotSpawnClearOfPlayers (edict_t *bot);

void		Cmd_PocketBot_Pokeball_f (edict_t *ent);
void		Cmd_PocketBot_DeployOne_f (edict_t *ent);
void		Cmd_PocketBot_Rescues_f (edict_t *ent);
void		Cmd_PocketBot_DeployRescue_f (edict_t *ent);
void		Cmd_PocketBot_Companions_f (edict_t *ent);
void		Cmd_PocketBot_DeployCompanion_f (edict_t *ent);
void		Cmd_PocketBot_LeashUp_f (edict_t *ent);
void		Cmd_PocketBot_LeashDown_f (edict_t *ent);

/* Future breach policies (stubs). */
void		PocketBotBreachTeleport (edict_t *bot);
void		PocketBotBreachRecall (edict_t *bot);

#endif
