#include "g_local.h"
#include "pb_crate.h"
#include "p_trail.h"
#include "m_player.h"
#include "bot_procs.h"

cvar_t	*pb_cratedm;
cvar_t	*pb_crate_min;

#define CRATE_CLIENTS	256

static char		crate_skin[CRATE_CLIENTS][16];
static float	crate_hold[CRATE_CLIENTS];
static float	crate_join[CRATE_CLIENTS];
static float	crate_plant_until[CRATE_CLIENTS];
static float	crate_fight_until[CRATE_CLIENTS];
static edict_t	*crate_goal[CRATE_CLIENTS];

static int CrateSlot (edict_t *ent)
{
	int	slot;

	if (!ent)
		return -1;
	slot = (int)(ent - g_edicts - 1);
	if (slot < 0 || slot >= CRATE_CLIENTS)
		return -1;
	return slot;
}

void CrateDMInit (void)
{
	pb_cratedm = gi.cvar ("pb_cratedm", "0", 0);
	pb_crate_min = gi.cvar ("pb_crate_min", "24", 0);
}

qboolean CrateDMEnabled (void)
{
	return pb_cratedm && pb_cratedm->value != 0;
}

static qboolean CrateDMOriginalMap (void)
{
	return level.mapname[0] && !strncmp (level.mapname, "cratedm", 7);
}

void CrateDMLevelStart (void)
{
	memset (crate_skin, 0, sizeof (crate_skin));
	memset (crate_hold, 0, sizeof (crate_hold));
	memset (crate_join, 0, sizeof (crate_join));
	memset (crate_plant_until, 0, sizeof (crate_plant_until));
	memset (crate_fight_until, 0, sizeof (crate_fight_until));
	memset (crate_goal, 0, sizeof (crate_goal));
}

static const char *CrateSkinFor (edict_t *ent)
{
	int	slot;

	slot = CrateSlot (ent);
	if (slot < 0)
		return "crate/crate";
	if (!crate_skin[slot][0])
		Com_strcpy (crate_skin[slot], sizeof (crate_skin[slot]),
			(rand () & 1) ? "crate/crate" : "crate/box");
	return crate_skin[slot];
}

void CrateDMApplySkin (edict_t *ent)
{
	const char	*skin;
	int			slot;

	if (!CrateDMEnabled () || !ent || !ent->client)
		return;
	slot = CrateSlot (ent);
	if (slot < 0)
		return;
	skin = CrateSkinFor (ent);
	Info_SetValueForKey (ent->client->pers.userinfo, "skin", (char *)skin);
	gi.configstring (CS_PLAYERSKINS + slot, va ("%s\\%s", ent->client->pers.netname, skin));
}

static qboolean CrateDMBusy (edict_t *ent)
{
	vec3_t	flat;

	if (!ent || !ent->client || ent->health <= 0)
		return false;
	VectorCopy (ent->velocity, flat);
	flat[2] = 0;
	if (VectorLength (flat) > 80)
		return true;
	if (ent->client->buttons & BUTTON_ATTACK)
		return true;
	if (ent->client->weaponstate == WEAPON_FIRING)
		return true;
	if (ent->last_fire > level.time - 0.35)
		return true;
	return false;
}

void CrateDMFrame (void)
{
	int		i;
	edict_t	*ent;

	if (!CrateDMEnabled ())
		return;
	for (i = 1; i <= game.maxclients && i < CRATE_CLIENTS; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client || ent->health <= 0)
			continue;
		if (CrateDMBusy (ent))
			crate_hold[i - 1] = level.time + 1.25f;
		/* A stopped crate should not be given away by the gun model. */
		if (!CrateDMBusy (ent))
			ent->s.modelindex2 = 0;
	}
}

qboolean CrateDMTargetNoticeable (edict_t *self, edict_t *targ)
{
	int	slot;

	if (!CrateDMEnabled () || !targ || !targ->client)
		return true;
	slot = CrateSlot (targ);
	if (slot < 0)
		return true;
	/* Standing on someone is not camouflage. */
	if (self && entdist (self, targ) < 96)
		return true;
	return level.time < crate_hold[slot];
}

static edict_t *CratePickNode (edict_t *self)
{
	edict_t	*ent;
	edict_t	*pick;
	edict_t	*near_crate;
	int		i;
	int		seen;
	int		want;

	pick = NULL;
	near_crate = NULL;
	seen = 0;
	for (i = 1, ent = g_edicts + 1; i < globals.num_edicts; i++, ent++)
	{
		if (!ent->inuse || !ent->classname)
			continue;
		if (!strcmp (ent->classname, "pb_crate") && (!near_crate || random () < 0.35f))
			near_crate = ent;
	}
	want = 1 + (rand () % 8);
	for (i = 1, ent = g_edicts + 1; i < globals.num_edicts; i++, ent++)
	{
		if (!ent->inuse || !ent->classname)
			continue;
		if (strcmp (ent->classname, "player_trail"))
			continue;
		if (ent == self->goalentity)
			continue;
		seen++;
		if (!pick || (rand () % seen) == 0)
			pick = ent;
		if (near_crate && entdist (ent, near_crate) < 160 && (rand () % want) == 0)
			return ent;
	}
	return pick;
}

