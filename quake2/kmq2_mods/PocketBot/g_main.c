
#include "g_local.h"

#include "bot_procs.h"
#include "g_map_mod.h"
#include "p_trail.h"
#include "aj_runes.h" // AJ
///Q2 Camera Begin
#include "camclient.h"
///Q2 Camera End
#include "aj_confcycle.h" // AJ
#include "pb_rescue.h"
#include "pb_enemy.h"
#include "pb_loadout.h"
#include "pb_mapstate.h"
#include "pb_tether.h"
#include "pb_route.h"
#include "pb_match_report.h"
#include "aj_main.h"

extern void CTFJoinTeam (edict_t *ent, int desired_team);

game_locals_t	game;
level_locals_t	level;
game_import_t	gi;
game_export_t	globals;
spawn_temp_t	st;

int	sm_meat_index;
int	snd_fry;
int meansOfDeath;

// Knightmare- moved this var here to fix GCC compile
qboolean paused;			// fake a paused game during deathmatch

edict_t		*g_edicts;

cvar_t	*deathmatch;
cvar_t	*coop;
cvar_t	*dmflags;
cvar_t	*skill;
cvar_t	*fraglimit;
cvar_t	*timelimit;
// ZOID
cvar_t	*capturelimit;
// ZOID
cvar_t	*passwd;
cvar_t	*maxclients;
cvar_t	*maxentities;
cvar_t	*g_select_empty;

cvar_t	*dedicated;

// AJ - funhook
cvar_t  *sk_hook_is_homing;
cvar_t  *sk_hook_homing_radius;
cvar_t  *sk_hook_homing_factor;
cvar_t  *sk_hook_players;
// cvar_t  *sk_hook_sky;
cvar_t  *sk_hook_min_length;
cvar_t  *sk_hook_max_length;
cvar_t  *sk_hook_pull_speed;
cvar_t  *sk_hook_fire_speed;
cvar_t  *sk_hook_messages;
cvar_t  *sk_hook_vampirism;
cvar_t  *sk_hook_vampire_ratio;
// end AJ

cvar_t	*sv_maxvelocity;
cvar_t	*sv_gravity;

cvar_t	*sv_rollspeed;
cvar_t	*sv_rollangle;
cvar_t	*gun_x;
cvar_t	*gun_y;
cvar_t	*gun_z;

cvar_t	*run_pitch;
cvar_t	*run_roll;
cvar_t	*bob_up;
cvar_t	*bob_pitch;
cvar_t	*bob_roll;

cvar_t	*sv_cheats;

cvar_t	*flood_msgs;
cvar_t	*flood_persecond;
cvar_t	*flood_waitdelay;

cvar_t	*sv_maplist;

cvar_t	*sv_stopspeed;	//PGM	 (this was a define in g_phys.c)

//ROGUE cvars
cvar_t	*g_showlogic;
cvar_t	*gamerules;
cvar_t	*huntercam;
cvar_t	*strong_mines;
cvar_t	*randomrespawn;
//ROGUE

cvar_t	*pocketbots;

qboolean PocketBotsEnabled (void)
{
	return (pocketbots && pocketbots->value);
}

qboolean ItemUsesCoopStay (void)
{
	return (coop && coop->value) || PocketBotsEnabled();
}

qboolean ItemUsesDeathmatchRespawn (void)
{
	return (deathmatch && deathmatch->value) && !PocketBotsEnabled();
}

cvar_t	*bot_num;
cvar_t	*bot_name;
cvar_t	*bot_allow_client_commands;
cvar_t	*bot_free_clients;
cvar_t	*bot_debug;
cvar_t	*bot_show_connect_info;
cvar_t	*bot_calc_nodes;
cvar_t	*bot_debug_nodes;
cvar_t	*bot_auto_skill;
cvar_t	*bot_drop;
cvar_t	*bot_chat;
cvar_t	*bot_optimize;
cvar_t	*bot_tarzan;

cvar_t	*players_per_team;
cvar_t	*addteam;
cvar_t	*teamplay;
cvar_t	*ctf_auto_teams;
cvar_t	*ctf_special_teams; // ~JLH
cvar_t	*ctf_humanonly_teams; // ~JLH
cvar_t	*grapple;

cvar_t	*view_weapons;

cvar_t	*turn_rider;				// Knightmare added

cvar_t	*g_aimfix;					// Knightmare- from Yamagi Q2
cvar_t	*g_aimfix_min_dist;			// Knightmare- minimum range for aimfix
cvar_t	*g_aimfix_taper_dist;		// Knightmare- transition range for aimfix
cvar_t	*g_quick_weapon_switch;		// Knightmare- enables fast weapon switching
cvar_t	*g_selected_item_show_time;	// Knightmare- time in seconds to display selected item name	

void SpawnEntities (char *mapname, char *entities, char *spawnpoint);
void ClientThink (edict_t *ent, usercmd_t *cmd);
qboolean ClientConnect (edict_t *ent, char *userinfo);
void ClientUserinfoChanged (edict_t *ent, char *userinfo);
void ClientDisconnect (edict_t *ent);
void ClientBegin (edict_t *ent);
void ClientCommand (edict_t *ent);
void RunEntity (edict_t *ent);
void WriteGame (char *filename, qboolean autosave);
void ReadGame (char *filename);
void WriteLevel (char *filename);
void ReadLevel (char *filename);
void InitGame (void);
void G_RunFrame (void);


//===================================================================


void WriteTrail ();
void ShutdownGame (void)
{
	WriteTrail();

	gi.dprintf ("==== ShutdownGame ====\n");

	gi.FreeTags (TAG_LEVEL);
	gi.FreeTags (TAG_GAME);
}

/*
=================
PocketBot_cprintf

KMQuake2 fatally drops the server on "cprintf to a non-client".
Hybrid mode (bots + real monsters) can hit that path when SP code
prints to a monster/world activator. Soft-fail like centerprintf.
=================
*/
static void (*real_cprintf) (edict_t *ent, int printlevel, char *fmt, ...);

static void PocketBot_cprintf (edict_t *ent, int printlevel, char *fmt, ...)
{
	char	msg[1024];
	va_list	argptr;
	int		n;
	qboolean	ok = false;

	va_start (argptr, fmt);
	Q_vsnprintf (msg, sizeof(msg), fmt, argptr);
	va_end (argptr);

	// Only unicast to live human client slots; otherwise console print.
	// Shipped KMQuake2 still ERR_DROPs on cprintf to non-clients.
	if (!ent)
		ok = true;
	else if (g_edicts && maxclients && ent->inuse && ent->client && !ent->bot_client)
	{
		n = (int)(ent - g_edicts);
		if ( (n >= 1) && (n <= game.maxclients) && (n <= (int)maxclients->value) )
			ok = true;
	}

	real_cprintf (ok ? ent : NULL, printlevel, "%s", msg);
}

