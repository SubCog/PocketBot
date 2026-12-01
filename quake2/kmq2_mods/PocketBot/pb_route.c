#include "g_local.h"
#include "p_trail.h"
#include "g_items.h"
#include "pb_route.h"
#include "pb_rescue.h"

void	respawn_bot (edict_t *self);
void	ResetDeathmatchSpawnCycle (void);

void	FindVisibleItemsFromNode (edict_t *node);
void	RemoveDroppedItem (edict_t *ent);
void	DoRespawn (edict_t *ent);
void	respawn (edict_t *self);

#define ROUTE_ITEM_MAX		512
/* Enough linked pickups to play. A loaded route at or above this skips the
   walk. Recording keeps going until every counted item is linked. */
#define ROUTE_PLAY_PERCENT	60
/* Idle time before a still-unconnected pad pulls the mapper there.
   Connecting a new pad restarts it. The 2 key freezes it. */
#define ROUTE_HOP_WAIT		30.0f

static edict_t	*route_items[ROUTE_ITEM_MAX];
static qboolean	route_linked[ROUTE_ITEM_MAX];
static int		route_item_count;
static qboolean	route_ready;
static qboolean	route_scanned;
static qboolean	route_mapping;
static qboolean	route_saved_lower;
static qboolean	route_saved_upper;
static int		route_attack_was_down;
static int		route_shown_pct;
static int		route_shown_mode;
static int		route_shown_secs;
static float	route_next_print;
static float	route_countdown_end;
static qboolean	route_incoming;
static int		route_incoming_have;
static float	route_incoming_progress;
static float	route_match_began;
static int		route_use_was_down;
static int		route_use_ready;
static int		route_hook_latched;
static int		route_spawn_linked;
static int		route_spawn_total;
static int		route_spawn_nodes;
static float	route_spawn_next;
static int		route_spawn_node[64];
static int		route_spawn_group[64];
static qboolean	route_spawn_in_main[64];
static edict_t	*route_spawn_spot[64];
static edict_t	*route_hop_ent;
static edict_t	*route_skip_ent;
static int		route_hop_index;
static int		route_hop_auto;
static float	route_hop_until;
static float	route_hop_ready;
static float	route_progress_time;
static qboolean	route_hop_paused;
static float	route_hop_frozen;
static int		route_shown_pause;
static qboolean	route_pad_on[64];
static qboolean	route_pads_known;
static int		route_fire_announced;
static int		route_shown_spawns;
/* The deathmatch pad the mapper spawned on, and the trail index where
   the first hop happened. Nodes before that hop are the walk off the
   starting pad. */
static qboolean	route_home_known;
static int		route_home_pad;
static int		route_home_limit;
static vec3_t	route_home_origin;
/* Trail index of each hop. The walk on either side stays one network.
   The hop itself does not join them. */
static int		route_break_node[64];
static int		route_break_count;
static qboolean	route_pad_stood[64];
static int		route_auto_cursor;
static qboolean	route_show_net;
static float	route_vis_next;
static route_pop_t	route_pop;
static qboolean	route_pop_valid;
static qboolean	route_pop_from_file;
static qboolean	route_pop_resaved;

static void RouteNetClear (void);
static void RouteNetUpdate (void);

static int RouteListId (edict_t *head)
{
	if (head == health_head)
		return 1;
	if (head == bonus_head)
		return 2;
	return 0;
}

static qboolean RouteCountItem (edict_t *ent, int list)
{
	vec3_t	org;

	if (!ent || !ent->inuse || !ent->item)
		return false;
	if (ent->think == RemoveDroppedItem)
		return false;
	if ((ent->spawnflags & ITEM_TRIGGER_SPAWN) && (ent->svflags & SVF_NOCLIENT))
		return false;

	VectorCopy (ent->s.origin, org);
	org[2] -= 8;
	if (gi.pointcontents (org) & (CONTENTS_LAVA | CONTENTS_SLIME))
		return false;

	/* Small health (stimpaks) and armor shards are not worth a route. */
	if (list == 1 && ent->count < 10)
		return false;
	if (list == 2 && ent->item->pickup == Pickup_Armor && ent->item->tag == ARMOR_SHARD)
		return false;
	return true;
}

static void RouteClearItemNode (edict_t *ent)
{
	/* Spawn linked these before ReadTrail, so the old node pointer is stale. */
	memset (ent->paths, -1, sizeof(ent->paths));
	ent->movetarget = NULL;
}

static void RouteSnapshotList (edict_t *head)
{
	edict_t	*trav;
	int		list;

	list = RouteListId (head);
	for (trav = head; trav; trav = trav->node_target)
	{
		RouteClearItemNode (trav);
		if (!RouteCountItem (trav, list))
			continue;
		if (route_item_count >= ROUTE_ITEM_MAX)
			break;
		route_items[route_item_count] = trav;
		route_linked[route_item_count] = false;
		route_item_count++;
	}
}

void RouteCoverage_Note (edict_t *item)
{
	int		i;

	if (!item)
		return;
	for (i = 0; i < route_item_count; i++)
	{
		if (route_items[i] == item)
		{
			route_linked[i] = true;
			return;
		}
	}
}

static void RouteRefreshLinked (void)
{
	int		i;
	edict_t	*item;

	for (i = 0; i < route_item_count; i++)
	{
		if (route_linked[i])
			continue;
		item = route_items[i];
		if (!item || !item->inuse || !item->movetarget || !item->movetarget->inuse)
			continue;
		if (!item->movetarget->classname)
			continue;
		if (!Q_stricmp (item->movetarget->classname, "player_trail"))
			route_linked[i] = true;
	}
}

/* 0..100. An empty spawn list is complete, so a map with no pickups
   does not sit in route-building forever. */
static int RoutePercent (int *linked_out, int *total_out)
{
	int		i, linked;

	RouteRefreshLinked ();
	linked = 0;
	for (i = 0; i < route_item_count; i++)
	{
		if (route_linked[i])
			linked++;
	}
	if (linked_out)
		*linked_out = linked;
	if (total_out)
		*total_out = route_item_count;
	if (route_item_count <= 0)
		return 0;
	return (linked * 100) / route_item_count;
}

static qboolean RouteLowerMet (void)
{
	int		linked, total;

	RoutePercent (&linked, &total);
	/* No pickups yet is not a finished route. An empty score must not
	   release the match or turn learning off. */
	if (total <= 0)
		return false;
	return (linked * 100) >= (total * ROUTE_PLAY_PERCENT);
}

static qboolean RouteUpperMet (void)
{
	int		linked, total;

	RoutePercent (&linked, &total);
	if (total <= 0)
		return false;
	return linked >= total;
}

