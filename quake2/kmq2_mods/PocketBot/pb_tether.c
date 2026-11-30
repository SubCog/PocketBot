#include "g_local.h"
#include "pb_tether.h"
#include "pb_enemy.h"
#include "bot_procs.h"
#include "aj_main.h"
#include "aj_statusbars.h"

cvar_t	*pb_leash_level;
cvar_t	*pb_leash_min;
cvar_t	*pb_leash_max;
cvar_t	*pb_leash_step;
cvar_t	*pb_tether_policy;
cvar_t	*pb_tether_breach_time;
cvar_t	*pb_human_items;
cvar_t	*pb_human_item_radius;
cvar_t	*pb_max_deployed_squad;
cvar_t	*pb_max_deployed_rescue;
cvar_t	*pb_fx;	/* 0 = mute PocketBot sparkle VFX (deploy/stow/leash) */

static qboolean	pb_ball_empty = true;	/* true = bots are out / following */

/* Per-client "first seen overlapping another player" stamp (see unstick below). */
static float	pb_overlap_since[MAX_CLIENTS + 1];

/* Soft-cap routine pocket sparkles per frame. Leash-ring flashes bypass this
   (they're rare and short). Rail TE crash was a separate colored-trail bug. */
static int		pb_fx_frame;
static int		pb_fx_sparks_this_frame;
#define PB_FX_SPARK_BUDGET	48

static int PocketBotOverlapIndex (edict_t *bot)
{
	int	idx;

	idx = (int)(bot - g_edicts);
	if (idx < 0 || idx > MAX_CLIENTS)
		return -1;
	return idx;
}

#define PB_DEPLOY_STAGGER	0.15f
#define PB_DEPLOY_SAFE_TIME	2.0f
#define PB_POCKET_FX_TIME	0.55f
#define PB_POCKET_FX_ARC	40.0f
/* Player origin is mid-bbox; eyes ~+22. Waist/pocket sits just above origin. */
#define PB_POCKET_FX_WAIST	8.0f
/* Ephemeral ground ring when F7/F8 changes leash radius.
   Segment count scales with circumference so far leashes stay continuous. */
#define PB_LEASH_FX_TIME	0.50f
#define PB_LEASH_FX_SEGS_MIN	36
#define PB_LEASH_FX_SEGS_MAX	144
#define PB_LEASH_FX_ARC_SPACING	34.0f	/* target units between ring samples */
#define PB_LEASH_FX_LIFT	6.0f
#define PB_LEASH_FX_SPARK_COUNT	12
#define PB_LEASH_FX_SPARK_COUNT_FAR	16	/* denser burst once spacing stretches */

static void PocketBotStowOne (edict_t *bot, qboolean fx);
static void PocketBotDeployOne (edict_t *bot, edict_t *human, int slot, qboolean fx);
static int PocketBotCountOut (int filter);
static qboolean PocketBotDeployHasRoom (edict_t *bot);
static void PocketBotPocketFxSparkle (vec3_t origin, vec3_t dir, int count, int color, qboolean force);
static void PocketBotPocketFxSparkleBurst (vec3_t origin, vec3_t dir);
static void PocketBotPocketFxStart (vec3_t from, vec3_t to, qboolean recall, int slot);
static void PocketBotPocketFxWaistPoint (edict_t *human, vec3_t out);
static void PocketBotShowLeashRing (edict_t *ent);
static qboolean PocketBotFxEnabled (void);
static qboolean PocketBotFxAllowed (void);

void PocketBotTetherInit (void)
{
	pb_leash_level = gi.cvar ("pb_leash_level", "3", CVAR_ARCHIVE);
	pb_leash_min = gi.cvar ("pb_leash_min", "1", CVAR_ARCHIVE);
	pb_leash_max = gi.cvar ("pb_leash_max", "10", CVAR_ARCHIVE);
	pb_leash_step = gi.cvar ("pb_leash_step", "200", CVAR_ARCHIVE);
	pb_tether_policy = gi.cvar ("pb_tether_policy", "0", CVAR_ARCHIVE);	/* 0=soft */
	/* Seconds outside leash before teleport-to-player; 0 = disabled. */
	pb_tether_breach_time = gi.cvar ("pb_tether_breach_time", "7", CVAR_ARCHIVE);
	/* 1 = bots yield weapons/ammo when a living human is nearby. */
	pb_human_items = gi.cvar ("pb_human_items", "1", CVAR_ARCHIVE);
	pb_human_item_radius = gi.cvar ("pb_human_item_radius", "224", CVAR_ARCHIVE);
	/* Soft caps: how many of each role may be out of the pocket at once (0 = unlimited). */
	pb_max_deployed_squad = gi.cvar ("pb_max_deployed_squad", "0", CVAR_ARCHIVE);
	pb_max_deployed_rescue = gi.cvar ("pb_max_deployed_rescue", "4", CVAR_ARCHIVE);
	/* Pocket/leash sparkles; turn off if CL_ParseTEnt crashes on packed maps. */
	pb_fx = gi.cvar ("pb_fx", "1", CVAR_ARCHIVE);
	pb_ball_empty = true;
	pb_fx_frame = -1;
	pb_fx_sparks_this_frame = 0;
}

static qboolean PocketBotFxEnabled (void)
{
	return !pb_fx || pb_fx->value != 0;
}

static qboolean PocketBotFxAllowed (void)
{
	if (!PocketBotFxEnabled ())
		return false;
	if (pb_fx_frame != level.framenum)
	{
		pb_fx_frame = level.framenum;
		pb_fx_sparks_this_frame = 0;
	}
	if (pb_fx_sparks_this_frame >= PB_FX_SPARK_BUDGET)
		return false;
	pb_fx_sparks_this_frame++;
	return true;
}

edict_t *PocketBotHuman (void)
{
	int		i;
	edict_t	*ent;

	for (i = 0; i < num_players; i++)
	{
		ent = players[i];
		if (!ent || !ent->inuse || ent->bot_client)
			continue;
		if (ent->health <= 0)
			continue;
		if (ent->flags & FL_POCKETBOT_STOWED)
			continue;
		return ent;
	}
	return NULL;
}

int PocketBotTetherLevel (void)
{
	int	level;
	int	minl;
	int	maxl;

	if (!pb_leash_level)
		return 3;

	minl = (int)pb_leash_min->value;
	maxl = (int)pb_leash_max->value;
	if (minl < 1)
		minl = 1;
	if (maxl < minl)
		maxl = minl;

	level = (int)pb_leash_level->value;
	if (level < minl)
		level = minl;
	if (level > maxl)
		level = maxl;
	return level;
}

float PocketBotRadiusForLevel (int level)
{
	float	step;

	if (level < 1)
		level = 1;
	if (level > 10)
		level = 10;
	step = pb_leash_step ? pb_leash_step->value : 200.0f;
	if (step < 50.0f)
		step = 50.0f;
	return (float)level * step;
}

float PocketBotTetherRadius (edict_t *bot)
{
	if (bot && bot->pb_tether_radius > 0.0f)
		return bot->pb_tether_radius;

	return PocketBotRadiusForLevel (PocketBotTetherLevel ());
}

qboolean PocketBotBotIsOut (edict_t *bot)
{
	if (!bot || !bot->inuse || !bot->bot_client)
		return false;
	if (bot->flags & FL_POCKETBOT_STOWED)
		return false;
	if (bot->flags & FL_POCKETBOT_CAPTURED)
		return false;
	return true;
}

void PocketBotAssertFollow (edict_t *bot)
{
	edict_t	*human;

	if (!PocketBotsEnabled ())
		return;
	if (!PocketBotBotIsOut (bot))
		return;
	if (bot->flags & FL_POCKETBOT_ENEMY)
	{
		bot->target_ent = NULL;
		return;
	}

	human = PocketBotHuman ();
	if (!human)
		return;

	bot->target_ent = human;
}


