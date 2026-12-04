#include "g_local.h"
#include "m_player.h"

void respawn_bot (edict_t *self);
void ResetDeathmatchSpawnCycle (void);
void ShowGun (edict_t *ent);
void lithium_choosestartweap (edict_t *ent);

static void FreezeTagRestoreWeapon (edict_t *ent)
{
	if (!ent || !ent->client)
		return;
	if (!ent->client->pers.weapon)
	{
		if (ent->client->pers.lastweapon)
			ent->client->newweapon = ent->client->pers.lastweapon;
		else
		{
			lithium_choosestartweap (ent);
			ent->client->newweapon = ent->client->pers.weapon;
		}
	}
	else
		ent->client->newweapon = ent->client->pers.weapon;

	if (ent->client->newweapon)
		ChangeWeapon (ent);
}

cvar_t	*pb_freezetag;
cvar_t	*pb_freeze_rounds;

static int		ft_rounds[3];
static float	ft_hold_until;
static int		ft_count_left;
static char		ft_hold_msg[96];
static qboolean	ft_intro;
static char		ft_map[64];

static const char *FreezeTagTeamName (int team)
{
	if (team == 1)
		return "Red";
	if (team == 2)
		return "Blue";
	return "a team";
}

qboolean FreezeTagEnabled (void)
{
	if (!pb_freezetag || !pb_freezetag->value)
		return false;
	if (!deathmatch || !deathmatch->value)
		return false;
	if (PocketBotsEnabled ())
		return false;
	return true;
}

qboolean FreezeTagFrozen (edict_t *ent)
{
	return ent && ent->client && ent->client->frozen;
}

qboolean FreezeTagSameTeam (edict_t *a, edict_t *b)
{
	int		ta, tb;

	if (!FreezeTagEnabled () || !a || !b || !a->client || !b->client)
		return false;
	ta = a->client->resp.freeze_team;
	tb = b->client->resp.freeze_team;
	return ta && ta == tb;
}

static int FreezeTagLimit (void)
{
	int	limit;

	limit = pb_freeze_rounds ? (int)pb_freeze_rounds->value : 5;
	if (limit < 1)
		limit = 5;
	if (limit > 50)
		limit = 50;
	return limit;
}

static void FreezeTagBurst (edict_t *ent)
{
	vec3_t	up;

	if (!ent)
		return;
	VectorSet (up, 0, 0, 1);
	gi.WriteByte (svc_temp_entity);
	gi.WriteByte (TE_ELECTRIC_SPARKS);
	gi.WritePosition (ent->s.origin);
	gi.WriteDir (up);
	gi.multicast (ent->s.origin, MULTICAST_PVS);
}

static void FreezeTagSteam (edict_t *ent)
{
	vec3_t	org;

	VectorCopy (ent->s.origin, org);
	org[2] += 12;
	gi.WriteByte (svc_temp_entity);
	gi.WriteByte (TE_CHAINFIST_SMOKE);
	gi.WritePosition (org);
	gi.multicast (org, MULTICAST_PVS);
}

static void FreezeTagCenter (const char *msg)
{
	int		i;
	edict_t	*ent;

	for (i = 1; i <= (int)maxclients->value; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client || ent->bot_client)
			continue;
		gi.centerprintf (ent, "%s", msg);
	}
}

static void FreezeTagTell (const char *msg)
{
	my_bprintf (PRINT_HIGH, "%s\n", msg);
	FreezeTagCenter (msg);
}