void RouteApplyLearning (void)
{
	int		want;
	char	*cur;

	if (trail_head >= TRAIL_LENGTH - 1)
		want = 0;
	else if (deathmatch->value && RouteUpperMet ())
		want = 0;
	else
		want = 1;

	cur = bot_calc_nodes && bot_calc_nodes->string ? bot_calc_nodes->string : "0";
	if ((want && cur[0] == '0') || (!want && cur[0] != '0'))
		gi.cvar_set ("bot_calc_nodes", want ? "1" : "0");
}

static short	route_adj[TRAIL_LENGTH][MAX_PATHS];
static unsigned char	route_adj_n[TRAIL_LENGTH];

static void RouteAdjAdd (int from, int to)
{
	int		i;

	if (from < 0 || to < 0 || from >= trail_head || to >= trail_head || from == to)
		return;
	if (route_adj_n[from] >= MAX_PATHS)
		return;
	for (i = 0; i < route_adj_n[from]; i++)
	{
		if (route_adj[from][i] == to)
			return;
	}
	route_adj[from][route_adj_n[from]++] = (short)to;
}

static void RouteBuildAdj (void)
{
	int		i, p, v;

	memset (route_adj_n, 0, sizeof(route_adj_n));
	for (i = 0; i < trail_head; i++)
	{
		if (!trail[i])
			continue;
		for (p = 0; p < MAX_PATHS && trail[i]->paths[p] >= 0; p++)
		{
			v = trail[i]->paths[p];
			if (v < 0 || v >= trail_head || !trail[v])
				continue;
			RouteAdjAdd (i, v);
			RouteAdjAdd (v, i);
		}
	}
}

static float RouteAverageTrip (void)
{
	static float	dist[TRAIL_LENGTH];
	static unsigned char	seen[TRAIL_LENGTH];
	int		src, step, i, u, p, v, pairs;
	float	best, weight, sum;

	RouteBuildAdj ();
	step = 1;
	if (trail_head > 60)
		step = trail_head / 40;
	if (step < 1)
		step = 1;

	sum = 0;
	pairs = 0;
	for (src = 0; src < trail_head; src += step)
	{
		for (i = 0; i < trail_head; i++)
		{
			dist[i] = 1e30f;
			seen[i] = 0;
		}
		dist[src] = 0;

		for (;;)
		{
			best = 1e30f;
			u = -1;
			for (i = 0; i < trail_head; i++)
			{
				if (!seen[i] && dist[i] < best)
				{
					best = dist[i];
					u = i;
				}
			}
			if (u < 0 || best >= 1e20f)
				break;
			seen[u] = 1;
			if (!trail[u])
				continue;
			for (p = 0; p < route_adj_n[u]; p++)
			{
				vec3_t	delta;

				v = route_adj[u][p];
				if (v < 0 || v >= trail_head || !trail[v])
					continue;
				if (trail[u]->node_type == NODE_TELEPORT)
					weight = 1;
				else
				{
					VectorSubtract (trail[v]->s.origin, trail[u]->s.origin, delta);
					weight = VectorLength (delta);
					if (weight < 1)
						weight = 1;
				}
				if (dist[u] + weight < dist[v])
					dist[v] = dist[u] + weight;
			}
		}

		for (i = 0; i < trail_head; i++)
		{
			if (i != src && dist[i] < 1e20f)
			{
				sum += dist[i];
				pairs++;
			}
		}
	}

	if (pairs <= 0)
		return 0;
	return sum / (float)pairs;
}

static int RouteSpawnCount (void)
{
	edict_t	*spot;
	int		count;

	count = 0;
	spot = NULL;
	while ((spot = G_Find (spot, FOFS(classname), "info_player_deathmatch")) != NULL)
		count++;
	return count;
}

void RouteIdeal_Reset (void)
{
	memset (&route_pop, 0, sizeof(route_pop));
	route_pop_valid = false;
	route_pop_from_file = false;
	route_pop_resaved = false;
}

qboolean RouteIdeal_FromFile (void)
{
	return route_pop_from_file;
}

void RouteIdeal_Load (const route_pop_t *in)
{
	if (!in || in->ideal < 2 || in->bots < 0 || in->bots > 63)
	{
		route_pop_from_file = false;
		return;
	}
	route_pop = *in;
	route_pop_valid = true;
	route_pop_from_file = true;
}

qboolean RouteIdeal_Fill (route_pop_t *out)
{
	route_pop_t	pop;
	float		trip, seconds, fit, degree;
	int		i, p, links, ideal, cap, spawns, linked, total;

	if (trail_head < 8)
	{
		if (route_pop_valid && out)
			*out = route_pop;
		return route_pop_valid;
	}

	trip = RouteAverageTrip ();
	if (trip <= 1)
	{
		if (route_pop_valid && out)
			*out = route_pop;
		return route_pop_valid;
	}

	links = 0;
	for (i = 0; i < trail_head; i++)
	{
		if (!trail[i])
			continue;
		for (p = 0; p < MAX_PATHS && trail[i]->paths[p] >= 0; p++)
			links++;
	}
	degree = (float)links / (float)trail_head;
	seconds = trip / 300.0f;
	/* Base64's average trip is 12.5 seconds, and that map plays 32.
	   Its viewshed is 6.61 nodes. Across the next 0.55 visible nodes the
	   travel score fades to 30%. Amtal is just open of that and plays 6.
	   A fully open room, 4u2map10a, is on the floor and plays 3. Tighter
	   than Base64 keeps the travel score. */
	fit = seconds / (12.5f / 32.0f);
	if (degree > 6.61f)
	{
		float fade = (degree - 6.61f) / 0.55f;
		if (fade > 1.0f)
			fade = 1.0f;
		fit *= 1.0f - fade * (1.0f - 0.30f);
	}

	ideal = (int)(fit + 0.5f);
	if (ideal < 2)
		ideal = 2;
	if (ideal > 64)
		ideal = 64;

	if (route_item_count > 0)
	{
		cap = route_item_count / 3;
		if (cap < 2)
			cap = 2;
		if (ideal > cap)
			ideal = cap;
	}

	spawns = RouteSpawnCount ();
	if (spawns > 0 && ideal > spawns)
		ideal = spawns;
	if (ideal < 1)
		ideal = 1;

	memset (&pop, 0, sizeof(pop));
	pop.ideal = ideal;
	pop.bots = ideal - 1;
	if (pop.bots < 0)
		pop.bots = 0;
	pop.low = ideal - 2;
	if (pop.low < 1)
		pop.low = 1;
	pop.high = ideal + 2;
	if (pop.high > 64)
		pop.high = 64;
	if (spawns > 0 && pop.high > spawns)
		pop.high = spawns;
	if (pop.low > ideal)
		pop.low = ideal;
	if (pop.high < ideal)
		pop.high = ideal;
	pop.avg_trip = seconds;
	pop.mean_degree = degree;
	pop.items = route_item_count;
	pop.spawns = spawns;
	pop.coverage = RoutePercent (&linked, &total);

	route_pop = pop;
	route_pop_valid = true;
	if (out)
		*out = pop;
	return true;
}