qboolean PocketBotTetherAllowsGoal (edict_t *bot, edict_t *goal)
{
	edict_t	*human;
	float	radius;
	float	dist;
	vec3_t	delta;

	if (!PocketBotsEnabled () || !goal)
		return true;
	if (!PocketBotBotIsOut (bot))
		return false;

	radius = PocketBotTetherRadius (bot);

	/* Hostile bots wander relative to their spawn anchor. */
	if (bot && (bot->flags & FL_POCKETBOT_ENEMY) && bot->pb_tether_radius > 0.0f)
	{
		VectorSubtract (goal->s.origin, bot->pb_tether_anchor, delta);
		dist = VectorLength (delta);
		return (dist <= radius);
	}

	human = PocketBotHuman ();
	if (!human)
		return true;

	if (entdist (human, goal) > radius)
		return false;
	return true;
}

/*
============
PocketBotBotYieldsItem

When pb_human_items is on, bots leave weapons and ammo alone if a living
human is within radius of the pickup — stops the squad vacuuming your kit.
Health / armor / powerups are never yielded.
============
*/
qboolean PocketBotBotYieldsItem (edict_t *bot, edict_t *item)
{
	edict_t	*other;
	float	radius;
	float	radius2;
	vec3_t	delta;
	int		i;

	if (!PocketBotsEnabled () || !bot || !bot->bot_client || !item || !item->item)
		return false;
	if (bot->flags & FL_POCKETBOT_ENEMY)
		return false;
	if (!pb_human_items || !pb_human_items->value)
		return false;
	/* Weapons + ammo only; leave health/armor/powerups alone. */
	if (!(item->item->flags & (IT_WEAPON | IT_AMMO)))
		return false;

	radius = pb_human_item_radius ? pb_human_item_radius->value : 224.0f;
	if (radius < 32.0f)
		radius = 32.0f;
	radius2 = radius * radius;

	for (i = 0; i < num_players; i++)
	{
		other = players[i];
		if (!other || !other->inuse || other->bot_client)
			continue;
		if (other->health <= 0)
			continue;
		if (other->flags & FL_POCKETBOT_STOWED)
			continue;
		VectorSubtract (other->s.origin, item->s.origin, delta);
		if (DotProduct (delta, delta) <= radius2)
			return true;
	}
	return false;
}

/*
============
PocketBotPocketFx*

Pure VFX for pocket stow/deploy: invisible mover emits sparkles along an arc
into/out of the player's waist (pocket). No grenade/orb model.
Gameplay hide/show stays instant at the call site.
============
*/
static void PocketBotPocketFxWaistPoint (edict_t *human, vec3_t out)
{
	VectorCopy (human->s.origin, out);
	out[2] += PB_POCKET_FX_WAIST;
}

/* Palette: cool blue + near-white (no red TE_BLASTER / no loud blaster-hit). */
#define PB_FX_COLOR_BLUE	0x71
#define PB_FX_COLOR_WHITE	0xD7

static void PocketBotPocketFxSparkle (vec3_t origin, vec3_t dir, int count, int color, qboolean force)
{
	vec3_t	ndir;

	/* force: leash-ring visualization — never starve it with the soft budget. */
	if (force)
	{
		if (!PocketBotFxEnabled ())
			return;
	}
	else if (!PocketBotFxAllowed ())
		return;

	VectorCopy (dir, ndir);
	if (VectorNormalize (ndir) < 0.1f)
		return;
	if (count < 1)
		count = 1;
	if (count > 16)
		count = 16;

	gi.WriteByte (svc_temp_entity);
	gi.WriteByte (TE_LASER_SPARKS);
	gi.WriteByte (count);
	gi.WritePosition (origin);
	gi.WriteDir (ndir);
	gi.WriteByte (color);
	gi.multicast (origin, MULTICAST_PVS);
}

static void PocketBotPocketFxSparkleBurst (vec3_t origin, vec3_t dir)
{
	/* Emphasize the stream: a few blue + white puffs along the path. */
	PocketBotPocketFxSparkle (origin, dir, 10, PB_FX_COLOR_BLUE, false);
	PocketBotPocketFxSparkle (origin, dir, 6, PB_FX_COLOR_WHITE, false);
}

static void PocketBotPocketFxOrbThink (edict_t *orb)
{
	edict_t	*beam;
	edict_t	*human;
	float	frac;
	float	arc;
	float	remain;
	vec3_t	pos;
	vec3_t	dir;
	vec3_t	waist;
	int		slot;

	beam = orb->teamchain;
	human = orb->owner;

	if (!human || !human->inuse || orb->wait <= 0.0f)
	{
		if (beam && beam->inuse)
			G_FreeEdict (beam);
		G_FreeEdict (orb);
		return;
	}

	/* Track the moving player's waist on recall so sparkles home into the pocket. */
	if (orb->count)
	{
		PocketBotPocketFxWaistPoint (human, waist);
		VectorCopy (waist, orb->pos2);
	}

	frac = (level.time - orb->timestamp) / orb->wait;
	if (frac < 0.0f)
		frac = 0.0f;

	if (frac >= 1.0f)
	{
		VectorCopy (orb->pos2, orb->s.origin);

		/* Finish with denser sparkles into the pocket — no teleport explosion. */
		VectorSubtract (orb->pos2, orb->pos1, dir);
		PocketBotPocketFxSparkleBurst (orb->pos2, dir);
		PocketBotPocketFxSparkleBurst (orb->pos2, dir);
		gi.sound (human, CHAN_ITEM, gi.soundindex ("misc/tele1.wav"), 0.6f, ATTN_NORM, 0);

		if (beam && beam->inuse)
			G_FreeEdict (beam);
		G_FreeEdict (orb);
		return;
	}

	/* Linear lerp + mild sine arc; lateral fan by slot. */
	pos[0] = orb->pos1[0] + (orb->pos2[0] - orb->pos1[0]) * frac;
	pos[1] = orb->pos1[1] + (orb->pos2[1] - orb->pos1[1]) * frac;
	pos[2] = orb->pos1[2] + (orb->pos2[2] - orb->pos1[2]) * frac;
	arc = (float)sin (M_PI * (double)frac) * PB_POCKET_FX_ARC;
	slot = orb->style;
	pos[0] += (float)((slot & 1) ? 10 : -10) * (float)sin (M_PI * (double)frac);
	pos[1] += (float)((slot & 2) ? 10 : -10) * (float)sin (M_PI * (double)frac);
	pos[2] += arc;

	VectorCopy (pos, orb->s.origin);

	VectorSubtract (orb->pos2, pos, dir);
	remain = VectorLength (dir);
	if (remain > 1.0f)
		PocketBotPocketFxSparkleBurst (pos, dir);

	if (beam && beam->inuse)
	{
		PocketBotPocketFxWaistPoint (human, beam->s.origin);
		VectorCopy (pos, beam->s.old_origin);
		gi.linkentity (beam);
	}

	orb->nextthink = level.time + FRAMETIME;
}