/* A camp is the whole point of the mode. Most expires just start another. */
static float CratePlantTime (void)
{
	return 35.0f + random () * 45.0f;
}

static void CrateHoldStill (edict_t *self)
{
	self->goalentity = NULL;
	self->movetarget = NULL;
	self->velocity[0] = 0;
	self->velocity[1] = 0;
	if (self->s.frame < FRAME_attack1 || self->s.frame > FRAME_attack8)
		self->s.frame = FRAME_stand01;
}

/* Fire from the hiding spot. A moving or shooting player nearby is the tell. */
static void CrateAmbush (edict_t *self)
{
	edict_t	*ent;
	edict_t	*best;
	int		i;
	float	best_dist;
	float	dist;
	vec3_t	vec;

	best = NULL;
	best_dist = 320;
	for (i = 1; i <= game.maxclients; i++)
	{
		ent = &g_edicts[i];
		if (ent == self || !ent->inuse || !ent->client || ent->health <= 0)
			continue;
		if (SameTeam (self, ent))
			continue;
		if (!CrateDMTargetNoticeable (self, ent))
			continue;
		dist = entdist (self, ent);
		if (dist >= best_dist)
			continue;
		if (!visible (self, ent) || !gi.inPVS (self->s.origin, ent->s.origin))
			continue;
		best = ent;
		best_dist = dist;
	}
	self->enemy = best;
	if (!best)
		return;
	VectorSubtract (best->s.origin, self->s.origin, vec);
	self->s.angles[YAW] = vectoyaw (vec);
	self->ideal_yaw = self->s.angles[YAW];
	if (self->bot_fire && infront (self, best)
		&& (self->last_fire + self->fire_interval) < level.time)
		bot_FireWeapon (self);
}

static qboolean CrateBeginPlant (edict_t *self, int slot)
{
	crate_goal[slot] = NULL;
	crate_plant_until[slot] = level.time + CratePlantTime ();
	CrateAmbush (self);
	CrateHoldStill (self);
	return true;
}

qboolean CrateDMBotPlanted (edict_t *self)
{
	int		slot;
	float	dist;
	edict_t	*node;

	if (!CrateDMEnabled () || !self || !self->bot_client || !self->client || self->health <= 0)
		return false;
	slot = CrateSlot (self);
	if (slot < 0)
		return false;
	if (crate_join[slot] <= 0)
		crate_join[slot] = level.time;
	/* One short look for a gun, then the camp starts. */
	if (level.time < crate_join[slot] + 5)
		return false;
	if (self->waterlevel > 1)
		return false;

	/* Camouflage is over when someone is standing on the crate. */
	if (crate_fight_until[slot] > level.time)
		return false;
	if (self->enemy && CrateDMTargetNoticeable (self, self->enemy)
		&& entdist (self, self->enemy) < 112)
	{
		crate_goal[slot] = NULL;
		crate_plant_until[slot] = 0;
		crate_fight_until[slot] = level.time + 4;
		return false;
	}

	if (crate_plant_until[slot] > level.time)
	{
		CrateAmbush (self);
		CrateHoldStill (self);
		return true;
	}

	/* Time's up. Usually stay in the same spot and start another long camp.
	   The walk is one decision, not a fresh coin flip every frame. */
	if (crate_plant_until[slot] > 0 && crate_plant_until[slot] <= level.time)
	{
		if (random () < 0.85f)
			return CrateBeginPlant (self, slot);
		crate_plant_until[slot] = 0;
		crate_goal[slot] = NULL;
	}

	node = crate_goal[slot];
	if (!node || !node->inuse)
	{
		node = CratePickNode (self);
		crate_goal[slot] = node;
		if (!node)
			return CrateBeginPlant (self, slot);
	}

	dist = entdist (self, node);
	if (dist < 72)
		return CrateBeginPlant (self, slot);

	/* Walk to the spot without chasing anyone seen on the way. */
	self->enemy = NULL;
	if (self->movetarget && self->movetarget->item)
		self->movetarget = NULL;
	self->movetarget = node;
	if (PathToEnt (self, node, false, true) > -1 && PathToEnt_Node)
		self->goalentity = PathToEnt_Node;
	else
		self->goalentity = node;
	self->last_roam_time = level.time;
	return false;
}