void FreezeTagAssign (edict_t *ent)
{
	int		i, n1, n2, team;
	edict_t	*other;
	char	msg[80];

	if (!FreezeTagEnabled () || !ent || !ent->client)
		return;
	if (ent->client->resp.spectator || ent->client->pers.spectator)
		return;
	if (ent->client->resp.freeze_team == 1 || ent->client->resp.freeze_team == 2)
		return;

	n1 = n2 = 0;
	for (i = 1; i <= (int)maxclients->value; i++)
	{
		other = &g_edicts[i];
		if (!other->inuse || !other->client || other == ent)
			continue;
		if (other->client->resp.freeze_team == 1)
			n1++;
		else if (other->client->resp.freeze_team == 2)
			n2++;
	}
	team = (n1 <= n2) ? 1 : 2;
	ent->client->resp.freeze_team = team;
	FreezeTagApplySkin (ent);
	Com_sprintf (msg, sizeof(msg), "%s joined the %s team.",
		ent->client->pers.netname, FreezeTagTeamName (team));
	my_bprintf (PRINT_HIGH, "%s\n", msg);
	if (!ent->bot_client)
		gi.centerprintf (ent, "You are on the %s team.\n%s wears %s. Thaw a teammate after 2 seconds.",
			FreezeTagTeamName (team), FreezeTagTeamName (team),
			team == 1 ? "red" : "blue");
}

void FreezeTagApplySkin (edict_t *ent)
{
	char		model[64];
	char		*slash;
	const char	*skin;
	const char	*ctfskin;
	int			team, playernum;

	if (!FreezeTagEnabled () || !ent || !ent->client)
		return;
	team = ent->client->resp.freeze_team;
	if (team != 1 && team != 2)
		return;

	skin = Info_ValueForKey (ent->client->pers.userinfo, "skin");
	if (!skin || !skin[0])
		skin = "male/grunt";
	Com_sprintf (model, sizeof(model), "%s", skin);
	slash = strrchr (model, '/');
	if (slash)
		slash[1] = 0;
	else
		Com_strcpy (model, sizeof(model), "male/");

	ctfskin = (team == 1) ? "ctf_r" : "ctf_b";
	playernum = ent - g_edicts - 1;
	gi.configstring (CS_PLAYERSKINS + playernum,
		va("%s\\%s%s", ent->client->pers.netname, model, ctfskin));
	gi.imageindex (va("players/%s%s_i", model, ctfskin));
}

void FreezeTagNoteDeath (edict_t *ent)
{
	if (!FreezeTagEnabled () || !ent || !ent->client)
		return;
	if (ent->client->frozen)
		return;
	FreezeTagBurst (ent);
	FreezeTagHold (ent);
	ent->client->respawn_time = level.time + 9999;
}

static void FreezeTagDropToFloor (edict_t *ent)
{
	vec3_t	start, end, mins, maxs;
	trace_t	tr;

	VectorCopy (ent->s.origin, start);
	VectorCopy (start, end);
	end[2] -= 256;
	VectorSet (mins, -16, -16, -24);
	VectorSet (maxs, 16, 16, 32);
	tr = gi.trace (start, mins, maxs, end, ent, MASK_SOLID);
	if (tr.startsolid)
	{
		start[2] += 8;
		VectorCopy (start, end);
		end[2] -= 264;
		tr = gi.trace (start, mins, maxs, end, ent, MASK_SOLID);
	}
	if (tr.startsolid || tr.allsolid || tr.fraction >= 1)
		return;
	if (tr.endpos[2] < ent->s.origin[2] - 1)
		VectorCopy (tr.endpos, ent->s.origin);
}

void FreezeTagHold (edict_t *ent)
{
	if (!ent || !ent->client)
		return;
	/* Hold runs every frame. The two-second lock starts on the freeze, once. */
	if (!ent->client->frozen)
		ent->client->thaw_time = level.time + 2.0f;
	ent->client->frozen = true;
	ent->takedamage = DAMAGE_NO;
	if (ent->health > 0)
		ent->health = 0;
	ent->s.effects &= ~EF_GIB;
	/* A gib turns the player into a head, lifts them, and steals their think. */
	if (ent->classname && !Q_stricmp (ent->classname, "gib"))
	{
		ent->classname = "player";
		if (ent->bot_client)
		{
			ent->think = monster_think;
			ent->nextthink = level.time;
		}
		else
		{
			ent->think = NULL;
			ent->nextthink = 0;
		}
	}
	VectorClear (ent->velocity);
	VectorClear (ent->avelocity);
	ent->movetype = MOVETYPE_NONE;
	ent->solid = SOLID_BBOX;
	ent->clipmask = MASK_PLAYERSOLID;
	ent->svflags |= SVF_DEADMONSTER;
	ent->deadflag = DEAD_DEAD;
	VectorSet (ent->mins, -16, -16, -24);
	ent->maxs[0] = 16;
	ent->maxs[1] = 16;
	ent->maxs[2] = 32;
	ent->viewheight = 22;
	ent->s.angles[PITCH] = 0;
	ent->s.angles[ROLL] = 0;
	FreezeTagDropToFloor (ent);
	ent->s.frame = FRAME_stand01;
	ent->s.modelindex = MAX_MODELS - 1;
	ent->s.modelindex2 = MAX_MODELS - 1;
	ent->client->anim_priority = ANIM_DEATH;
	ent->client->anim_end = FRAME_stand01;
	ent->client->ps.pmove.pm_flags &= ~PMF_DUCKED;
	ent->client->ps.pmove.pm_type = PM_FREEZE;
	ShowGun (ent);
	gi.linkentity (ent);
}