/*
=================
GetGameAPI

Returns a pointer to the structure with all entry points
and global variables
=================
*/
game_export_t *GetGameAPI (game_import_t *import)
{
	gi = *import;

	// Soft-wrap cprintf so hybrid SP entities can't abort map load.
	real_cprintf = import->cprintf;
	gi.cprintf = PocketBot_cprintf;

	gi.dprintf ("PocketBot: GetGameAPI cprintf wrap installed\n");

	globals.apiversion = GAME_API_VERSION;
	globals.Init = InitGame;
	globals.Shutdown = ShutdownGame;
	globals.SpawnEntities = SpawnEntities;

	globals.WriteGame = WriteGame;
	globals.ReadGame = ReadGame;
	globals.WriteLevel = WriteLevel;
	globals.ReadLevel = ReadLevel;

	globals.ClientThink = ClientThink;
	globals.ClientConnect = ClientConnect;
	globals.ClientUserinfoChanged = ClientUserinfoChanged;
	globals.ClientDisconnect = ClientDisconnect;
	globals.ClientBegin = ClientBegin;
	globals.ClientCommand = ClientCommand;

	globals.RunFrame = G_RunFrame;

	globals.ServerCommand = ServerCommand;

	globals.edict_size = sizeof(edict_t);

	return &globals;
}

#ifndef GAME_HARD_LINKED
// this is only here so the functions in q_shared.c and q_shwin.c can link
void Sys_Error (char *error, ...)
{
	va_list		argptr;
	char		text[1024];

	va_start (argptr, error);
//	vsprintf (text, error, argptr);
	Q_vsnprintf (text, sizeof(text), error, argptr);
	va_end (argptr);

	gi.error (ERR_FATAL, "%s", text);
}

void Com_Printf (char *msg, ...)
{
	va_list		argptr;
	char		text[1024];

	va_start (argptr, msg);
//	vsprintf (text, msg, argptr);
	Q_vsnprintf (text, sizeof(text), msg, argptr);
	va_end (argptr);

	gi.dprintf ("%s", text);
}

#endif

//======================================================================


/*
=================
ClientEndServerFrames
=================
*/
void ClientEndServerFrames (void)
{
	int		i;
	edict_t	*ent;

	// calc the player views now that all pushing
	// and damage has been added
	for (i=0 ; i<maxclients->value ; i++)
	{
		ent = g_edicts + 1 + i;
		if (!ent->inuse || !ent->client || ent->bot_client)
			continue;
		ClientEndServerFrame (ent);
	}

}

/*
=================
EndDMLevel

The timelimit or fraglimit has been exceeded
=================
*/
static char	pb_dm_end_reason[32] = "fraglimit";

void PB_NoteDMEnd (const char *reason)
{
	if (reason && reason[0])
		Com_strcpy (pb_dm_end_reason, sizeof(pb_dm_end_reason), reason);
}

void EndDMLevel (void)
{
	edict_t		*ent;

  	///Q2 Camera Begin
    EnitityListClean();
	///Q2 Camera End

	PB_MatchReport_Finish (pb_dm_end_reason[0] ? pb_dm_end_reason : "fraglimit");

// AJ
	setup_config();
// end AJ

	// MAP MOD
	if (map_mod_)
	{
		char *nextmap;

		if (nextmap = map_mod_next_map())
		{	// only use a map_mod map if the current level is known
		//	strcpy(level.nextmap, nextmap);
			Com_strcpy(level.nextmap, sizeof(level.nextmap), nextmap);
		}
	}
	// MAP MOD

	// stay on same level flag
	if ((int)dmflags->value & DF_SAME_LEVEL)
	{
		ent = G_Spawn ();
		ent->classname = "target_changelevel";
		ent->map = level.mapname;
	}
	else if (level.nextmap[0])
	{	// go to a specific map
		ent = G_Spawn ();
		ent->classname = "target_changelevel";
		ent->map = level.nextmap;
	}
	else
	{	// search for a changeleve
		ent = G_Find (NULL, FOFS(classname), "target_changelevel");
		if (!ent)
		{	// the map designer didn't include a changelevel,
			// so create a fake ent that goes back to the same level
			ent = G_Spawn ();
			ent->classname = "target_changelevel";
			ent->map = level.mapname;
		}
	}

	BeginIntermission (ent);

	WriteTrail();
}

/*
=================
CheckDMRules
=================
*/
void CheckDMRules (void)
{
	int			i;
	gclient_t	*cl;

	if (level.intermissiontime)
		return;

	if (!deathmatch->value)
		return;

	// PocketBot campaign/hybrid matches are not frag/time limited DM.
	if (PocketBotsEnabled())
		return;

	/* Route building, bot spawn, and the countdown are not the match. */
	if (!RouteFragsCount ())
		return;

	if (timelimit->value)
	{
		if (RouteMatchElapsed () >= timelimit->value*60)
		{
			my_bprintf (PRINT_HIGH, "Timelimit hit.\n");
			Com_strcpy (pb_dm_end_reason, sizeof(pb_dm_end_reason), "timelimit");
			EndDMLevel ();
			return;
		}
	}

	if (ctf->value) {
		if (CTFCheckRules()) {
			Com_strcpy (pb_dm_end_reason, sizeof(pb_dm_end_reason), "ctf");
			EndDMLevel ();
		}
	}

// AJ added extra CTF clause
	if (fraglimit->value && !ctf->value)
// end AJ
	{
		for (i=0 ; i<maxclients->value ; i++)
		{
			cl = game.clients + i;
			if (!g_edicts[i+1].inuse)
				continue;

			if (cl->resp.score >= fraglimit->value)
			{
				my_bprintf (PRINT_HIGH, "Fraglimit hit.\n");
				Com_strcpy (pb_dm_end_reason, sizeof(pb_dm_end_reason), "fraglimit");
				EndDMLevel ();
				return;
			}
		}
	}
// AJ - added CTFfraglimit check
	else if (ctffraglimit->value && ctf->value)
	{
		for (i=0 ; i<maxclients->value ; i++)
		{
			cl = game.clients + i;
			if (!g_edicts[i+1].inuse)
				continue;

			if (cl->resp.score >= ctffraglimit->value)
			{
				my_bprintf (PRINT_HIGH, "Fraglimit hit.\n");
				Com_strcpy (pb_dm_end_reason, sizeof(pb_dm_end_reason), "fraglimit");
				EndDMLevel ();
				return;
			}
		}
	}
// end AJ
}

