#include "g_local.h"
#include "pb_rescue.h"
#include "pb_enemy.h"
#include "pb_skill.h"
#include "pb_tether.h"
#include "pb_mapstate.h"
#include "p_trail.h"
#include "bot_procs.h"
#include "aj_main.h"
#include "aj_statusbars.h"
#include "m_actor.h"

#define MAX_PB_RESCUE_SPOTS		64
#define PB_RESCUE_SAFE_TIME		2.0f
#define PB_RESCUE_TOUCH_XY			96.0f	/* horizontal (same idea as freeze-tag thaw) */
#define PB_RESCUE_TOUCH_Z			128.0f	/* origin Z can sit well above the feet */
#define PB_RESCUE_TOUCH_WATER_XY	192.0f
#define PB_INJECT_MAX_WANT		16
#define PB_INJECT_MIN_SEP		140.0f
#define PB_INJECT_START_SEP		200.0f
#define PB_INJECT_MAX_CANDS		128
#define PB_INJECT_TRIES_PER		24

typedef struct
{
	edict_t		*ent;
	qboolean	used;
	char		skin[64];
	char		name[16];
	int			display_slot;	/* CS_PLAYERSKINS index, or -1 */
} pb_rescue_prisoner_t;

static pb_rescue_prisoner_t	pb_rescue_list[MAX_PB_RESCUE_SPOTS];
static int					pb_rescue_count;
static cvar_t				*pb_rescue;
static cvar_t				*pb_bot_rescue;
static cvar_t				*pb_rescue_skins;
static cvar_t				*pb_rescue_names;
static cvar_t				*pb_rescue_lives;
static cvar_t				*pb_rescue_health;
static cvar_t				*pb_rescue_inject_min;
static int					pb_rescue_skin_cursor;
static int					pb_rescue_name_cursor;

extern mmove_t	actor_move_stand;
extern void		actor_stand (edict_t *self);
extern void		actor_walk (edict_t *self);
extern void		actor_run (edict_t *self);

static void		PocketBotPickRescueSkin (char *out, size_t outSize);
static void		PocketBotPickRescueName (char *out, size_t outSize);
static void		PocketBotDressPrisoner (edict_t *prisoner, const char *skin, int display_slot);
static int		PocketBotAllocDisplaySlot (void);
static void		PocketBotReleaseDisplaySlot (int slot);
static pb_rescue_prisoner_t *PocketBotFindPrisonerSlot (edict_t *prisoner);
static qboolean	PocketBotConvertPrisoner (edict_t *prisoner, edict_t *human);

/* Built-in rescue callsigns (fit client pers.netname[16]). */
static const char *pb_default_rescue_names[] = {
	"Jones", "Blake", "Hicks", "Hudson", "Apone", "Vasquez",
	"Ferro", "Drake", "Frost", "Crowe", "Bishop", "Gorman",
	"Ripley", "Dallas", "Kane", "Ash", "Parker", "Lambert",
	"Brett", "Newt", "Spunk", "Wierz", "Dietrich", "Ace",
	NULL
};

extern void ClientUserinfoChanged (edict_t *ent, char *userinfo);
extern edict_t *spawn_bot (char *botname);
extern edict_t *spawn_bot_with_botdata (bot_info_t *botdata);
extern cvar_t *bot_free_clients;
extern void ED_CallSpawn (edict_t *ent);
extern bot_info_t *teambot_list;

void PocketBotRescueInit (void)
{
	memset (pb_rescue_list, 0, sizeof(pb_rescue_list));
	pb_rescue_count = 0;
	pb_rescue_skin_cursor = 0;
	pb_rescue_name_cursor = 0;
	/* 1 = prisoners become rescue bots and inject may add more. 0 = stock campaign. */
	pb_rescue = gi.cvar ("pb_rescue", "1", CVAR_ARCHIVE);
	/* 1 = companions / freed rescues can free prisoners, not only the human. */
	pb_bot_rescue = gi.cvar ("pb_bot_rescue", "0", CVAR_ARCHIVE);
	pb_rescue_skins = gi.cvar ("pb_rescue_skins", "male/grunt", CVAR_ARCHIVE);
	/* Empty = built-in callsign pool; semicolon/comma list overrides. */
	pb_rescue_names = gi.cvar ("pb_rescue_names", "", CVAR_ARCHIVE);
	pb_rescue_lives = gi.cvar ("pb_rescue_lives", "1", CVAR_ARCHIVE);	/* 0 = unlimited; 1 = one life / permadeath */
	/* Absolute HP. 100 = normal. 0 = invulnerable (godmode). Cap 9999 (HUD/short-safe). */
	pb_rescue_health = gi.cvar ("pb_rescue_health", "100", CVAR_ARCHIVE);
	/* 0 = no random fill; N = ensure at least N live prisoners after map load. */
	pb_rescue_inject_min = gi.cvar ("pb_rescue_inject_min", "0", CVAR_ARCHIVE);
}

qboolean PocketBotRescueEnabled (void)
{
	if (!PocketBotsEnabled ())
		return false;
	/* Before init, keep the historical default (rescues on). */
	if (!pb_rescue)
		return true;
	return pb_rescue->value != 0.0f;
}

qboolean PocketBotBotRescueEnabled (void)
{
	if (!PocketBotRescueEnabled ())
		return false;
	if (!pb_bot_rescue)
		return false;
	return pb_bot_rescue->value != 0.0f;
}

/* Humans always can free captives. Friendly bots only when pb_bot_rescue is on. */
static qboolean PocketBotIsLiberator (edict_t *ent)
{
	if (!ent || !ent->inuse || !ent->client || ent->health <= 0)
		return false;
	if (ent->flags & (FL_POCKETBOT_STOWED | FL_POCKETBOT_CAPTURED
		| FL_POCKETBOT_ENEMY | FL_POCKETBOT_DORMANT))
		return false;
	if (!ent->bot_client)
		return true;
	return PocketBotBotRescueEnabled ();
}