edict_t *FreezeTagThawTarget (edict_t *self)
{
	int		i;
	float	best, dist;
	edict_t	*other, *pick;

	if (!FreezeTagEnabled () || !self || !self->client || self->health <= 0)
		return NULL;
	best = 99999;
	pick = NULL;
	for (i = 1; i <= (int)maxclients->value; i++)
	{
		other = &g_edicts[i];
		if (!other->inuse || !other->client || other == self)
			continue;
		if (!other->client->frozen)
			continue;
		if (!FreezeTagSameTeam (self, other))
			continue;
		dist = entdist (self, other);
		if (dist < best)
		{
			best = dist;
			pick = other;
		}
	}
	return pick;
}

static void FreezeTagPaint (edict_t *ent)
{
	int		team, shell;

	if (!ent || !ent->client)
		return;
	team = ent->client->resp.freeze_team;
	if (team == 1)
		shell = RF_SHELL_RED;
	else if (team == 2)
		shell = RF_SHELL_BLUE;
	else
		return;

	ent->s.effects |= EF_COLOR_SHELL;
	ent->s.renderfx &= ~(RF_SHELL_RED | RF_SHELL_GREEN | RF_SHELL_BLUE | RF_SHELL_DOUBLE | RF_SHELL_HALF_DAM | RF_TRANSLUCENT);
	ent->s.renderfx |= shell | RF_IR_VISIBLE;
	ent->s.alpha = 0;

	if (!ent->client->frozen)
		return;

	ent->s.renderfx |= RF_TRANSLUCENT;
	ent->s.alpha = ((level.framenum / 4) & 1) ? 0.72f : 0.5f;
	if (((level.framenum + (ent - g_edicts)) % 8) == 0)
		FreezeTagSteam (ent);
}

static void FreezeTagThaw (edict_t *ent, edict_t *by)
{
	char	msg[96];

	ent->client->frozen = false;
	ent->deadflag = DEAD_NO;
	ent->health = (ent->max_health > 0) ? ent->max_health : 100;
	ent->takedamage = DAMAGE_AIM;
	ent->movetype = MOVETYPE_WALK;
	ent->solid = SOLID_BBOX;
	ent->svflags &= ~SVF_DEADMONSTER;
	ent->maxs[2] = 32;
	ent->viewheight = 22;
	VectorClear (ent->velocity);
	ent->client->ps.pmove.pm_type = PM_NORMAL;
	ent->client->weaponstate = WEAPON_READY;
	FreezeTagRestoreWeapon (ent);
	ent->client->anim_priority = ANIM_BASIC;
	ent->client->anim_end = FRAME_stand40;
	ent->client->invincible_framenum = level.framenum + 20;
	ent->s.frame = FRAME_stand01;
	ent->s.effects = 0;
	ent->s.renderfx = 0;
	ent->s.alpha = 0;
	ent->client->respawn_time = level.time;
	gi.linkentity (ent);
	FreezeTagBurst (ent);
	gi.sound (ent, CHAN_ITEM, gi.soundindex ("items/protect.wav"), 1, ATTN_NORM, 0);
	if (by && by->client)
		Com_sprintf (msg, sizeof(msg), "%s thawed %s.",
			by->client->pers.netname, ent->client->pers.netname);
	else
		Com_sprintf (msg, sizeof(msg), "%s thawed.", ent->client->pers.netname);
	my_bprintf (PRINT_HIGH, "%s\n", msg);
}