static void PocketBotPocketFxStart (vec3_t from, vec3_t to, qboolean recall, int slot)
{
	edict_t	*orb;
	edict_t	*beam;
	edict_t	*human;
	vec3_t	dir;

	human = PocketBotHuman ();
	if (!human)
		return;

	VectorSubtract (to, from, dir);
	PocketBotPocketFxSparkleBurst (from, dir);
	gi.sound (human, CHAN_ITEM, gi.soundindex ("misc/tele1.wav"), 0.6f, ATTN_NORM, 0);

	/* Invisible mover — sparkles only, no grenade/orb mesh. */
	orb = G_Spawn ();
	orb->classname = "pb_pocket_orb";
	orb->solid = SOLID_NOT;
	orb->movetype = MOVETYPE_NONE;
	orb->svflags |= SVF_NOCLIENT;
	orb->takedamage = DAMAGE_NO;
	orb->s.modelindex = 0;
	orb->s.effects = 0;
	orb->owner = human;
	orb->count = recall ? 1 : 0;
	orb->style = slot & 7;
	orb->wait = PB_POCKET_FX_TIME;
	orb->timestamp = level.time;
	VectorCopy (from, orb->pos1);
	VectorCopy (to, orb->pos2);
	VectorCopy (from, orb->s.origin);

	beam = G_Spawn ();
	beam->classname = "pb_pocket_beam";
	beam->solid = SOLID_NOT;
	beam->movetype = MOVETYPE_NONE;
	beam->owner = orb;
	beam->s.renderfx |= RF_BEAM | RF_TRANSLUCENT;
	beam->s.modelindex = 1;
	beam->s.frame = 3;
	beam->s.skinnum = 0xd0d1d2d3;
	PocketBotPocketFxWaistPoint (human, beam->s.origin);
	VectorCopy (from, beam->s.old_origin);
	gi.linkentity (beam);

	orb->teamchain = beam;
	orb->think = PocketBotPocketFxOrbThink;
	orb->nextthink = level.time + FRAMETIME;
}

static void PocketBotStowOne (edict_t *bot, qboolean fx)
{
	edict_t	*human;
	vec3_t	from;
	vec3_t	to;
	int		slot;

	if (!bot || (bot->flags & FL_POCKETBOT_ENEMY))
		return;

	human = PocketBotHuman ();
	VectorCopy (bot->s.origin, from);
	slot = (int)(bot - g_edicts);

	bot->flags |= FL_POCKETBOT_STOWED;
	bot->svflags |= SVF_NOCLIENT;
	bot->solid = SOLID_NOT;
	bot->takedamage = DAMAGE_NO;
	bot->movetype = MOVETYPE_NONE;
	bot->enemy = NULL;
	bot->movetarget = NULL;
	bot->goalentity = NULL;
	bot->target_ent = NULL;
	/* Keep a valid think; stowed bots early-out in bot_run via monster_think. */
	bot->think = monster_think;
	bot->nextthink = -1;
	bot->pb_tether_breach_start = 0;
	bot->s.event = 0;
	bot->s.modelindex = 0;
	bot->s.modelindex2 = 0;
	bot->s.effects = 0;
	gi.unlinkentity (bot);

	/* VFX after gameplay hide: sparkles fly bot -> player waist/pocket. */
	if (fx && human && human->inuse)
	{
		from[2] += 16.0f;	/* roughly bot mid-torso */
		PocketBotPocketFxWaistPoint (human, to);
		PocketBotPocketFxStart (from, to, true, slot);
	}
}

void PocketBotOnBotSpawned (edict_t *bot)
{
	if (!PocketBotsEnabled () || !bot || !bot->bot_client)
		return;

	/* Map lasers are traps for Eraser pathing — walk through without damage. */
	bot->flags |= FL_IMMUNE_LASER;

	/* Fresh placement: forget any stale overlap timer from a previous life/map. */
	if (PocketBotOverlapIndex (bot) >= 0)
		pb_overlap_since[PocketBotOverlapIndex (bot)] = 0;

	if (bot->flags & FL_POCKETBOT_CAPTURED)
		return;

	/* Hostile bots never follow the human or enter the pokeball. */
	if ((bot->flags & FL_POCKETBOT_ENEMY) || PocketBotEnemySpawning ())
	{
		bot->flags |= FL_POCKETBOT_ENEMY;
		bot->target_ent = NULL;
		bot->flags &= ~FL_POCKETBOT_STOWED;
		/* spawn_bot arms safety — clear it so dormants aren't immortal statues. */
		bot->takedamage = DAMAGE_YES;
		bot->s.effects &= ~EF_HALF_DAMAGE;
		if (bot->client)
		{
			bot->client->safety_mode = false;
			bot->client->safety_time = 0;
		}
		return;
	}

	/* If the ball currently holds the squad, new bots join the ball. */
	if (!pb_ball_empty)
	{
		PocketBotStowOne (bot, true);
		return;
	}

	PocketBotAssertFollow (bot);
	PocketBotEnforceDeployCaps ();
}

static qboolean PocketBotDeploySpotOk (edict_t *bot, vec3_t spot)
{
	trace_t	tr;
	int		i;
	edict_t	*other;
	vec3_t	end;

	/* Feet in a pool still counts — MASK_PLAYERSOLID traces fall through water. */
	if (gi.pointcontents (spot) & (CONTENTS_SOLID | CONTENTS_LAVA | CONTENTS_SLIME | CONTENTS_WATER))
		return false;
	if (PocketBotOriginSubmerged (spot))
		return false;

	/* Must have ground under the feet (not floating / in ceiling). */
	VectorCopy (spot, end);
	end[2] -= 64.0f;
	tr = gi.trace (spot, bot->mins, bot->maxs, end, bot, MASK_PLAYERSOLID);
	if (tr.allsolid || tr.startsolid)
		return false;
	if (tr.fraction >= 1.0f)
		return false;

	/* Keep clear of other living players / out bots. */
	for (i = 0; i < num_players; i++)
	{
		vec3_t	delta;
		float	dist;

		other = players[i];
		if (!other || !other->inuse || other == bot)
			continue;
		if (other->flags & FL_POCKETBOT_STOWED)
			continue;
		if (other->solid == SOLID_NOT || other->health <= 0)
			continue;

		VectorSubtract (other->s.origin, spot, delta);
		dist = VectorLength (delta);
		if (dist < 64.0f)
			return false;
	}

	return true;
}

/*
 * Search the ring around center for a validated spot.
 * pass 0 additionally requires a clear world-geometry path from center to the
 * spot (no placing a bot behind a wall); pass 1 relaxes that.
 * los_ent is the entity ignored during the LOS trace (usually the human, or bot).
 * Returns false when nothing qualified (out untouched).
 */
static qboolean PocketBotPickDeploySpotAt (edict_t *bot, vec3_t center, float yaw,
	edict_t *los_ent, int slot, vec3_t out)
{
	vec3_t	spot, start;
	float	ang, radius;
	int		attempt, pass;
	trace_t	tr;

	VectorCopy (center, start);
	start[2] += 8.0f;

	VectorSet (bot->mins, -16, -16, -24);
	VectorSet (bot->maxs, 16, 16, 32);

	for (pass = 0; pass < 2; pass++)
	{
		for (attempt = 0; attempt < 16; attempt++)
		{
			ang = (yaw + (slot * 45.0f) + (attempt * 22.5f)) * ((float)M_PI / 180.0f);
			radius = 56.0f + (attempt * 12.0f) + ((slot & 3) * 8.0f);

			spot[0] = start[0] + (float)cos (ang) * radius;
			spot[1] = start[1] + (float)sin (ang) * radius;
			spot[2] = start[2];

			/* Drop to floor from above. */
			tr = gi.trace (spot, bot->mins, bot->maxs, spot, bot, MASK_PLAYERSOLID);
			if (tr.startsolid || tr.allsolid)
			{
				spot[2] = center[2] + 24.0f;
				tr = gi.trace (spot, bot->mins, bot->maxs, spot, bot, MASK_PLAYERSOLID);
				if (tr.startsolid || tr.allsolid)
					continue;
			}

			if (!PocketBotDeploySpotOk (bot, spot))
				continue;

			if (pass == 0)
			{
				tr = gi.trace (center, bot->mins, bot->maxs, spot,
					los_ent ? los_ent : bot, MASK_SOLID);
				if (tr.startsolid || tr.allsolid || tr.fraction < 1.0f)
					continue;
			}

			VectorCopy (spot, out);
			return true;
		}
	}

	return false;
}