edict_t *PocketBotRescueTarget (edict_t *self)
{
	int		i;
	float	best, dist;
	edict_t	*prisoner, *pick;

	if (!PocketBotBotRescueEnabled () || !self || !PocketBotIsLiberator (self))
		return NULL;

	best = 99999;
	pick = NULL;
	for (i = 0; i < pb_rescue_count; i++)
	{
		if (pb_rescue_list[i].used)
			continue;
		prisoner = pb_rescue_list[i].ent;
		if (!prisoner || !prisoner->inuse || prisoner->health <= 0)
			continue;
		dist = entdist (self, prisoner);
		if (dist < best)
		{
			best = dist;
			pick = prisoner;
		}
	}
	return pick;
}

/* Cylinder touch — spherical entdist misses when origins sit at different heights
   (crucified / ledge / bot vs actor origin). Same lesson as freeze-tag thaw. */
static qboolean PocketBotRescueInTouch (edict_t *liberator, edict_t *prisoner)
{
	vec3_t	delta;
	float	xy;
	float	xy_lim;
	float	z_lim;

	if (!liberator || !prisoner)
		return false;
	VectorSubtract (liberator->s.origin, prisoner->s.origin, delta);
	xy = delta[0] * delta[0] + delta[1] * delta[1];
	xy_lim = PB_RESCUE_TOUCH_XY;
	z_lim = PB_RESCUE_TOUCH_Z;
	if ((liberator->waterlevel > 0) || (prisoner->waterlevel > 0)
		|| (liberator->watertype & (CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA))
		|| (prisoner->watertype & (CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA)))
		xy_lim = PB_RESCUE_TOUCH_WATER_XY;
	if (liberator->bot_client && xy_lim < 120.0f)
		xy_lim = 120.0f;
	if (xy > xy_lim * xy_lim)
		return false;
	if (fabs (delta[2]) > z_lim)
		return false;
	return true;
}

/* Public: bot AI calls this when standing on a captive it was seeking. */
qboolean PocketBotTryRescueTouch (edict_t *liberator, edict_t *prisoner)
{
	int		i;

	if (!PocketBotRescueEnabled ())
		return false;
	if (!PocketBotIsLiberator (liberator))
		return false;
	if (!prisoner || !prisoner->inuse || prisoner->health <= 0)
		return false;
	if (!PocketBotIsPendingRescue (prisoner))
		return false;
	if (!PocketBotRescueInTouch (liberator, prisoner))
		return false;

	for (i = 0; i < pb_rescue_count; i++)
	{
		if (pb_rescue_list[i].used)
			continue;
		if (pb_rescue_list[i].ent != prisoner)
			continue;
		if (!PocketBotConvertPrisoner (prisoner, liberator))
			return false;
		pb_rescue_list[i].used = true;
		pb_rescue_list[i].ent = NULL;
		return true;
	}
	return false;
}

qboolean PocketBotIsCaptured (edict_t *bot)
{
	return (bot && bot->inuse && bot->bot_client && (bot->flags & FL_POCKETBOT_CAPTURED));
}

qboolean PocketBotIsRescue (edict_t *bot)
{
	return (bot && bot->inuse && bot->bot_client && (bot->flags & FL_POCKETBOT_RESCUE));
}

qboolean PocketBotIsPendingRescue (edict_t *ent)
{
	int	i;

	if (!ent || !ent->inuse || !PocketBotsEnabled ())
		return false;
	for (i = 0; i < pb_rescue_count; i++)
	{
		if (pb_rescue_list[i].used)
			continue;
		if (pb_rescue_list[i].ent == ent)
			return true;
	}
	return false;
}

int PocketBotFreeSquadCount (void)
{
	int		i;
	int		n = 0;
	edict_t	*bot;

	for (i = 0; i < num_players; i++)
	{
		bot = players[i];
		if (!bot || !bot->inuse || !bot->bot_client)
			continue;
		if (bot->flags & (FL_POCKETBOT_RESCUE | FL_POCKETBOT_CAPTURED | FL_POCKETBOT_ENEMY))
			continue;
		n++;
	}
	return n;
}

edict_t *PocketBotPickFreeSquadDrop (void)
{
	edict_t	*trav;
	edict_t	*lowest = NULL;
	int		i;

	for (i = 0; i < num_players; i++)
	{
		trav = players[i];
		if (!trav || !trav->inuse || !trav->bot_client)
			continue;
		if (trav->flags & (FL_POCKETBOT_RESCUE | FL_POCKETBOT_CAPTURED | FL_POCKETBOT_ENEMY))
			continue;
		if (!lowest || (trav->client && lowest->client
			&& trav->client->resp.score < lowest->client->resp.score))
			lowest = trav;
	}
	return lowest;
}

static int PocketBotConfiguredRescueLives (void)
{
	if (!pb_rescue_lives)
		return 0;
	return (int)pb_rescue_lives->value;
}

void PocketBotApplyRescueHealth (edict_t *bot)
{
	int	hp;

	if (!PocketBotIsRescue (bot) || PocketBotIsCaptured (bot))
		return;
	if (!pb_rescue_health)
		return;

	hp = (int)pb_rescue_health->value;
	if (hp < 0)
		hp = 0;
	if (hp > 9999)
		hp = 9999;

	/* 0 = invulnerable (godmode). Otherwise absolute starting / max HP. */
	if (hp == 0)
	{
		bot->flags |= FL_GODMODE;
		bot->max_health = 100;
		bot->health = 100;
		if (bot->client)
		{
			bot->client->pers.max_health = 100;
			bot->client->pers.health = 100;
		}
		return;
	}

	bot->flags &= ~FL_GODMODE;
	bot->max_health = hp;
	bot->health = hp;
	if (bot->client)
	{
		bot->client->pers.max_health = hp;
		bot->client->pers.health = hp;
	}
}