static void FreezeTagSyncScores (void)
{
	int		i;
	edict_t	*ent;

	for (i = 1; i <= (int)maxclients->value; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client)
			continue;
		if (ent->client->resp.freeze_team == 1 || ent->client->resp.freeze_team == 2)
			ent->client->resp.score = ft_rounds[ent->client->resp.freeze_team];
	}
}

static void FreezeTagSendToSpawn (edict_t *ent)
{
	ent->client->frozen = false;
	ent->deadflag = DEAD_DEAD;
	ent->health = 0;
	if (ent->bot_client)
		respawn_bot (ent);
	else
	{
		PutClientInServer (ent);
		ent->s.event = EV_PLAYER_TELEPORT;
		ent->client->ps.pmove.pm_flags = PMF_TIME_TELEPORT;
		ent->client->ps.pmove.pm_time = 14;
	}
	ent->client->frozen = false;
	ent->s.effects = 0;
	ent->s.renderfx = RF_IR_VISIBLE;
	ent->s.alpha = 0;
}

static void FreezeTagBeginRound (void)
{
	int		i;
	edict_t	*ent;

	ft_hold_until = 0;
	ft_count_left = 0;
	ResetDeathmatchSpawnCycle ();
	for (i = 1; i <= (int)maxclients->value; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client)
			continue;
		if (ent->client->resp.spectator || ent->client->pers.spectator)
			continue;
		if (!ent->client->resp.freeze_team)
			continue;
		FreezeTagSendToSpawn (ent);
	}
	FreezeTagTell ("Next round.");
}

static void FreezeTagCount (int *members, int *living)
{
	int		i, team;
	edict_t	*ent;

	members[1] = members[2] = 0;
	living[1] = living[2] = 0;
	for (i = 1; i <= (int)maxclients->value; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client)
			continue;
		if (ent->client->resp.spectator || ent->client->pers.spectator)
			continue;
		team = ent->client->resp.freeze_team;
		if (team != 1 && team != 2)
			continue;
		members[team]++;
		if (ent->health > 0 && !ent->client->frozen)
			living[team]++;
	}
}

static void FreezeTagCheckRound (void)
{
	int		members[3], living[3], winner, loser, limit;
	char	msg[96];

	if (level.time < 8)
		return;
	FreezeTagCount (members, living);
	if (members[1] < 1 || members[2] < 1)
		return;
	if (living[1] > 0 && living[2] > 0)
		return;
	if (living[1] == 0 && living[2] == 0)
		return;

	winner = living[1] > 0 ? 1 : 2;
	loser = winner == 1 ? 2 : 1;
	ft_rounds[winner]++;
	FreezeTagSyncScores ();
	limit = FreezeTagLimit ();
	Com_sprintf (msg, sizeof(msg), "%s froze %s.  Rounds %d - %d.",
		FreezeTagTeamName (winner), FreezeTagTeamName (loser),
		ft_rounds[1], ft_rounds[2]);
	FreezeTagTell (msg);

	if (ft_rounds[winner] >= limit)
	{
		Com_sprintf (msg, sizeof(msg), "%s wins the match.", FreezeTagTeamName (winner));
		FreezeTagTell (msg);
		PB_NoteDMEnd ("freezetag");
		EndDMLevel ();
		return;
	}
	Com_sprintf (ft_hold_msg, sizeof(ft_hold_msg), "%s", msg);
	ft_hold_until = level.time + 3.0f;
	ft_count_left = 3;
	{
		char	shown[128];
		Com_sprintf (shown, sizeof(shown), "%s\n3", ft_hold_msg);
		FreezeTagCenter (shown);
	}
}