static qboolean PocketBotPickDeploySpotEx (edict_t *bot, edict_t *human, int slot, vec3_t out)
{
	return PocketBotPickDeploySpotAt (bot, human->s.origin, human->s.angles[YAW],
		human, slot, out);
}

qboolean PocketBotOriginSubmerged (vec3_t origin)
{
	vec3_t	p;

	if (!origin)
		return false;
	VectorCopy (origin, p);
	p[2] += 16.0f;
	if (gi.pointcontents (p) & MASK_WATER)
		return true;
	p[2] += 16.0f;
	if (gi.pointcontents (p) & MASK_WATER)
		return true;
	return false;
}

qboolean PocketBotFindClearSpotNearOrigin (edict_t *bot, vec3_t center, int slot, vec3_t out)
{
	if (!PocketBotsEnabled () || !bot || !center || !out)
		return false;
	return PocketBotPickDeploySpotAt (bot, center, 0.0f, bot, slot, out);
}

static void PocketBotPickDeploySpot (edict_t *bot, edict_t *human, int slot, vec3_t out)
{
	vec3_t	fwd, right, up, spot;

	if (PocketBotPickDeploySpotEx (bot, human, slot, out))
		return;

	/* Fallback: slightly behind/ beside player, still no KillBox. */
	AngleVectors (human->s.angles, fwd, right, up);
	VectorMA (human->s.origin, -40.0f, fwd, spot);
	VectorMA (spot, (float)((slot & 1) ? 32 : -32), right, spot);
	spot[2] = human->s.origin[2];
	VectorCopy (spot, out);
}

/*
============
PocketBotFindClearSpotNearHuman

Public wrapper used by spawn code: validated floor spot beside the human that
is clear of every living player / bot. Returns false if there is no human or no
spot qualified.
============
*/
qboolean PocketBotFindClearSpotNearHuman (edict_t *bot, vec3_t out)
{
	edict_t	*human;

	if (!PocketBotsEnabled () || !bot)
		return false;

	human = PocketBotHuman ();
	if (!human || human == bot)
		return false;

	return PocketBotPickDeploySpotEx (bot, human, (int)(bot - g_edicts), out);
}

/*
============
PocketBot overlap resolver

Players/bots never overlap through normal movement (they clip each other), so
any bbox overlap is a spawn/teleport accident. When it happens everyone is
jammed (Pmove starts inside a solid), so move the *bot* beside the human using
the deploy-spot logic. The human is never moved or telefragged.
============
*/
#define PB_OVERLAP_XY		30.0f	/* hulls are 32 wide; < 32 = penetrating */
#define PB_OVERLAP_Z		50.0f	/* hulls are 56 tall; standing on a head is ~56 */
#define PB_OVERLAP_HOLD		0.5f	/* seconds of continuous overlap before acting */

static edict_t *PocketBotOverlappingPlayer (edict_t *bot)
{
	int		i;
	edict_t	*other;

	for (i = 0; i < num_players; i++)
	{
		other = players[i];
		if (!other || other == bot || !other->inuse)
			continue;
		if (other->flags & (FL_POCKETBOT_STOWED | FL_POCKETBOT_CAPTURED))
			continue;
		if (other->health <= 0 || other->solid == SOLID_NOT)
			continue;
		if (other->movetype == MOVETYPE_NOCLIP)
			continue;

		if (fabs (other->s.origin[0] - bot->s.origin[0]) < PB_OVERLAP_XY
			&& fabs (other->s.origin[1] - bot->s.origin[1]) < PB_OVERLAP_XY
			&& fabs (other->s.origin[2] - bot->s.origin[2]) < PB_OVERLAP_Z)
			return other;
	}
	return NULL;
}

static qboolean PocketBotRelocateBot (edict_t *bot, edict_t *human)
{
	vec3_t	spot;

	if (!PocketBotPickDeploySpotEx (bot, human, (int)(bot - g_edicts), spot))
		return false;

	gi.unlinkentity (bot);
	VectorCopy (spot, bot->s.origin);
	VectorCopy (spot, bot->s.old_origin);
	VectorClear (bot->velocity);
	bot->groundentity = NULL;
	if (bot->client)
	{
		bot->client->ps.pmove.origin[0] = spot[0] * 8;
		bot->client->ps.pmove.origin[1] = spot[1] * 8;
		bot->client->ps.pmove.origin[2] = spot[2] * 8;
	}
	gi.linkentity (bot);
	return true;
}

/* Immediate check right after a bot is placed (spawn_bot / respawn_bot). */
qboolean PocketBotSpawnClearOfPlayers (edict_t *bot)
{
	edict_t	*human;

	if (!PocketBotsEnabled () || !bot || !bot->inuse || !bot->bot_client)
		return false;
	if (bot->flags & (FL_POCKETBOT_STOWED | FL_POCKETBOT_CAPTURED))
		return false;
	/* Hostiles are relocated to exits by pb_enemy — never pull them to the human. */
	if ((bot->flags & FL_POCKETBOT_ENEMY) || PocketBotEnemySpawning ())
		return false;
	if (!PocketBotOverlappingPlayer (bot))
		return false;

	human = PocketBotHuman ();
	if (!human || human == bot)
		return false;

	if (!PocketBotRelocateBot (bot, human))
		return false;

	gi.dprintf ("PocketBot: moved %s off an occupied spawn spot\n",
		bot->client ? bot->client->pers.netname : "bot");
	return true;
}

/* Runtime safety net, called from PocketBotTetherUpdate every bot think. */
static void PocketBotUnstickUpdate (edict_t *bot)
{
	int		idx;
	edict_t	*human;
	edict_t	*other;

	idx = PocketBotOverlapIndex (bot);
	if (idx < 0)
		return;

	if (level.intermissiontime || bot->health <= 0
		|| (bot->flags & (FL_POCKETBOT_STOWED | FL_POCKETBOT_CAPTURED)))
	{
		pb_overlap_since[idx] = 0;
		return;
	}

	other = PocketBotOverlappingPlayer (bot);
	if (!other)
	{
		pb_overlap_since[idx] = 0;
		return;
	}

	human = PocketBotHuman ();

	/* Overlapping the human shoves them (Pmove) — resolve immediately.
	   Bot-vs-bot can wait a beat so we don't thrash on crowded deploys.
	   Enemies don't wait: a pile inside the exit brush never starts moving,
	   which looks like they never woke. */
	if (!(human && other == human) && !(bot->flags & FL_POCKETBOT_ENEMY))
	{
		if (pb_overlap_since[idx] <= 0 || pb_overlap_since[idx] > level.time)
		{
			pb_overlap_since[idx] = level.time;
			return;
		}
		if (level.time - pb_overlap_since[idx] < PB_OVERLAP_HOLD)
			return;
	}

	/* Enemies unstick back to their exit tether, never to the human.
	   If the pack is already awake, wake this straggler too (overlap teleports
	   can leave one bot parked alone still dormant). */
	if (bot->flags & FL_POCKETBOT_ENEMY)
	{
		if (bot->flags & FL_POCKETBOT_DORMANT)
			PocketBotEnemyWake (bot);
		PocketBotBreachTeleport (bot);
		pb_overlap_since[idx] = 0;
		return;
	}

	if (!human || human == bot)
		return;

	if (PocketBotRelocateBot (bot, human))
	{
		pb_overlap_since[idx] = 0;
		gi.dprintf ("PocketBot: unstuck %s (was overlapping another player)\n",
			bot->client ? bot->client->pers.netname : "bot");
	}
}

