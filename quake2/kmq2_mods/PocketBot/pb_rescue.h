/*
 * PocketBot: misc_actor / misc_insane prisoners keep their map animations
 * until the player gets close, then convert into rescue bots.
 */
#ifndef PB_RESCUE_H
#define PB_RESCUE_H

void		PocketBotRescueInit (void);
/* False when pb_rescue is 0: map actors stay stock and nothing is injected. */
qboolean	PocketBotRescueEnabled (void);
/* True when pb_bot_rescue is on: companions / freed rescues can free captives. */
qboolean	PocketBotBotRescueEnabled (void);
/* Nearest pending captive for a liberator bot to walk toward, or NULL. */
edict_t		*PocketBotRescueTarget (edict_t *self);
/* Liberator standing on a pending captive — free them now. */
qboolean	PocketBotTryRescueTouch (edict_t *liberator, edict_t *prisoner);
void		PocketBotRescueRegister (edict_t *prisoner);
void		PocketBotRescueInjectFill (void);	/* top-up to pb_rescue_inject_min */
void		PocketBotRescueFrame (void);
qboolean	PocketBotIsCaptured (edict_t *bot);
qboolean	PocketBotIsRescue (edict_t *bot);
/* True for map captives waiting to be freed (not yet converted). */
qboolean	PocketBotIsPendingRescue (edict_t *ent);
int			PocketBotFreeSquadCount (void);
void		PocketBotInitRescue (edict_t *bot, qboolean fresh_lives);
void		PocketBotApplyRescueHealth (edict_t *bot);
void		PocketBotApplySkin (edict_t *bot, const char *skin);
void		PocketBotApplyName (edict_t *bot, const char *name);
void		PocketBotApplyIdentity (edict_t *bot, const char *name, const char *skin);
struct bot_info_s *PocketBotMakeRescueBotData (const char *name, const char *skin);
qboolean	PocketBotHandleRescueDeath (edict_t *bot);
void		PocketBotWakeCaptured (edict_t *bot, edict_t *human);
/* True while a living captive is rendered through this client skin slot. */
qboolean	PocketBotRescueDisplayBusy (int slot);
/* Put a living bot's model back on its own client slot if a corpse stole it. */
void		PocketBotPinBotModels (void);
edict_t		*PocketBotPickFreeSquadDrop (void);

/* Legacy name used by m_actor / m_insane call sites during transition. */
#define PocketBotRescueQueueActor	PocketBotRescueRegister

#endif
