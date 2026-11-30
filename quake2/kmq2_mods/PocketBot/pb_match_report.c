/*
 * Authoritative match stats + objective evaluation for the launcher.
 * Writes pb_match_result.json atomically under GameDir().
 */
#include "g_local.h"
#include "pb_match_report.h"
#include "pb_rescue.h"
#include "pb_route.h"

#define PB_BRIEF_NAME		"pb_challenge.json"
#define PB_RESULT_NAME		"pb_match_result.json"
#define PB_RESULT_TMP		"pb_match_result.json.tmp"
#define PB_MAX_OBJS			16
#define PB_ID_LEN			80
#define PB_TYPE_LEN			40
#define PB_NAME_LEN			64
#define PB_WK_COUNT			13

enum {
	WK_BLASTER = 0,
	WK_SHOTGUN,
	WK_SSHOTGUN,
	WK_MACHINEGUN,
	WK_CHAINGUN,
	WK_GRENADE,
	WK_GLAUNCHER,
	WK_ROCKET,
	WK_HYPER,
	WK_RAIL,
	WK_BFG,
	WK_TELEFRAG,
	WK_OTHER
};

static const char *wk_names[PB_WK_COUNT] = {
	"blaster", "shotgun", "sshotgun", "machinegun", "chaingun",
	"grenade", "grenadelauncher", "rocket", "hyperblaster", "railgun",
	"bfg", "telefrag", "other"
};

typedef struct {
	char	id[PB_ID_LEN];
	char	type[PB_TYPE_LEN];
	int		value;
	int		required;
	int		survive;		/* modifier: deaths must stay 0 */
	char	weapon[32];
} pb_obj_t;

typedef struct {
	int		used;
	char	name[PB_NAME_LEN];
	int		bot;
	int		team;
	int		score;
	int		kills;
	int		deaths;
	int		suicides;
	int		streak;
	int		streak_max;
	int		weapon_kills[PB_WK_COUNT];
	int		damage_dealt;
	int		damage_taken;
	int		health_end;
} pb_player_stat_t;

static pb_player_stat_t	pb_stats[MAX_CLIENTS];
static pb_obj_t			pb_objs[PB_MAX_OBJS];
static int				pb_obj_count;
static char				pb_challenge_id[PB_ID_LEN];
static char				pb_kind[32];
static int				pb_wrote;
static float			pb_start_time;

static int PB_ClientIndex (edict_t *ent)
{
	int		n;

	if (!ent || !ent->client)
		return -1;
	n = ent - g_edicts - 1;
	if (n < 0 || n >= game.maxclients || n >= MAX_CLIENTS)
		return -1;
	return n;
}

static int PB_WeaponBucket (int mod)
{
	mod &= ~MOD_FRIENDLY_FIRE;
	switch (mod)
	{
	case MOD_BLASTER:
	case MOD_BLASTER2:
	case MOD_TARGET_BLASTER:
		return WK_BLASTER;
	case MOD_SHOTGUN:
		return WK_SHOTGUN;
	case MOD_SSHOTGUN:
		return WK_SSHOTGUN;
	case MOD_MACHINEGUN:
		return WK_MACHINEGUN;
	case MOD_CHAINGUN:
		return WK_CHAINGUN;
	case MOD_HANDGRENADE:
	case MOD_HG_SPLASH:
	case MOD_HELD_GRENADE:
		return WK_GRENADE;
	case MOD_GRENADE:
	case MOD_G_SPLASH:
		return WK_GLAUNCHER;
	case MOD_ROCKET:
	case MOD_R_SPLASH:
	case MOD_AM_ROCKET:
		return WK_ROCKET;
	case MOD_HYPERBLASTER:
		return WK_HYPER;
	case MOD_RAILGUN:
		return WK_RAIL;
	case MOD_BFG_LASER:
	case MOD_BFG_BLAST:
	case MOD_BFG_EFFECT:
		return WK_BFG;
	case MOD_TELEFRAG:
		return WK_TELEFRAG;
	default:
		return WK_OTHER;
	}
}

static void PB_JsonEscape (FILE *f, const char *s)
{
	if (!s)
		s = "";
	fputc ('"', f);
	for (; *s; s++)
	{
		if (*s == '"' || *s == '\\')
		{
			fputc ('\\', f);
			fputc (*s, f);
		}
		else if ((unsigned char)*s < 32)
			fprintf (f, "\\u%04x", (unsigned char)*s);
		else
			fputc (*s, f);
	}
	fputc ('"', f);
}