void RouteIdeal_Apply (void)
{
	cvar_t	*use, *density;
	char	buf[16];
	float	factor;
	int		bots;

	if (!route_pop_valid)
		return;
	use = gi.cvar ("pb_map_bots", "0", 0);
	if (!use || !use->value)
		return;
	density = gi.cvar ("pb_bot_density", "1", 0);
	factor = density ? density->value : 1.0f;
	if (factor < 0.0f)
		factor = 0.0f;
	if (factor > 4.0f)
		factor = 4.0f;
	bots = (int)(route_pop.bots * factor + 0.5f);
	if (bots < 0)
		bots = 0;
	if (bots > 63)
		bots = 63;
	Com_sprintf (buf, sizeof(buf), "%d", bots);
	gi.cvar_set ("bot_num", buf);
	if (factor > 1.01f || factor < 0.99f)
		gi.dprintf ("Map default: %d bots (%.2f x %d).\n", bots, factor, route_pop.bots);
	else
		gi.dprintf ("Map default: %d bots for %d players.\n", route_pop.bots, route_pop.ideal);
}

static void RouteIdeal_AfterScan (void)
{
	route_pop_t	prev, pop;

	prev = route_pop;
	if (!RouteIdeal_Fill (&pop))
	{
		if (deathmatch->value && !route_mapping)
			RouteIdeal_Apply ();
		return;
	}
	/* A file saved under the old 2.5-second ruler still has its trip time.
	   Write the rescored count once. */
	if (!route_pop_resaved
		&& (!route_pop_from_file || prev.ideal != pop.ideal || prev.bots != pop.bots))
	{
		route_pop_resaved = true;
		Route_WriteTrailNow ();
	}
	if (deathmatch->value && !route_mapping)
		RouteIdeal_Apply ();
}

static void RouteSave (void)
{
	Route_WriteTrailNow ();
}

static void RouteCenter (char *msg)
{
	int		i;
	edict_t	*ent;

	for (i = 1; i <= game.maxclients; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client || ent->bot_client)
			continue;
		gi.centerprintf (ent, "%s", msg);
	}
}

static int RouteAttackDown (void)
{
	int		i;
	edict_t	*ent;

	for (i = 1; i <= game.maxclients; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client || ent->bot_client)
			continue;
		if (ent->client->buttons & BUTTON_ATTACK)
			return 1;
	}
	return 0;
}

static int RouteSpawnFind (int *parent, int i)
{
	while (parent[i] != i)
		i = parent[i];
	return i;
}

static qboolean RouteHopBroke (int node_index)
{
	int	b;

	for (b = 0; b < route_break_count; b++)
	{
		if (route_break_node[b] == node_index)
			return true;
	}
	return false;
}

/* Consecutive nodes are one walk, including stairs and drops. A hop is
   recorded as a break, so the step across that teleport stays apart. */
static void RouteStitchWalk (int *node_parent)
{
	int	i;

	for (i = 1; i < trail_head; i++)
	{
		int	a, b;

		if (!trail[i] || !trail[i]->timestamp || !trail[i - 1] || !trail[i - 1]->timestamp)
			continue;
		if (RouteHopBroke (i))
			continue;
		a = RouteSpawnFind (node_parent, i);
		b = RouteSpawnFind (node_parent, i - 1);
		if (a == b)
			continue;
		node_parent[b] = a;
	}
}

/* A later walk joins an earlier one when it stands on the same ground.
   Sightlines do not. */
static void RouteMergeOverlaps (int *node_parent)
{
	int	i, j;

	for (i = 0; i < trail_head; i++)
	{
		if (!trail[i] || !trail[i]->timestamp)
			continue;
		for (j = i + 1; j < trail_head; j++)
		{
			vec3_t	delta;
			float	len2, dz;
			int		a, b;

			if (!trail[j] || !trail[j]->timestamp)
				continue;
			VectorSubtract (trail[i]->s.origin, trail[j]->s.origin, delta);
			dz = fabs (delta[2]);
			if (dz > 48.0f)
				continue;
			len2 = DotProduct (delta, delta);
			if (len2 > 96.0f * 96.0f)
				continue;
			/* The node dropped on arrival must not glue this hop to a
			   web that already had a node here. Walking onto it does. */
			if (RouteHopBroke (j))
				continue;
			a = RouteSpawnFind (node_parent, i);
			b = RouteSpawnFind (node_parent, j);
			if (a != b)
				node_parent[b] = a;
		}
	}
}

/* Nearest same-floor node within reach. A pad the player stood on can
   claim the node around the alcove corner. Any other pad needs a clear
   step, so a node in the next room does not belong to it. */
static int RoutePadSearch (edict_t *spot, float reach, int stop, qboolean loose)
{
	int		i, best;
	float	best_dist;
	vec3_t	start;

	best = -1;
	best_dist = reach;
	VectorCopy (spot->s.origin, start);
	start[2] += 16;
	if (stop > trail_head)
		stop = trail_head;
	for (i = 0; i < stop; i++)
	{
		float	dist, dz;
		vec3_t	end;
		trace_t	tr;

		if (!trail[i] || !trail[i]->timestamp)
			continue;
		dist = entdist (spot, trail[i]);
		if (dist >= best_dist)
			continue;
		dz = fabs (spot->s.origin[2] - trail[i]->s.origin[2]);
		if (dz > 48.0f)
			continue;
		if (!loose && dist > 48.0f)
		{
			VectorCopy (trail[i]->s.origin, end);
			end[2] += 16;
			tr = gi.trace (start, vec3_origin, vec3_origin, end, spot, MASK_SOLID);
			if (tr.fraction < 1.0f && tr.ent != trail[i])
				continue;
		}
		best = i;
		best_dist = dist;
	}
	return best;
}

static int RoutePadNode (edict_t *spot, qboolean home, qboolean stood)
{
	int	best;

	best = RoutePadSearch (spot, 160.0f, trail_head, stood || home);
	if (best >= 0 || !home)
		return best;
	/* The first node off the starting pad can land a stride away. */
	if (route_home_limit >= 0)
		return RoutePadSearch (spot, 256.0f, route_home_limit, true);
	return RoutePadSearch (spot, 256.0f, trail_head, true);
}

/* Remember which pad the human appeared on, before they walk off it. */
void RouteMapping_NoteSpawn (edict_t *ent)
{
	if (!ent || !ent->client || ent->bot_client)
		return;
	if (!deathmatch || !deathmatch->value)
		return;
	if (route_home_known)
		return;
	VectorCopy (ent->s.origin, route_home_origin);
	route_home_known = true;
}