static void PocketBotDeployOne (edict_t *bot, edict_t *human, int slot, qboolean fx)
{
	vec3_t	spot;
	float	safe;

	if (!bot || !human || !bot->inuse || !human->inuse)
		return;
	if (!PocketBotDeployHasRoom (bot))
		return;

	PocketBotPickDeploySpot (bot, human, slot, spot);

	bot->flags &= ~FL_POCKETBOT_STOWED;
	bot->svflags &= ~SVF_NOCLIENT;
	bot->solid = SOLID_BBOX;
	bot->movetype = MOVETYPE_WALK;
	bot->deadflag = DEAD_NO;
	/* Keep HP from before stow (strategic with rescue lives); only refill if dead. */
	if (bot->health < 1)
	{
		bot->health = bot->max_health;
		if (bot->health < 1)
			bot->health = 100;
	}

	VectorSet (bot->mins, -16, -16, -24);
	VectorSet (bot->maxs, 16, 16, 32);

	bot->s.modelindex = MAX_MODELS - 1;
	bot->s.modelindex2 = MAX_MODELS - 1;
	bot->s.skinnum = bot - g_edicts - 1;
	bot->s.frame = 0;

	VectorCopy (spot, bot->s.origin);
	VectorCopy (spot, bot->s.old_origin);
	VectorCopy (human->s.angles, bot->s.angles);
	bot->viewheight = 22;
	bot->enemy = NULL;
	bot->movetarget = NULL;
	bot->goalentity = NULL;
	bot->target_ent = human;

	/* Invulnerable briefly — do NOT KillBox (that telefrags squadmates). */
	safe = PB_DEPLOY_SAFE_TIME;
	if (safety_time && safety_time->value > 0)
		safe = safety_time->value;
	bot->takedamage = DAMAGE_NO;
	if (bot->client)
	{
		bot->client->safety_mode = true;
		bot->client->safety_time = level.time + safe;
		bot->client->ps.stats[STAT_LITHIUM_MODE] = CS_SAFETY;
	}

	bot->monsterinfo.stand = bot_run;
	bot->monsterinfo.walk = bot_run;
	bot->monsterinfo.run = bot_run;
	bot->monsterinfo.attack = bot_run;
	/* Must use monster_think (not bare bot_run): it rate-limits to one
	   100ms Pmove per server frame via last_think_time. Bare bot_run was
	   over-stepping and causing twitch / floaty jumps. */
	bot->think = monster_think;
	bot->nextthink = level.time + FRAMETIME;
	bot->last_think_time = 0;
	bot->pb_tether_breach_start = 0;

	/* Quiet path for map-carry / mass deploy — teleport+sparkles desync the
	   client when 10+ bots appear in the same few frames. */
	if (fx)
		bot->s.event = EV_PLAYER_TELEPORT;
	else
		bot->s.event = 0;
	gi.linkentity (bot);

	if (fx)
	{
		vec3_t	from;
		vec3_t	dest;

		PocketBotPocketFxWaistPoint (human, from);
		VectorCopy (spot, dest);
		dest[2] += 16.0f;
		PocketBotPocketFxStart (from, dest, false, slot);
	}
}

static void PocketBotDeployThink (edict_t *self)
{
	edict_t	*bot;
	edict_t	*human;

	bot = self->enemy;
	human = self->owner;
	if (bot && bot->inuse && (bot->flags & FL_POCKETBOT_STOWED) && human && human->inuse)
		PocketBotDeployOne (bot, human, self->count, true);

	G_FreeEdict (self);
}

void PocketBotTetherUpdate (edict_t *bot)
{
	edict_t	*human;
	float	dist;
	float	radius;
	float	limit;
	vec3_t	delta;

	if (!PocketBotsEnabled () || !bot || !bot->bot_client)
		return;
	if (bot->flags & FL_POCKETBOT_STOWED)
		return;

	/* Independent of leash/ball state: never stay jammed inside the human. */
	PocketBotUnstickUpdate (bot);

	if (bot->flags & FL_POCKETBOT_ENEMY)
	{
		if (bot->health <= 0)
			return;
		/* Asleep until the player enters tether — stay put. */
		if (bot->flags & FL_POCKETBOT_DORMANT)
		{
			bot->target_ent = NULL;
			bot->pb_tether_breach_start = 0;
			return;
		}
		bot->target_ent = NULL;
		radius = PocketBotTetherRadius (bot);
		VectorSubtract (bot->s.origin, bot->pb_tether_anchor, delta);
		dist = VectorLength (delta);
		limit = pb_tether_breach_time ? pb_tether_breach_time->value : 0;
		if (limit <= 0)
		{
			bot->pb_tether_breach_start = 0;
			return;
		}
		if (dist <= radius)
		{
			bot->pb_tether_breach_start = 0;
			return;
		}
		if (bot->pb_tether_breach_start <= 0)
			bot->pb_tether_breach_start = level.time;
		else if (level.time - bot->pb_tether_breach_start >= limit)
		{
			PocketBotBreachTeleport (bot);
			bot->pb_tether_breach_start = 0;
		}
		return;
	}

	if (!pb_ball_empty)
		return;
	if (bot->health <= 0)
		return;

	human = PocketBotHuman ();
	if (!human)
		return;

	/* Always keep companions on follow while out of the ball. */
	if (bot->target_ent != human)
		bot->target_ent = human;

	radius = PocketBotTetherRadius (bot);
	dist = entdist (bot, human);
	limit = pb_tether_breach_time ? pb_tether_breach_time->value : 0;

	/* 0 = teleport-on-breach disabled. */
	if (limit <= 0)
	{
		bot->pb_tether_breach_start = 0;
		return;
	}

	if (dist <= radius)
	{
		bot->pb_tether_breach_start = 0;
		return;
	}

	/* Start / continue breach timer (dedicated field — not edict->wait). */
	if (bot->pb_tether_breach_start <= 0)
		bot->pb_tether_breach_start = level.time;
	else if (level.time - bot->pb_tether_breach_start >= limit)
	{
		PocketBotBreachTeleport (bot);
		bot->pb_tether_breach_start = 0;
	}

	(void)pb_tether_policy;
}

void PocketBotBreachTeleport (edict_t *bot)
{
	edict_t	*human;
	vec3_t	spot;

	if (!bot || !bot->inuse || !bot->bot_client)
		return;

	if (bot->flags & FL_POCKETBOT_ENEMY)
	{
		/* No EV_PLAYER_TELEPORT — waking a pack of 20 with teleport particles
		   desyncs the client (CL_ParseTEnt: bad type). */
		if (PocketBotFindClearSpotNearOrigin (bot, bot->pb_tether_anchor,
			(int)(bot - g_edicts), spot))
		{
			gi.unlinkentity (bot);
			VectorCopy (spot, bot->s.origin);
			VectorCopy (spot, bot->s.old_origin);
			VectorClear (bot->velocity);
			bot->groundentity = NULL;
			if (bot->client)
			{
				bot->client->ps.pmove.origin[0] = spot[0] * 8;
				bot->client->ps.pmove.origin[1] = spot[1] * 8;
				bot->client->ps.pmove.origin[2] = spot[2] * 8;
			}
			bot->s.event = 0;
			gi.linkentity (bot);
		}
		else
		{
			gi.unlinkentity (bot);
			VectorCopy (bot->pb_tether_anchor, bot->s.origin);
			bot->s.origin[2] += 8.0f;
			VectorCopy (bot->s.origin, bot->s.old_origin);
			VectorClear (bot->velocity);
			if (bot->client)
			{
				bot->client->ps.pmove.origin[0] = bot->s.origin[0] * 8;
				bot->client->ps.pmove.origin[1] = bot->s.origin[1] * 8;
				bot->client->ps.pmove.origin[2] = bot->s.origin[2] * 8;
			}
			bot->s.event = 0;
			gi.linkentity (bot);
		}
		if (!(bot->flags & FL_POCKETBOT_DORMANT))
			gi.dprintf ("PocketBot: enemy tether recall %s\n",
				bot->client ? bot->client->pers.netname : "bot");
		return;
	}

	human = PocketBotHuman ();
	if (!human)
		return;

	PocketBotDeployOne (bot, human, 0, true);
	gi.dprintf ("PocketBot: tether recall %s\n",
		bot->client ? bot->client->pers.netname : "bot");
}