void PocketBotInitRescue (edict_t *bot, qboolean fresh_lives)
{
	int	lives;

	if (!bot || !bot->bot_client)
		return;

	bot->flags |= FL_POCKETBOT_RESCUE;
	/* Rescue flag changes role skill — re-apply after marking. */
	PocketBotApplyRoleSkill (bot);

	if (!fresh_lives)
		return;

	lives = PocketBotConfiguredRescueLives ();
	/* count < 0 means unlimited combat lives */
	if (lives <= 0)
		bot->count = -1;
	else
		bot->count = lives;

	PocketBotApplyRescueHealth (bot);
}

/*
 * Borrow an unused clientinfo / CS_PLAYERSKINS index so a non-client
 * prisoner can render with modelindex MAX_MODELS-1 (custom player skin).
 *
 * Bots allocate from the HIGH end (bot_GetLastFreeClient). Captives take
 * from the LOW end so they don't fight the same slots — that race made
 * captives flicker between their skin and male/grunt (empty/stolen CS).
 */
static int PocketBotAllocDisplaySlot (void)
{
	int		i;
	int		maxc;
	edict_t	*ent;
	int		j;
	qboolean	taken;

	maxc = (int)(maxclients ? maxclients->value : 0);
	if (maxc < 1)
		maxc = game.maxclients;
	if (maxc < 1)
		maxc = 8;
	if (maxc > MAX_CLIENTS)
		maxc = MAX_CLIENTS;

	/* Prefer low unused indices — humans usually occupy 0; bots take high. */
	for (i = 0; i < maxc; i++)
	{
		ent = g_edicts + 1 + i;
		if (ent->inuse)
			continue;
		/* Corpse skins live on free client slots until the body is replaced. */
		if (PocketBotCorpseUsesClientSlot (i))
			continue;
		taken = false;
		for (j = 0; j < pb_rescue_count; j++)
		{
			if (pb_rescue_list[j].used)
				continue;
			if (pb_rescue_list[j].display_slot == i)
			{
				taken = true;
				break;
			}
		}
		if (taken)
			continue;
		return i;
	}
	return -1;
}

qboolean PocketBotRescueDisplayBusy (int slot)
{
	int	i;

	if (slot < 0 || slot >= MAX_CLIENTS)
		return false;
	for (i = 0; i < pb_rescue_count; i++)
	{
		edict_t	*prisoner;

		if (pb_rescue_list[i].used)
			continue;
		if (pb_rescue_list[i].display_slot != slot)
			continue;
		prisoner = pb_rescue_list[i].ent;
		if (!prisoner || !prisoner->inuse || prisoner->health <= 0)
			continue;
		return true;
	}
	return false;
}

static void PocketBotReleaseDisplaySlot (int slot)
{
	if (slot < 0 || slot >= MAX_CLIENTS)
		return;
	/* Don't clear if a live client now owns the slot. */
	if (g_edicts[slot + 1].inuse && g_edicts[slot + 1].client)
		return;
	/* A body-queue corpse may still be drawn through this slot. */
	if (PocketBotCorpseUsesClientSlot (slot))
		return;
	gi.configstring (CS_PLAYERSKINS + slot, "");
}

/*
 * Show the selected player skin before rescue. Custom models won't have
 * insane captive anims, so force actor idle/stand frames.
 */
static void PocketBotDressPrisoner (edict_t *prisoner, const char *skin, int display_slot)
{
	char	cfg[MAX_QPATH + 32];

	if (!prisoner || !prisoner->inuse || !skin || !skin[0])
		return;

	/* Standing player bbox — drop crucified/crawl insane bounds. */
	VectorSet (prisoner->mins, -16, -16, -24);
	VectorSet (prisoner->maxs, 16, 16, 32);
	prisoner->flags &= ~FL_NO_KNOCKBACK;
	prisoner->movetype = MOVETYPE_STEP;
	prisoner->viewheight = 22;
	prisoner->yaw_speed = 20;

	/* Idle only — no walk/run while waiting for rescue. */
	prisoner->monsterinfo.stand = actor_stand;
	prisoner->monsterinfo.walk = actor_stand;
	prisoner->monsterinfo.run = actor_stand;
	prisoner->monsterinfo.attack = NULL;
	prisoner->monsterinfo.melee = NULL;
	prisoner->monsterinfo.sight = NULL;
	prisoner->monsterinfo.aiflags |= AI_GOOD_GUY | AI_STAND_GROUND;
	prisoner->monsterinfo.currentmove = &actor_move_stand;
	prisoner->monsterinfo.scale = MODEL_SCALE;
	prisoner->s.frame = FRAME_stand101;

	if (display_slot >= 0)
	{
		Com_sprintf (cfg, sizeof(cfg), "Captive\\%s", skin);
		gi.configstring (CS_PLAYERSKINS + display_slot, cfg);
		prisoner->s.modelindex = MAX_MODELS - 1;
		prisoner->s.modelindex2 = 0;
		prisoner->s.skinnum = display_slot & 0xff;
	}
	else
	{
		/* Fallback: load players/<model>/tris.md2 (embedded skin 0). */
		char	model[64];
		char	path[MAX_QPATH];
		char	*slash;

		Com_strcpy (model, sizeof(model), skin);
		slash = strchr (model, '/');
		if (slash)
			*slash = 0;
		if (!model[0])
			Com_strcpy (model, sizeof(model), "male");
		Com_sprintf (path, sizeof(path), "players/%s/tris.md2", model);
		prisoner->s.modelindex = gi.modelindex (path);
		prisoner->s.modelindex2 = 0;
		prisoner->s.skinnum = 0;
	}

	gi.linkentity (prisoner);
}

static pb_rescue_prisoner_t *PocketBotFindPrisonerSlot (edict_t *prisoner)
{
	int	i;

	if (!prisoner)
		return NULL;
	for (i = 0; i < pb_rescue_count; i++)
	{
		if (pb_rescue_list[i].ent == prisoner && !pb_rescue_list[i].used)
			return &pb_rescue_list[i];
	}
	return NULL;
}