static void RouteHomeResolve (void)
{
	int		i, best;
	float	best_dist;

	if (route_home_pad >= 0 || !route_home_known || route_spawn_total <= 0)
		return;
	best = -1;
	best_dist = 128.0f;
	for (i = 0; i < route_spawn_total; i++)
	{
		vec3_t	delta;
		float	dist;

		if (!route_spawn_spot[i])
			continue;
		VectorSubtract (route_spawn_spot[i]->s.origin, route_home_origin, delta);
		dist = VectorLength (delta);
		if (dist >= best_dist)
			continue;
		best = i;
		best_dist = dist;
	}
	route_home_pad = best;
}

/* True when the mapper is standing on a pad. That pad may then claim
   the node just outside its alcove. */
static qboolean RouteNoteStood (void)
{
	edict_t	*mapper;
	int		i;
	qboolean fresh;

	fresh = false;
	mapper = NULL;
	for (i = 1; i <= game.maxclients; i++)
	{
		mapper = &g_edicts[i];
		if (mapper->inuse && mapper->client && !mapper->bot_client)
			break;
		mapper = NULL;
	}
	if (!mapper || route_spawn_total <= 0)
		return false;
	for (i = 0; i < route_spawn_total && i < 64; i++)
	{
		vec3_t	delta;
		float	dist, dz;

		if (route_pad_stood[i] || !route_spawn_spot[i])
			continue;
		VectorSubtract (mapper->s.origin, route_spawn_spot[i]->s.origin, delta);
		dz = fabs (delta[2]);
		delta[2] = 0;
		dist = VectorLength (delta);
		if (dist <= 64.0f && dz <= 48.0f)
		{
			route_pad_stood[i] = true;
			fresh = true;
		}
	}
	return fresh;
}

/* The primary web is the single largest set of pads whose nodes share
   one walk. A second web, however many pads it holds, does not add to
   the count. A node dropped on a pad waits until that walk joins. */
static void RouteSpawnRefresh (void)
{
	edict_t	*spot;
	int		node_parent[TRAIL_LENGTH];
	int		parent[64], count[64];
	int		n, i, k, best, best_root;

	if (RouteNoteStood ())
		route_spawn_nodes = -1;
	if (level.time < route_spawn_next && route_spawn_nodes == trail_head)
		return;
	route_spawn_next = level.time + 0.5f;
	route_spawn_nodes = trail_head;

	n = 0;
	spot = NULL;
	while ((spot = G_Find (spot, FOFS (classname), "info_player_deathmatch")) != NULL && n < 64)
		route_spawn_spot[n++] = spot;
	route_spawn_total = n;
	RouteHomeResolve ();
	RouteNoteStood ();

	for (i = 0; i < trail_head; i++)
		node_parent[i] = i;
	/* paths[0] is the previous node, even across a teleport. A link longer
	   than one stride is a sightline, not a walked connection, so it does
	   not join two spawn pads. */
	for (i = 0; i < trail_head; i++)
	{
		if (!trail[i])
			continue;
		for (k = 0; k < MAX_PATHS && trail[i]->paths[k] >= 0; k++)
		{
			vec3_t	delta;
			int		v, a, b;

			v = trail[i]->paths[k];
			if (v < 0 || v >= trail_head || v == i || !trail[v])
				continue;
			/* The arrival node can see the web it landed beside. That
			   sightline is not a walk, so it does not join the two. */
			if (RouteHopBroke (i) && v < i)
				continue;
			if (RouteHopBroke (v) && i < v)
				continue;
			VectorSubtract (trail[i]->s.origin, trail[v]->s.origin, delta);
			if (fabs (delta[2]) > 48.0f)
				continue;
			if (DotProduct (delta, delta) > 160.0f * 160.0f)
				continue;
			a = RouteSpawnFind (node_parent, i);
			b = RouteSpawnFind (node_parent, v);
			if (a != b)
				node_parent[b] = a;
		}
	}
	RouteStitchWalk (node_parent);
	RouteMergeOverlaps (node_parent);

	for (i = 0; i < n; i++)
		route_spawn_node[i] = (trail_head > 0)
			? RoutePadNode (route_spawn_spot[i], i == route_home_pad, route_pad_stood[i])
			: -1;
	for (i = 0; i < n; i++)
	{
		route_spawn_group[i] = 0;
		parent[i] = i;
		count[i] = (route_spawn_node[i] >= 0) ? 1 : 0;
	}
	for (i = 0; i < n; i++)
	{
		int	j;

		if (route_spawn_node[i] < 0)
			continue;
		for (j = i + 1; j < n; j++)
		{
			int	a, b;

			if (route_spawn_node[j] < 0)
				continue;
			if (RouteSpawnFind (node_parent, route_spawn_node[i])
				!= RouteSpawnFind (node_parent, route_spawn_node[j]))
				continue;
			a = RouteSpawnFind (parent, i);
			b = RouteSpawnFind (parent, j);
			if (a == b)
				continue;
			parent[b] = a;
			count[a] += count[b];
		}
	}
	best = 0;
	best_root = -1;
	for (i = 0; i < n; i++)
	{
		int	root;

		route_spawn_in_main[i] = false;
		if (route_spawn_node[i] < 0)
			continue;
		root = RouteSpawnFind (parent, i);
		route_spawn_group[i] = count[root];
		if (count[root] > best)
		{
			best = count[root];
			best_root = root;
		}
	}
	route_spawn_linked = best;
	if (best_root >= 0)
	{
		for (i = 0; i < n; i++)
		{
			if (route_spawn_node[i] < 0)
				continue;
			if (RouteSpawnFind (parent, i) == best_root)
				route_spawn_in_main[i] = true;
		}
	}
}

static qboolean RouteSpawnsReady (void)
{
	RouteSpawnRefresh ();
	if (route_spawn_total <= 0)
		return true;
	return route_spawn_linked >= route_spawn_total;
}

static qboolean RouteFireReady (void)
{
	return (RouteLowerMet () || RouteUpperMet ()) && RouteSpawnsReady ();
}