static const char *PB_FindKey (const char *json, const char *key)
{
	char	pat[96];
	const char	*p;

	Com_sprintf (pat, sizeof(pat), "\"%s\"", key);
	p = strstr (json, pat);
	if (!p)
		return NULL;
	p = strchr (p + strlen (pat), ':');
	if (!p)
		return NULL;
	return p + 1;
}

static int PB_ParseString (const char *p, char *out, size_t outlen)
{
	const char	*end;

	if (!p || !out || outlen < 2)
		return 0;
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
		p++;
	if (*p != '"')
		return 0;
	p++;
	end = p;
	while (*end && *end != '"')
	{
		if (*end == '\\' && end[1])
			end += 2;
		else
			end++;
	}
	if (*end != '"')
		return 0;
	if ((size_t)(end - p) >= outlen)
		return 0;
	memcpy (out, p, end - p);
	out[end - p] = 0;
	return 1;
}

static int PB_ParseInt (const char *p, int *out)
{
	if (!p || !out)
		return 0;
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '"')
		p++;
	*out = atoi (p);
	return 1;
}

static void PB_LoadBrief (void)
{
	char	path[MAX_OSPATH];
	FILE	*f;
	long	len;
	static char	buf[65536];
	const char	*p;
	const char	*arr;
	int		i;

	pb_obj_count = 0;
	pb_challenge_id[0] = 0;
	Com_strcpy (pb_kind, sizeof(pb_kind), "deathmatch");

	GameDirRelativePath (PB_BRIEF_NAME, path, sizeof(path));
	f = fopen (path, "rb");
	if (!f)
		return;
	if (fseek (f, 0, SEEK_END) != 0)
	{
		fclose (f);
		return;
	}
	len = ftell (f);
	if (len <= 0 || len >= (long)sizeof(buf))
	{
		fclose (f);
		return;
	}
	rewind (f);
	if (fread (buf, 1, (size_t)len, f) != (size_t)len)
	{
		fclose (f);
		return;
	}
	buf[len] = 0;
	fclose (f);

	p = PB_FindKey (buf, "challenge_id");
	if (p)
		PB_ParseString (p, pb_challenge_id, sizeof(pb_challenge_id));
	p = PB_FindKey (buf, "kind");
	if (p)
		PB_ParseString (p, pb_kind, sizeof(pb_kind));

	arr = strstr (buf, "\"objectives\"");
	if (arr)
		arr = strchr (arr, '[');
	if (arr)
	{
		const char	*obj = arr;
		for (i = 0; i < PB_MAX_OBJS; i++)
		{
			const char	*next;
			pb_obj_t	*o = &pb_objs[pb_obj_count];

			obj = strstr (obj, "{");
			if (!obj)
				break;
			next = strchr (obj + 1, '{');
			memset (o, 0, sizeof(*o));
			o->required = 1;
			o->value = 0;
			p = PB_FindKey (obj, "id");
			if (p && (!next || p < next))
				PB_ParseString (p, o->id, sizeof(o->id));
			p = PB_FindKey (obj, "type");
			if (p && (!next || p < next))
				PB_ParseString (p, o->type, sizeof(o->type));
			p = PB_FindKey (obj, "value");
			if (p && (!next || p < next))
				PB_ParseInt (p, &o->value);
			p = PB_FindKey (obj, "required");
			if (p && (!next || p < next))
			{
				while (*p == ' ' || *p == '\t')
					p++;
				if (!strncmp (p, "false", 5) || *p == '0')
					o->required = 0;
			}
			p = PB_FindKey (obj, "weapon");
			if (p && (!next || p < next))
				PB_ParseString (p, o->weapon, sizeof(o->weapon));
			if (strstr (obj, "\"survive\"") && (!next || strstr (obj, "\"survive\"") < next))
				o->survive = 1;
			if (o->type[0])
				pb_obj_count++;
			if (!next)
				break;
			obj = next;
		}
	}
}

static void PB_ClearStaleResult (void)
{
	char	path[MAX_OSPATH];

	GameDirRelativePath (PB_RESULT_NAME, path, sizeof(path));
	remove (path);
	GameDirRelativePath (PB_RESULT_TMP, path, sizeof(path));
	remove (path);
}

void PB_MatchReport_LevelStart (void)
{
	memset (pb_stats, 0, sizeof(pb_stats));
	pb_wrote = 0;
	pb_start_time = level.time;
	PB_ClearStaleResult ();
	PB_LoadBrief ();
}