void PocketBotRescueRegister (edict_t *prisoner)
{
	pb_rescue_prisoner_t	*slot;
	char					skin[64];
	char					name[16];

	if (!PocketBotRescueEnabled ())
		return;
	if (!prisoner || !prisoner->inuse)
		return;
	/* Pools are not rescue spots. The floor trace falls through water, and
	   a submerged captive can't be reached and renders as a grunt. */
	if (PocketBotOriginSubmerged (prisoner->s.origin))
	{
		gi.dprintf ("PocketBot: skipping underwater captive at %s\n", vtos (prisoner->s.origin));
		G_FreeEdict (prisoner);
		return;
	}
	if (pb_rescue_count >= MAX_PB_RESCUE_SPOTS)
	{
		gi.dprintf ("PocketBot: rescue list full, ignoring prisoner at %s\n", vtos (prisoner->s.origin));
		return;
	}

	slot = &pb_rescue_list[pb_rescue_count++];
	memset (slot, 0, sizeof(*slot));
	slot->ent = prisoner;
	slot->used = false;
	slot->display_slot = -1;

	PocketBotPickRescueSkin (skin, sizeof(skin));
	PocketBotPickRescueName (name, sizeof(name));
	Com_strcpy (slot->skin, sizeof(slot->skin), skin);
	Com_strcpy (slot->name, sizeof(slot->name), name);
	slot->display_slot = PocketBotAllocDisplaySlot ();

	PocketBotDressPrisoner (prisoner, slot->skin, slot->display_slot);
}

static int PocketBotRescueLiveCount (void)
{
	int		i;
	int		n = 0;
	edict_t	*ent;

	for (i = 0; i < pb_rescue_count; i++)
	{
		ent = pb_rescue_list[i].ent;
		if (!ent || !ent->inuse || pb_rescue_list[i].used)
			continue;
		n++;
	}
	return n;
}

static qboolean PocketBotInjectTooClose (vec3_t spot, float min_sep)
{
	int		i;
	edict_t	*ent;
	vec3_t	delta;
	float	sep2;

	sep2 = min_sep * min_sep;
	for (i = 0; i < pb_rescue_count; i++)
	{
		ent = pb_rescue_list[i].ent;
		if (!ent || !ent->inuse || pb_rescue_list[i].used)
			continue;
		VectorSubtract (ent->s.origin, spot, delta);
		if (DotProduct (delta, delta) < sep2)
			return true;
	}
	return false;
}

static qboolean PocketBotInjectFloorSpot (vec3_t base, float radius, float yaw_deg, vec3_t out)
{
	vec3_t	mins, maxs, start, end, spot;
	float	ang;
	trace_t	tr;

	VectorSet (mins, -16, -16, -24);
	VectorSet (maxs, 16, 16, 32);

	ang = yaw_deg * ((float)M_PI / 180.0f);
	spot[0] = base[0] + (float)cos (ang) * radius;
	spot[1] = base[1] + (float)sin (ang) * radius;
	spot[2] = base[2] + 48.0f;

	VectorCopy (spot, start);
	VectorCopy (spot, end);
	end[2] -= 512.0f;
	tr = gi.trace (start, mins, maxs, end, NULL, MASK_PLAYERSOLID);
	if (tr.startsolid || tr.allsolid)
		return false;
	if (tr.fraction >= 1.0f)
		return false;	/* fell into void */
	/* Reject steep / tiny ledges. */
	if (tr.plane.normal[2] < 0.7f)
		return false;

	VectorCopy (tr.endpos, out);
	out[2] += 1.0f;
	if (gi.pointcontents (out) & (CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA))
		return false;
	if (PocketBotOriginSubmerged (out))
		return false;

	tr = gi.trace (out, mins, maxs, out, NULL, MASK_PLAYERSOLID);
	if (tr.startsolid || tr.allsolid)
		return false;
	return true;
}

static int PocketBotInjectGatherBases (vec3_t *bases, int max_bases, vec3_t startpad)
{
	int			n = 0;
	int			i;
	edict_t		*ent;
	qboolean	have_start = false;

	VectorClear (startpad);

	ent = NULL;
	while ((ent = G_Find (ent, FOFS(classname), "info_player_start")) != NULL)
	{
		if (n >= max_bases)
			break;
		VectorCopy (ent->s.origin, bases[n]);
		if (!have_start)
		{
			VectorCopy (ent->s.origin, startpad);
			have_start = true;
		}
		n++;
	}
	ent = NULL;
	while ((ent = G_Find (ent, FOFS(classname), "info_player_coop")) != NULL)
	{
		if (n >= max_bases)
			break;
		VectorCopy (ent->s.origin, bases[n]);
		if (!have_start)
		{
			VectorCopy (ent->s.origin, startpad);
			have_start = true;
		}
		n++;
	}

	/* Prefer scattered nav nodes when a route table is loaded. */
	for (i = 0; i < trail_head && n < max_bases; i++)
	{
		if (!trail[i] || !trail[i]->timestamp)
			continue;
		VectorCopy (trail[i]->s.origin, bases[n]);
		n++;
	}

	return n;
}

static qboolean PocketBotInjectOneAt (vec3_t origin)
{
	edict_t	*ent;

	ent = G_Spawn ();
	ent->classname = "misc_insane";
	VectorCopy (origin, ent->s.origin);
	ent->s.angles[YAW] = (float)(rand () % 360);
	/* Standing prisoner — not crucified / crawl. */
	ent->spawnflags = 16;	/* STAND_GROUND */

	ED_CallSpawn (ent);
	if (!ent->inuse)
		return false;

	/* Parse loop already remembered map ents; injected ones need it too. */
	PocketBotMapStateRememberSpawn (ent);
	return true;
}