static qboolean RouteHopTo (edict_t *ent, int index)
{
	edict_t	*spot;
	vec3_t	origin, angles;
	int		i;

	if (!ent || !ent->client || index < 0 || index >= route_spawn_total)
		return false;
	/* One press can repeat. Ignore anything inside half a second. */
	if (level.time < route_hop_ready)
		return false;
	spot = route_spawn_spot[index];
	if (!spot)
		return false;

	route_hop_index = index;
	route_hop_ready = level.time + 0.5f;
	/* Nodes already dropped stay on their own walk. The next node is the
	   other side of this hop and must not stitch back across it. */
	if (route_home_limit < 0)
		route_home_limit = trail_head;
	if (route_break_count < 64)
		route_break_node[route_break_count++] = trail_head;
	/* A manual hop always restarts the countdown, including a pad that is
	   already on the web. An automatic hop only restarts on an open pad,
	   so the move is not followed by another one on the next frame. */
	if (!route_hop_auto || !route_spawn_in_main[index])
	{
		route_progress_time = level.time;
		if (route_hop_paused)
			route_hop_frozen = ROUTE_HOP_WAIT;
	}
	VectorCopy (spot->s.origin, origin);
	origin[2] += 9;
	VectorCopy (spot->s.angles, angles);
	VectorCopy (origin, ent->s.origin);
	VectorCopy (angles, ent->s.angles);
	VectorCopy (angles, ent->client->ps.viewangles);
	VectorCopy (angles, ent->client->v_angle);
	VectorClear (ent->velocity);
	ent->client->ps.pmove.pm_flags = PMF_TIME_TELEPORT;
	ent->client->ps.pmove.pm_time = 14;
	for (i = 0; i < 3; i++)
		ent->client->ps.pmove.delta_angles[i] = ANGLE2SHORT (angles[i] - ent->client->resp.cmd_angles[i]);
	ent->groundentity = NULL;
	ent->s.event = EV_PLAYER_TELEPORT;
	gi.linkentity (ent);
	route_hop_until = level.time + 2.5f;
	route_shown_mode = -1;
	gi.dprintf ("Route hop: spawn %d of %d.\n", route_hop_index + 1, route_spawn_total);
	return true;
}

static void RouteHopNext (edict_t *ent)
{
	int	n;

	RouteSpawnRefresh ();
	if (route_spawn_total <= 0)
		return;
	n = route_hop_index + 1;
	if (n < 0 || n >= route_spawn_total)
		n = 0;
	route_hop_auto = 0;
	RouteHopTo (ent, n);
}

/* Auto-hop walks the pads that are still off the primary web. The manual
   hop keeps its own index and visits every pad. */
static int RouteNextUnmapped (void)
{
	int	i, start;

	start = route_auto_cursor;
	if (start < 0)
		start = route_hop_index;
	if (start < 0)
		start = 0;
	for (i = 1; i <= route_spawn_total; i++)
	{
		int	n;

		n = (start + i) % route_spawn_total;
		if (!route_spawn_in_main[n])
			return n;
	}
	return -1;
}

static edict_t *RouteMapper (void)
{
	int		i;
	edict_t	*ent;

	for (i = 1; i <= game.maxclients; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client || ent->bot_client)
			continue;
		return ent;
	}
	return NULL;
}

qboolean RouteMapping_UseCommand (edict_t *ent, char *item)
{
	if (!route_mapping || !ent || !ent->client || ent->bot_client || !item)
		return false;
	if (!Q_stricmp (item, "Blaster"))
	{
		route_hop_ent = ent;
		return true;
	}
	if (!Q_stricmp (item, "Shotgun"))
	{
		/* All pads are already on the web, so there is no countdown to hold. */
		if (route_spawn_total <= 0 || route_spawn_linked >= route_spawn_total)
		{
			gi.dprintf ("Every spawn is connected. Auto-hop is off.\n");
			return true;
		}
		if (route_hop_paused)
		{
			route_hop_paused = false;
			route_progress_time = level.time - (ROUTE_HOP_WAIT - route_hop_frozen);
			gi.dprintf ("Auto-hop resumed.\n");
		}
		else
		{
			float	remain;

			remain = ROUTE_HOP_WAIT - (level.time - route_progress_time);
			if (remain < 0)
				remain = 0;
			route_hop_frozen = remain;
			route_hop_paused = true;
			gi.dprintf ("Auto-hop paused.\n");
		}
		route_shown_mode = -1;
		return true;
	}
	if (!Q_stricmp (item, "Super Shotgun"))
	{
		route_show_net = !route_show_net;
		route_vis_next = 0;
		if (!route_show_net)
			RouteNetClear ();
		gi.dprintf (route_show_net ? "Node network shown.\n" : "Node network hidden.\n");
		return true;
	}
	if (!Q_stricmp (item, "BFG10K"))
	{
		route_skip_ent = ent;
		return true;
	}
	return false;
}

static int RouteHopSeconds (void)
{
	float	remain;
	int		secs;

	if (route_hop_paused)
		remain = route_hop_frozen;
	else
		remain = ROUTE_HOP_WAIT - (level.time - route_progress_time);
	if (remain < 0)
		remain = 0;
	secs = (int)remain;
	if (remain > secs)
		secs++;
	return secs;
}

static void RouteShow (int mode, int pct, int secs, int hop_paused)
{
	char	msg[192];
	char	timer[48];
	float	now;
	int		spawns;

	now = level.time;
	spawns = route_spawn_linked * 100 + route_spawn_total;
	if (mode == route_shown_mode && pct == route_shown_pct && secs == route_shown_secs
		&& hop_paused == route_shown_pause && spawns == route_shown_spawns && now < route_next_print)
		return;
	route_shown_mode = mode;
	route_shown_pct = pct;
	route_shown_secs = secs;
	route_shown_pause = hop_paused;
	route_shown_spawns = spawns;
	route_next_print = now + 2.0f;

	timer[0] = 0;
	if (secs >= 0)
	{
		if (hop_paused)
			Com_sprintf (timer, sizeof(timer), "\nAuto-hop paused (%ds)", secs);
		else
			Com_sprintf (timer, sizeof(timer), "\nNext unconnected spawn in %ds", secs);
	}

	if (mode == 5)
	{
		if (route_spawn_node[route_hop_index] < 0)
			Com_sprintf (msg, sizeof(msg),
				"%s %d of %d\nNo route from this spawn yet.\nItems linked: %d%%\nSpawns connected: %d/%d%s",
				route_hop_auto ? "Open spawn" : "Spawn",
				route_hop_index + 1, route_spawn_total, pct, route_spawn_linked, route_spawn_total, timer);
		else if (!route_spawn_in_main[route_hop_index])
			Com_sprintf (msg, sizeof(msg),
				"Spawn %d of %d\nNot on the main route yet.\nItems linked: %d%%\nSpawns connected: %d/%d%s",
				route_hop_index + 1, route_spawn_total, pct, route_spawn_linked, route_spawn_total, timer);
		else
			Com_sprintf (msg, sizeof(msg),
				"Spawn %d of %d\nOn the main route.\nItems linked: %d%%\nSpawns connected: %d/%d%s",
				route_hop_index + 1, route_spawn_total, pct, route_spawn_linked, route_spawn_total, timer);
	}
	else if (mode == 3)
	{
		Com_sprintf (msg, sizeof(msg), "Match starting\n%d", secs);
	}
	else if (mode == 2)
	{
		Com_sprintf (msg, sizeof(msg),
			"Route ready\nPress FIRE to start the match.\nItems linked: %d%%\nSpawns connected: %d/%d",
			pct, route_spawn_linked, route_spawn_total);
	}
	else
	{
		Com_sprintf (msg, sizeof(msg),
			"Route building\nWalk the map. No strafe jumping.\n1 hops spawns. 2 pauses auto-hop. 3 shows nodes. 0 starts now.\nItems linked: %d%%\nSpawns connected: %d/%d%s",
			pct, route_spawn_linked, route_spawn_total, timer);
	}
	RouteCenter (msg);
}

