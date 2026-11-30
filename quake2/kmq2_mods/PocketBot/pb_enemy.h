/*
 * PocketBot hostile Eraser bots (campaign enemies).
 * Spawn near map exits; tether to spawn anchor; never follow / pokeball.
 */
#ifndef PB_ENEMY_H
#define PB_ENEMY_H

void		PocketBotEnemyInit (void);
void		PocketBotEnemyLevelStart (void);
void		PocketBotEnemyThink (void);
qboolean	PocketBotHandleEnemyDeath (edict_t *bot);
/* True while still dormant (caller should skip combat AI). */
qboolean	PocketBotEnemySleepThink (edict_t *bot);
void		PocketBotEnemyWake (edict_t *bot);
/* False when pb_enemy_pickup is 0, or this map's loadout sets enemy_pickup 0. */
qboolean	PocketBotEnemyPickupsAllowed (void);
int			PocketBotCountAwakeEnemies (void);

/* True while spawn_bot_with_botdata is creating a hostile bot. */
qboolean	PocketBotEnemySpawning (void);

/* Soft-cap enemy muzzle flashes when the pack is large (datagram safety). */
qboolean	PocketBotAllowEnemyMuzzleFlash (edict_t *ent);

/* Corpse keeps a player skin after the client slot is wiped or reused. */
void		PocketBotNoteCorpse (edict_t *body, edict_t *ent);
void		PocketBotMigrateCorpsesOffSlot (int slot);
void		PocketBotRefreshCorpseSkin (int slot);
qboolean	PocketBotCorpseUsesClientSlot (int slot);

#endif