/*
============
PocketBotRescueInjectFill

If pb_rescue_inject_min > live prisoner count, spawn misc_insane fillers on
safe floors near starts / coop pads / trail nodes — no BSP edits required.
============
*/
void PocketBotRescueInjectFill (void)
{
	int		want;
	int		have;
	int		need;
	int		added;
	int		nbase;
	int		attempt;
	int		bi;
	vec3_t	bases[PB_INJECT_MAX_CANDS];
	vec3_t	startpad;
	vec3_t	spot;
	vec3_t	delta;
	float	radius;
	float	yaw;

	if (!PocketBotRescueEnabled ())
		return;
	if (!pb_rescue_inject_min)
		return;

	want = (int)pb_rescue_inject_min->value;
	if (want <= 0)
		return;
	if (want > PB_INJECT_MAX_WANT)
		want = PB_INJECT_MAX_WANT;
	if (want > MAX_PB_RESCUE_SPOTS)
		want = MAX_PB_RESCUE_SPOTS;

	have = PocketBotRescueLiveCount ();
	need = want - have;
	if (need <= 0)
		return;

	nbase = PocketBotInjectGatherBases (bases, PB_INJECT_MAX_CANDS, startpad);
	if (nbase < 1)
	{
		gi.dprintf ("PocketBot: rescue inject found no candidate pads\n");
		return;
	}

	added = 0;
	for (attempt = 0; attempt < need * PB_INJECT_TRIES_PER && added < need; attempt++)
	{
		if (pb_rescue_count >= MAX_PB_RESCUE_SPOTS)
			break;

		bi = rand () % nbase;
		radius = 80.0f + (float)(rand () % 280);
		yaw = (float)(rand () % 360);
		if (!PocketBotInjectFloorSpot (bases[bi], radius, yaw, spot))
			continue;

		VectorSubtract (spot, startpad, delta);
		if (VectorLength (delta) < PB_INJECT_START_SEP)
			continue;
		if (PocketBotInjectTooClose (spot, PB_INJECT_MIN_SEP))
			continue;

		if (!PocketBotInjectOneAt (spot))
			continue;

		added++;
	}
}

/*
 * Client CL_LoadClientinfo needs tris + weapon + skin.pcx + skin_i.pcx or it
 * nulls the clientinfo and captives render as baseclientinfo (male/grunt).
 */
static qboolean PocketBotSkinFilesExist (const char *skin)
{
	char		model[64];
	char		sk[64];
	char		root[MAX_OSPATH];
	char		path[MAX_OSPATH];
	char		*slash;
	cvar_t		*basedir;
	cvar_t		*gamedir;
	int			pass;
	FILE		*f;

	if (!skin || !skin[0])
		return false;

	Com_strcpy (model, sizeof(model), skin);
	slash = strchr (model, '/');
	if (!slash || !slash[1])
		return false;
	*slash = 0;
	Com_strcpy (sk, sizeof(sk), slash + 1);
	if (!model[0] || !sk[0])
		return false;

	basedir = gi.cvar ("basedir", ".", 0);
	gamedir = gi.cvar ("gamedir", "", 0);
	if ((!gamedir || !gamedir->string[0]))
		gamedir = gi.cvar ("game", "", 0);

	/* pass 0 = baseq2, pass 1 = active mod folder */
	for (pass = 0; pass < 2; pass++)
	{
		if (!basedir || !basedir->string[0])
		{
			if (pass == 0)
				Com_strcpy (root, sizeof(root), "baseq2");
			else
				break;
		}
		else if (pass == 0)
			Com_sprintf (root, sizeof(root), "%s/baseq2", basedir->string);
		else if (gamedir && gamedir->string[0])
			Com_sprintf (root, sizeof(root), "%s/%s", basedir->string, gamedir->string);
		else
			break;

		Com_sprintf (path, sizeof(path), "%s/players/%s/tris.md2", root, model);
		f = fopen (path, "rb");
		if (!f)
			continue;
		fclose (f);
		Com_sprintf (path, sizeof(path), "%s/players/%s/weapon.md2", root, model);
		f = fopen (path, "rb");
		if (!f)
			continue;
		fclose (f);
		Com_sprintf (path, sizeof(path), "%s/players/%s/%s.pcx", root, model, sk);
		f = fopen (path, "rb");
		if (!f)
			continue;
		fclose (f);
		Com_sprintf (path, sizeof(path), "%s/players/%s/%s_i.pcx", root, model, sk);
		f = fopen (path, "rb");
		if (!f)
			continue;
		fclose (f);
		return true;
	}
	return false;
}

static void PocketBotPickRescueSkin (char *out, size_t outSize)
{
	char	buf[512];
	char	*tok;
	char	*skins[32];
	int		n = 0;
	int		i;
	int		tries;

	if (!out || outSize < 1)
		return;

	Com_strcpy (out, outSize, "male/grunt");
	if (!pb_rescue_skins || !pb_rescue_skins->string || !pb_rescue_skins->string[0])
		return;

	Com_strcpy (buf, sizeof(buf), pb_rescue_skins->string);
	tok = strtok (buf, ";,");
	while (tok && n < 32)
	{
		while (*tok == ' ' || *tok == '\t')
			tok++;
		if (*tok)
			skins[n++] = tok;
		tok = strtok (NULL, ";,");
	}

	if (n < 1)
		return;

	i = pb_rescue_skin_cursor % n;
	if (i < 0)
		i = 0;
	for (tries = 0; tries < n; tries++)
	{
		int	idx = (i + tries) % n;
		if (PocketBotSkinFilesExist (skins[idx]))
		{
			pb_rescue_skin_cursor = (idx + 1) % n;
			Com_strcpy (out, outSize, skins[idx]);
			return;
		}
		gi.dprintf ("PocketBot: rescue skin '%s' missing pcx/icon — skipping (would look like grunt)\n",
			skins[idx]);
	}
}

/*
 * Ephemeral botdata for rescues (chained on teambot_list for map-carry by name).
 * Rescues never borrow unused squad bots.cfg rows.
 */