/* The crate player mesh is a box, about -26,-26,-24 to 26,26,28.
   The player hull is narrower, so the prop uses the mesh. */
static void CratePropBounds (vec3_t mins, vec3_t maxs)
{
	VectorSet (mins, -26, -26, -24);
	VectorSet (maxs, 26, 26, 28);
}

static void CrateSpawnOne (vec3_t origin)
{
	edict_t	*ent;
	vec3_t	mins;
	vec3_t	maxs;

	ent = G_Spawn ();
	if (!ent)
		return;
	ent->classname = "pb_crate";
	VectorCopy (origin, ent->s.origin);
	ent->s.angles[YAW] = rand () % 360;
	/* tris.md2 lists no skins. KMQuake2 then paints male/grunt.
	   prop.md2 is that same mesh with crate.pcx and box.pcx named in it. */
	gi.setmodel (ent, "players/crate/prop.md2");
	ent->s.skinnum = rand () & 1;
	ent->s.frame = FRAME_stand01;
	CratePropBounds (mins, maxs);
	VectorCopy (mins, ent->mins);
	VectorCopy (maxs, ent->maxs);
	ent->movetype = MOVETYPE_NONE;
	ent->solid = SOLID_BBOX;
	ent->takedamage = DAMAGE_NO;
	ent->clipmask = MASK_PLAYERSOLID;
	gi.linkentity (ent);
}

static qboolean CrateSpotFree (vec3_t origin)
{
	edict_t	*ent;
	int		i;
	vec3_t	spot;

	VectorCopy (origin, spot);
	if (gi.pointcontents (spot) & (CONTENTS_LAVA | CONTENTS_SLIME | CONTENTS_WATER))
		return false;
	for (i = 1, ent = g_edicts + 1; i < globals.num_edicts; i++, ent++)
	{
		if (!ent->inuse || !ent->classname)
			continue;
		if (!strcmp (ent->classname, "pb_crate"))
		{
			vec3_t	delta;
			VectorSubtract (ent->s.origin, origin, delta);
			if (VectorLength (delta) < 80)
				return false;
		}
		if (ent->classname && !strcmp (ent->classname, "info_player_deathmatch"))
		{
			vec3_t	delta;
			VectorSubtract (ent->s.origin, origin, delta);
			delta[2] = 0;
			if (VectorLength (delta) < 128)
				return false;
		}
	}
	return true;
}

void CrateDMPopulate (void)
{
	edict_t	*ent;
	vec3_t	seeds[128];
	int		nseeds;
	int		want;
	int		made;
	int		i;
	int		attempt;
	vec3_t	mins;
	vec3_t	maxs;

	CrateDMLevelStart ();
	if (!CrateDMEnabled () || !deathmatch || !deathmatch->value)
		return;
	if (CrateDMOriginalMap ())
	{
		gi.dprintf ("PocketBot: crate deathmatch on %s (map crates already in place)\n", level.mapname);
		return;
	}
	want = pb_crate_min ? (int)pb_crate_min->value : 24;
	if (want < 0)
		want = 0;
	if (want > 80)
		want = 80;
	if (want > 0)
		want += rand () % ((want / 2) + 1);

	nseeds = 0;
	for (i = 1, ent = g_edicts + 1; i < globals.num_edicts && nseeds < 128; i++, ent++)
	{
		if (!ent->inuse || !ent->classname)
			continue;
		if (!strcmp (ent->classname, "info_player_deathmatch") || ent->item)
		{
			VectorCopy (ent->s.origin, seeds[nseeds]);
			nseeds++;
		}
	}
	if (!nseeds || !want)
		return;

	CratePropBounds (mins, maxs);
	made = 0;
	for (i = 0; i < want; i++)
	{
		for (attempt = 0; attempt < 12; attempt++)
		{
			vec3_t	start;
			vec3_t	end;
			vec3_t	spot;
			trace_t	tr;

			VectorCopy (seeds[rand () % nseeds], start);
			start[0] += crandom () * 220;
			start[1] += crandom () * 220;
			start[2] += 48;
			VectorCopy (start, end);
			end[2] -= 320;
			tr = gi.trace (start, mins, maxs, end, NULL, MASK_SOLID);
			if (tr.startsolid || tr.allsolid || tr.fraction >= 1)
				continue;
			if (tr.plane.normal[2] < 0.7)
				continue;
			/* endpos is already the origin that rests this box on the floor. */
			VectorCopy (tr.endpos, spot);
			if (!CrateSpotFree (spot))
				continue;
			CrateSpawnOne (spot);
			made++;
			break;
		}
	}
	gi.dprintf ("PocketBot: crate deathmatch added %d crates on %s (minimum %d)\n",
		made, level.mapname, pb_crate_min ? (int)pb_crate_min->value : 24);
}