void PB_MatchReport_Damage (edict_t *targ, edict_t *attacker, int take)
{
	int		ti, ai;

	if (pb_wrote || take <= 0 || !RouteFragsCount ())
		return;
	ti = PB_ClientIndex (targ);
	ai = PB_ClientIndex (attacker);
	if (ti >= 0)
	{
		pb_stats[ti].used = 1;
		pb_stats[ti].damage_taken += take;
	}
	if (ai >= 0 && ai != ti)
	{
		pb_stats[ai].used = 1;
		pb_stats[ai].damage_dealt += take;
	}
}

void PB_MatchReport_PlayerKilled (edict_t *victim, edict_t *attacker, int mod)
{
	int		vi, ai;
	int		bucket;
	qboolean	suicide;

	if (pb_wrote || !RouteFragsCount ())
		return;
	vi = PB_ClientIndex (victim);
	if (vi < 0)
		return;

	pb_stats[vi].used = 1;
	if (victim->client && victim->client->pers.netname[0])
		Com_strcpy (pb_stats[vi].name, sizeof(pb_stats[vi].name), victim->client->pers.netname);
	pb_stats[vi].bot = victim->bot_client ? 1 : 0;
	if (victim->client)
		pb_stats[vi].team = victim->client->resp.ctf_team;
	pb_stats[vi].deaths++;
	pb_stats[vi].streak = 0;

	mod &= ~MOD_FRIENDLY_FIRE;
	suicide = (!attacker || attacker == victim || !attacker->client || mod == MOD_SUICIDE
		|| mod == MOD_FALLING || mod == MOD_WATER || mod == MOD_SLIME || mod == MOD_LAVA
		|| mod == MOD_CRUSH || mod == MOD_EXPLOSIVE || mod == MOD_BARREL || mod == MOD_BOMB
		|| mod == MOD_EXIT || mod == MOD_SPLASH || mod == MOD_TRIGGER_HURT);
	if (suicide)
	{
		pb_stats[vi].suicides++;
		return;
	}

	ai = PB_ClientIndex (attacker);
	if (ai < 0)
		return;
	pb_stats[ai].used = 1;
	if (attacker->client && attacker->client->pers.netname[0])
		Com_strcpy (pb_stats[ai].name, sizeof(pb_stats[ai].name), attacker->client->pers.netname);
	pb_stats[ai].bot = attacker->bot_client ? 1 : 0;
	pb_stats[ai].kills++;
	pb_stats[ai].streak++;
	if (pb_stats[ai].streak > pb_stats[ai].streak_max)
		pb_stats[ai].streak_max = pb_stats[ai].streak;
	bucket = PB_WeaponBucket (mod);
	if (bucket >= 0 && bucket < PB_WK_COUNT)
		pb_stats[ai].weapon_kills[bucket]++;
}

static edict_t *PB_HumanPlayer (void)
{
	int		i;
	edict_t	*ent;

	for (i = 0; i < game.maxclients; i++)
	{
		ent = g_edicts + 1 + i;
		if (!ent->inuse || !ent->client || ent->bot_client)
			continue;
		return ent;
	}
	return NULL;
}

static void PB_SyncLiveScores (void)
{
	int		i;
	edict_t	*ent;

	for (i = 0; i < game.maxclients && i < MAX_CLIENTS; i++)
	{
		ent = g_edicts + 1 + i;
		if (!ent->inuse || !ent->client)
			continue;
		pb_stats[i].used = 1;
		Com_strcpy (pb_stats[i].name, sizeof(pb_stats[i].name), ent->client->pers.netname);
		pb_stats[i].bot = ent->bot_client ? 1 : 0;
		pb_stats[i].score = ent->client->resp.score;
		pb_stats[i].health_end = ent->health;
		pb_stats[i].team = ent->client->resp.ctf_team;
	}
}

static int PB_HumanWinsFfa (edict_t *human)
{
	int		i, best, ties;
	edict_t	*ent;

	if (!human || !human->client)
		return 0;
	best = human->client->resp.score;
	ties = 0;
	for (i = 0; i < game.maxclients; i++)
	{
		ent = g_edicts + 1 + i;
		if (!ent->inuse || !ent->client)
			continue;
		if (ent->client->resp.score > best)
			return 0;
		if (ent != human && ent->client->resp.score == best)
			ties++;
	}
	return ties == 0;
}

