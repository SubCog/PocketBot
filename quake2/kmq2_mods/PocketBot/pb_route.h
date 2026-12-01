/*
 * Route coverage and deathmatch route-building.
 *
 * Coverage is the share of real pickups a node can see: weapons, ammo,
 * armor, powerups, and large health. Shards, small health, and pickups
 * in lava or slime are not counted. The denominator is the spawn list,
 * so picking an item up does not raise the percentage.
 *
 * Deathmatch below the start line holds the bots and prompts the player
 * to walk the map. FIRE starts the match once 60% of items are linked
 * and every deathmatch spawn shares that route web. The 1 key hops
 * between spawn pads while mapping and restarts the auto-hop countdown.
 * The 2 key pauses that countdown. The 3 key shows the node network.
 * The 0 key saves the route and starts early, before either
 * requirement. A file that already loads at 60% or more skips the walk.
 * The center print counts 30 seconds down to the next unconnected pad.
 * Connecting a pad that was off the web restarts that count. Walking a
 * pad already on the web does not. Once every pad is on the web the
 * count goes away.
 * FIRE or 0 both bring the roster in. The bots run and fight
 * while they spawn, and frags
 * are not counted. When every bot is in, a 3 second countdown plays.
 * At zero, picked-up items come back, everyone is returned to a spawn
 * with a fresh loadout, and the match starts keeping score. Fraglimit
 * and timelimit start then. Recording continues until 100%. At 100%,
 * or when the node table is full, recording stops.
 *
 * Each save stores a player-count estimate in the route header. The ruler
 * is Base64: a 12.5 second average trip is 32 players. Openness is how
 * many nodes a typical node can see. Past Base64's viewshed the travel
 * score fades to 30% across the next 0.55 visible nodes. Amtal sits in
 * that band and lands at 6 players. A fully open room such as 4u2map10a
 * is on the floor and lands at 3.
 * A tighter graph keeps the travel score. Item count and spawn pads can
 * only pull the number down. pb_map_bots 1 applies it to bot_num,
 * multiplied by pb_bot_density, when
 * the match is allowed to start. A file whose stored score is off is
 * rewritten on load.
 *
 * Single-player and coop do not hold bots and do not stop at 100% items.
 * Recording stays on until the table is full.
 */
#ifndef PB_ROUTE_H
#define PB_ROUTE_H

/* True for the interstitial files between units: .cin .roq .pcx .dm2. */
qboolean	RouteMapIsCutscene (const char *mapname);
void		RouteMapping_LevelStart (void);
void		RouteMapping_Frame (void);
void		RouteApplyLearning (void);
qboolean	RouteMappingHoldBots (void);
/* Mapping only. 1 hops pads, 2 pauses auto-hop, 3 shows nodes, 0 starts.
   None selects a weapon. */
qboolean	RouteMapping_UseCommand (edict_t *ent, char *item);
/* The human's first spawn this level. The starting pad is part of the walk. */
void		RouteMapping_NoteSpawn (edict_t *ent);
/* False while a deathmatch is still spawning bots or counting down. */
qboolean	RouteFragsCount (void);
/* Seconds since the match reset. 0 until that reset. */
float		RouteMatchElapsed (void);
/* USE starts the match. That same held key must not fire the red grapple. */
qboolean	RouteHookBlocked (edict_t *ent);
/* An item just gained a route node. Safe before the snapshot exists. */
void		RouteCoverage_Note (edict_t *item);

/* Fixed 36-byte block written immediately after TRAIL_VERSION (>= 14).
   Little-endian ints and floats, in this order. ideal 0 means "no score". */
typedef struct route_pop_s {
	int		ideal;
	int		low;
	int		high;
	int		bots;
	float	avg_trip;
	float	mean_degree;
	int		items;
	int		spawns;
	int		coverage;
} route_pop_t;

typedef char route_pop_size_check[(sizeof(route_pop_t) == 36) ? 1 : -1];

void		RouteIdeal_Reset (void);
qboolean	RouteIdeal_Fill (route_pop_t *out);
void		RouteIdeal_Load (const route_pop_t *in);
qboolean	RouteIdeal_FromFile (void);
void		RouteIdeal_Apply (void);

#endif
