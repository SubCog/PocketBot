#include "g_local.h"
#include "pb_mapstate.h"
#include "pb_loadout.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/*
 * Session-only kill / rescue persistence.
 * Survives map changes within a run (backtracking), cleared on InitGame
 * and chapter (*) boundaries. Never written to disk — a fresh game start
 * always gets full monster layouts.
 */

#define PB_MAX_KILLS		512
#define PB_MAX_MAPS			48
#define PB_ORIGIN_EPS		2.0f

typedef struct
{
	char	classname[64];
	vec3_t	origin;
} pb_kill_t;

typedef struct
{
	char		map[64];
	int			count;
	pb_kill_t	kills[PB_MAX_KILLS];
} pb_map_bucket_t;

static pb_map_bucket_t	pb_maps[PB_MAX_MAPS];
static int				pb_map_count;

/* Active map working set */
static pb_kill_t	pb_kills[PB_MAX_KILLS];
static int			pb_kill_count;
static char			pb_kill_map[64];

static vec3_t		pb_spawn_org[MAX_EDICTS];
static qboolean		pb_spawn_valid[MAX_EDICTS];

static void PocketBotMapStateClearSpawns (void)
{
	memset (pb_spawn_org, 0, sizeof(pb_spawn_org));
	memset (pb_spawn_valid, 0, sizeof(pb_spawn_valid));
}

static void PocketBotMapStateDeleteDiskFiles (void)
{
#ifdef _WIN32
	WIN32_FIND_DATAA	fd;
	HANDLE				h;
	char				dir[MAX_OSPATH];
	char				path[MAX_OSPATH];

	Com_sprintf (dir, sizeof(dir), "%s\\pbstate_*.dat", SavegameDir ());
	h = FindFirstFileA (dir, &fd);
	if (h == INVALID_HANDLE_VALUE)
		return;
	do
	{
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
		{
			Com_sprintf (path, sizeof(path), "%s/%s", SavegameDir (), fd.cFileName);
			remove (path);
		}
	} while (FindNextFileA (h, &fd));
	FindClose (h);
#endif
}

static pb_map_bucket_t *PocketBotMapStateFindBucket (const char *map, qboolean create)
{
	int		i;
	char	norm[64];

	PocketBotNormalizeMapName (map, norm, sizeof(norm));
	if (!norm[0])
		return NULL;

	for (i = 0; i < pb_map_count; i++)
	{
		if (!Q_stricmp (pb_maps[i].map, norm))
			return &pb_maps[i];
	}

	if (!create || pb_map_count >= PB_MAX_MAPS)
		return NULL;

	memset (&pb_maps[pb_map_count], 0, sizeof(pb_maps[pb_map_count]));
	Com_strcpy (pb_maps[pb_map_count].map, sizeof(pb_maps[pb_map_count].map), norm);
	return &pb_maps[pb_map_count++];
}

static qboolean PocketBotMapStateGetSpawnOrg (edict_t *ent, vec3_t out)
{
	int	idx;

	if (!ent || !out)
		return false;

	idx = ent - g_edicts;
	if (idx < 0 || idx >= MAX_EDICTS || !pb_spawn_valid[idx])
	{
		VectorCopy (ent->s.origin, out);
		return false;
	}

	VectorCopy (pb_spawn_org[idx], out);
	return true;
}

static qboolean PocketBotMapStateTrackable (edict_t *ent)
{
	if (!ent || !ent->classname || !ent->classname[0])
		return false;
	if (ent->client || ent->bot_client)
		return false;
	if (!Q_stricmp (ent->classname, "player"))
		return false;
	if (!Q_stricmp (ent->classname, "bodyque"))
		return false;

	/* Breakables / boxes — session persist so glass & walls stay gone. */
	if (!Q_stricmp (ent->classname, "func_explosive"))
		return true;
	if (!Q_stricmp (ent->classname, "misc_explobox"))
		return true;

	if (!(ent->svflags & SVF_MONSTER))
		return false;
	if (!Q_strncasecmp (ent->classname, "monster_", 8))
		return true;
	if (!Q_stricmp (ent->classname, "misc_insane"))
		return true;
	if (!Q_stricmp (ent->classname, "misc_actor"))
		return true;
	return false;
}

/* Brush models often have origin 0,0,0 — use absbox center as the key. */
static void PocketBotMapStateKeyOrigin (edict_t *ent, vec3_t out)
{
	vec3_t	size;

	if (!ent || !out)
		return;

	if (ent->solid == SOLID_BSP
		|| (ent->s.origin[0] == 0 && ent->s.origin[1] == 0 && ent->s.origin[2] == 0
			&& (ent->absmax[0] > ent->absmin[0])))
	{
		VectorScale (ent->size, 0.5f, size);
		VectorAdd (ent->absmin, size, out);
		return;
	}

	VectorCopy (ent->s.origin, out);
}

void PocketBotMapStateInit (void)
{
	pb_kill_count = 0;
	pb_kill_map[0] = 0;
	pb_map_count = 0;
	memset (pb_maps, 0, sizeof(pb_maps));
	PocketBotMapStateClearSpawns ();
	/* Drop any leftover files from older builds. */
	PocketBotMapStateDeleteDiskFiles ();
}

void PocketBotMapStateClearAll (void)
{
	pb_kill_count = 0;
	pb_kill_map[0] = 0;
	pb_map_count = 0;
	memset (pb_maps, 0, sizeof(pb_maps));
	PocketBotMapStateClearSpawns ();
	PocketBotMapStateDeleteDiskFiles ();
}