static const char *PB_EvalObjective (const pb_obj_t *o, edict_t *human, int *progress)
{
	int		hi;

	if (progress)
		*progress = 0;
	if (!o || !o->type[0])
		return "unknown";

	if (!Q_stricmp ((char *)o->type, "map_clear"))
		return "pass";

	hi = PB_ClientIndex (human);
	if (hi < 0)
		return "fail";

	if (!Q_stricmp ((char *)o->type, "kill"))
	{
		int		k = pb_stats[hi].kills;
		if (progress)
			*progress = k;
		if (o->survive && pb_stats[hi].deaths > 0)
			return "fail";
		return (k >= o->value) ? "pass" : "fail";
	}
	if (!Q_stricmp ((char *)o->type, "death_limit"))
	{
		int		d = pb_stats[hi].deaths;
		if (progress)
			*progress = d;
		if (!PB_HumanWinsFfa (human))
			return "fail";
		return (d <= o->value) ? "pass" : "fail";
	}
	if (!Q_stricmp ((char *)o->type, "win_ffa"))
		return PB_HumanWinsFfa (human) ? "pass" : "fail";

	return "unknown";
}

static void PB_CountHelpers (int *rescued_alive, int *squad_alive, int *rescued_total_seen)
{
	int		i;
	edict_t	*ent;

	*rescued_alive = *squad_alive = *rescued_total_seen = 0;
	for (i = 0; i < game.maxclients; i++)
	{
		ent = g_edicts + 1 + i;
		if (!ent->inuse || !ent->client || !ent->bot_client)
			continue;
		if (PocketBotIsRescue (ent))
		{
			(*rescued_total_seen)++;
			if (ent->health > 0)
				(*rescued_alive)++;
		}
		else if (ent->health > 0)
			(*squad_alive)++;
	}
}

static void PB_WriteContinue (FILE *f, edict_t *human)
{
	int		i;
	int		first;
	gitem_t	*it;
	int		count;

	fprintf (f, "\"continue\": {");
	if (!human || !human->client)
	{
		fprintf (f, "}");
		return;
	}
	fprintf (f, "\"health\": %d, \"max_health\": %d, \"inventory\": {",
		human->health, human->max_health);
	first = 1;
	for (i = 0; i < game.num_items; i++)
	{
		it = &itemlist[i];
		if (!it || !it->classname || !it->classname[0])
			continue;
		count = human->client->pers.inventory[i];
		if (count <= 0)
			continue;
		if (!first)
			fprintf (f, ", ");
		first = 0;
		PB_JsonEscape (f, it->classname);
		fprintf (f, ": %d", count);
	}
	fprintf (f, "}, \"keys\": [");
	first = 1;
	for (i = 0; i < game.num_items; i++)
	{
		it = &itemlist[i];
		if (!it || !it->classname || !(it->flags & IT_KEY))
			continue;
		if (human->client->pers.inventory[i] <= 0)
			continue;
		if (!first)
			fprintf (f, ", ");
		first = 0;
		PB_JsonEscape (f, it->classname);
	}
	fprintf (f, "]}");
}

static void PB_WriteExtras (FILE *f, edict_t *human, const char *end_reason)
{
	int		rescued_alive, squad_alive, rescued_seen;
	int		hi;

	PB_CountHelpers (&rescued_alive, &squad_alive, &rescued_seen);
	hi = PB_ClientIndex (human);

	fprintf (f, "  \"extras\": {\n");
	fprintf (f, "    \"secrets_found\": %d,\n", level.found_secrets);
	fprintf (f, "    \"secrets_total\": %d,\n", level.total_secrets);
	fprintf (f, "    \"monsters_killed\": %d,\n", level.killed_monsters);
	fprintf (f, "    \"monsters_total\": %d,\n", level.total_monsters);
	fprintf (f, "    \"helpers_rescued_alive\": %d,\n", rescued_alive);
	fprintf (f, "    \"helpers_rescued_seen\": %d,\n", rescued_seen);
	fprintf (f, "    \"squad_alive\": %d,\n", squad_alive);
	if (hi >= 0)
		fprintf (f, "    \"human_deaths\": %d,\n", pb_stats[hi].deaths);
	else
		fprintf (f, "    \"human_deaths\": 0,\n");
	fprintf (f, "    ");
	PB_WriteContinue (f, human);
	fprintf (f, "\n  }\n");
	(void)end_reason;
}