static void FreezeTagTryThaws (void)
{
	int		i, j;
	edict_t	*frozen, *mate;
	vec3_t	delta;

	for (i = 1; i <= (int)maxclients->value; i++)
	{
		frozen = &g_edicts[i];
		if (!frozen->inuse || !frozen->client || !frozen->client->frozen)
			continue;
		if (level.time < frozen->client->thaw_time)
			continue;
		for (j = 1; j <= (int)maxclients->value; j++)
		{
			mate = &g_edicts[j];
			if (!mate->inuse || !mate->client || mate == frozen)
				continue;
			if (mate->health <= 0 || mate->client->frozen)
				continue;
			if (!FreezeTagSameTeam (frozen, mate))
				continue;
			VectorSubtract (mate->s.origin, frozen->s.origin, delta);
			/* Beside them counts. The old 80-unit sphere missed a body that was still off the floor. */
			if (delta[0] * delta[0] + delta[1] * delta[1] > 72 * 72)
				continue;
			if (fabs (delta[2]) > 96)
				continue;
			FreezeTagThaw (frozen, mate);
			break;
		}
	}
}

void FreezeTagFrame (void)
{
	int		i;
	edict_t	*ent;
	char	msg[96];

	if (!FreezeTagEnabled ())
		return;
	if (level.intermissiontime)
		return;

	if (Q_stricmp (ft_map, level.mapname))
	{
		ft_rounds[1] = ft_rounds[2] = 0;
		ft_hold_until = 0;
		ft_count_left = 0;
		ft_hold_msg[0] = 0;
		ft_intro = false;
		Com_strcpy (ft_map, sizeof(ft_map), level.mapname);
	}

	if (!((int)dmflags->value & DF_NO_FRIENDLY_FIRE))
	{
		char	buf[16];
		Com_sprintf (buf, sizeof(buf), "%d", (int)dmflags->value | DF_NO_FRIENDLY_FIRE);
		gi.cvar_set ("dmflags", buf);
	}

	if (!ft_intro && level.time > 1)
	{
		ft_intro = true;
		Com_sprintf (msg, sizeof(msg),
			"Freeze tag. First to %d rounds.\nTouch a frozen teammate to thaw them after 2 seconds.",
			FreezeTagLimit ());
		FreezeTagTell (msg);
	}

	for (i = 1; i <= (int)maxclients->value; i++)
	{
		ent = &g_edicts[i];
		if (!ent->inuse || !ent->client)
			continue;
		if (ent->client->resp.spectator || ent->client->pers.spectator)
			continue;
		if (ent->client->frozen)
			FreezeTagHold (ent);
		FreezeTagPaint (ent);
	}

	if (ft_hold_until > 0)
	{
		float	remain;
		int		left;
		char	shown[128];

		if (level.time >= ft_hold_until)
		{
			FreezeTagBeginRound ();
			return;
		}
		remain = ft_hold_until - level.time;
		left = (int)remain;
		if (remain > (float)left)
			left++;
		if (left < 1)
			left = 1;
		if (left > 3)
			left = 3;
		if (left != ft_count_left)
		{
			ft_count_left = left;
			Com_sprintf (shown, sizeof(shown), "%s\n%d", ft_hold_msg, left);
			FreezeTagCenter (shown);
		}
		return;
	}

	FreezeTagTryThaws ();
	FreezeTagCheckRound ();
}

static void FreezeTagLayoutName (char *dst, int size, const char *src)
{
	int		n;

	n = 0;
	if (!src)
		src = "";
	while (*src && n < size - 1 && n < 14)
	{
		char	c;

		c = *src++;
		if (c == '"' || c == '\\' || c < 32)
			c = '\'';
		dst[n++] = c;
	}
	dst[n] = 0;
	if (!dst[0])
		Com_strcpy (dst, size, "player");
}