bot_info_t *PocketBotMakeRescueBotData (const char *name, const char *skin)
{
	bot_info_t	*botdata;
	bot_info_t	*trav;
	size_t		sz = BOTDATA_STRINGSIZE;
	const char	*use_name = (name && name[0]) ? name : "Rescue";
	const char	*use_skin = (skin && skin[0]) ? skin : "male/grunt";

	for (trav = teambot_list; trav; trav = trav->next)
	{
		if (trav->ingame_count)
			continue;
		if (!trav->name || Q_stricmp (trav->name, use_name))
			continue;
		if (trav->skin)
			Com_strcpy (trav->skin, sz, use_skin);
		return trav;
	}

	botdata = gi.TagMalloc (sizeof(bot_info_t), TAG_GAME);
	memset (botdata, 0, sizeof(*botdata));
	botdata->ingame_count = 0;
	botdata->name = gi.TagMalloc (sz, TAG_GAME);
	Com_strcpy (botdata->name, sz, use_name);
	botdata->skin = gi.TagMalloc (sz, TAG_GAME);
	Com_strcpy (botdata->skin, sz, use_skin);
	botdata->color1 = gi.TagMalloc (sz, TAG_GAME);
	Com_strcpy (botdata->color1, sz, "1430B0");
	botdata->bot_stats.accuracy = 3;
	botdata->bot_stats.aggr = 3;
	botdata->bot_stats.combat = 3;
	botdata->bot_stats.fav_weapon = item_blaster;
	botdata->bot_stats.quad_freak = 0;
	botdata->bot_stats.camper = 0;
	botdata->bot_stats.avg_ping = 0;
	botdata->next = teambot_list;
	teambot_list = botdata;
	return botdata;
}

void PocketBotApplySkin (edict_t *bot, const char *skin)
{
	char	userinfo[MAX_INFO_STRING];

	if (!bot || !bot->client || !skin || !skin[0])
		return;

	memcpy (userinfo, bot->client->pers.userinfo, sizeof(userinfo));
	Info_SetValueForKey (userinfo, "skin", (char *)skin);
	ClientUserinfoChanged (bot, userinfo);
}

void PocketBotApplyName (edict_t *bot, const char *name)
{
	char	userinfo[MAX_INFO_STRING];
	char	clean[16];
	size_t	n;

	if (!bot || !bot->client || !name || !name[0])
		return;

	/* pers.netname is 16 bytes including NUL. */
	Com_strcpy (clean, sizeof(clean), name);
	for (n = 0; clean[n]; n++)
	{
		if (clean[n] == '\\' || clean[n] == ';' || clean[n] == '"'
			|| clean[n] == '\n' || clean[n] == '\r')
			clean[n] = '_';
	}
	if (!clean[0])
		return;

	memcpy (userinfo, bot->client->pers.userinfo, sizeof(userinfo));
	Info_SetValueForKey (userinfo, "name", clean);
	ClientUserinfoChanged (bot, userinfo);
	Com_strcpy (bot->client->pers.netname, sizeof(bot->client->pers.netname), clean);
	if (bot->map)
	{
		gi.TagFree (bot->map);
		bot->map = NULL;
	}
	bot->map = G_CopyString (clean);
}

void PocketBotApplyIdentity (edict_t *bot, const char *name, const char *skin)
{
	if (!bot || !bot->client)
		return;
	if (name && name[0])
		PocketBotApplyName (bot, name);
	if (skin && skin[0])
		PocketBotApplySkin (bot, skin);
}

static qboolean PocketBotNameInUse (const char *name)
{
	int		i;
	edict_t	*ent;

	if (!name || !name[0])
		return true;

	for (i = 0; i < num_players; i++)
	{
		ent = players[i];
		if (!ent || !ent->inuse || !ent->client)
			continue;
		if (!Q_stricmp (ent->client->pers.netname, name))
			return true;
	}
	return false;
}

static void PocketBotPickRescueName (char *out, size_t outSize)
{
	char		buf[512];
	char		*tok;
	char		*names[48];
	int			n = 0;
	int			i;
	int			tries;
	const char	*pick;
	char		fallback[16];

	if (!out || outSize < 1)
		return;
	Com_strcpy (out, outSize, "Rescue");

	if (pb_rescue_names && pb_rescue_names->string && pb_rescue_names->string[0])
	{
		Com_strcpy (buf, sizeof(buf), pb_rescue_names->string);
		tok = strtok (buf, ";,");
		while (tok && n < 48)
		{
			while (*tok == ' ' || *tok == '\t')
				tok++;
			if (*tok)
				names[n++] = tok;
			tok = strtok (NULL, ";,");
		}
	}
	else
	{
		for (i = 0; pb_default_rescue_names[i] && n < 48; i++)
			names[n++] = (char *)pb_default_rescue_names[i];
	}

	if (n < 1)
		return;

	/* Random start offset so we don't always open with the same callsign. */
	i = (int)(random() * (float)n);
	if (i < 0)
		i = 0;
	pb_rescue_name_cursor = i % n;

	for (tries = 0; tries < n; tries++)
	{
		i = (pb_rescue_name_cursor + tries) % n;
		pick = names[i];
		if (!pick || !pick[0])
			continue;
		if (!PocketBotNameInUse (pick))
		{
			pb_rescue_name_cursor = (i + 1) % n;
			Com_strcpy (out, outSize, pick);
			out[15] = 0;	/* hard cap for netname */
			return;
		}
	}

	/* All pool names taken — numbered suffix. */
	pb_rescue_name_cursor = (pb_rescue_name_cursor + 1) % n;
	Com_sprintf (fallback, sizeof(fallback), "Rescue%d",
		(pb_rescue_name_cursor % 90) + 1);
	Com_strcpy (out, outSize, fallback);
}