/* Picked-up map items are waiting on a respawn timer. Bring them back so
   the match starts on a full map. Dropped copies are the walk-around kit
   and go away with it. */
static void RouteRestoreMapItems (void)
{
	int		i;
	edict_t	*ent;

	for (i = 1; i < globals.num_edicts; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse)
			continue;
		if (ent->think == RemoveDroppedItem)
		{
			G_FreeEdict (ent);
			continue;
		}
		if (!ent->item || ent->think != DoRespawn)
			continue;
		if (!(ent->svflags & SVF_NOCLIENT) || ent->solid != SOLID_NOT)
			continue;
		if (ent->nextthink <= level.time)
			continue;
		DoRespawn (ent);
	}
}

static void RouteResetEveryone (void)
{
	int		i;
	edict_t	*ent;

	/* The incoming wave already used a pad each. Start the spread over
	   so the match itself is not piled onto whatever was left. */
	ResetDeathmatchSpawnCycle ();

	for (i = 1; i <= game.maxclients; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client)
			continue;
		if (ent->bot_client)
		{
			respawn_bot (ent);
			continue;
		}
		if (ent->health <= 0)
		{
			respawn (ent);
			continue;
		}
		PutClientInServer (ent);
		ent->flags &= ~FL_POWER_ARMOR;
		ent->s.event = EV_PLAYER_TELEPORT;
		ent->client->ps.pmove.pm_flags = PMF_TIME_TELEPORT;
		ent->client->ps.pmove.pm_time = 14;
		ent->client->respawn_time = level.time;
	}
}

/* True once bot_num bots are in, or the fill has stopped producing anyone. */
static qboolean RouteRosterReady (void)
{
	int	want, have;

	/* Match-mode fills wait out the same 8s the spawn loop does. A stall
	   before that would start the countdown with an empty roster. */
	if (!PocketBotsEnabled () && level.time <= 8.0f)
	{
		route_incoming_progress = level.time;
		return false;
	}
	if (!bot_num)
		return true;
	want = (int)bot_num->value;
	if (want < 1)
		return true;
	have = PocketBotFreeSquadCount ();
	if (have != route_incoming_have)
	{
		route_incoming_have = have;
		route_incoming_progress = level.time;
	}
	if (have >= want)
		return true;
	if (level.time - route_incoming_progress >= 3.0f)
		return true;
	return false;
}

static void RouteNetClear (void)
{
	edict_t	*e;

	e = NULL;
	while ((e = G_Find (e, FOFS (classname), "route_vis_node")) != NULL)
		G_FreeEdict (e);
	e = NULL;
	while ((e = G_Find (e, FOFS (classname), "route_vis_beam")) != NULL)
		G_FreeEdict (e);
}

static int RouteFreeEdicts (void)
{
	int	i, free_n;

	free_n = game.maxentities - globals.num_edicts;
	if (free_n < 0)
		free_n = 0;
	for (i = game.maxclients + 1; i < globals.num_edicts; i++)
	{
		if (!g_edicts[i].inuse)
			free_n++;
	}
	return free_n;
}

static void RouteNetBeam (vec3_t spos, vec3_t epos)
{
	edict_t	*beam;

	beam = G_Spawn ();
	beam->classname = "route_vis_beam";
	beam->movetype = MOVETYPE_NONE;
	beam->solid = SOLID_NOT;
	beam->s.renderfx = RF_BEAM | RF_TRANSLUCENT;
	beam->s.modelindex = 1;
	beam->s.frame = 4;
	beam->s.skinnum = 0xd0d1d2d3;
	beam->svflags &= ~SVF_NOCLIENT;
	VectorCopy (spos, beam->s.origin);
	VectorCopy (epos, beam->s.old_origin);
	VectorSet (beam->mins, -8, -8, -8);
	VectorSet (beam->maxs, 8, 8, 8);
	gi.linkentity (beam);
}

/* Crystals on the nodes near the mapper, lasers on the walked links. */
static void RouteNetUpdate (void)
{
	edict_t	*mapper;
	int		shown[96];
	int		nshown, beams, i, k;
	qboolean mark[TRAIL_LENGTH];

	if (!route_show_net || !route_mapping)
		return;
	if (level.time < route_vis_next)
		return;
	route_vis_next = level.time + 0.5f;

	RouteNetClear ();
	if (trail_head <= 0)
		return;
	if (RouteFreeEdicts () < 280)
	{
		route_show_net = false;
		gi.dprintf ("Not enough free entities to draw the node network.\n");
		return;
	}

	mapper = RouteMapper ();
	if (!mapper)
		return;

	nshown = 0;
	for (i = 0; i < trail_head; i++)
	{
		float	dist;
		int		slot;

		if (!trail[i] || !trail[i]->timestamp)
			continue;
		dist = entdist (mapper, trail[i]);
		if (dist > 1400.0f)
			continue;
		if (nshown >= 96 && dist >= entdist (mapper, trail[shown[95]]))
			continue;
		slot = nshown;
		if (slot >= 96)
			slot = 95;
		else
			nshown++;
		while (slot > 0 && entdist (mapper, trail[shown[slot - 1]]) > dist)
		{
			if (slot < 96)
				shown[slot] = shown[slot - 1];
			slot--;
		}
		if (slot < 96)
			shown[slot] = i;
	}

	memset (mark, 0, sizeof(mark));
	for (i = 0; i < nshown; i++)
	{
		edict_t	*markent;
		vec3_t	org;

		mark[shown[i]] = true;
		markent = G_Spawn ();
		markent->classname = "route_vis_node";
		markent->movetype = MOVETYPE_NONE;
		markent->solid = SOLID_NOT;
		markent->s.effects = EF_ROTATE;
		markent->s.renderfx = RF_FULLBRIGHT;
		VectorCopy (trail[shown[i]]->s.origin, org);
		org[2] += 32;
		VectorCopy (org, markent->s.origin);
		gi.setmodel (markent, "models/items/quaddama/tris.md2");
		gi.linkentity (markent);
	}

	beams = 0;
	for (i = 0; i < nshown && beams < 160; i++)
	{
		int		a, b;
		vec3_t	start, end;

		a = shown[i];
		b = a - 1;
		if (b >= 0 && mark[b] && !RouteHopBroke (a))
		{
			VectorCopy (trail[a]->s.origin, start);
			VectorCopy (trail[b]->s.origin, end);
			start[2] += 32;
			end[2] += 32;
			RouteNetBeam (start, end);
			beams++;
		}
		for (k = 0; k < MAX_PATHS && trail[a]->paths[k] >= 0 && beams < 160; k++)
		{
			vec3_t	delta;
			float	len2;

			b = trail[a]->paths[k];
			if (b <= a || b >= trail_head || !mark[b] || !trail[b])
				continue;
			if (b == a + 1)
				continue;
			VectorSubtract (trail[a]->s.origin, trail[b]->s.origin, delta);
			len2 = DotProduct (delta, delta);
			if (len2 > 160.0f * 160.0f || len2 <= 1.0f)
				continue;
			VectorCopy (trail[a]->s.origin, start);
			VectorCopy (trail[b]->s.origin, end);
			start[2] += 32;
			end[2] += 32;
			RouteNetBeam (start, end);
			beams++;
		}
	}
}