char	respawn_bots[64][256];
char	respawn_bot_skins[64][64];
int		respawn_bot_lives[64];
int		respawn_bot_health[64];
int		respawn_bot_maxhealth[64];
int		respawn_bot_inventory[64][MAX_ITEMS];
char	respawn_bot_weapon[64][32];
qboolean	respawn_bot_has_inv[64];
bot_team_t	*respawn_bot_teams[64];
int		respawn_ctf_teams[64];
qboolean	respawn_bot_is_rescue[64];
qboolean	respawn_bot_stowed[64];
extern int force_team;
qboolean	respawn_init = false, respawn_flag = false;

/*
=============
ExitLevel
=============
*/
void ExitLevel (void)
{
	int		i,j;
	edict_t	*ent;
	char	command [256];

	/* PocketBot / Eraser: EndDMLevel is the usual save path, but campaign
	   exits and PocketBot's skipped CheckDMRules never hit it. Save here
	   before gamemap wipes the trail via SpawnEntities. */
	WriteTrail();

	if (PocketBotsEnabled ())
	{
		qboolean	alive_human = false;

		/* Coop/campaign map clear — authoritative launcher result. */
		PB_MatchReport_Finish ("map_clear");

		PocketBotMapStateSave (level.mapname);
		if (level.changemap && strchr (level.changemap, '*'))
			PocketBotMapStateClearAll ();

		/* Carry full inventory into the next map if the human is alive. */
		for (i = 0; i < maxclients->value; i++)
		{
			ent = g_edicts + 1 + i;
			if (!ent->inuse || ent->bot_client || !ent->client)
				continue;
			if (ent->health > 0 || ent->client->pers.health > 0)
			{
				alive_human = true;
				break;
			}
		}
		PocketBotMarkInventoryCarry (alive_human);
	}

	if (!level.changemap || !level.changemap[0])
	{
		gi.dprintf ("ExitLevel: missing changemap on %s — aborting\n", level.mapname);
		level.exitintermission = 0;
		level.intermissiontime = 0;
		return;
	}

	Com_sprintf (command, sizeof(command), "gamemap \"%s\"\n", level.changemap);
	gi.AddCommandString (command);
	level.changemap = NULL;
	level.exitintermission = 0;
	level.intermissiontime = 0;
	ClientEndServerFrames ();

	memset(respawn_bots, 0, sizeof(respawn_bots));
	memset(respawn_bot_skins, 0, sizeof(respawn_bot_skins));
	memset(respawn_bot_lives, 0, sizeof(respawn_bot_lives));
	memset(respawn_bot_health, 0, sizeof(respawn_bot_health));
	memset(respawn_bot_maxhealth, 0, sizeof(respawn_bot_maxhealth));
	memset(respawn_bot_inventory, 0, sizeof(respawn_bot_inventory));
	memset(respawn_bot_weapon, 0, sizeof(respawn_bot_weapon));
	memset(respawn_bot_has_inv, 0, sizeof(respawn_bot_has_inv));
	memset(respawn_bot_teams, 0, sizeof(bot_teams));
	memset(respawn_bot_is_rescue, 0, sizeof(respawn_bot_is_rescue));
	memset(respawn_bot_stowed, 0, sizeof(respawn_bot_stowed));

	/* PocketBot: carry-over cap comes from the DESTINATION map's loadout. */
	j = 0;
	if (PocketBotsEnabled ())
	{
		edict_t	*candidates[64];
		int		n = 0;
		int		c;
		int		kind;
		int		carry;
		char	nextmap[MAX_QPATH];
		char	tmp[256];
		char	*q1, *q2;
		const char	*skin;

		nextmap[0] = 0;
		Com_strcpy (tmp, sizeof(tmp), command);
		q1 = strchr (tmp, '\"');
		q2 = q1 ? strchr (q1 + 1, '\"') : NULL;
		if (q1 && q2)
		{
			*q2 = 0;
			PocketBotNormalizeMapName (q1 + 1, nextmap, sizeof(nextmap));
		}

		carry = PocketBotLoadoutCarryLimit (nextmap);
		gi.dprintf ("PocketBot: carrying at most %d bots into %s\n", carry, nextmap[0] ? nextmap : "(unknown)");

		for (i = 0; i < maxclients->value && n < 64; i++)
		{
			ent = g_edicts + 1 + i;
			if (!ent->inuse || !ent->bot_client || !ent->client)
				continue;
			if (ent->flags & FL_POCKETBOT_CAPTURED)
				continue;	/* leave map-local prisoners behind */
			if (ent->flags & FL_POCKETBOT_ENEMY)
				continue;	/* enemies re-spawn fresh each level near exits */
			candidates[n++] = ent;
		}

		/* Prefer rescues, then free squad; within each, out then stowed. */
		for (kind = 0; kind < 2 && j < carry; kind++)
		{
			for (c = 0; c < 2 && j < carry; c++)
			{
				for (i = 0; i < n && j < carry && j < 64; i++)
				{
					ent = candidates[i];
					if (!ent)
						continue;
					if (kind == 0 && !(ent->flags & FL_POCKETBOT_RESCUE))
						continue;
					if (kind == 1 && (ent->flags & FL_POCKETBOT_RESCUE))
						continue;
					if (c == 0 && (ent->flags & FL_POCKETBOT_STOWED))
						continue;
					if (c == 1 && !(ent->flags & FL_POCKETBOT_STOWED))
						continue;

					Com_sprintf (respawn_bots[j], sizeof(respawn_bots[j]), "%s", ent->client->pers.netname);
					skin = Info_ValueForKey (ent->client->pers.userinfo, "skin");
					if (skin && skin[0])
						Com_strcpy (respawn_bot_skins[j], sizeof(respawn_bot_skins[j]), skin);
					respawn_bot_lives[j] = ent->count;
					respawn_bot_health[j] = ent->health;
					respawn_bot_maxhealth[j] = ent->max_health;
					if (teamplay->value || !ctf->value)
						respawn_bot_teams[j] = ent->client->team;
					if (ctf->value)
						respawn_ctf_teams[j] = ent->client->resp.ctf_team;
					respawn_bot_is_rescue[j] = !!(ent->flags & FL_POCKETBOT_RESCUE);
					respawn_bot_stowed[j] = !!(ent->flags & FL_POCKETBOT_STOWED);
					memcpy (respawn_bot_inventory[j], ent->client->pers.inventory,
						sizeof(respawn_bot_inventory[j]));
					respawn_bot_has_inv[j] = true;
					if (ent->client->pers.weapon && ent->client->pers.weapon->classname)
						Com_strcpy (respawn_bot_weapon[j], sizeof(respawn_bot_weapon[j]),
							ent->client->pers.weapon->classname);
					candidates[i] = NULL;
					j++;
				}
			}
		}

		if (j > 0)
			respawn_flag = true;

		/* Drop bots before the engine WriteLevelFile — bot edict pointers
		   in the .sav path were crashing on base2→base3 style transitions. */
		for (i = 0; i < maxclients->value; i++)
		{
			ent = g_edicts + 1 + i;
			if (!ent->inuse || !ent->bot_client)
				continue;
			botDisconnect (ent);
		}
	}
	else
	{
		// clear some things before going to next level
		for (i=0 ; i<maxclients->value ; i++)
		{
			ent = g_edicts + 1 + i;
			if (!ent->inuse)
				continue;

			// save the list of bots for respawning in next level
			if (ent->bot_client)
			{	// add to list
				Com_sprintf (respawn_bots[j], sizeof(respawn_bots[j]), ent->client->pers.netname);
				if (teamplay->value || !ctf->value)
					respawn_bot_teams[j] = ent->client->team;
				if (ctf->value)
					respawn_ctf_teams[j] = ent->client->resp.ctf_team;

				j++;
			}
		}

		respawn_flag = true;
	}

// ZOID
	CTFInit();
// ZOID
}