void PB_MatchReport_Finish (const char *end_reason)
{
	char	tmp[MAX_OSPATH], final[MAX_OSPATH];
	FILE	*f;
	edict_t	*human;
	int		i, w, first_player;
	float	duration;
	const char	*mode;

	if (pb_wrote)
		return;
	pb_wrote = 1;

	if (!end_reason || !end_reason[0])
		end_reason = "abort";

	PB_SyncLiveScores ();
	human = PB_HumanPlayer ();
	duration = level.time - pb_start_time;
	if (duration < 0)
		duration = level.time;
	mode = PocketBotsEnabled () ? "coop" : "dm";

	GameDirRelativePath (PB_RESULT_TMP, tmp, sizeof(tmp));
	GameDirRelativePath (PB_RESULT_NAME, final, sizeof(final));
	f = fopen (tmp, "wb");
	if (!f)
		return;

	fprintf (f, "{\n");
	fprintf (f, "  \"schema\": 1,\n");
	fprintf (f, "  \"challenge_id\": ");
	PB_JsonEscape (f, pb_challenge_id);
	fprintf (f, ",\n  \"mode\": ");
	PB_JsonEscape (f, mode);
	fprintf (f, ",\n  \"map\": ");
	PB_JsonEscape (f, level.mapname);
	fprintf (f, ",\n  \"end_reason\": ");
	PB_JsonEscape (f, end_reason);
	fprintf (f, ",\n  \"duration_sec\": %.2f,\n", duration);

	fprintf (f, "  \"objectives\": [\n");
	for (i = 0; i < pb_obj_count; i++)
	{
		int			progress = 0;
		const char	*status = PB_EvalObjective (&pb_objs[i], human, &progress);
		fprintf (f, "    {\"id\": ");
		PB_JsonEscape (f, pb_objs[i].id[0] ? pb_objs[i].id : pb_objs[i].type);
		fprintf (f, ", \"type\": ");
		PB_JsonEscape (f, pb_objs[i].type);
		fprintf (f, ", \"status\": ");
		PB_JsonEscape (f, status);
		fprintf (f, ", \"value\": %d, \"progress\": %d}%s\n",
			pb_objs[i].value, progress, (i + 1 < pb_obj_count) ? "," : "");
	}
	fprintf (f, "  ],\n");

	fprintf (f, "  \"players\": [\n");
	first_player = 1;
	for (i = 0; i < game.maxclients && i < MAX_CLIENTS; i++)
	{
		if (!pb_stats[i].used && !(g_edicts[i + 1].inuse && g_edicts[i + 1].client))
			continue;
		if (!first_player)
			fprintf (f, ",\n");
		first_player = 0;
		fprintf (f, "    {\"name\": ");
		PB_JsonEscape (f, pb_stats[i].name);
		fprintf (f, ", \"bot\": %s, \"team\": %d, \"score\": %d, \"kills\": %d, \"deaths\": %d, \"suicides\": %d",
			pb_stats[i].bot ? "true" : "false",
			pb_stats[i].team,
			pb_stats[i].score,
			pb_stats[i].kills,
			pb_stats[i].deaths,
			pb_stats[i].suicides);
		fprintf (f, ", \"kill_streak_max\": %d, \"kill_streak_end\": %d",
			pb_stats[i].streak_max, pb_stats[i].streak);
		fprintf (f, ", \"damage_dealt\": %d, \"damage_taken\": %d, \"health_end\": %d",
			pb_stats[i].damage_dealt, pb_stats[i].damage_taken, pb_stats[i].health_end);
		fprintf (f, ", \"weapon_kills\": {");
		for (w = 0; w < PB_WK_COUNT; w++)
		{
			fprintf (f, "%s\"%s\": %d", w ? ", " : "", wk_names[w], pb_stats[i].weapon_kills[w]);
		}
		fprintf (f, "}, \"extras\": {}}");
	}
	fprintf (f, "\n  ],\n");
	PB_WriteExtras (f, human, end_reason);
	fprintf (f, "}\n");
	fclose (f);

	remove (final);
	if (rename (tmp, final) != 0)
	{
		/* Windows may need delete+rename; try copy fallback. */
		FILE	*src = fopen (tmp, "rb");
		FILE	*dst = fopen (final, "wb");
		char	chunk[4096];
		size_t	n;
		if (src && dst)
		{
			while ((n = fread (chunk, 1, sizeof(chunk), src)) > 0)
				fwrite (chunk, 1, n, dst);
		}
		if (src) fclose (src);
		if (dst) fclose (dst);
		remove (tmp);
	}
}