void PocketBotWakeCaptured (edict_t *bot, edict_t *human)
{
	float	safe;
	const char	*who;

	if (!bot || !bot->bot_client)
		return;

	/* Always deploy on rescue — even if the pokeball currently holds the squad. */
	bot->flags &= ~(FL_POCKETBOT_CAPTURED | FL_POCKETBOT_STOWED);
	bot->svflags &= ~SVF_NOCLIENT;
	bot->touch = NULL;
	bot->movetype = MOVETYPE_WALK;
	bot->solid = SOLID_BBOX;

	bot->enemy = NULL;
	bot->movetarget = NULL;
	bot->goalentity = NULL;
	bot->target_ent = human;

	safe = PB_RESCUE_SAFE_TIME;
	if (safety_time && safety_time->value > 0)
		safe = safety_time->value;
	bot->takedamage = DAMAGE_NO;
	if (bot->client)
	{
		bot->client->safety_mode = true;
		bot->client->safety_time = level.time + safe;
		bot->client->ps.stats[STAT_LITHIUM_MODE] = CS_SAFETY;
	}

	bot->s.modelindex = MAX_MODELS - 1;
	bot->s.modelindex2 = MAX_MODELS - 1;
	bot->s.skinnum = bot - g_edicts - 1;
	/* monster_think rate-limits bot Pmoves; bare bot_run over-steps. */
	bot->think = monster_think;
	bot->nextthink = level.time + FRAMETIME;
	bot->last_think_time = 0;
	bot->pb_tether_breach_start = 0;
	bot->s.event = EV_PLAYER_TELEPORT;
	gi.linkentity (bot);

	PocketBotInitRescue (bot, true);
	PocketBotRefreshBallEmpty ();
	/* Soft deploy cap may pocket this rescue immediately if already at max out. */
	PocketBotEnforceDeployCaps ();

	if (human && human->inuse)
	{
		edict_t	*notify = human;

		who = (bot->client && bot->client->pers.netname[0])
			? bot->client->pers.netname : "a companion";
		/* centerprintf is human-only; bots freeing captives still ping the player. */
		if (notify->bot_client)
			notify = PocketBotHuman ();
		if (notify && notify->inuse && !notify->bot_client)
			gi.centerprintf (notify, "Rescued %s!", who);
		/* Follow the player when a squadmate did the free. */
		if (human->bot_client)
		{
			edict_t	*player = PocketBotHuman ();
			if (player && player->inuse)
				bot->target_ent = player;
		}
	}
}

/*
 * Convert a living map prisoner (insane/actor) into a woken rescue bot.
 * Uses the skin/name assigned at register so the captive look matches rescue.
 */
static qboolean PocketBotConvertPrisoner (edict_t *prisoner, edict_t *human)
{
	edict_t					*bot;
	pb_rescue_prisoner_t	*slot;
	char					skin[64];
	char					name[16];
	vec3_t					origin;
	vec3_t					angles;

	if (!prisoner || !prisoner->inuse || prisoner->health <= 0)
		return false;
	if (!human || !human->inuse || !PocketBotIsLiberator (human))
		return false;

	if (num_players >= (maxclients->value - (bot_free_clients ? bot_free_clients->value : 0)))
	{
		if (!human->bot_client)
			gi.centerprintf (human, "Can't rescue - no free slots!");
		return false;
	}

	VectorCopy (prisoner->s.origin, origin);
	VectorCopy (prisoner->s.angles, angles);
	angles[PITCH] = 0;
	angles[ROLL] = 0;

	slot = PocketBotFindPrisonerSlot (prisoner);
	if (slot && slot->skin[0])
		Com_strcpy (skin, sizeof(skin), slot->skin);
	else
		PocketBotPickRescueSkin (skin, sizeof(skin));
	if (slot && slot->name[0])
		Com_strcpy (name, sizeof(name), slot->name);
	else
		PocketBotPickRescueName (name, sizeof(name));

	/* Always mint rescue botdata — never borrow a squad bots.cfg row
	   (that reused squad skins/names and could leave Blake/grunt leftovers). */
	bot = spawn_bot_with_botdata (PocketBotMakeRescueBotData (name, skin));
	if (!bot)
	{
		if (!human->bot_client)
			gi.centerprintf (human, "Can't rescue - no free client slots!");
		gi.dprintf ("PocketBot: rescue failed for %s (%s) — spawn_bot returned NULL\n",
			name, skin);
		return false;
	}

	if (slot)
	{
		PocketBotReleaseDisplaySlot (slot->display_slot);
		slot->display_slot = -1;
	}

	/* Persist rescue so this prisoner doesn't reappear on map revisit. */
	PocketBotMapStateRecordKill (prisoner);

	/* Remove the map prisoner before placing the bot on top of them. */
	G_FreeEdict (prisoner);

	VectorCopy (origin, bot->s.origin);
	VectorCopy (origin, bot->s.old_origin);
	VectorCopy (angles, bot->s.angles);
	gi.linkentity (bot);

	/* Name + skin stick across stow/deploy and map carry. */
	PocketBotApplyIdentity (bot, name, skin);
	PocketBotWakeCaptured (bot, human);
	return true;
}

/* Hazards / world deaths — never spend rescue lives. Combat MODs only. */
static qboolean PocketBotIsEnvironmentDeath (int mod)
{
	switch (mod)
	{
	case MOD_WATER:
	case MOD_SLIME:
	case MOD_LAVA:
	case MOD_CRUSH:
	case MOD_FALLING:
	case MOD_SUICIDE:
	case MOD_EXPLOSIVE:
	case MOD_BARREL:
	case MOD_BOMB:
	case MOD_EXIT:
	case MOD_SPLASH:
	case MOD_TARGET_LASER:
	case MOD_TRIGGER_HURT:
	case MOD_TARGET_BLASTER:
	case MOD_TELEFRAG:
		return true;
	default:
		return false;
	}
}

