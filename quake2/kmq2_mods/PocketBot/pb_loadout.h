/*
 * PocketBot per-map spawn loadouts (loadouts.cfg).
 * Also carries `carry N` — max bots that may enter this map from the previous one.
 */
#ifndef PB_LOADOUT_H
#define PB_LOADOUT_H

void	PocketBotLoadoutInit (void);

/* pb_no_handgrenade: block the hand throw. Launcher ammo is left alone. */
int		PocketBotHandGrenadesBlocked (void);
void	PocketBotStripLooseGrenades (gclient_t *client);
void	PocketBotLoadoutReload (void);
void	PocketBotApplyLoadout (gclient_t *client);
int		PocketBotLoadoutCarryLimit (const char *mapname);
void	PocketBotNormalizeMapName (const char *in, char *out, size_t outSize);

/* Full kit carry across maps; loadouts only on fresh start / death. */
void	PocketBotMarkInventoryCarry (qboolean carry);
qboolean	PocketBotShouldKeepInventory (edict_t *ent);

/* Loadout ammo count 0 (and dmflags infinite ammo): keep that ammo topped up. */
void	PocketBotRefreshInfiniteAmmo (edict_t *ent);

/* Map enemy scenario. -1 means "not set in loadouts.cfg" (use the cvar). */
int		PocketBotLoadoutMapEnemyCount (void);
int		PocketBotLoadoutMapEnemyLeash (void);
int		PocketBotLoadoutMapEnemyLives (void);
int		PocketBotLoadoutMapEnemyHealth (void);
int		PocketBotLoadoutMapEnemyPickup (void);

/* Map enemy_* kit, else the [enemy] section, else leave the spawn weapon. */
void	PocketBotApplyEnemyLoadout (edict_t *ent);

#endif
