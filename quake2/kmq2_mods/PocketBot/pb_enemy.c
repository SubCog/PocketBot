#include "g_local.h"
#include "m_player.h"
#include "p_trail.h"
#include "pb_enemy.h"
#include "pb_tether.h"
#include "pb_loadout.h"
#include "pb_skill.h"
#include "pb_rescue.h"
#include "pb_route.h"
#include "bot_procs.h"

extern qboolean trail_active;

#define PB_ENEMY_MAX_EXITS		32
#define PB_ENEMY_MAX_ROSTER		64
#define PB_ENEMY_NAME_SIZE		64
#define PB_ENEMY_SKIN_SIZE		64

static cvar_t	*pb_enemy_num;
static cvar_t	*pb_enemy_leash;
static cvar_t	*pb_enemy_lives;
static cvar_t	*pb_enemy_health;
static cvar_t	*pb_enemy_pickup;

static qboolean	pb_enemy_spawned;
static qboolean	pb_enemy_spawning;

/* Stagger pack spawn so 20 enemies don't all appear in one frame. */
#define PB_ENEMY_SPAWN_PER_FRAME	3
static int		pb_enemy_spawn_want;
static int		pb_enemy_spawn_done;
static edict_t	*pb_enemy_spawn_exit;
static vec3_t	pb_enemy_spawn_center;
static char		pb_enemy_spawn_place[32];

typedef struct pb_enemy_roster_s
{
	char	name[PB_ENEMY_NAME_SIZE];
	char	skin[PB_ENEMY_SKIN_SIZE];
} pb_enemy_roster_t;

static pb_enemy_roster_t	pb_enemy_roster[PB_ENEMY_MAX_ROSTER];
static int					pb_enemy_roster_count;
static int					pb_enemy_roster_next;

static const char *pb_enemy_stock_skins[] = {
	"male/grunt",
	"male/cipher",
	"male/flak",
	"male/pointman",
	"male/major",
	"male/recon",
	NULL
};

extern edict_t *spawn_bot_with_botdata (bot_info_t *botdata);
extern bot_info_t *teambot_list;
extern void PutClientInServer (edict_t *ent);
extern void botDisconnect (edict_t *bot);

static void PocketBotEnemyRelocate (edict_t *bot, vec3_t center, int slot);
static qboolean PocketBotEnemyFindFloorSpot (edict_t *bot, vec3_t center, int slot, vec3_t out);

qboolean PocketBotEnemySpawning (void)
{
	return pb_enemy_spawning;
}

qboolean PocketBotEnemyPickupsAllowed (void)
{
	int	mapped;

	mapped = PocketBotLoadoutMapEnemyPickup ();
	if (mapped >= 0)
		return mapped ? true : false;
	if (!pb_enemy_pickup)
		return true;
	return pb_enemy_pickup->value != 0.0f;
}

void PocketBotEnemyInit (void)
{
	pb_enemy_num = gi.cvar ("pb_enemy_num", "0", CVAR_ARCHIVE);
	/* Same scale as squad tether: level 1–10 (× pb_leash_step units). */
	pb_enemy_leash = gi.cvar ("pb_enemy_leash", "3", CVAR_ARCHIVE);
	/* 0 = unlimited combat lives; default 1 = one life (permadeath). */
	pb_enemy_lives = gi.cvar ("pb_enemy_lives", "1", CVAR_ARCHIVE);
	/* Absolute HP; 0 = invulnerable; capped at 9999 (same as rescues). */
	pb_enemy_health = gi.cvar ("pb_enemy_health", "100", CVAR_ARCHIVE);
	/* 1 = enemies may pick up weapons, ammo, and items. 0 = loadout only. */
	pb_enemy_pickup = gi.cvar ("pb_enemy_pickup", "1", CVAR_ARCHIVE);
	pb_enemy_spawned = false;
	pb_enemy_spawning = false;
	pb_enemy_spawn_want = 0;
	pb_enemy_spawn_done = 0;
	pb_enemy_spawn_exit = NULL;
	VectorClear (pb_enemy_spawn_center);
	pb_enemy_spawn_place[0] = 0;
	pb_enemy_roster_count = 0;
	pb_enemy_roster_next = 0;
}

/*
 * pb_enemy_leash is a tether level (1–10). Older configs stored raw units
 * (e.g. 400); convert those so radius stays sensible.
 */
static int PocketBotEnemyLeashLevel (void)
{
	float	raw;
	int		leash_lvl;
	int		mapped;

	mapped = PocketBotLoadoutMapEnemyLeash ();
	if (mapped >= 1 && mapped <= 10)
		return mapped;

	raw = pb_enemy_leash ? pb_enemy_leash->value : 3.0f;
	if (raw > 10.0f)
	{
		leash_lvl = (int)((raw / 200.0f) + 0.5f);
		if (leash_lvl < 1)
			leash_lvl = 1;
		if (leash_lvl > 10)
			leash_lvl = 10;
		return leash_lvl;
	}
	leash_lvl = (int)raw;
	if (leash_lvl < 1)
		leash_lvl = 1;
	if (leash_lvl > 10)
		leash_lvl = 10;
	return leash_lvl;
}

static void PocketBotEnemyClearSafety (edict_t *bot)
{
	if (!bot)
		return;
	/* spawn_bot leaves safety_mode on — that zeros T_Damage take and blocked
	   both wake-on-shot and killing while dormant. Sleepers must be hittable. */
	bot->takedamage = DAMAGE_YES;
	bot->s.effects &= ~EF_HALF_DAMAGE;
	if (bot->client)
	{
		bot->client->safety_mode = false;
		bot->client->safety_time = 0;
	}
}

static void PocketBotEnemyGoDormant (edict_t *bot)
{
	if (!bot)
		return;
	bot->flags |= FL_POCKETBOT_DORMANT;
	bot->enemy = bot->goalentity = bot->movetarget = NULL;
	bot->target_ent = NULL;
	bot->pb_tether_breach_start = 0;
	VectorClear (bot->velocity);
	PocketBotEnemyClearSafety (bot);
}

static qboolean PocketBotEnemyEmbedded (edict_t *bot)
{
	trace_t	tr;
	vec3_t	mins, maxs;

	if (!bot)
		return false;
	VectorCopy (bot->mins, mins);
	VectorCopy (bot->maxs, maxs);
	if (mins[0] == 0 && maxs[0] == 0)
	{
		VectorSet (mins, -16, -16, -24);
		VectorSet (maxs, 16, 16, 32);
	}
	tr = gi.trace (bot->s.origin, mins, maxs, bot->s.origin, bot, MASK_PLAYERSOLID);
	return tr.startsolid || tr.allsolid;
}