void	RemoveDroppedItem(edict_t	*ent);

qboolean AllItemsHaveMovetarget(edict_t *list_head)
{
	edict_t	*trav;

	trav = list_head;
	while (trav)
	{
		if (!trav->movetarget && (trav->think != RemoveDroppedItem))
			return false;

		trav = trav->node_target;
	}

	return true;
}

/*
================
CheckNodeCalcDisable

  Checks at set intervals to see if we can safely disable node calc.
================
*/
void CheckNodeCalcDisable(edict_t *ent)
{
	// check all item lists, to see if they have a movetarget (visible node)
	// BUT only check static items, dropped items don't count
	if (!AllItemsHaveMovetarget(weapons_head))
		goto failure;
	if (!AllItemsHaveMovetarget(health_head))
		goto failure;
	if (!AllItemsHaveMovetarget(bonus_head))
		goto failure;
	if (!AllItemsHaveMovetarget(ammo_head))
		goto failure;

	// all items are visible from a node, so we're done

	gi.cvar_set("bot_calc_nodes", "0");
	gi.dprintf("Dynamic node calculation DISABLED\n");

	G_FreeEdict(ent);
	return;

failure:

	ent->nextthink = level.time + 15;
}

qboolean PlayerNameExists(char *name)
{
	int		i,j;
	char	testname[128];

	for (i=0; i<num_players; i++)
	{
		Com_strcpy(testname, sizeof(testname), players[i]->client->pers.netname);

		for (j=0; testname[j]; j++)
		{
			if (testname[j] == '[')
			{
				testname[j] = 0;
				break;
			}
		}

		if ( !Q_stricmp(testname, name) )
			return true;
	}

	return false;
}

extern int	force_team;