void PocketBotBreachRecall (edict_t *bot)
{
	/* Future: auto-stow into pokeball. */
	(void)bot;
}

static void PocketBotPrintLeash (edict_t *ent)
{
	char	msg[80];

	Com_sprintf (msg, sizeof(msg), "Bot tether: level %d  (%.0f units)",
		PocketBotTetherLevel (), PocketBotTetherRadius (NULL));
	gi.centerprintf (ent, "%s", msg);
}

/*
============
PocketBotShowLeashRing

Flash a ground-hugging sparkle circle at the current tether radius when the
player taps F7/F8. Spamming reuses one controller per player.
============
*/
static int PocketBotLeashRingSegCount (float radius)
{
	int	n;

	if (radius < 50.0f)
		radius = 50.0f;
	n = (int)((2.0 * M_PI * (double)radius) / (double)PB_LEASH_FX_ARC_SPACING + 0.5);
	if (n < PB_LEASH_FX_SEGS_MIN)
		n = PB_LEASH_FX_SEGS_MIN;
	if (n > PB_LEASH_FX_SEGS_MAX)
		n = PB_LEASH_FX_SEGS_MAX;
	return n;
}

static void PocketBotLeashRingFloorPoint (edict_t *ent, vec3_t center, float radius,
	float ang, vec3_t out)
{
	vec3_t	start;
	vec3_t	end;
	trace_t	tr;

	start[0] = center[0] + (float)cos (ang) * radius;
	start[1] = center[1] + (float)sin (ang) * radius;
	start[2] = ent->s.origin[2] + 48.0f;
	end[0] = start[0];
	end[1] = start[1];
	end[2] = start[2] - 512.0f;
	tr = gi.trace (start, NULL, NULL, end, ent, MASK_SOLID);
	VectorCopy (tr.endpos, out);
	out[2] += PB_LEASH_FX_LIFT;
}

static void PocketBotFreeOwnedLeashRing (edict_t *owner)
{
	int		i;
	edict_t	*e;

	for (i = 1; i < globals.num_edicts; i++)
	{
		e = &g_edicts[i];
		if (!e->inuse || !e->classname)
			continue;
		if (strcmp (e->classname, "pb_leash_ring") != 0)
			continue;
		if (e->owner != owner)
			continue;
		G_FreeEdict (e);
		return;
	}
}

static void PocketBotLeashRingThink (edict_t *ctrl)
{
	edict_t	*ent;
	float	radius;
	float	step;
	float	arc;
	int		i;
	int		n;
	int		spark_count;
	vec3_t	center;
	vec3_t	start;
	vec3_t	end;
	vec3_t	up;
	vec3_t	pts[PB_LEASH_FX_SEGS_MAX];
	trace_t	tr;

	ent = ctrl->owner;
	if (!ent || !ent->inuse || !ent->client || level.time >= ctrl->timestamp)
	{
		G_FreeEdict (ctrl);
		return;
	}

	radius = ctrl->wait;
	if (radius < 50.0f)
		radius = 50.0f;

	VectorCopy (ent->s.origin, start);
	VectorCopy (ent->s.origin, end);
	end[2] -= 384.0f;
	tr = gi.trace (start, NULL, NULL, end, ent, MASK_SOLID);
	VectorCopy (tr.endpos, center);
	center[2] += PB_LEASH_FX_LIFT;
	VectorCopy (center, ctrl->s.origin);

	/* More samples on longer leashes so the circle stays continuous. */
	VectorSet (up, 0, 0, 1);
	n = PocketBotLeashRingSegCount (radius);
	step = (float)(2.0 * M_PI / (double)n);
	arc = (float)(2.0 * M_PI * (double)radius / (double)n);
	spark_count = PB_LEASH_FX_SPARK_COUNT;
	if (arc > PB_LEASH_FX_ARC_SPACING * 1.25f)
		spark_count = PB_LEASH_FX_SPARK_COUNT_FAR;
	for (i = 0; i < n; i++)
	{
		PocketBotLeashRingFloorPoint (ent, center, radius, step * (float)i, pts[i]);
		/* force=true: leash viz must not be eaten by the soft sparkle budget. */
		PocketBotPocketFxSparkle (pts[i], up, spark_count, PB_FX_COLOR_BLUE, true);
		if ((i & 1) == 0)
			PocketBotPocketFxSparkle (pts[i], up, spark_count / 2, PB_FX_COLOR_WHITE, true);
	}

	ctrl->count++;
	ctrl->nextthink = level.time + FRAMETIME;
}

static void PocketBotShowLeashRing (edict_t *ent)
{
	float	radius;
	edict_t	*ctrl;

	if (!ent || !ent->inuse || !ent->client)
		return;

	radius = PocketBotTetherRadius (NULL);
	if (radius < 50.0f)
		radius = 50.0f;

	PocketBotFreeOwnedLeashRing (ent);

	ctrl = G_Spawn ();
	ctrl->classname = "pb_leash_ring";
	ctrl->solid = SOLID_NOT;
	ctrl->movetype = MOVETYPE_NONE;
	ctrl->svflags |= SVF_NOCLIENT;
	ctrl->takedamage = DAMAGE_NO;
	ctrl->s.modelindex = 0;
	ctrl->owner = ent;
	ctrl->wait = radius;					/* frozen radius for this flash */
	ctrl->timestamp = level.time + PB_LEASH_FX_TIME;
	ctrl->count = 0;
	ctrl->think = PocketBotLeashRingThink;
	ctrl->nextthink = level.time;
	VectorCopy (ent->s.origin, ctrl->s.origin);

	gi.sound (ent, CHAN_ITEM, gi.soundindex ("misc/menu1.wav"), 0.45f, ATTN_STATIC, 0);
}

void Cmd_PocketBot_LeashUp_f (edict_t *ent)
{
	int	level;
	int	maxl;
	char	buf[32];

	if (!PocketBotsEnabled ())
	{
		gi.cprintf (ent, PRINT_HIGH, "PocketBot tether only works with pocketbots 1\n");
		return;
	}

	level = PocketBotTetherLevel () + 1;
	maxl = (int)pb_leash_max->value;
	if (level > maxl)
		level = maxl;
	Com_sprintf (buf, sizeof(buf), "%d", level);
	gi.cvar_set ("pb_leash_level", buf);
	PocketBotPrintLeash (ent);
	PocketBotShowLeashRing (ent);
}

void Cmd_PocketBot_LeashDown_f (edict_t *ent)
{
	int	level;
	int	minl;
	char	buf[32];

	if (!PocketBotsEnabled ())
	{
		gi.cprintf (ent, PRINT_HIGH, "PocketBot tether only works with pocketbots 1\n");
		return;
	}

	level = PocketBotTetherLevel () - 1;
	minl = (int)pb_leash_min->value;
	if (minl < 1)
		minl = 1;
	if (level < minl)
		level = minl;
	Com_sprintf (buf, sizeof(buf), "%d", level);
	gi.cvar_set ("pb_leash_level", buf);
	PocketBotPrintLeash (ent);
	PocketBotShowLeashRing (ent);
}