/* Step a bot up until the head is out of water. Pools are not floors. */
static void PocketBotEnemyLeaveLiquid (edict_t *bot)
{
	vec3_t	dry;
	int		step;
	trace_t	tr;

	if (!bot || !PocketBotOriginSubmerged (bot->s.origin))
		return;

	VectorSet (bot->mins, -16, -16, -24);
	VectorSet (bot->maxs, 16, 16, 32);
	for (step = 1; step <= 16; step++)
	{
		VectorCopy (bot->s.origin, dry);
		dry[2] += 32.0f * (float)step;
		if (PocketBotOriginSubmerged (dry))
			continue;
		tr = gi.trace (dry, bot->mins, bot->maxs, dry, bot, MASK_PLAYERSOLID);
		if (tr.startsolid || tr.allsolid)
			continue;
		gi.unlinkentity (bot);
		VectorCopy (dry, bot->s.origin);
		VectorCopy (dry, bot->s.old_origin);
		VectorClear (bot->velocity);
		if (bot->client)
		{
			bot->client->ps.pmove.origin[0] = dry[0] * 8;
			bot->client->ps.pmove.origin[1] = dry[1] * 8;
			bot->client->ps.pmove.origin[2] = dry[2] * 8;
		}
		gi.linkentity (bot);
		return;
	}
}

/* Drop a wedged / stacked / far-from-anchor hostile onto a clear floor.
   Standing still in the open is left alone. */