void PocketBotWipeLevelSaves (const char *mapname)
{
	char	map[64];
	char	path[MAX_OSPATH];

	if (!mapname || !mapname[0])
		return;

	PocketBotNormalizeMapName (mapname, map, sizeof(map));
	if (!map[0])
		return;

	Com_sprintf (path, sizeof(path), "%s/save/current/%s.sav", SavegameDir (), map);
	remove (path);
	Com_sprintf (path, sizeof(path), "%s/save/current/%s.sv2", SavegameDir (), map);
	remove (path);
	Com_sprintf (path, sizeof(path), "%s/save/current/%s.savz", SavegameDir (), map);
	remove (path);
}

void PocketBotMapStateRememberSpawn (edict_t *ent)
{
	int	idx;

	if (!PocketBotMapStateTrackable (ent))
		return;

	idx = ent - g_edicts;
	if (idx < 0 || idx >= MAX_EDICTS)
		return;

	PocketBotMapStateKeyOrigin (ent, pb_spawn_org[idx]);
	pb_spawn_valid[idx] = true;
}

void PocketBotMapStateLoad (const char *mapname)
{
	pb_map_bucket_t	*bucket;
	char			map[64];
	int				i;

	pb_kill_count = 0;
	pb_kill_map[0] = 0;
	PocketBotMapStateClearSpawns ();
	if (!mapname || !mapname[0])
		return;

	PocketBotNormalizeMapName (mapname, map, sizeof(map));
	Com_strcpy (pb_kill_map, sizeof(pb_kill_map), map);

	bucket = PocketBotMapStateFindBucket (map, false);
	if (!bucket || bucket->count < 1)
		return;

	for (i = 0; i < bucket->count && pb_kill_count < PB_MAX_KILLS; i++)
	{
		pb_kills[pb_kill_count] = bucket->kills[i];
		pb_kill_count++;
	}

	gi.dprintf ("PocketBot: session-restored %d cleared ents for %s\n", pb_kill_count, map);
}

void PocketBotMapStateSave (const char *mapname)
{
	pb_map_bucket_t	*bucket;
	char			map[64];
	int				i;

	if (!mapname || !mapname[0])
		return;

	PocketBotNormalizeMapName (mapname, map, sizeof(map));
	bucket = PocketBotMapStateFindBucket (map, true);
	if (!bucket)
	{
		gi.dprintf ("PocketBot: map-state bucket full, cannot store %s\n", map);
		return;
	}

	bucket->count = 0;
	for (i = 0; i < pb_kill_count && bucket->count < PB_MAX_KILLS; i++)
		bucket->kills[bucket->count++] = pb_kills[i];

	gi.dprintf ("PocketBot: session-saved %d cleared ents for %s\n", bucket->count, map);
}

void PocketBotMapStateRecordKill (edict_t *monster)
{
	int		i;
	float	dx, dy, dz;
	vec3_t	spawn_org;

	if (!PocketBotsEnabled () || !PocketBotMapStateTrackable (monster))
		return;

	if (!PocketBotMapStateGetSpawnOrg (monster, spawn_org))
		return;

	for (i = 0; i < pb_kill_count; i++)
	{
		if (Q_stricmp (pb_kills[i].classname, monster->classname))
			continue;
		dx = pb_kills[i].origin[0] - spawn_org[0];
		dy = pb_kills[i].origin[1] - spawn_org[1];
		dz = pb_kills[i].origin[2] - spawn_org[2];
		if (dx > -PB_ORIGIN_EPS && dx < PB_ORIGIN_EPS
			&& dy > -PB_ORIGIN_EPS && dy < PB_ORIGIN_EPS
			&& dz > -PB_ORIGIN_EPS && dz < PB_ORIGIN_EPS)
			return;
	}

	if (pb_kill_count >= PB_MAX_KILLS)
		return;

	memset (pb_kills[pb_kill_count].classname, 0, sizeof(pb_kills[pb_kill_count].classname));
	Com_strcpy (pb_kills[pb_kill_count].classname, sizeof(pb_kills[pb_kill_count].classname), monster->classname);
	VectorCopy (spawn_org, pb_kills[pb_kill_count].origin);
	pb_kill_count++;
}

static qboolean PocketBotMapStateWasKilled (edict_t *ent)
{
	int		i;
	float	dx, dy, dz;
	vec3_t	spawn_org;

	if (!PocketBotMapStateTrackable (ent))
		return false;
	if (!PocketBotMapStateGetSpawnOrg (ent, spawn_org))
		return false;

	for (i = 0; i < pb_kill_count; i++)
	{
		if (Q_stricmp (pb_kills[i].classname, ent->classname))
			continue;
		dx = pb_kills[i].origin[0] - spawn_org[0];
		dy = pb_kills[i].origin[1] - spawn_org[1];
		dz = pb_kills[i].origin[2] - spawn_org[2];
		if (dx > -PB_ORIGIN_EPS && dx < PB_ORIGIN_EPS
			&& dy > -PB_ORIGIN_EPS && dy < PB_ORIGIN_EPS
			&& dz > -PB_ORIGIN_EPS && dz < PB_ORIGIN_EPS)
			return true;
	}
	return false;
}

void PocketBotMapStateCullKilled (void)
{
	edict_t	*ent;
	int		i;
	int		culled = 0;

	if (!PocketBotsEnabled () || pb_kill_count < 1)
		return;

	for (i = 1; i < globals.num_edicts; i++)
	{
		ent = g_edicts + i;
		if (!ent->inuse)
			continue;
		if (!PocketBotMapStateWasKilled (ent))
			continue;
		G_FreeEdict (ent);
		culled++;
	}

	if (culled)
		gi.dprintf ("PocketBot: culled %d previously-cleared map ents\n", culled);
}