static void RouteBeginIncoming (int pct, int linked, int total, qboolean latch_hook)
{
	/* Score the walk first, so the bots that start arriving are the
	   count for this map. */
	route_show_net = false;
	RouteNetClear ();
	RouteSave ();
	route_saved_lower = true;
	RouteIdeal_Apply ();
	route_mapping = false;
	route_incoming = true;
	route_incoming_have = -1;
	route_incoming_progress = level.time;
	route_countdown_end = 0;
	route_shown_mode = -1;
	route_attack_was_down = 1;
	route_use_was_down = 1;
	/* USE is the early-start key and also fires the offhand hook. A map
	   that was already ready to play did not ask for that press. */
	route_hook_latched = latch_hook ? 1 : 0;
	gi.dprintf ("Spawning bots at %d%% (%d/%d). Frags start after the countdown.\n",
		pct, linked, total);
}

static void RouteClearScores (void)
{
	int		i;
	edict_t	*ent;

	for (i = 1; i <= game.maxclients; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client)
			continue;
		ent->client->resp.score = 0;
		ent->client->pers.score = 0;
		if (ent->client->team)
			ent->client->team->score = 0;
	}
}

static void RouteBeginCountdown (int pct, int linked, int total)
{
	/* The roster can keep running. The reset happens when this hits zero. */
	route_incoming = false;
	route_countdown_end = level.time + 3.0f;
	route_shown_mode = -1;
	gi.dprintf ("Roster ready. Match starting in 3 seconds (%d%%, %d/%d).\n",
		pct, linked, total);
	RouteShow (3, pct, 3, 0);
}

static void RouteBeginMatch (int pct, int linked, int total)
{
	route_countdown_end = 0;
	RouteRestoreMapItems ();
	RouteResetEveryone ();
	RouteClearScores ();
	route_match_began = level.time;
	gi.dprintf ("Match started (%d%%, %d/%d).\n", pct, linked, total);
}

qboolean RouteMappingHoldBots (void)
{
	return route_mapping;
}

qboolean RouteFragsCount (void)
{
	/* Campaign and single-player never wait on this countdown. */
	if (deathmatch->value && !PocketBotsEnabled () && route_match_began <= 0)
		return false;
	return true;
}

float RouteMatchElapsed (void)
{
	if (route_match_began <= 0)
		return 0;
	return level.time - route_match_began;
}

qboolean RouteHookBlocked (edict_t *ent)
{
	/* The offhand hook fires on USE and draws a red laser. USE is also the
	   key that starts the match, and it homes onto whoever is closest, so a
	   held press becomes beams stuck on the player once the bots spawn. */
	if (!ent || !ent->client || ent->bot_client)
		return false;
	if (route_mapping)
	{
		route_hook_latched = 1;
		return true;
	}
	if (!route_hook_latched)
		return false;
	if (ent->client->buttons & BUTTON_USE)
		return true;
	route_hook_latched = 0;
	return false;
}

static void RouteDecide (qboolean final_try)
{
	int		i, linked, total, pct;

	route_item_count = 0;
	/* Lists are filled by droptofloor, which runs after spawn. Clear the
	   links made before the trail existed and score the loaded file. */
	RouteSnapshotList (weapons_head);
	RouteSnapshotList (health_head);
	RouteSnapshotList (ammo_head);
	RouteSnapshotList (bonus_head);

	if (route_item_count <= 0 && !final_try)
		return;

	gi.cvar_set ("bot_calc_nodes", "1");
	for (i = 0; i < trail_head; i++)
	{
		if (trail[i] && trail[i]->timestamp)
			FindVisibleItemsFromNode (trail[i]);
	}

	pct = RoutePercent (&linked, &total);
	route_scanned = true;
	route_ready = true;
	RouteApplyLearning ();

	gi.dprintf ("Route coverage: %d/%d items (%d%%).\n", linked, total, pct);

	if (total <= 0)
		gi.dprintf ("No counted pickups. Recording continues.\n");
	else if (!deathmatch->value)
		gi.dprintf ("Recording continues until the route table is full.\n");
	else if (RouteUpperMet ())
	{
		gi.dprintf ("Route complete. Dynamic node-table generation DISABLED.\n");
		route_saved_upper = true;
	}
	else if (RouteLowerMet ())
		gi.dprintf ("Route coverage is enough to play. Skipping the walk. Recording continues until every item is linked.\n");
	else
	{
		route_mapping = true;
		gi.dprintf ("Route building: bots held until %d%% of items are linked.\n", ROUTE_PLAY_PERCENT);
	}

	RouteIdeal_AfterScan ();

	/* A map that does not need the walk still waits out the roster and the
	   3 second countdown. Campaign play keeps its own start. */
	if (deathmatch->value && !PocketBotsEnabled () && !route_mapping)
		RouteBeginIncoming (pct, linked, total, false);
}

qboolean RouteMapIsCutscene (const char *mapname)
{
	size_t		n;
	const char	*ext;

	if (!mapname || !mapname[0])
		return true;
	n = strlen (mapname);
	if (n <= 4)
		return false;
	ext = mapname + n - 4;
	if (!Q_stricmp (ext, ".cin") || !Q_stricmp (ext, ".roq")
		|| !Q_stricmp (ext, ".pcx") || !Q_stricmp (ext, ".dm2"))
		return true;
	return false;
}