qboolean PocketBotHandleRescueDeath (edict_t *bot)
{
	int	mod;

	if (!bot || !bot->bot_client)
		return false;

	/* Still imprisoned bot (legacy path): never join the squad. */
	if (bot->flags & FL_POCKETBOT_CAPTURED)
	{
		bot->flags &= ~(FL_POCKETBOT_CAPTURED | FL_POCKETBOT_RESCUE);
		botDisconnect (bot);
		return true;
	}

	if (!(bot->flags & FL_POCKETBOT_RESCUE))
		return false;

	/* Latched in bot_die so it survives the death anim. */
	mod = bot->style & ~MOD_FRIENDLY_FIRE;

	/* Navigation / environment deaths never spend lives. */
	if (PocketBotIsEnvironmentDeath (mod))
	{
		respawn_bot (bot);
		PocketBotApplyRescueHealth (bot);
		return true;
	}

	/* Unlimited combat lives (count < 0). */
	if (bot->count < 0)
	{
		respawn_bot (bot);
		PocketBotApplyRescueHealth (bot);
		return true;
	}

	/* Finite combat lives. */
	if (bot->count > 0)
		bot->count--;

	if (bot->count <= 0)
	{
		bot->flags &= ~FL_POCKETBOT_RESCUE;
		botDisconnect (bot);
		return true;
	}

	respawn_bot (bot);
	PocketBotApplyRescueHealth (bot);
	return true;
}

void PocketBotRescueFrame (void)
{
	edict_t	*prisoner;
	edict_t	*slot_ent;
	int		i;

	if (!PocketBotRescueEnabled ())
		return;

	/* Keep captive skins visible even if a bot later occupies a display slot. */
	for (i = 0; i < pb_rescue_count; i++)
	{
		if (pb_rescue_list[i].used)
			continue;
		prisoner = pb_rescue_list[i].ent;
		if (!prisoner || !prisoner->inuse || prisoner->health <= 0)
			continue;
		if (PocketBotOriginSubmerged (prisoner->s.origin))
		{
			gi.dprintf ("PocketBot: removing underwater captive at %s\n",
				vtos (prisoner->s.origin));
			PocketBotReleaseDisplaySlot (pb_rescue_list[i].display_slot);
			pb_rescue_list[i].display_slot = -1;
			pb_rescue_list[i].used = true;
			pb_rescue_list[i].ent = NULL;
			G_FreeEdict (prisoner);
			continue;
		}
		if (pb_rescue_list[i].display_slot < 0)
		{
			/* Previously exhausted — keep trying as bots disconnect/stow. */
			pb_rescue_list[i].display_slot = PocketBotAllocDisplaySlot ();
			if (pb_rescue_list[i].display_slot >= 0)
				PocketBotDressPrisoner (prisoner, pb_rescue_list[i].skin,
					pb_rescue_list[i].display_slot);
			continue;
		}
		slot_ent = g_edicts + 1 + pb_rescue_list[i].display_slot;
		if (slot_ent->inuse
			|| PocketBotCorpseUsesClientSlot (pb_rescue_list[i].display_slot)
			|| prisoner->s.modelindex != (MAX_MODELS - 1)
			|| (prisoner->s.skinnum & 0xff) != pb_rescue_list[i].display_slot)
		{
			/* Slot stolen by a live client or a corpse skin, or actor code
			   overwrote skinnum (an empty slot draws as male/grunt, a
			   stolen one draws as whoever died in it). */
			if (slot_ent->inuse
				|| PocketBotCorpseUsesClientSlot (pb_rescue_list[i].display_slot))
				pb_rescue_list[i].display_slot = PocketBotAllocDisplaySlot ();
			PocketBotDressPrisoner (prisoner, pb_rescue_list[i].skin,
				pb_rescue_list[i].display_slot);
		}
	}

	if (level.time < 3.0f)
		return;

	for (i = 0; i < pb_rescue_count; i++)
	{
		int		p;
		edict_t	*liberator;
		edict_t	*best;
		float	best_dist;
		float	dist;

		if (pb_rescue_list[i].used)
			continue;

		prisoner = pb_rescue_list[i].ent;
		if (!prisoner || !prisoner->inuse || prisoner->health <= 0)
		{
			PocketBotReleaseDisplaySlot (pb_rescue_list[i].display_slot);
			pb_rescue_list[i].display_slot = -1;
			pb_rescue_list[i].used = true;
			pb_rescue_list[i].ent = NULL;
			continue;
		}

		best = NULL;
		best_dist = 99999;
		for (p = 0; p < num_players; p++)
		{
			liberator = players[p];
			if (!PocketBotIsLiberator (liberator))
				continue;
			if (!PocketBotRescueInTouch (liberator, prisoner))
				continue;
			dist = entdist (liberator, prisoner);
			if (dist < best_dist)
			{
				best_dist = dist;
				best = liberator;
			}
		}
		if (!best)
			continue;

		if (PocketBotConvertPrisoner (prisoner, best))
		{
			pb_rescue_list[i].used = true;
			pb_rescue_list[i].ent = NULL;
			return;	/* one per tick */
		}
		/* Slot pressure: keep scanning other captives this frame. */
	}
}

void PocketBotPinBotModels (void)
{
	int		i;

	if (!PocketBotsEnabled ())
		return;

	for (i = 0; i < num_players; i++)
	{
		edict_t	*bot;
		int		slot;
		qboolean	stolen;

		bot = players[i];
		if (!bot || !bot->inuse || !bot->bot_client || !bot->client)
			continue;
		if (bot->health <= 0 || bot->deadflag)
			continue;
		if (bot->flags & FL_POCKETBOT_STOWED)
			continue;

		slot = (int)(bot - g_edicts - 1) & 0xff;
		stolen = false;
		/* A corpse left on this client slot keeps the dead enemy's skin
		   in the configstring, so this bot draws as that enemy until
		   respawn rewrites userinfo. */
		if (PocketBotCorpseUsesClientSlot (slot))
		{
			PocketBotMigrateCorpsesOffSlot (slot);
			if (!PocketBotCorpseUsesClientSlot (slot))
				stolen = true;
		}
		if (bot->s.modelindex == (MAX_MODELS - 1)
			&& (bot->s.skinnum & 0xff) == slot
			&& !stolen)
			continue;

		bot->s.modelindex = MAX_MODELS - 1;
		bot->s.modelindex2 = MAX_MODELS - 1;
		bot->s.skinnum = (bot->s.skinnum & ~0xff) | slot;
		if (bot->botdata && bot->botdata->skin && bot->botdata->skin[0])
			PocketBotApplyIdentity (bot, NULL, bot->botdata->skin);
	}
}