// enforce ctf_special_teams with real humans
// what enforce_ctf_special_teams does is keep the teams even with the human players
// based on a multiplier ctf_special_teams.
// if one human enters the games then one bot times ctf_special_teams is added.
// normally you would set ctf_special_teams = 1. However, if ctf_special_teams = 2
// then 2 bots for every 1 human is added until the connections are used up.
// If on the otherhand a human enters the other team then the teams are
// automatically evened up. However, if ctf_humanonly_teams is set to 1 then we
// only allow humans in one team and no bots. Human in this case may start in
// any team. But any other human that tries to enter into the game on  the
// other team will be forced to join other team.
//
static qboolean enforce_ctf_special_teams (void)
{
	qboolean	bRet = FALSE;
	int			i;
	static float	s_iLastTime = 0;

	if (level.time < s_iLastTime)
		s_iLastTime = 0;

	if ( ctf->value && ctf_special_teams->value )
	{
		bRet = TRUE;

		if ( s_iLastTime < (level.time - 1) )
		{
		//	qboolean	bRet = FALSE;		// set to true if this is valid command
			qboolean	bHumanOnly = ctf_humanonly_teams->value;
			int			iTeam1Count=0;		// total current team players
			int			iTeam2Count=0;
			int			iTeam3Count=0;		// AJ
			int			iTeam1NeedCount=0;	// how many bots we need to even it out
			int			iTeam2NeedCount=0;
			int			iTeam3NeedCount=0;	// AJ
			int			iTeam1Humans=0;		// number of humans in game
			int			iTeam2Humans=0;
			int			iTeam3Humans=0;		// AJ
            double		dSpecialTeams = ctf_special_teams->value;
			int			iMaxPlayers = maxclients->value;
			edict_t		*pDropBotTeam1=NULL; // player we drop from team is needed
			edict_t		*pDropBotTeam2=NULL;
			edict_t		*pDropBotTeam3=NULL;	// AJ
			edict_t		*pNewBot;			// new bot created


			// count number of players on each team
			for (i=0; i<num_players; i++)
			{
				if (players[i]->client->resp.ctf_team == CTF_TEAM1)
				{
					iTeam1Count++;

					if (players[i]->bot_client)
					{
						if (!pDropBotTeam1 || (players[i]->client->resp.score < pDropBotTeam1->client->resp.score))
							pDropBotTeam1 = players[i];
					}
					else
						iTeam1Humans++;
				}
				else if (players[i]->client->resp.ctf_team == CTF_TEAM2)
				{
					iTeam2Count++;

					if (players[i]->bot_client)
					{
						if (!pDropBotTeam2 || (players[i]->client->resp.score < pDropBotTeam2->client->resp.score))
							pDropBotTeam2 = players[i];
					}
					else
						iTeam2Humans++;
				}
// AJ 3tctf
				else if (players[i]->client->resp.ctf_team == CTF_TEAM3)
				{
					iTeam3Count++;

					if (players[i]->bot_client)
					{
						if (!pDropBotTeam3 || (players[i]->client->resp.score < pDropBotTeam3->client->resp.score))
							pDropBotTeam3 = players[i];
					}
					else
						iTeam3Humans++;
				}
// end AJ
			}

			// Range check special to 1+
			if ( dSpecialTeams < 1 )
				dSpecialTeams = 1;
			// First pass, set teams to max of other

			if (iTeam1Count > iTeam2Count)
				iTeam3NeedCount = iTeam1NeedCount = iTeam2NeedCount = iTeam1Count; // even teams
			else
				iTeam3NeedCount = iTeam1NeedCount = iTeam2NeedCount = iTeam2Count; // even teams

			if ( iTeam1Humans > 0 && iTeam2Humans > 0 )
			{
				// Do the following only if we have set ctf_humanonly_teams
				if ( bHumanOnly && force_team != CTF_NOTEAM )
				{
					// scan all players and look for human in the wrong place
					for ( i = 0; i < num_players; i++ )
						if ( !players[i]->bot_client ) // if this is a human
							if ( players[i]->client->resp.ctf_team == force_team ) // if they are on bot team
							{
								if ( force_team == CTF_TEAM1 ) // switch them to the other team
									CTFJoinTeam( players[i], CTF_TEAM2 );
								else if ((force_team == CTF_TEAM2) && (ttctf->value))
									CTFJoinTeam( players[i], CTF_TEAM3 );
								else if (force_team == CTF_TEAM2)
									CTFJoinTeam( players[i], CTF_TEAM1 );
								else
									CTFJoinTeam( players[i], CTF_TEAM1 );

								return TRUE; // we need to restart the count again
							}
				}
			}
			else if ( iTeam1Humans == 0 && iTeam2Humans == 0 && iTeam3Humans == 0 )
			{
				iTeam1NeedCount = iTeam2NeedCount = iTeam3Humans = 0;	// no humans in game no playing!
				force_team = CTF_NOTEAM;
			}
			else
				if ( iTeam1Humans == 0 || iTeam2Humans == 0 || iTeam1Humans == 0 )
				{
					if ( iTeam1Humans == 0 ) // no humans on team 1
					{
						force_team = CTF_TEAM1;
						iTeam1NeedCount = (int) ( (double) iTeam2Humans * dSpecialTeams );
						// if human only then don't allow bot to be created in Team2
						if ( bHumanOnly )
						{
							iTeam2NeedCount = iTeam2Count;
							if (ttctf->value)
								iTeam3NeedCount = iTeam3Count;
						}
						// Adjust BOT if multiplier is >1 and <2 you could have 1.5 bots per teams
						if ( iTeam1NeedCount == 1 && ( dSpecialTeams > 1 && dSpecialTeams < 2 ) )
							iTeam1NeedCount++;
						// Range check this to make sure we are not over doing it
						if ( iTeam1NeedCount + iTeam2Count + iTeam3Count> iMaxPlayers )
							iTeam1NeedCount = iMaxPlayers - iTeam2Count - iTeam3Count;
					}
					else if ( iTeam2Humans == 0 ) // no humans on team 2
					{	// no humans on team 2
						force_team = CTF_TEAM2;
						iTeam2NeedCount = (int) ( (double) iTeam3Humans * dSpecialTeams );
						// if human only then don't allow bot to be created in Team1
						if ( bHumanOnly )
						{
							iTeam1NeedCount = iTeam1Count;							if (ttctf->value)
							if (ttctf->value)
								iTeam3NeedCount = iTeam3Count;
						}
						// Adjust BOT if multiplier is >1 and <2 you could have 1.5 bots per team
						if ( iTeam2NeedCount == 1 && ( dSpecialTeams > 1 && dSpecialTeams < 2 ) )
							iTeam2NeedCount++;
						// Range check this to make sure we are not over doing it
						if ( iTeam2NeedCount + iTeam1Count + iTeam3Count> iMaxPlayers )
							iTeam2NeedCount = iMaxPlayers - iTeam1Count - iTeam3Count;
					}
					else if (ttctf->value)
					{	// no humans on team 3
						force_team = CTF_TEAM3;
						iTeam3NeedCount = (int) ( (double) iTeam1Humans * dSpecialTeams );
						// if human only then don't allow bot to be created in Team1
						if ( bHumanOnly )
						{
							iTeam1NeedCount = iTeam1Count;
							iTeam2NeedCount = iTeam2Count;
						}
						// Adjust BOT if multiplier is >1 and <2 you could have 1.5 bots per team
						if ( iTeam3NeedCount == 1 && ( dSpecialTeams > 1 && dSpecialTeams < 2 ) )
							iTeam3NeedCount++;
						// Range check this to make sure we are not over doing it
						if ( iTeam3NeedCount + iTeam1Count + iTeam2Count> iMaxPlayers )
							iTeam3NeedCount = iMaxPlayers - iTeam1Count - iTeam2Count;
					}
				}
			// Let add bots to team 1 if necessary
			if ( iTeam1Count !=  iTeam1NeedCount )
			{
				pNewBot = NULL;
				if (iTeam1Count > iTeam1NeedCount )
				{
					if (pDropBotTeam1)
						botDisconnect(pDropBotTeam1);  // drop it
				}
				else
					pNewBot = spawn_bot(NULL); // the game needs more players
				// make sure its on the right team
				//if ( pNewBot &&  pNewBot->client->resp.ctf_team != CTF_TEAM1 )
				//		CTFJoinTeam( pNewBot, CTF_TEAM1 );
			}
			// Let add bots to team 2 if necessary
			if ( iTeam2Count !=  iTeam2NeedCount )
			{
				// Lets fix up team 2
				pNewBot = NULL;
				if ( iTeam2Count > iTeam2NeedCount )
				{
					if (pDropBotTeam2)
						botDisconnect(pDropBotTeam2); // drop it
				}
				else	// the game needs more players
					pNewBot = spawn_bot(NULL);
				// make sure its on the right team
				//if ( pNewBot &&  pNewBot->client->resp.ctf_team != CTF_TEAM2 )
				//	CTFJoinTeam( pNewBot, CTF_TEAM2 );
			}
// AJ - 3tctf
			// Let add bots to team 3 if necessary
			if ( iTeam3Count !=  iTeam3NeedCount )
			{
				// Lets fix up team 3
				pNewBot = NULL;
				if ( iTeam3Count > iTeam3NeedCount )
				{
					if (pDropBotTeam3)
						botDisconnect(pDropBotTeam3); // drop it
				}
				else	// the game needs more players
					pNewBot = spawn_bot(NULL);
				// make sure its on the right team
				//if ( pNewBot &&  pNewBot->client->resp.ctf_team != CTF_TEAM2 )
				//	CTFJoinTeam( pNewBot, CTF_TEAM2 );
			}
// end AJ
			s_iLastTime = level.time;
		}
	}
	return bRet;
}
/*
================
G_RunFrame

Advances the world by 0.1 seconds
================
*/
void ClientUserinfoChanged (edict_t *ent, char *userinfo);

qboolean execed_launcher_cfg = false;
void CheckNumRunes (void);