void RouteMapping_LevelStart (void)
{
	route_item_count = 0;
	route_mapping = false;
	route_saved_lower = false;
	route_saved_upper = false;
	route_attack_was_down = 0;
	route_use_was_down = 0;
	route_use_ready = 0;
	route_hook_latched = 0;
	route_shown_pct = -1;
	route_shown_mode = -1;
	route_shown_secs = -1;
	route_next_print = 0;
	route_countdown_end = 0;
	route_incoming = false;
	route_match_began = 0;
	route_spawn_linked = 0;
	route_spawn_total = 0;
	route_spawn_nodes = -1;
	route_spawn_next = 0;
	route_hop_ent = NULL;
	route_skip_ent = NULL;
	route_hop_index = -1;
	route_hop_auto = 0;
	route_hop_until = 0;
	route_hop_ready = 0;
	route_progress_time = 0;
	route_hop_paused = false;
	route_hop_frozen = ROUTE_HOP_WAIT;
	route_shown_pause = -1;
	route_pads_known = false;
	memset (route_pad_on, 0, sizeof(route_pad_on));
	route_fire_announced = 0;
	route_shown_spawns = -1;
	route_home_known = false;
	route_home_pad = -1;
	route_home_limit = -1;
	route_break_count = 0;
	route_auto_cursor = -1;
	memset (route_pad_stood, 0, sizeof(route_pad_stood));
	route_show_net = false;
	route_vis_next = 0;
	gi.modelindex ("models/items/quaddama/tris.md2");
	route_incoming_have = -1;
	route_incoming_progress = 0;
	route_ready = false;
	route_scanned = false;
}

void RouteMapping_Frame (void)
{
	int		linked, total, pct, attack, secs;
	float	remain;

	/* Unit breaks (base3 -> eou1_.cin+train) have no BSP. Building the
	   route here walks the previous map's leafs and drops CM_LeafCluster. */
	if (RouteMapIsCutscene (level.mapname))
		return;

	/* droptofloor places items at 0.2s and only then fills the item lists.
	   Scoring before that sees an empty map and used to mark the route done. */
	if (!route_scanned)
	{
		if (level.time < 0.3f)
			return;
		RouteDecide (level.time >= 1.0f);
		if (!route_scanned)
			return;
	}

	if (!route_ready)
		return;

	pct = RoutePercent (&linked, &total);

	if (deathmatch->value && RouteUpperMet ())
	{
		if (!route_saved_upper)
		{
			RouteApplyLearning ();
			if (trail_head > 0)
				RouteSave ();
			route_saved_upper = true;
			gi.dprintf ("Route complete (%d/%d items). Dynamic node-table generation DISABLED.\n",
				linked, total);
		}
	}

	if (route_incoming)
	{
		if (RouteRosterReady ())
			RouteBeginCountdown (pct, linked, total);
		return;
	}

	if (route_countdown_end > 0)
	{
		remain = route_countdown_end - level.time;
		if (remain <= 0)
		{
			RouteBeginMatch (pct, linked, total);
			return;
		}
		secs = (int)remain;
		if (remain > secs)
			secs++;
		if (secs < 1)
			secs = 1;
		RouteShow (3, pct, secs, 0);
		return;
	}

	if (!route_mapping)
		return;

	RouteSpawnRefresh ();

	if (route_hop_ent)
	{
		RouteHopNext (route_hop_ent);
		route_hop_ent = NULL;
	}

	if (route_skip_ent && trail_head > 0)
	{
		gi.dprintf ("Route start at %d%% (%d/%d).\n", pct, linked, total);
		RouteBeginIncoming (pct, linked, total, false);
		route_skip_ent = NULL;
		return;
	}
	route_skip_ent = NULL;

	RouteNetUpdate ();

	/* Connecting a pad that was off the web restarts the 30 seconds.
	   Walking one that is already connected does not. */
	if (route_spawn_linked < route_spawn_total)
	{
		int		i;
		qboolean	gained;

		gained = false;
		for (i = 0; i < route_spawn_total && i < 64; i++)
		{
			qboolean	on;

			on = route_spawn_in_main[i];
			if (route_pads_known && on && !route_pad_on[i])
				gained = true;
			route_pad_on[i] = on;
		}
		route_pads_known = true;
		if (gained)
		{
			route_progress_time = level.time;
			if (route_hop_paused)
				route_hop_frozen = ROUTE_HOP_WAIT;
			route_shown_mode = -1;
		}

		if (!route_hop_paused)
		{
			edict_t	*mapper;
			int		open;

			mapper = RouteMapper ();
			if (route_progress_time <= 0)
				route_progress_time = level.time;
			if (level.time - route_progress_time >= ROUTE_HOP_WAIT)
			{
				open = RouteNextUnmapped ();
				if (open >= 0 && mapper && level.time >= route_hop_ready)
				{
					route_hop_auto = 1;
					gi.dprintf ("30 seconds without connecting a spawn. Moving to spawn %d of %d.\n",
						open + 1, route_spawn_total);
					if (RouteHopTo (mapper, open))
						route_auto_cursor = open;
				}
			}
		}
	}

	/* 60% of items saves the file. FIRE waits until every spawn pad is on
	   that same web. 0 still starts early. */
	if ((RouteLowerMet () || RouteUpperMet ()) && !route_saved_lower)
	{
		RouteSave ();
		route_saved_lower = true;
		route_attack_was_down = RouteAttackDown ();
		route_shown_mode = -1;
		if (RouteSpawnsReady ())
		{
			route_fire_announced = 1;
			gi.dprintf ("Route coverage %d%% (%d/%d). All %d spawn points connected. Press FIRE to start the match.\n",
				pct, linked, total, route_spawn_total);
		}
		else
			gi.dprintf ("Route coverage %d%% (%d/%d). FIRE waits for spawn points (%d/%d connected).\n",
				pct, linked, total, route_spawn_linked, route_spawn_total);
	}

	if (RouteFireReady ())
	{
		if (!route_fire_announced)
		{
			route_fire_announced = 1;
			route_attack_was_down = RouteAttackDown ();
			route_shown_mode = -1;
			gi.dprintf ("All %d spawn points connected. Press FIRE to start the match.\n",
				route_spawn_total);
		}
		attack = RouteAttackDown ();
		if (attack && !route_attack_was_down)
		{
			RouteBeginIncoming (pct, linked, total, true);
			return;
		}
		route_attack_was_down = attack;
		if (route_hop_until > level.time)
			RouteShow (5, pct, -1, 0);
		else
			RouteShow (2, pct, -1, 0);
		return;
	}

	{
		int	hop_secs;
		int	hop_pause;

		/* The countdown is only for pads still outside the web. */
		if (route_spawn_total > 0 && route_spawn_linked < route_spawn_total)
		{
			hop_secs = RouteHopSeconds ();
			hop_pause = route_hop_paused ? 1 : 0;
		}
		else
		{
			hop_secs = -1;
			hop_pause = 0;
		}
		if (route_hop_until > level.time)
			RouteShow (5, pct, hop_secs, hop_pause);
		else
			RouteShow (0, pct, hop_secs, hop_pause);
	}
}