/* filter: 0 = any, 1 = rescue only, 2 = companion (non-rescue) only */
#define PB_FILTER_ANY			0
#define PB_FILTER_RESCUE		1
#define PB_FILTER_COMPANION		2

/*
============
PocketBotCountPocketed / PocketBotUpdateHud

Companions vs rescues currently in the pokeball (FL_POCKETBOT_STOWED).
============
*/
void PocketBotCountPocketed (int *companions, int *rescues)
{
	int		i;
	int		c = 0;
	int		r = 0;
	edict_t	*bot;

	for (i = 0; i < num_players; i++)
	{
		bot = players[i];
		if (!bot || !bot->inuse || !bot->bot_client)
			continue;
		if (!(bot->flags & FL_POCKETBOT_STOWED))
			continue;
		if (bot->flags & FL_POCKETBOT_ENEMY)
			continue;
		if (bot->flags & FL_POCKETBOT_RESCUE)
			r++;
		else
			c++;
	}
	if (companions)
		*companions = c;
	if (rescues)
		*rescues = r;
}

void PocketBotUpdateHud (edict_t *ent)
{
	int	c;
	int	r;

	if (!ent || !ent->client || ent->bot_client)
		return;

	if (!PocketBotsEnabled ())
	{
		ent->client->ps.stats[STAT_PB_COMPANIONS] = 0;
		ent->client->ps.stats[STAT_PB_RESCUES] = 0;
		return;
	}

	PocketBotCountPocketed (&c, &r);
	ent->client->ps.stats[STAT_PB_COMPANIONS] = c;
	ent->client->ps.stats[STAT_PB_RESCUES] = r;
}

void PocketBotAnnouncePocket (edict_t *ent, const char *action)
{
	int		c;
	int		r;
	char	msg[96];

	if (!ent || !ent->client)
		return;

	PocketBotCountPocketed (&c, &r);
	if (action && action[0])
		Com_sprintf (msg, sizeof(msg), "%s\nPocket  squad %d  rescue %d", action, c, r);
	else
		Com_sprintf (msg, sizeof(msg), "Pocket  squad %d  rescue %d", c, r);
	gi.centerprintf (ent, "%s", msg);
}

void PocketBotRefreshBallEmpty (void)
{
	int		i;
	edict_t	*bot;

	for (i = 0; i < num_players; i++)
	{
		bot = players[i];
		if (!bot || !bot->inuse || !bot->bot_client)
			continue;
		if (bot->flags & FL_POCKETBOT_CAPTURED)
			continue;
		if (bot->flags & FL_POCKETBOT_ENEMY)
			continue;
		if (bot->flags & FL_POCKETBOT_STOWED)
		{
			pb_ball_empty = false;
			return;
		}
	}
	pb_ball_empty = true;
}

void PocketBotForceStow (edict_t *bot)
{
	if (!bot || !bot->inuse || !bot->bot_client)
		return;
	/* Quiet: map-carry / bulk paths must not flood TE_LASER_SPARKS. */
	PocketBotStowOne (bot, false);
	PocketBotRefreshBallEmpty ();
}

void PocketBotForceDeploy (edict_t *bot)
{
	edict_t	*human;

	if (!bot || !bot->inuse || !bot->bot_client)
		return;
	if (!PocketBotDeployHasRoom (bot))
		return;

	human = PocketBotHuman ();
	if (human)
	{
		/* Unique ring slot per edict — map-carry used to pass 0 for everyone
		   and stack the whole squad inside the player (forward shove).
		   Quiet FX: bulk map entry must not spam teleport/sparkles. */
		PocketBotDeployOne (bot, human, (int)(bot - g_edicts), false);
		PocketBotRefreshBallEmpty ();
		return;
	}

	/* No human yet — undo any stow from OnBotSpawned and leave at spawn point. */
	bot->flags &= ~FL_POCKETBOT_STOWED;
	bot->svflags &= ~SVF_NOCLIENT;
	bot->solid = SOLID_BBOX;
	bot->movetype = MOVETYPE_WALK;
	bot->s.modelindex = MAX_MODELS - 1;
	bot->s.modelindex2 = MAX_MODELS - 1;
	bot->s.skinnum = bot - g_edicts - 1;
	bot->think = monster_think;
	bot->nextthink = level.time + FRAMETIME;
	bot->last_think_time = 0;
	bot->pb_tether_breach_start = 0;
	gi.linkentity (bot);
	PocketBotRefreshBallEmpty ();
	PocketBotEnforceDeployCaps ();
}

static qboolean PocketBotMatchesFilter (edict_t *bot, int filter)
{
	if (!bot || !bot->inuse || !bot->bot_client)
		return false;
	if (bot->flags & FL_POCKETBOT_CAPTURED)
		return false;
	if (bot->flags & FL_POCKETBOT_ENEMY)
		return false;
	if (filter == PB_FILTER_RESCUE)
		return !!(bot->flags & FL_POCKETBOT_RESCUE);
	if (filter == PB_FILTER_COMPANION)
		return !(bot->flags & FL_POCKETBOT_RESCUE);
	return true;
}

static int PocketBotDeployCap (int filter)
{
	int	cap;

	if (filter == PB_FILTER_RESCUE)
		cap = pb_max_deployed_rescue ? (int)pb_max_deployed_rescue->value : 0;
	else if (filter == PB_FILTER_COMPANION)
		cap = pb_max_deployed_squad ? (int)pb_max_deployed_squad->value : 0;
	else
		return 0;
	if (cap < 0)
		cap = 0;
	return cap;
}

static qboolean PocketBotDeployHasRoom (edict_t *bot)
{
	int	filter;
	int	cap;

	if (!bot || !bot->bot_client)
		return false;
	/* Already out: deploying again is a no-op for the cap check. */
	if (PocketBotBotIsOut (bot))
		return true;
	filter = (bot->flags & FL_POCKETBOT_RESCUE) ? PB_FILTER_RESCUE : PB_FILTER_COMPANION;
	cap = PocketBotDeployCap (filter);
	if (cap <= 0)
		return true;
	return PocketBotCountOut (filter) < cap;
}

static void PocketBotTrimDeployed (int filter)
{
	int		cap;
	int		i;
	edict_t	*bot;

	cap = PocketBotDeployCap (filter);
	if (cap <= 0)
		return;

	while (PocketBotCountOut (filter) > cap)
	{
		bot = NULL;
		for (i = num_players - 1; i >= 0; i--)
		{
			if (!PocketBotBotIsOut (players[i]))
				continue;
			if (!PocketBotMatchesFilter (players[i], filter))
				continue;
			bot = players[i];
			break;
		}
		if (!bot)
			break;
		PocketBotStowOne (bot, false);
	}
}

void PocketBotEnforceDeployCaps (void)
{
	if (!PocketBotsEnabled ())
		return;
	PocketBotTrimDeployed (PB_FILTER_COMPANION);
	PocketBotTrimDeployed (PB_FILTER_RESCUE);
	PocketBotRefreshBallEmpty ();
}

static edict_t *PocketBotResolveHuman (edict_t *ent)
{
	edict_t	*human;

	human = ent;
	if (!human || human->bot_client)
		human = PocketBotHuman ();
	return human;
}