void G_RunFrame (void)
{
	int		i;
	edict_t	*ent;
	static float last_ctf_teams=0;

	if (paused)
		return;

	if (level.time < last_ctf_teams)
		last_ctf_teams = 0;

	level.framenum++;
	level.time = level.framenum*FRAMETIME;

	/* Item coverage owns when recording stops. The old five-minute
	   all-items check counted shards and could end a partial route. */
	RouteMapping_Frame ();

	if (!execed_launcher_cfg && (level.time > 1))
	{
		gi.AddCommandString("exec launcher.cfg\n");
		execed_launcher_cfg = true;
	}

	// do BOT stuff

	roam_calls_this_frame = 0;
	bestdirection_callsthisframe = 0;

	if (level.time < last_bot_spawn)
		last_bot_spawn = 0;

	/* PocketBot: ~1s is enough for reconnect; stock Eraser kept 8s. */
	{
		float	bot_ready = PocketBotsEnabled () ? 1.0f : 8.0f;

	if (level.time > bot_ready)
	{	// give the clients some time to reconnect
		/* End-of-unit cinematics call SpawnEntities/RunFrame with no BSP
		   starts. Defer carried-bot respawn until the real map loads. */
		{
			size_t	ml = strlen (level.mapname);
			qboolean	cinematic_map = false;

			if (ml > 4)
			{
				const char	*ext = level.mapname + ml - 4;
				if (!Q_stricmp (ext, ".cin") || !Q_stricmp (ext, ".roq") || !Q_stricmp (ext, ".pcx")
					|| !Q_stricmp (ext, ".dm2"))
					cinematic_map = true;
			}
			if (cinematic_map)
				goto no_spawnbots;
		}

		if (RouteMappingHoldBots ())
			goto no_spawnbots;

		if (!respawn_init)
		{
			memset(respawn_bots, 0, sizeof(respawn_bots));
			memset(respawn_bot_skins, 0, sizeof(respawn_bot_skins));
			memset(respawn_bot_lives, 0, sizeof(respawn_bot_lives));
			memset(respawn_bot_health, 0, sizeof(respawn_bot_health));
			memset(respawn_bot_maxhealth, 0, sizeof(respawn_bot_maxhealth));
			memset(respawn_bot_inventory, 0, sizeof(respawn_bot_inventory));
			memset(respawn_bot_weapon, 0, sizeof(respawn_bot_weapon));
			memset(respawn_bot_has_inv, 0, sizeof(respawn_bot_has_inv));
			memset(respawn_bot_is_rescue, 0, sizeof(respawn_bot_is_rescue));
			memset(respawn_bot_stowed, 0, sizeof(respawn_bot_stowed));
			respawn_init = true;
		}
		else if (respawn_flag)
		{	// we need to spawn some bots from the previous level
			int count=0;
			static float	last_spawn=0;

			if (level.time < last_spawn)
				last_spawn = 0;

			if (last_spawn > (level.time - (PocketBotsEnabled () ? 0.15f : 0.3f)))
				goto no_spawnbots;

			last_spawn = level.time;

			for (i=0; i<64; i++)
			{
				if (respawn_bots[i][0] == '\0')
					continue;

				/* Deathmatch rotation keeps every bot from the last map.
				   A smaller map has already written its own bot_num by now,
				   so names past that count would pile the old roster in. */
				if (!PocketBotsEnabled () && bot_num
					&& PocketBotFreeSquadCount () >= (int)bot_num->value)
				{
					respawn_bots[i][0] = '\0';
					continue;
				}

				force_team = respawn_ctf_teams[i];
				ent = spawn_bot(respawn_bots[i]);
				/* Rescue callsigns aren't in bots.cfg — mint rescue botdata.
				   Never spawn_bot(NULL) for rescues (that borrowed a squad row). */
				if (!ent && PocketBotsEnabled () && respawn_bot_is_rescue[i])
					ent = spawn_bot_with_botdata (PocketBotMakeRescueBotData (
						respawn_bots[i],
						respawn_bot_skins[i][0] ? respawn_bot_skins[i] : "male/grunt"));
				else if (!ent && PocketBotsEnabled ())
					ent = spawn_bot (NULL);
				force_team = CTF_NOTEAM; //~~JLH

				if (ent && respawn_bot_teams[i])
				{
					ent->client->team = respawn_bot_teams[i];
				}

				// restore identity (name, skin, rescue/lives, pocket status, kit)
				if (ent)
				{
					if (PocketBotsEnabled ())
						PocketBotApplyIdentity (ent, respawn_bots[i],
							respawn_bot_skins[i][0] ? respawn_bot_skins[i] : NULL);
					else
					{
						Com_strcpy(ent->client->pers.netname, sizeof(ent->client->pers.netname), respawn_bots[i]);
						Info_SetValueForKey (ent->client->pers.userinfo, "name", respawn_bots[i]);
						if (respawn_bot_skins[i][0])
							PocketBotApplySkin (ent, respawn_bot_skins[i]);
					}
					if (respawn_bot_is_rescue[i])
					{
						PocketBotInitRescue (ent, false);
						ent->count = respawn_bot_lives[i];
					}
					if (respawn_bot_has_inv[i] && ent->client)
					{
						gitem_t	*weap;

						memcpy (ent->client->pers.inventory, respawn_bot_inventory[i],
							sizeof(ent->client->pers.inventory));
						weap = NULL;
						if (respawn_bot_weapon[i][0])
							weap = FindItemByClassname (respawn_bot_weapon[i]);
						if (!weap && respawn_bot_weapon[i][0])
							weap = FindItem (respawn_bot_weapon[i]);
						if (weap)
						{
							ent->client->pers.weapon = weap;
							ent->client->pers.lastweapon = weap;
							ent->client->pers.selected_item = ITEM_INDEX(weap);
							ent->client->newweapon = weap;
						}
						else
							lithium_choosestartweap (ent);
					}
					if (respawn_bot_maxhealth[i] > 0)
						ent->max_health = respawn_bot_maxhealth[i];
					if (respawn_bot_health[i] > 0)
						ent->health = respawn_bot_health[i];
					else if (ent->health < 1)
						ent->health = ent->max_health;
					if (ent->client)
					{
						ent->client->pers.max_health = ent->max_health;
						ent->client->pers.health = ent->health;
					}
					/* Restore stowed/deployed. Unique ring slots in ForceDeploy
					   keep the squad off the player's origin; leftover overlap
					   shove clears once Unstick relocates them. */
					if (respawn_bot_stowed[i])
						PocketBotForceStow (ent);
					else
						PocketBotForceDeploy (ent);
				}

				respawn_bots[i][0] = '\0';
				respawn_bot_skins[i][0] = '\0';
				respawn_bot_lives[i] = 0;
				respawn_bot_health[i] = 0;
				respawn_bot_maxhealth[i] = 0;
				respawn_bot_weapon[i][0] = '\0';
				respawn_bot_has_inv[i] = false;
				respawn_bot_is_rescue[i] = false;
				respawn_bot_stowed[i] = false;

				if (++count > 2)
					goto no_spawnbots;
			}

			/* Kill residual shove from any overlapping placement this frame. */
			if (PocketBotsEnabled ())
			{
				edict_t	*human = PocketBotHuman ();
				if (human && human->inuse)
				{
					VectorClear (human->velocity);
					if (human->client)
					{
						human->client->ps.pmove.velocity[0] = 0;
						human->client->ps.pmove.velocity[1] = 0;
						human->client->ps.pmove.velocity[2] = 0;
					}
				}
			}

			respawn_flag = false;

			goto no_spawnbots;
		}

		// enforce ctf_auto_teams as best as possible, and keep teams even
		if (ctf->value && ctf_auto_teams->value)
		{
			if (last_ctf_teams < (level.time - 1))
			{
				int team1=0, team2=0;
				edict_t *bot_team1=NULL, *bot_team2=NULL;

				// count number of players on each team
				for (i=0; i<num_players; i++)
				{
					if (players[i]->client->resp.ctf_team == CTF_TEAM1)
					{
						team1++;

						if (players[i]->bot_client)
						{
							if (!bot_team1 || (players[i]->client->resp.score < bot_team1->client->resp.score))
								bot_team1 = players[i];
						}
					}
					else if (players[i]->client->resp.ctf_team == CTF_TEAM2)
					{
						team2++;

						if (players[i]->bot_client)
						{
							if (!bot_team2 || (players[i]->client->resp.score < bot_team2->client->resp.score))
								bot_team2 = players[i];
						}
					}
				}

				if (team1 != team2)
				{
					if (team1 > team2)
					{
						if (team1 > ctf_auto_teams->value)
						{
							if (bot_team1)
							{		// drop it
								botDisconnect(bot_team1);
							}
							else	// add a bot to the game, which will get added to team2
							{
								spawn_bot(NULL);
							}
						}
						else	// the game needs more players
						    if (team1 < ctf_auto_teams->value ) // ~~JLH fix respawn forever
							{
								spawn_bot(NULL);
							}
					}
					else	// team2 has more players than team1
					{
						if (team2 > ctf_auto_teams->value)
						{
							if (bot_team2)
							{		// drop it
								botDisconnect(bot_team2);
							}
							else	// add a bot to the game, which will get added to team1
							{
								spawn_bot(NULL);
							}
						}
						else	// the game needs more players
						    if (team2 < ctf_auto_teams->value ) // ~~JLH fix respawn forever
							{
								spawn_bot(NULL);
							}
					}
				}
				else	// teams are equal
				{
					if (team1 > ctf_auto_teams->value)
					{
						if (bot_team1 && bot_team2)
						{
							// drop the lowest scoring bot from team1 & team2
							botDisconnect(bot_team1);
							botDisconnect(bot_team2);
						}
					}
					else if (team1 < ctf_auto_teams->value)
					{
						spawn_bot(NULL);
						spawn_bot(NULL);
					}
				}
			}
		}
		else if (((spawn_bots > 0) || (PocketBotFreeSquadCount () < bot_num->value))
			&& (last_bot_spawn < (level.time - (PocketBotsEnabled () ? 0.15f : 0.5f))))
		{
			static float	pb_squad_retry_at;

			if (num_players < (maxclients->value - bot_free_clients->value))
			{
				/* PocketBot: after a failed fill (bots.cfg exhausted vs bot_num /
				   enemies used to inflate bot_count), wait before retrying so we
				   don't spam "Unable to find bot" every frame. */
				if (!(PocketBotsEnabled () && spawn_bots <= 0 && level.time < pb_squad_retry_at))
				{
					edict_t	*nb = spawn_bot (NULL);
					if (!nb && PocketBotsEnabled () && spawn_bots <= 0)
						pb_squad_retry_at = level.time + 5.0f;
					else if (nb)
						pb_squad_retry_at = 0;
				}
			}
			else
			{
//				gi.dprintf("Cannot spawn bot: not enough free client spaces (bot_free_clients = %i)\n", (int) bot_free_clients->value);
			}

			if (spawn_bots > 0)
				spawn_bots--;
		}
		else if (PocketBotsEnabled () && (PocketBotFreeSquadCount () > bot_num->value)
			&& (last_bot_spawn < (level.time - 0.15f)))
		{
			edict_t	*drop = PocketBotPickFreeSquadDrop ();
			if (drop)
				botDisconnect (drop);
		}
		else if (strlen(bot_name->string) > 1)
		{
			if (num_players < (maxclients->value - bot_free_clients->value))
			{
				spawn_bot(bot_name->string);
			}
			else
			{
				gi.dprintf("Cannot spawn bot: not enough free client spaces (bot_free_clients = %i)\n", (int)bot_free_clients->value);
			}

			gi.cvar_set("bot_name", "");
		}

		if (!ctf->value && teamplay->value && (strlen(addteam->string) > 0))
		{	// spawn the new team
			// find the team
			i=0;
			while (i<MAX_TEAMS)
			{
				if (!bot_teams[i])
					break;

				if ( !Q_stricmp(bot_teams[i]->teamname, addteam->string) || !Q_stricmp(bot_teams[i]->abbrev, addteam->string) )
				{	// found the team, so add the bots
					bot_teams[i]->ingame = true;	// bots will be added automatically (below)
					break;
				}

				i++;
			}

			if (i == MAX_TEAMS)
			{
				gi.dprintf("Team \"%s\" does not exist.\n", addteam->string);
			}

			gi.cvar_set("addteam", "");
		}

		if (players_per_team->value > MAX_PLAYERS_PER_TEAM)
		{
			char str[16];

		//	sprintf(str, "%i", MAX_PLAYERS_PER_TEAM);
			Com_sprintf (str, sizeof(str), "%i", MAX_PLAYERS_PER_TEAM);
			gi.cvar_set("players_per_team", str);

			gi.dprintf("MAX_PLAYERS_PER_TEAM = %i\n", MAX_PLAYERS_PER_TEAM);
		}

		// check for a team that needs more players
	if (!ctf->value && teamplay->value)
		for (i=0; i<MAX_TEAMS; i++)
		{
			int bot;
			edict_t *newbot;

			if (!bot_teams[i])
				break;

			if (!bot_teams[i]->ingame)
				continue;

			if (bot_teams[i]->num_players < players_per_team->value)
			{	// try to spawn a new bot
				size_t		botdata_stringSize = BOTDATA_STRINGSIZE;

				for (bot = 0; bot<players_per_team->value; bot++)
				{
					if (bot_teams[i]->bots[bot])
					{
						if (bot_teams[i]->bots[bot]->ingame_count)
							continue;

						if (PlayerNameExists(bot_teams[i]->bots[bot]->name))
							continue;

						if (strlen(bot_teams[i]->default_skin) > 0)
						{	// overwrite this bot's skin, with the team's default
						//	strcpy(bot_teams[i]->bots[bot]->skin, bot_teams[i]->default_skin);
							Com_strcpy(bot_teams[i]->bots[bot]->skin, botdata_stringSize, bot_teams[i]->default_skin);
						}

						newbot = spawn_bot(bot_teams[i]->bots[bot]->name);

						if (newbot)
						{
							char userinfo[MAX_INFO_STRING];

							bot_teams[i]->num_players++;
							bot_teams[i]->num_bots++;
							newbot->client->team = bot_teams[i];

							// add the abbreviation to the name
							Com_strcat (newbot->client->pers.netname, sizeof(newbot->client->pers.netname), "[");
							Com_strcat (newbot->client->pers.netname, sizeof(newbot->client->pers.netname), bot_teams[i]->abbrev);
							Com_strcat (newbot->client->pers.netname, sizeof(newbot->client->pers.netname), "]");

							// add bot's name to userinfo
							Com_strcpy(userinfo, sizeof(userinfo), newbot->client->pers.userinfo);
							Info_SetValueForKey (userinfo, "name", newbot->client->pers.netname);
							ClientUserinfoChanged(newbot, userinfo);

							if (bot_teams[i]->num_players == players_per_team->value)
								break;	// we have enough players
						}
					}
				}
			}
		}
	}

	if ((bot_count > 0) && (num_players > (maxclients->value - bot_free_clients->value)))
	{	// drop a bot to free a client spot
		edict_t	*trav, *lowest=NULL;
		edict_t	*lowest_rescue=NULL;
		int	i;

		/* Prefer free-squad drops; never kick still-captured prisoners. */
		lowest = PocketBotPickFreeSquadDrop ();
		if (!lowest)
		{
			for (i=0; i < num_players; i++)
			{
				trav = players[i];

				if (!trav->bot_client)
					continue;
				if (trav->flags & FL_POCKETBOT_CAPTURED)
					continue;

				if (!lowest_rescue || (trav->client->resp.score < lowest_rescue->client->resp.score))
					lowest_rescue = trav;
			}
			lowest = lowest_rescue;
		}

		if (lowest)		// if NULL, then must be full of real players / captives
		{
			botDisconnect(lowest);
		}
	}

	// Enforce players_per_team->value
	if (!ctf->value && teamplay->value)
	{
		int t;

		for (t=0; t<MAX_TEAMS; t++)
		{
			if (!bot_teams[t])
				break;

			if (bot_teams[t]->ingame)
			{
				if (bot_teams[t]->num_players > players_per_team->value)
				{	// kick the lowest scoring bot from this team
					edict_t	*trav, *lowest=NULL;

					// drop the lowest scoring bot
					for (i=0; i < num_players; i++)
					{
						trav = players[i];

						if (!trav->bot_client || (trav->client->team != bot_teams[t]))
							continue;

						if (!lowest || (trav->client->resp.score < lowest->client->resp.score))
						{
							lowest = trav;
						}
					}

					if (lowest)		// if NULL, then must be full of real players
					{
						botDisconnect(lowest);
					}
				}

				if ((level.time - (float)floor(level.time)) == 0)	// only check every second
				{
					// start a team grouping?
					if (bot_teams[t]->last_grouping < (level.time - 15))
					{	// check for a new grouping

						for (i=0; i<num_players; i++)
						{
							if (	(players[i]->bot_client)
								 && (players[i]->client->team == bot_teams[t])
								 && (players[i]->health > 80)
								 &&	(players[i]->waterlevel == 0)
								 && (players[i]->bot_fire != botBlaster)
								 && (players[i]->bot_fire != botShotgun)
								 && (!players[i]->target_ent)
								 && (!players[i]->enemy)
								 && (!players[i]->movetarget || (entdist(players[i], players[i]->movetarget) > 400)))
							{	// this bot shall start a gathering
								TeamGroup(players[i]);
								break;
							}
						}
					}
				}
			}
		}
	}

	if (strlen(bot_drop->string) > 0)
	{	// kill the bot
		edict_t	*trav;
		int	i;

		// locate the bot
		for (i=0; i < num_players; i++)
		{
			trav = players[i];

			if (!trav->bot_client)
				continue;

			if ( !Q_stricmp(trav->client->pers.netname, bot_drop->string) )
			{
				botDisconnect(trav);
			}
		}

		gi.cvar_set("bot_drop", "");
	}

	}	/* PocketBot bot_ready scope */

no_spawnbots:

	PocketBotRescueFrame ();
	PocketBotEnemyThink ();
	PocketBotMaintainEntityScales ();

	// run bot animations
	if (num_players >= 1)
	{
		for (i=0; i< num_players; i++)
		{
			if (players[i]->bot_client)
			{
				if (players[i]->flags & FL_POCKETBOT_STOWED)
					continue;

				bot_AnimateFrames(players[i]);

				// check for a bot that has stopped thinking
				if (!(players[i]->flags & FL_POCKETBOT_CAPTURED)
					&& players[i]->nextthink < (level.time - 0.2))
					players[i]->nextthink = level.time + 0.1;
			}
		}
	}

	// end BOT stuff

	// choose a client for monsters to target this frame
	AI_SetSightClient ();

	if (level.intermissiontime && (level.intermissiontime < (level.time - 10)))
	{
		level.exitintermission = true;
	}

	// exit intermissions

	if (level.exitintermission)
	{
		ExitLevel ();
		return;
	}

//ScarFace- check number of runes to see if any more need to be spawned
//I couldn't think of anywhere else to put this
	if (use_runes->value)
		CheckNumRunes ();
//End ScarFace

	//
	// treat each object in turn
	// even the world gets a chance to think
	//
	ent = &g_edicts[0];
	for (i=0 ; i<globals.num_edicts ; i++, ent++)
	{
		if (!ent->inuse)
			continue;

		level.current_entity = ent;

		if (!ent->s.old_origin[0] && !ent->s.old_origin[1] && !ent->s.old_origin[2])
			VectorCopy (ent->s.origin, ent->s.old_origin);

		// if the ground entity moved, make sure we are still on it
		if ((ent->groundentity) && (ent->groundentity->linkcount != ent->groundentity_linkcount))
		{
			ent->groundentity = NULL;
			if ( !(ent->flags & (FL_SWIM|FL_FLY)) && (ent->svflags & SVF_MONSTER) )
			{
				M_CheckGround (ent);
			}
		}

		if ((i > 0) && (i <= maxclients->value) && !ent->bot_client)
		{
			ClientBeginServerFrame (ent);
			VectorCopy (ent->s.origin, ent->s.old_origin);
			continue;
		}

		VectorCopy (ent->s.origin, ent->s.old_origin);

		G_RunEntity (ent);
	}

	/* After weapon code has set skinnum, put any bot back on its own skin
	   before the snapshot. A borrowed slot draws as whoever owns it. */
	PocketBotPinBotModels ();

	// see if it is time to end a deathmatch
	CheckDMRules ();

	// build the playerstate_t structures for all players
	ClientEndServerFrames ();
	FreezeTagFrame ();
	CrateDMFrame ();

	if (dedicated->value)
		OptimizeRouteCache();


}