static qboolean FreezeTagIconPath (edict_t *ent, char *out, int outsize)
{
	char		model[64];
	char		*slash;
	const char	*skin;
	const char	*ctfskin;
	const char	*p;
	int			team;

	if (!out || outsize < 1)
		return false;
	out[0] = 0;
	if (!ent || !ent->client)
		return false;
	team = ent->client->resp.freeze_team;
	if (team != 1 && team != 2)
		return false;

	skin = Info_ValueForKey (ent->client->pers.userinfo, "skin");
	if (!skin || !skin[0])
		skin = "male/grunt";
	Com_sprintf (model, sizeof(model), "%s", skin);
	slash = strrchr (model, '/');
	if (slash)
		slash[1] = 0;
	else
		Com_strcpy (model, sizeof(model), "male/");
	ctfskin = (team == 1) ? "ctf_r" : "ctf_b";
	Com_sprintf (out, outsize, "players/%s%s_i", model, ctfskin);
	for (p = out; *p; p++)
	{
		if (*p == ' ' || *p == '"' || *p == ';')
			return false;
	}
	gi.imageindex (out);
	return true;
}

static qboolean FreezeTagLayoutAdd (char *buf, int bufsize, int *len, const char *entry)
{
	int		n;

	if (!entry || !entry[0])
		return true;
	n = (int)strlen (entry);
	if (*len + n >= bufsize - 1)
		return false;
	Com_strcpy (buf + *len, bufsize - *len, entry);
	*len += n;
	return true;
}

void FreezeTagScoreboardMessage (edict_t *ent, edict_t *killer)
{
	char		string[1400];
	char		entry[256];
	char		name[16];
	char		icon[80];
	int			stringlength;
	int			i, pass, team, row[3], x, y;
	edict_t		*cl;
	const char	*nametok;
	const char	*icetok;
	qboolean	frozen;
	qboolean	full;

	(void)killer;

	gi.imageindex ("players/male/ctf_r_i");
	gi.imageindex ("players/male/ctf_b_i");
	Com_sprintf (string, sizeof(string),
		"xv 108 yv -8 string2 \"FREEZE TAG\" "
		"xv 0 yv 8 picn players/male/ctf_r_i "
		"xv 26 yv 12 string2 \"RED\" xv 64 yv 12 string2 \"%d\" "
		"xv 168 yv 8 picn players/male/ctf_b_i "
		"xv 194 yv 12 string \"BLUE\" xv 240 yv 12 string \"%d\" ",
		ft_rounds[1], ft_rounds[2]);
	stringlength = (int)strlen (string);
	row[1] = row[2] = 0;
	full = false;

	for (pass = 0; pass < 2 && !full; pass++)
	{
		for (i = 1; i <= (int)maxclients->value; i++)
		{
			cl = &g_edicts[i];
			if (!cl->inuse || !cl->client)
				continue;
			if (cl->client->resp.spectator || cl->client->pers.spectator)
				continue;
			team = cl->client->resp.freeze_team;
			if (team != 1 && team != 2)
				continue;
			frozen = cl->client->frozen || cl->health <= 0;
			if (pass == 0 && frozen)
				continue;
			if (pass == 1 && !frozen)
				continue;
			if (row[team] >= 8)
				continue;

			x = (team == 1) ? 0 : 168;
			y = 36 + row[team] * 26;
			row[team]++;
			FreezeTagLayoutName (name, sizeof(name), cl->client->pers.netname);
			if (cl == ent)
				nametok = "string2";
			else
				nametok = (team == 1) ? "string2" : "string";
			icetok = (nametok[6] == '2') ? "string" : "string2";

			if (FreezeTagIconPath (cl, icon, sizeof(icon)))
				Com_sprintf (entry, sizeof(entry), "xv %d yv %d picn %s ", x, y, icon);
			else
				entry[0] = 0;
			if (!FreezeTagLayoutAdd (string, sizeof(string), &stringlength, entry))
			{
				full = true;
				break;
			}

			if (frozen)
				Com_sprintf (entry, sizeof(entry),
					"xv %d yv %d %s \"%s\" xv %d yv %d %s \"FROZEN\" ",
					x + 26, y + 2, nametok, name, x + 26, y + 12, icetok);
			else
				Com_sprintf (entry, sizeof(entry),
					"xv %d yv %d %s \"%s\" ",
					x + 26, y + 2, nametok, name);
			if (!FreezeTagLayoutAdd (string, sizeof(string), &stringlength, entry))
			{
				full = true;
				break;
			}
		}
	}

	gi.WriteByte (svc_layout);
	gi.WriteString (string);
}