static void PocketBotProtectHuman (edict_t *human, float extra)
{
	float	protect;

	if (!human || !human->inuse)
		return;
	protect = PB_DEPLOY_SAFE_TIME + extra;
	human->takedamage = DAMAGE_NO;
	if (human->client)
	{
		human->client->safety_mode = true;
		human->client->safety_time = level.time + protect;
		human->client->ps.stats[STAT_LITHIUM_MODE] = CS_SAFETY;
	}
}

static int PocketBotCountOut (int filter)
{
	int		i;
	int		n = 0;

	for (i = 0; i < num_players; i++)
	{
		if (!PocketBotBotIsOut (players[i]))
			continue;
		if (!PocketBotMatchesFilter (players[i], filter))
			continue;
		n++;
	}
	return n;
}

static int PocketBotStowMatching (int filter)
{
	int		i;
	int		count = 0;
	edict_t	*bot;

	for (i = 0; i < num_players; i++)
	{
		bot = players[i];
		if (!PocketBotBotIsOut (bot))
			continue;
		if (!PocketBotMatchesFilter (bot, filter))
			continue;
		/* First recall gets FX; rest stay quiet to avoid TE floods. */
		PocketBotStowOne (bot, count == 0);
		count++;
	}
	if (count > 0)
		pb_ball_empty = false;
	else
		PocketBotRefreshBallEmpty ();
	return count;
}

static int PocketBotDeployMatching (edict_t *human, int filter)
{
	int		i;
	int		count = 0;
	int		pending_squad = 0;
	int		pending_rescue = 0;
	edict_t	*bot;

	if (!human)
		return 0;

	PocketBotProtectHuman (human, 0.5f);

	for (i = 0; i < num_players; i++)
	{
		int	role;
		int	cap;
		int	out;
		int	*pending;

		bot = players[i];
		if (!PocketBotMatchesFilter (bot, filter))
			continue;
		if (!(bot->flags & FL_POCKETBOT_STOWED))
			continue;

		role = (bot->flags & FL_POCKETBOT_RESCUE) ? PB_FILTER_RESCUE : PB_FILTER_COMPANION;
		cap = PocketBotDeployCap (role);
		out = PocketBotCountOut (role);
		pending = (role == PB_FILTER_RESCUE) ? &pending_rescue : &pending_squad;
		if (cap > 0 && (out + *pending) >= cap)
			continue;

		if (count == 0)
		{
			/* Immediate deploy updates CountOut; no pending reservation needed. */
			PocketBotDeployOne (bot, human, count, true);
		}
		else
		{
			edict_t	*deployer;

			deployer = G_Spawn ();
			deployer->classname = "pb_deploy";
			deployer->owner = human;
			deployer->enemy = bot;
			deployer->count = count;
			deployer->think = PocketBotDeployThink;
			deployer->nextthink = level.time + (PB_DEPLOY_STAGGER * count);
			deployer->svflags |= SVF_NOCLIENT;
			(*pending)++;	/* still stowed until DeployThink */
		}
		count++;
	}

	PocketBotRefreshBallEmpty ();
	return count;
}

static void PocketBotToggleFilter (edict_t *ent, int filter, const char *label)
{
	edict_t	*human;
	int		count;
	char	msg[64];

	if (!PocketBotsEnabled ())
	{
		gi.cprintf (ent, PRINT_HIGH, "PocketBot only works with pocketbots 1\n");
		return;
	}

	human = PocketBotResolveHuman (ent);
	if (!human)
	{
		gi.cprintf (ent, PRINT_HIGH, "No player to deploy near\n");
		return;
	}

	if (PocketBotCountOut (filter) > 0)
	{
		count = PocketBotStowMatching (filter);
		if (count == 1)
			Com_sprintf (msg, sizeof(msg), "Recalled 1 %s", label);
		else
			Com_sprintf (msg, sizeof(msg), "Recalled %d %ss", count, label);
	}
	else
	{
		count = PocketBotDeployMatching (human, filter);
		if (count == 0)
			Com_sprintf (msg, sizeof(msg), "No %ss in the pocket", label);
		else if (count == 1)
			Com_sprintf (msg, sizeof(msg), "Deployed 1 %s", label);
		else
			Com_sprintf (msg, sizeof(msg), "Deployed %d %ss", count, label);
	}
	PocketBotAnnouncePocket (ent, msg);
}

static void PocketBotDeployOneFilter (edict_t *ent, int filter, const char *label, qboolean companions_first)
{
	int		i;
	edict_t	*bot;
	edict_t	*human;
	edict_t	*pick = NULL;
	char	msg[64];

	if (!PocketBotsEnabled ())
	{
		gi.cprintf (ent, PRINT_HIGH, "PocketBot only works with pocketbots 1\n");
		return;
	}

	human = PocketBotResolveHuman (ent);
	if (!human)
	{
		gi.cprintf (ent, PRINT_HIGH, "No player to deploy near\n");
		return;
	}

	if (companions_first && filter == PB_FILTER_ANY)
	{
		for (i = 0; i < num_players; i++)
		{
			bot = players[i];
			if (!PocketBotMatchesFilter (bot, PB_FILTER_COMPANION))
				continue;
			if (!(bot->flags & FL_POCKETBOT_STOWED))
				continue;
			pick = bot;
			break;
		}
		if (!pick)
		{
			for (i = 0; i < num_players; i++)
			{
				bot = players[i];
				if (!PocketBotMatchesFilter (bot, PB_FILTER_RESCUE))
					continue;
				if (!(bot->flags & FL_POCKETBOT_STOWED))
					continue;
				pick = bot;
				break;
			}
		}
	}
	else
	{
		for (i = 0; i < num_players; i++)
		{
			bot = players[i];
			if (!PocketBotMatchesFilter (bot, filter))
				continue;
			if (!(bot->flags & FL_POCKETBOT_STOWED))
				continue;
			pick = bot;
			break;
		}
	}

	if (!pick)
	{
		Com_sprintf (msg, sizeof(msg), "No %ss in the pocket", label);
		PocketBotAnnouncePocket (ent, msg);
		return;
	}

	if (!PocketBotDeployHasRoom (pick))
	{
		Com_sprintf (msg, sizeof(msg), "%s deploy cap reached", label);
		PocketBotAnnouncePocket (ent, msg);
		return;
	}

	PocketBotProtectHuman (human, 0.0f);
	PocketBotDeployOne (pick, human, 0, true);
	PocketBotRefreshBallEmpty ();
	Com_sprintf (msg, sizeof(msg), "Deployed 1 %s",
		(pick->flags & FL_POCKETBOT_RESCUE) ? "rescue" : "companion");
	PocketBotAnnouncePocket (ent, msg);
}

void Cmd_PocketBot_DeployOne_f (edict_t *ent)
{
	/* O: one bot, companions first then rescues. */
	PocketBotDeployOneFilter (ent, PB_FILTER_ANY, "bot", true);
}

void Cmd_PocketBot_Rescues_f (edict_t *ent)
{
	PocketBotToggleFilter (ent, PB_FILTER_RESCUE, "rescue");
}

void Cmd_PocketBot_DeployRescue_f (edict_t *ent)
{
	PocketBotDeployOneFilter (ent, PB_FILTER_RESCUE, "rescue", false);
}

void Cmd_PocketBot_Companions_f (edict_t *ent)
{
	PocketBotToggleFilter (ent, PB_FILTER_COMPANION, "companion");
}

void Cmd_PocketBot_DeployCompanion_f (edict_t *ent)
{
	PocketBotDeployOneFilter (ent, PB_FILTER_COMPANION, "companion", false);
}

void Cmd_PocketBot_Pokeball_f (edict_t *ent)
{
	/* Two-state only: any bot out → recall all; else deploy all. */
	PocketBotToggleFilter (ent, PB_FILTER_ANY, "bot");
}