static void PocketBotEnemySettle (edict_t *bot)
{
	vec3_t	delta;
	vec3_t	spot;
	float	dist;

	if (!bot || !bot->inuse)
		return;

	VectorSubtract (bot->s.origin, bot->pb_tether_anchor, delta);
	dist = VectorLength (delta);
	/* Spread around the anchor is normal. Pull stragglers, anyone wedged in
	   a brush (Pmove never starts), and anyone left under water. */
	if (dist <= 256.0f && !PocketBotEnemyEmbedded (bot)
		&& !PocketBotOriginSubmerged (bot->s.origin))
		return;
	if (bot->pb_tether_breach_start > 0
		&& level.time - bot->pb_tether_breach_start < 0.5f)
		return;
	bot->pb_tether_breach_start = level.time;

	if (PocketBotEnemyFindFloorSpot (bot, bot->pb_tether_anchor,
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
		return;
	}

	PocketBotBreachTeleport (bot);
	PocketBotEnemyLeaveLiquid (bot);
}

static void PocketBotEnemyWakeOne (edict_t *bot)
{
	if (!bot || !(bot->flags & FL_POCKETBOT_DORMANT))
		return;
	bot->flags &= ~FL_POCKETBOT_DORMANT;
	PocketBotEnemyClearSafety (bot);

	/* Out-of-PVS Eraser scheduling parks nextthink at -1. Force a think
	   this frame so a woken bot actually starts combat AI. */
	if (!bot->think)
		bot->think = monster_think;
	if (bot->nextthink <= 0 || bot->nextthink > level.time)
		bot->nextthink = level.time;

	/* Snap out of the exit brush / pile. Breach is silent (no teleport TE). */
	PocketBotEnemySettle (bot);
}

static qboolean PocketBotEnemyAnyPeerAwake (edict_t *bot)
{
	edict_t	*other;
	int		i;

	for (i = 1; i < globals.num_edicts; i++)
	{
		other = &g_edicts[i];
		if (other == bot || !other->inuse || !other->bot_client)
			continue;
		if (!(other->flags & FL_POCKETBOT_ENEMY))
			continue;
		if (other->flags & FL_POCKETBOT_DORMANT)
			continue;
		if (other->health <= 0)
			continue;
		return true;
	}
	return false;
}

static int PocketBotEnemyCountDormant (void)
{
	edict_t	*other;
	int		i;
	int		n = 0;

	for (i = 1; i < globals.num_edicts; i++)
	{
		other = &g_edicts[i];
		if (!other->inuse || !other->bot_client)
			continue;
		if (!(other->flags & FL_POCKETBOT_ENEMY))
			continue;
		if (!(other->flags & FL_POCKETBOT_DORMANT))
			continue;
		if (other->health <= 0)
			continue;
		n++;
	}
	return n;
}

/* Wake every live dormant hostile. No per-frame budget — the old stagger
   raced with pending-clear and left stragglers asleep forever. Breach
   teleports are silent and rail TE is vanilla, so wake-all is safe. */
static void PocketBotEnemyWakeAllDormant (void)
{
	edict_t	*other;
	int		i;

	for (i = 1; i < globals.num_edicts; i++)
	{
		other = &g_edicts[i];
		if (!other->inuse || !other->bot_client)
			continue;
		if (!(other->flags & FL_POCKETBOT_ENEMY))
			continue;
		if (!(other->flags & FL_POCKETBOT_DORMANT))
			continue;
		PocketBotEnemyWakeOne (other);
	}
}

int PocketBotCountAwakeEnemies (void)
{
	edict_t	*other;
	int		i;
	int		n = 0;

	for (i = 1; i < globals.num_edicts; i++)
	{
		other = &g_edicts[i];
		if (!other->inuse || !other->bot_client)
			continue;
		if (!(other->flags & FL_POCKETBOT_ENEMY))
			continue;
		if (other->flags & FL_POCKETBOT_DORMANT)
			continue;
		if (other->health <= 0)
			continue;
		n++;
	}
	return n;
}

qboolean PocketBotAllowEnemyMuzzleFlash (edict_t *ent)
{
	static int	fx_frame = -1;
	static int	fx_count = 0;
	int			awake;
	int			budget;

	if (!ent || !(ent->flags & FL_POCKETBOT_ENEMY))
		return true;
	if (!PocketBotsEnabled ())
		return true;

	if (fx_frame != level.framenum)
	{
		fx_frame = level.framenum;
		fx_count = 0;
	}
	awake = PocketBotCountAwakeEnemies ();
	if (awake >= 16)
		budget = 4;
	else if (awake >= 8)
		budget = 8;
	else
		return true;
	if (++fx_count > budget)
		return false;
	return true;
}

void PocketBotEnemyWake (edict_t *bot)
{
	if (bot && (bot->flags & FL_POCKETBOT_DORMANT))
	{
		PocketBotEnemyWakeOne (bot);
		gi.dprintf ("PocketBot: enemy %s woke — waking entire pack\n",
			bot->client ? bot->client->pers.netname : "bot");
	}
	PocketBotEnemyWakeAllDormant ();
}

static qboolean PocketBotEnemyShouldWake (edict_t *bot)
{
	edict_t	*other;
	float	radius;
	float	radius2;
	vec3_t	delta;
	int		i;

	if (!bot)
		return false;

	radius = PocketBotTetherRadius (bot);
	if (radius < 64.0f)
		radius = 64.0f;
	radius2 = radius * radius;

	for (i = 0; i < num_players; i++)
	{
		other = players[i];
		if (!other || !other->inuse || !other->client)
			continue;
		if (other->health <= 0)
			continue;
		if (other->flags & (FL_POCKETBOT_ENEMY | FL_POCKETBOT_STOWED | FL_POCKETBOT_CAPTURED))
			continue;
		/* Near the exit tether OR near the body (Relocate can park them off-anchor). */
		VectorSubtract (other->s.origin, bot->pb_tether_anchor, delta);
		if (DotProduct (delta, delta) <= radius2)
			return true;
		VectorSubtract (other->s.origin, bot->s.origin, delta);
		if (DotProduct (delta, delta) <= radius2)
			return true;
	}
	return false;
}

/*
 * Keep dormant enemies frozen until a human/squad/rescue enters their tether.
 * Returns true while still asleep (caller must skip combat AI).
 */
qboolean PocketBotEnemySleepThink (edict_t *bot)
{
	if (!bot || !bot->bot_client)
		return false;
	if (!(bot->flags & FL_POCKETBOT_ENEMY))
		return false;
	if (!(bot->flags & FL_POCKETBOT_DORMANT))
		return false;

	/* Always hittable while asleep (spawn_bot / deploy may re-arm safety). */
	PocketBotEnemyClearSafety (bot);

	/* Pin to a clear floor while asleep. Exit brushes and stacked spawns
	   leave them startsolid; Pmove then never runs, so they look frozen. */
	PocketBotEnemySettle (bot);

	/* Proximity wakes this bot and the whole pack. */
	if (PocketBotEnemyShouldWake (bot))
	{
		PocketBotEnemyWake (bot);
		return false;
	}

	/* Peer already fighting — join the pack immediately. */
	if (PocketBotEnemyAnyPeerAwake (bot))
	{
		PocketBotEnemyWakeAllDormant ();
		return false;
	}

	bot->enemy = bot->goalentity = bot->movetarget = NULL;
	bot->target_ent = NULL;
	VectorClear (bot->velocity);
	if (bot->s.frame < FRAME_stand01 || bot->s.frame > FRAME_stand40)
		bot->s.frame = FRAME_stand01;
	else if (bot->s.frame < FRAME_stand40)
		bot->s.frame++;
	else
		bot->s.frame = FRAME_stand01;
	return true;
}

static int PocketBotConfiguredEnemyLives (void)
{
	int	mapped;

	mapped = PocketBotLoadoutMapEnemyLives ();
	if (mapped >= 0)
		return mapped;
	if (!pb_enemy_lives)
		return 1;
	return (int)pb_enemy_lives->value;
}

static void PocketBotInitEnemyLives (edict_t *bot)
{
	int	lives;

	if (!bot)
		return;
	lives = PocketBotConfiguredEnemyLives ();
	if (lives <= 0)
		bot->count = -1;
	else
		bot->count = lives;
}

static void PocketBotApplyEnemyHealth (edict_t *bot)
{
	int	hp;
	int	mapped;

	if (!bot || !(bot->flags & FL_POCKETBOT_ENEMY))
		return;
	mapped = PocketBotLoadoutMapEnemyHealth ();
	if (mapped >= 0)
		hp = mapped;
	else
	{
		if (!pb_enemy_health)
			return;
		hp = (int)pb_enemy_health->value;
	}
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

/* One saved "name\model/skin" per body-queue entry. The corpse renders through
   CS_PLAYERSKINS[skinnum & 0xff]. Disconnect clears that slot and the client
   substitutes baseclientinfo (male/grunt). skinnum's high byte is the view
   weapon, so an exact slot compare never matched armed bots. */
static char	pb_corpse_cfg[BODY_QUEUE_SIZE][MAX_QPATH];

static edict_t *PocketBotBodyQueEnt (int index)
{
	if (!maxclients || index < 0 || index >= BODY_QUEUE_SIZE)
		return NULL;
	return &g_edicts[(int)maxclients->value + index + 1];
}

static int PocketBotBodyQueIndex (edict_t *body)
{
	int	base;
	int	idx;

	if (!body || !maxclients)
		return -1;
	base = (int)maxclients->value + 1;
	idx = (int)(body - g_edicts) - base;
	if (idx < 0 || idx >= BODY_QUEUE_SIZE)
		return -1;
	return idx;
}

static void PocketBotCorpseConfigString (edict_t *ent, char *out, int outSize)
{
	char		skin[64];
	char		name[16];
	const char	*src;

	skin[0] = 0;
	Com_strcpy (name, sizeof(name), "body");
	if (!ent || !out || outSize < 8)
		return;

	if (ent->client && ent->client->pers.netname[0])
		Com_strcpy (name, sizeof(name), ent->client->pers.netname);
	if (strchr (name, '\\'))
		Com_strcpy (name, sizeof(name), "body");

	if (ent->botdata && ent->botdata->skin && ent->botdata->skin[0])
		Com_strcpy (skin, sizeof(skin), ent->botdata->skin);
	else if (ent->client && ent->client->team
		&& ent->client->team->default_skin && ent->client->team->default_skin[0])
		Com_strcpy (skin, sizeof(skin), ent->client->team->default_skin);
	else if (ent->client)
	{
		src = Info_ValueForKey (ent->client->pers.userinfo, "skin");
		if (src && src[0])
			Com_strcpy (skin, sizeof(skin), src);
	}
	if (!skin[0])
		Com_strcpy (skin, sizeof(skin), "male/grunt");
	Com_sprintf (out, outSize, "%s\\%s", name, skin);
}

qboolean PocketBotCorpseUsesClientSlot (int slot)
{
	edict_t	*body;
	int		i;

	if (slot < 0 || slot >= MAX_CLIENTS)
		return false;
	for (i = 0; i < BODY_QUEUE_SIZE; i++)
	{
		body = PocketBotBodyQueEnt (i);
		if (!body || !body->inuse)
			continue;
		if (body->s.modelindex != (MAX_MODELS - 1))
			continue;
		if ((body->s.skinnum & 0xff) == slot)
			return true;
	}
	return false;
}

static int PocketBotFindFreeCorpseSlot (void)
{
	int		maxc;
	int		i;
	edict_t	*ent;

	maxc = maxclients ? (int)maxclients->value : 0;
	if (maxc < 1)
		maxc = game.maxclients;
	if (maxc > MAX_CLIENTS)
		maxc = MAX_CLIENTS;

	for (i = 0; i < maxc; i++)
	{
		ent = &g_edicts[1 + i];
		if (ent->inuse && ent->client)
			continue;
		if (PocketBotCorpseUsesClientSlot (i))
			continue;
		return i;
	}
	return -1;
}

void PocketBotNoteCorpse (edict_t *body, edict_t *ent)
{
	int	idx;

	idx = PocketBotBodyQueIndex (body);
	if (idx < 0 || !ent)
		return;
	PocketBotCorpseConfigString (ent, pb_corpse_cfg[idx], (int)sizeof(pb_corpse_cfg[idx]));
	/* Refresh the slot now, while the bot is still connected. Disconnect
	   must not be the only writer — an empty string draws as male/grunt. */
	if (body->s.modelindex == (MAX_MODELS - 1) && pb_corpse_cfg[idx][0])
		gi.configstring (CS_PLAYERSKINS + (body->s.skinnum & 0xff), pb_corpse_cfg[idx]);
}

void PocketBotRefreshCorpseSkin (int slot)
{
	edict_t	*body;
	int		i;
	int		idx;

	if (slot < 0 || slot >= MAX_CLIENTS)
		return;
	for (i = 0; i < BODY_QUEUE_SIZE; i++)
	{
		body = PocketBotBodyQueEnt (i);
		if (!body || !body->inuse)
			continue;
		if (body->s.modelindex != (MAX_MODELS - 1))
			continue;
		if ((body->s.skinnum & 0xff) != slot)
			continue;
		idx = PocketBotBodyQueIndex (body);
		if (idx >= 0 && pb_corpse_cfg[idx][0])
			gi.configstring (CS_PLAYERSKINS + slot, pb_corpse_cfg[idx]);
		return;
	}
}

void PocketBotMigrateCorpsesOffSlot (int slot)
{
	edict_t	*body;
	int		i;
	int		neu;
	int		idx;

	if (slot < 0 || slot >= MAX_CLIENTS)
		return;
	if (!PocketBotCorpseUsesClientSlot (slot))
		return;

	for (i = 0; i < BODY_QUEUE_SIZE; i++)
	{
		body = PocketBotBodyQueEnt (i);
		if (!body || !body->inuse)
			continue;
		if (body->s.modelindex != (MAX_MODELS - 1))
			continue;
		if ((body->s.skinnum & 0xff) != slot)
			continue;

		neu = PocketBotFindFreeCorpseSlot ();
		if (neu < 0)
			return;

		idx = PocketBotBodyQueIndex (body);
		if (idx >= 0 && pb_corpse_cfg[idx][0])
			gi.configstring (CS_PLAYERSKINS + neu, pb_corpse_cfg[idx]);
		/* Keep the view-weapon in the high byte; only the client slot moves. */
		body->s.skinnum = (body->s.skinnum & ~0xff) | neu;
		gi.linkentity (body);
	}
}

/* Revive at exit tether — never leave them on player-start pads. */
static void PocketBotEnemyRespawnAtAnchor (edict_t *bot)
{
	vec3_t	anchor;
	int		lives_left;
	char	skin[64];
	char	name[64];

	if (!bot || !bot->client)
		return;

	VectorCopy (bot->pb_tether_anchor, anchor);
	if (VectorLength (anchor) < 1.0f)
		VectorCopy (bot->s.origin, anchor);
	lives_left = bot->count;

	skin[0] = name[0] = 0;
	if (bot->botdata && bot->botdata->skin && bot->botdata->skin[0])
		Com_strcpy (skin, sizeof(skin), bot->botdata->skin);
	else
		Com_strcpy (skin, sizeof(skin),
			Info_ValueForKey (bot->client->pers.userinfo, "skin"));
	if (bot->botdata && bot->botdata->name && bot->botdata->name[0])
		Com_strcpy (name, sizeof(name), bot->botdata->name);
	else
		Com_strcpy (name, sizeof(name), bot->client->pers.netname);

	bot->s.event = EV_PLAYER_TELEPORT;
	PutClientInServer (bot);
	bot->count = lives_left;
	bot->think = monster_think;
	bot->nextthink = level.time;
	bot->movetype = MOVETYPE_WALK;
	bot->svflags &= ~SVF_NOCLIENT;
	bot->s.modelindex = MAX_MODELS - 1;
	bot->s.modelindex2 = MAX_MODELS - 1;
	bot->s.skinnum = (bot - g_edicts - 1) & 0xff;
	bot->flags |= FL_POCKETBOT_ENEMY;
	bot->flags &= ~(FL_POCKETBOT_STOWED | FL_POCKETBOT_CAPTURED | FL_POCKETBOT_RESCUE);
	bot->target_ent = NULL;
	bot->enemy = bot->goalentity = bot->movetarget = NULL;
	bot->viewheight = 22;
	/* PutClientInServer can drop custom skins — restore from botdata. */
	PocketBotApplyIdentity (bot, name[0] ? name : NULL, skin[0] ? skin : NULL);
	PocketBotEnemyRelocate (bot, anchor, 0);
	PocketBotEnemyGoDormant (bot);
	PocketBotApplyRoleSkill (bot);
	PocketBotOnBotSpawned (bot);
	PocketBotApplyEnemyHealth (bot);
	PocketBotApplyEnemyLoadout (bot);

	/* Suicide/crush used to send a fighting bot back to sleep inside the
	   same brush. If the pack is already up, or the player is in tether,
	   come back awake. */
	if (PocketBotCountAwakeEnemies () > 0 || PocketBotEnemyShouldWake (bot))
		PocketBotEnemyWake (bot);
}

/*
 * Combat death for hostiles. Returns true if handled (caller must not
 * fall through to default respawn_bot at the player start).
 */
qboolean PocketBotHandleEnemyDeath (edict_t *bot)
{
	int	mod;

	if (!bot || !bot->bot_client)
		return false;
	if (!(bot->flags & FL_POCKETBOT_ENEMY))
		return false;

	mod = bot->style & ~MOD_FRIENDLY_FIRE;

	/* Environment / nav deaths: free respawn at exit tether. */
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
		PocketBotEnemyRespawnAtAnchor (bot);
		return true;
	default:
		break;
	}

	/* Unlimited combat lives. */
	if (bot->count < 0)
	{
		PocketBotEnemyRespawnAtAnchor (bot);
		return true;
	}

	if (bot->count > 0)
		bot->count--;

	if (bot->count <= 0)
	{
		/* Corpse skin was snapshotted in CopyToBodyQue. Leave that
		   configstring up — clearing it here is what painted them grunt. */
		bot->flags &= ~FL_POCKETBOT_ENEMY;
		botDisconnect (bot);
		return true;
	}

	PocketBotEnemyRespawnAtAnchor (bot);
	return true;
}

void PocketBotEnemyLevelStart (void)
{
	pb_enemy_spawned = false;
	pb_enemy_spawning = false;
	pb_enemy_spawn_want = 0;
	pb_enemy_spawn_done = 0;
	pb_enemy_spawn_exit = NULL;
	VectorClear (pb_enemy_spawn_center);
	pb_enemy_spawn_place[0] = 0;
	pb_enemy_roster_next = 0;
}

/*
============
PocketBotLoadEnemyRoster

Optional enemy_bots.cfg in the game/mod dir (same row format as bots.cfg [bots]).
============
*/
static void PocketBotLoadEnemyRoster (void)
{
	FILE	*f;
	char	filename[256];
	char	line[512];
	char	name[PB_ENEMY_NAME_SIZE];
	char	skin[PB_ENEMY_SKIN_SIZE];
	int		n;
	qboolean	in_bots = false;

	pb_enemy_roster_count = 0;
	pb_enemy_roster_next = 0;

	Com_strcpy (filename, sizeof(filename), GameDir());
	Com_strcat (filename, sizeof(filename), "/enemy_bots.cfg");

	f = fopen (filename, "r");
	if (!f)
		return;

	while (fgets (line, sizeof(line), f) && pb_enemy_roster_count < PB_ENEMY_MAX_ROSTER)
	{
		char	*p = line;
		while (*p == ' ' || *p == '\t')
			p++;
		if (*p == '#' || *p == '\0' || *p == '\n' || *p == '\r')
			continue;
		if (*p == '[')
		{
			in_bots = (Q_strncasecmp (p, "[bots]", 6) == 0);
			continue;
		}
		if (!in_bots)
			continue;
		/* "Name" "model/skin" ... */
		n = sscanf (p, " \"%63[^\"]\" \"%63[^\"]\"", name, skin);
		if (n != 2)
			n = sscanf (p, "\"%63[^\"]\" \"%63[^\"]\"", name, skin);
		if (n != 2)
			continue;
		Com_strcpy (pb_enemy_roster[pb_enemy_roster_count].name,
			sizeof(pb_enemy_roster[0].name), name);
		Com_strcpy (pb_enemy_roster[pb_enemy_roster_count].skin,
			sizeof(pb_enemy_roster[0].skin), skin);
		pb_enemy_roster_count++;
	}
	fclose (f);

	if (pb_enemy_roster_count > 0)
		gi.dprintf ("PocketBot: loaded %d enemy roster entries from enemy_bots.cfg\n",
			pb_enemy_roster_count);
}

static bot_info_t *PocketBotMakeEnemyBotData (const char *name, const char *skin)
{
	bot_info_t	*botdata;
	bot_info_t	*trav;
	size_t		sz = BOTDATA_STRINGSIZE;
	const char	*use_name = (name && name[0]) ? name : "Hostile";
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
	Com_strcpy (botdata->color1, sz, "8B0000");
	botdata->bot_stats.accuracy = 3;
	botdata->bot_stats.aggr = 4;
	botdata->bot_stats.combat = 3;
	botdata->bot_stats.fav_weapon = item_machinegun ? item_machinegun : item_blaster;
	botdata->bot_stats.quad_freak = 0;
	botdata->bot_stats.camper = 0;
	botdata->bot_stats.avg_ping = 0;
	botdata->next = teambot_list;
	teambot_list = botdata;
	return botdata;
}

static void PocketBotEnemyPickIdentity (char *name, size_t nameSize, char *skin, size_t skinSize)
{
	int	idx;

	if (pb_enemy_roster_count > 0)
	{
		idx = pb_enemy_roster_next % pb_enemy_roster_count;
		pb_enemy_roster_next++;
		Com_strcpy (name, nameSize, pb_enemy_roster[idx].name);
		Com_strcpy (skin, skinSize, pb_enemy_roster[idx].skin);
		return;
	}

	idx = pb_enemy_roster_next % 6;
	pb_enemy_roster_next++;
	Com_sprintf (name, nameSize, "Hostile-%d", idx + 1);
	Com_strcpy (skin, skinSize, pb_enemy_stock_skins[idx]);
}

static int PocketBotCollectChangelevels (edict_t **out, int maxOut, qboolean preferNonStar)
{
	edict_t	*ent = NULL;
	edict_t	*all[PB_ENEMY_MAX_EXITS];
	edict_t	*pref[PB_ENEMY_MAX_EXITS];
	int		n_all = 0;
	int		n_pref = 0;
	int		i;
	int		n;

	while ((ent = G_Find (ent, FOFS(classname), "target_changelevel")) != NULL
		&& n_all < PB_ENEMY_MAX_EXITS)
	{
		all[n_all++] = ent;
		if (preferNonStar && ent->map && !strchr (ent->map, '*'))
			pref[n_pref++] = ent;
	}

	n = (preferNonStar && n_pref > 0) ? n_pref : n_all;
	if (n > maxOut)
		n = maxOut;
	for (i = 0; i < n; i++)
		out[i] = (preferNonStar && n_pref > 0) ? pref[i] : all[i];
	return n;
}

/*
 * Prefer route/path distance when Eraser trails exist — Euclidean fails on
 * maps that fold back so the exit sits near the entrance in XYZ.
 */
static float PocketBotEnemyReachDist (edict_t *from, edict_t *to)
{
	float	path;

	if (!from || !to)
		return -1.0f;
	if (trail_active)
	{
		path = PathToEnt (from, to, false, true);
		if (path >= 0.0f)
			return path;
	}
	return entdist (from, to);
}

/*
 * Keep exits that are farthest along the route (or Euclidean fallback).
 * Backtracking pads near the entrance are dropped.
 */
static int PocketBotFilterExitsFarFromHuman (edict_t **exits, int n_exits, edict_t *human)
{
	edict_t	*kept[PB_ENEMY_MAX_EXITS];
	float	dists[PB_ENEMY_MAX_EXITS];
	float	max_dist = 0.0f;
	float	min_keep;
	int		n_kept = 0;
	int		i;

	if (!human || n_exits <= 0)
		return n_exits;

	for (i = 0; i < n_exits; i++)
	{
		dists[i] = PocketBotEnemyReachDist (human, exits[i]);
		if (dists[i] < 0.0f)
			dists[i] = entdist (human, exits[i]);
		if (dists[i] > max_dist)
			max_dist = dists[i];
	}

	/* At least 512, or 55% of the deepest exit. */
	min_keep = max_dist * 0.55f;
	if (min_keep < 512.0f)
		min_keep = 512.0f;

	for (i = 0; i < n_exits; i++)
	{
		if (dists[i] < min_keep)
			continue;
		kept[n_kept++] = exits[i];
	}

	if (n_kept <= 0)
	{
		int	best = 0;
		for (i = 1; i < n_exits; i++)
		{
			if (dists[i] > dists[best])
				best = i;
		}
		exits[0] = exits[best];
		return 1;
	}

	for (i = 0; i < n_kept; i++)
		exits[i] = kept[i];
	return n_kept;
}

/*
 * Prefer a spot near the exit; if that lands too close to the entrance
 * (folded maps), move it somewhere deeper in the level.
 */
#define PB_ENEMY_EXIT_DEADZONE		320.0f
#define PB_ENEMY_MONSTER_RANGE		2200.0f
#define PB_ENEMY_STANDOFF			640.0f
#define PB_ENEMY_MIN_FROM_ENTRANCE	768.0f

static qboolean PocketBotEnemyIsCombatStrogg (edict_t *ent)
{
	if (!ent || !ent->inuse || ent->bot_client || ent->client)
		return false;
	if (!(ent->svflags & SVF_MONSTER) || ent->health <= 0 || ent->deadflag)
		return false;
	if (ent->monsterinfo.aiflags & AI_GOOD_GUY)
		return false;
	if (ent->solid == SOLID_NOT)
		return false;
	return true;
}

static float PocketBotEnemyDistFromEntrance (vec3_t spot, edict_t *human)
{
	vec3_t	delta;

	if (!human || !spot)
		return 99999.0f;
	VectorSubtract (spot, human->s.origin, delta);
	return VectorLength (delta);
}

static qboolean PocketBotEnemyTooCloseToEntrance (vec3_t spot, edict_t *human)
{
	return (PocketBotEnemyDistFromEntrance (spot, human) < PB_ENEMY_MIN_FROM_ENTRANCE);
}

/* Primary: near-exit Strogg / cluster / standoff / exit pad. */
static void PocketBotEnemyPickNearExit (edict_t *exit_ent, edict_t *human,
	vec3_t out, const char **reason)
{
	edict_t	*ent;
	edict_t	*best = NULL;
	float	best_score = -1.0f;
	float	d_exit;
	float	d_reach;
	float	dz;
	vec3_t	dir;
	vec3_t	centroid;
	int		near_count = 0;
	float	len;
	int		i;

	VectorClear (centroid);

	for (i = 1; i < globals.num_edicts; i++)
	{
		ent = &g_edicts[i];
		if (!PocketBotEnemyIsCombatStrogg (ent))
			continue;

		d_exit = entdist (ent, exit_ent);
		if (d_exit < PB_ENEMY_EXIT_DEADZONE || d_exit > PB_ENEMY_MONSTER_RANGE)
			continue;
		dz = fabs (ent->s.origin[2] - exit_ent->s.origin[2]);
		if (dz > 256.0f && d_exit > 800.0f)
			continue;

		VectorAdd (centroid, ent->s.origin, centroid);
		near_count++;

		if (human)
			d_reach = PocketBotEnemyReachDist (human, ent);
		else
			d_reach = -1.0f;
		if (d_reach < 0.0f)
			d_reach = (human ? entdist (human, ent) : (10000.0f - d_exit));

		/* Deepest reach, slight pull toward the exit. */
		d_reach = d_reach - (d_exit * 0.15f);
		if (d_reach > best_score)
		{
			best_score = d_reach;
			best = ent;
		}
	}

	if (best)
	{
		VectorCopy (best->s.origin, out);
		if (reason)
			*reason = trail_active ? "strogg-path" : "strogg";
		return;
	}

	if (near_count >= 2)
	{
		VectorScale (centroid, 1.0f / (float)near_count, centroid);
		VectorCopy (centroid, out);
		if (reason)
			*reason = "cluster";
		return;
	}

	if (human)
	{
		VectorSubtract (human->s.origin, exit_ent->s.origin, dir);
		dir[2] = 0.0f;
		len = VectorLength (dir);
		if (len > 64.0f)
		{
			dir[0] /= len;
			dir[1] /= len;
			VectorMA (exit_ent->s.origin, PB_ENEMY_STANDOFF, dir, out);
			out[2] = exit_ent->s.origin[2];
			if (reason)
				*reason = "standoff";
			return;
		}
	}

	VectorCopy (exit_ent->s.origin, out);
	if (reason)
		*reason = "exit";
}

/* Alternate: somewhere clearly away from the entrance. */
static qboolean PocketBotEnemyPickAwayFromEntrance (edict_t *human, edict_t *exit_ent,
	vec3_t out, const char **reason)
{
	edict_t	*ent;
	edict_t	*best = NULL;
	float	best_score = -1.0f;
	float	d;
	int		i;

	if (!human)
		return false;

	for (i = 1; i < globals.num_edicts; i++)
	{
		ent = &g_edicts[i];
		if (!PocketBotEnemyIsCombatStrogg (ent))
			continue;

		d = PocketBotEnemyReachDist (human, ent);
		if (d < 0.0f)
			d = entdist (human, ent);
		if (d < PB_ENEMY_MIN_FROM_ENTRANCE)
			continue;
		/* Prefer candidates that aren't on top of the exit pad either. */
		if (exit_ent && entdist (ent, exit_ent) < PB_ENEMY_EXIT_DEADZONE)
			continue;
		if (d > best_score)
		{
			best_score = d;
			best = ent;
		}
	}

	if (!best)
		return false;

	VectorCopy (best->s.origin, out);
	if (reason)
		*reason = "reloc-entrance";
	return true;
}

static qboolean PocketBotEnemyPickSpawnCenter (edict_t *exit_ent, edict_t *human,
	vec3_t out, const char **reason)
{
	const char	*place = "exit";
	vec3_t		alt;

	if (!exit_ent)
		return false;

	PocketBotEnemyPickNearExit (exit_ent, human, out, &place);

	/* Folded maps: near-exit pick can land on the entrance. Move it. */
	if (human && PocketBotEnemyTooCloseToEntrance (out, human))
	{
		gi.dprintf ("PocketBot: enemy near-exit pick too close to entrance (%.0f u) — relocating\n",
			PocketBotEnemyDistFromEntrance (out, human));
		if (PocketBotEnemyPickAwayFromEntrance (human, exit_ent, alt, &place))
			VectorCopy (alt, out);
		else
		{
			/* Last resort: keep exit pad but log it. */
			place = "exit-near-entrance";
		}
	}

	if (reason)
		*reason = place;
	return true;
}

/*
 * Search for a real floor near center (lifted centers + drop traces).
 * changelevel / standoff points are often mid-air or inside brushes.
 */
static qboolean PocketBotEnemyFindFloorSpot (edict_t *bot, vec3_t center, int slot, vec3_t out)
{
	static const float lifts[] = { 0.0f, 24.0f, 48.0f, 96.0f, 160.0f, 256.0f, 384.0f };
	vec3_t	try_center, start, end;
	trace_t	tr;
	int		i;

	if (slot < 0)
		slot = 0;

	for (i = 0; i < (int)(sizeof(lifts) / sizeof(lifts[0])); i++)
	{
		VectorCopy (center, try_center);
		try_center[2] += lifts[i];
		if (PocketBotFindClearSpotNearOrigin (bot, try_center, slot + i, out))
			return true;
	}

	VectorSet (bot->mins, -16, -16, -24);
	VectorSet (bot->maxs, 16, 16, 32);
	for (i = 0; i < (int)(sizeof(lifts) / sizeof(lifts[0])); i++)
	{
		VectorCopy (center, start);
		start[2] += lifts[i] + 64.0f;
		VectorCopy (start, end);
		end[2] = center[2] - 512.0f;
		tr = gi.trace (start, bot->mins, bot->maxs, end, bot, MASK_PLAYERSOLID);
		if (tr.startsolid || tr.allsolid || tr.fraction >= 1.0f)
			continue;
		if (gi.pointcontents (tr.endpos) & (CONTENTS_SOLID | CONTENTS_LAVA | CONTENTS_SLIME | CONTENTS_WATER))
			continue;
		VectorCopy (tr.endpos, out);
		out[2] += 1.0f;
		if (PocketBotOriginSubmerged (out))
			continue;
		return true;
	}

	return false;
}

static void PocketBotEnemyRelocate (edict_t *bot, vec3_t center, int slot)
{
	vec3_t	spot;
	vec3_t	anchor;

	/* Tether around the last-room center (not the moving elevator exit). */
	VectorCopy (center, anchor);

	gi.unlinkentity (bot);

	if (PocketBotEnemyFindFloorSpot (bot, center, slot, spot))
		VectorCopy (spot, bot->s.origin);
	else if (PocketBotFindClearSpotNearOrigin (bot, center, slot, spot))
		VectorCopy (spot, bot->s.origin);
	else
	{
		VectorCopy (center, bot->s.origin);
		bot->s.origin[2] += 24.0f;
	}

	VectorCopy (bot->s.origin, bot->s.old_origin);
	VectorClear (bot->velocity);
	bot->groundentity = NULL;
	if (bot->client)
	{
		bot->client->ps.pmove.origin[0] = bot->s.origin[0] * 8;
		bot->client->ps.pmove.origin[1] = bot->s.origin[1] * 8;
		bot->client->ps.pmove.origin[2] = bot->s.origin[2] * 8;
	}
	gi.linkentity (bot);

	VectorCopy (anchor, bot->pb_tether_anchor);
	bot->pb_tether_radius = PocketBotRadiusForLevel (PocketBotEnemyLeashLevel ());
	PocketBotEnemyLeaveLiquid (bot);
}

static edict_t *PocketBotEnemySpawnOne (edict_t *exit_or_null, int index,
	vec3_t shared_center, const char *place_name)
{
	edict_t		*bot;
	edict_t		*human;
	bot_info_t	*botdata;
	char		name[PB_ENEMY_NAME_SIZE];
	char		skin[PB_ENEMY_SKIN_SIZE];
	vec3_t		center;
	const char	*place = place_name ? place_name : "exit";

	PocketBotEnemyPickIdentity (name, sizeof(name), skin, sizeof(skin));
	botdata = PocketBotMakeEnemyBotData (name, skin);
	if (!botdata)
		return NULL;

	pb_enemy_spawning = true;
	bot = spawn_bot_with_botdata (botdata);
	pb_enemy_spawning = false;

	if (!bot)
		return NULL;

	bot->flags |= FL_POCKETBOT_ENEMY;
	bot->flags &= ~(FL_POCKETBOT_STOWED | FL_POCKETBOT_CAPTURED | FL_POCKETBOT_RESCUE);
	bot->target_ent = NULL;
	bot->svflags &= ~SVF_NOCLIENT;
	bot->solid = SOLID_BBOX;
	bot->movetype = MOVETYPE_WALK;

	if (!exit_or_null || !shared_center)
	{
		botDisconnect (bot);
		return NULL;
	}

	human = PocketBotHuman ();
	VectorCopy (shared_center, center);
	PocketBotEnemyRelocate (bot, center, index);

	PocketBotInitEnemyLives (bot);
	PocketBotEnemyGoDormant (bot);
	PocketBotApplyRoleSkill (bot);
	PocketBotApplyEnemyHealth (bot);
	PocketBotApplyEnemyLoadout (bot);

	gi.dprintf ("PocketBot: enemy %s near %s (tether L%d / %.0f u, lives %d, dormant, %.0f u from entrance)\n",
		bot->client ? bot->client->pers.netname : name,
		place,
		PocketBotEnemyLeashLevel (),
		bot->pb_tether_radius,
		bot->count,
		human ? PocketBotEnemyDistFromEntrance (bot->s.origin, human) : -1.0f);

	return bot;
}

void PocketBotEnemyThink (void)
{
	edict_t		*exits[PB_ENEMY_MAX_EXITS];
	edict_t		*human;
	edict_t		*exit_ent;
	vec3_t		center;
	const char	*place = "exit";
	float		best_dist;
	float		d;
	int			n_exits;
	int			want;
	int			i;
	int			best;
	int			batch;

	if (!PocketBotsEnabled ())
		return;
	if (RouteMappingHoldBots ())
		return;

	/* Eraser only thinks out-of-sight bots a few at a time and then sets
	   nextthink = -1. A dormant bot that never thinks never notices the
	   player. Pull every hostile back onto the think schedule. */
	{
		edict_t	*other;
		int		n;

		for (n = 1; n < globals.num_edicts; n++)
		{
			other = &g_edicts[n];
			if (!other->inuse || !other->bot_client)
				continue;
			if (!(other->flags & FL_POCKETBOT_ENEMY))
				continue;
			if (other->health <= 0 || other->deadflag)
				continue;
			/* Eraser parks out-of-sight bots at nextthink -1, and a bad
			   modelindex freezes bot_AnimateFrames on frame 0 (a statue)
			   while the client draws male/grunt. Pin both every frame. */
			other->think = monster_think;
			other->nextthink = level.time;
			other->movetype = MOVETYPE_WALK;
			other->svflags &= ~SVF_NOCLIENT;
			other->solid = SOLID_BBOX;
			if (other->s.modelindex != (MAX_MODELS - 1)
				|| ((other->s.skinnum & 0xff) != (int)(other - g_edicts - 1)))
			{
				other->s.modelindex = MAX_MODELS - 1;
				other->s.modelindex2 = MAX_MODELS - 1;
				other->s.skinnum = (other->s.skinnum & ~0xff)
					| ((other - g_edicts - 1) & 0xff);
				if (other->botdata && other->botdata->skin && other->botdata->skin[0])
					PocketBotApplyIdentity (other, NULL, other->botdata->skin);
			}
			if (PocketBotEnemyEmbedded (other) || PocketBotOriginSubmerged (other->s.origin))
				PocketBotEnemySettle (other);
		}
	}

	/* Proximity wake does not depend on that bot having thought this frame. */
	{
		edict_t	*other;
		int		n;
		qboolean	wake = false;

		if (PocketBotCountAwakeEnemies () > 0 && PocketBotEnemyCountDormant () > 0)
			wake = true;
		else
		{
			for (n = 1; n < globals.num_edicts; n++)
			{
				other = &g_edicts[n];
				if (!other->inuse || !other->bot_client)
					continue;
				if (!(other->flags & FL_POCKETBOT_ENEMY))
					continue;
				if (!(other->flags & FL_POCKETBOT_DORMANT))
					continue;
				if (PocketBotEnemyShouldWake (other))
				{
					wake = true;
					break;
				}
			}
		}
		if (wake)
			PocketBotEnemyWakeAllDormant ();
	}

	if (pb_enemy_spawned)
		return;
	if (level.time <= 1.0f)
		return;
	human = PocketBotHuman ();
	if (!human)
		return;

	/* Continue a staggered spawn already in progress. */
	if (pb_enemy_spawn_want > 0 && pb_enemy_spawn_done < pb_enemy_spawn_want
		&& pb_enemy_spawn_exit && pb_enemy_spawn_exit->inuse)
	{
		batch = 0;
		while (pb_enemy_spawn_done < pb_enemy_spawn_want && batch < PB_ENEMY_SPAWN_PER_FRAME)
		{
			if (!PocketBotEnemySpawnOne (pb_enemy_spawn_exit, pb_enemy_spawn_done,
					pb_enemy_spawn_center, pb_enemy_spawn_place[0] ? pb_enemy_spawn_place : "exit"))
				gi.dprintf ("PocketBot: failed to spawn enemy #%d\n", pb_enemy_spawn_done + 1);
			pb_enemy_spawn_done++;
			batch++;
		}
		if (pb_enemy_spawn_done >= pb_enemy_spawn_want)
		{
			pb_enemy_spawned = true;
			pb_enemy_spawn_want = 0;
			pb_enemy_spawn_exit = NULL;
		}
		return;
	}

	want = PocketBotLoadoutMapEnemyCount ();
	if (want < 0)
		want = pb_enemy_num ? (int)pb_enemy_num->value : 0;
	if (want < 0)
		want = 0;
	/* Soft cap — keep headroom for human + squad + rescues in maxclients. */
	if (want > 24)
		want = 24;
	if (want <= 0)
	{
		pb_enemy_spawned = true;
		return;
	}

	if (pb_enemy_roster_count <= 0)
		PocketBotLoadEnemyRoster ();

	n_exits = PocketBotCollectChangelevels (exits, PB_ENEMY_MAX_EXITS, true);
	n_exits = PocketBotFilterExitsFarFromHuman (exits, n_exits, human);
	if (n_exits <= 0)
	{
		gi.dprintf ("PocketBot: no far exits found — skipping enemy spawn\n");
		pb_enemy_spawned = true;
		return;
	}

	/* One fight: farthest far-exit only (round-robin left half the pack asleep). */
	best = 0;
	best_dist = PocketBotEnemyReachDist (human, exits[0]);
	if (best_dist < 0.0f)
		best_dist = entdist (human, exits[0]);
	for (i = 1; i < n_exits; i++)
	{
		d = PocketBotEnemyReachDist (human, exits[i]);
		if (d < 0.0f)
			d = entdist (human, exits[i]);
		if (d > best_dist)
		{
			best_dist = d;
			best = i;
		}
	}
	exit_ent = exits[best];

	if (!PocketBotEnemyPickSpawnCenter (exit_ent, human, center, &place))
	{
		gi.dprintf ("PocketBot: could not pick enemy spawn center — skipping\n");
		pb_enemy_spawned = true;
		return;
	}

	gi.dprintf ("PocketBot: spawning %d enemy bot(s) at %s (%.0f u from entrance, %d far exit candidate(s), %d/frame)\n",
		want, place, best_dist, n_exits, PB_ENEMY_SPAWN_PER_FRAME);

	/* Arm staggered spawn; first batch runs this frame. */
	pb_enemy_spawn_want = want;
	pb_enemy_spawn_done = 0;
	pb_enemy_spawn_exit = exit_ent;
	VectorCopy (center, pb_enemy_spawn_center);
	Com_strcpy (pb_enemy_spawn_place, sizeof(pb_enemy_spawn_place), place ? place : "exit");

	batch = 0;
	while (pb_enemy_spawn_done < pb_enemy_spawn_want && batch < PB_ENEMY_SPAWN_PER_FRAME)
	{
		if (!PocketBotEnemySpawnOne (pb_enemy_spawn_exit, pb_enemy_spawn_done,
				pb_enemy_spawn_center, pb_enemy_spawn_place))
			gi.dprintf ("PocketBot: failed to spawn enemy #%d\n", pb_enemy_spawn_done + 1);
		pb_enemy_spawn_done++;
		batch++;
	}
	if (pb_enemy_spawn_done >= pb_enemy_spawn_want)
	{
		pb_enemy_spawned = true;
		pb_enemy_spawn_want = 0;
		pb_enemy_spawn_exit = NULL;
	}
}
