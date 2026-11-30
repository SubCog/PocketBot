/*
===========================================================================
Copyright (C) 1997-2001 Id Software, Inc.
Copyright (C) 2000-2002 Mr. Hyde and Mad Dog

This file is part of Lazarus Quake 2 Mod source code.

Lazarus Quake 2 Mod source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Lazarus Quake 2 Mod source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Lazarus Quake 2 Mod source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// g_utils.c -- misc utility functions for game module

#include "g_local.h"


void G_ProjectSource (vec3_t point, vec3_t distance, vec3_t forward, vec3_t right, vec3_t result)
{
	result[0] = point[0] + forward[0] * distance[0] + right[0] * distance[1];
	result[1] = point[1] + forward[1] * distance[0] + right[1] * distance[1];
	result[2] = point[2] + forward[2] * distance[0] + right[2] * distance[1] + distance[2];
}

void G_ProjectSource2 (vec3_t point, vec3_t distance, vec3_t forward, vec3_t right, vec3_t up, vec3_t result)
{
	result[0] = point[0] + forward[0] * distance[0] + right[0] * distance[1] + up[0] * distance[2];
	result[1] = point[1] + forward[1] * distance[0] + right[1] * distance[1] + up[1] * distance[2];
	result[2] = point[2] + forward[2] * distance[0] + right[2] * distance[1] + up[2] * distance[2];
}

/*
=============
G_Find

Searches all active entities for the next one that holds
the matching string at fieldofs (use the FOFS() macro) in the structure.

Searches beginning at the edict after from, or the beginning if NULL
NULL will be returned if the end of the list is reached.

=============
*/
edict_t *G_Find (edict_t *from, size_t fieldofs, char *match)	// Knightmare- changed fieldofs from int
{
	char	*s;

	if (!from)
		from = g_edicts;
	else
		from++;

	for (; from < &g_edicts[globals.num_edicts]; from++)
	{
		if (!from->inuse)
			continue;
		s = *(char **) ((byte *)from + fieldofs);
		if (!s)
			continue;
		if (!Q_stricmp (s, match))
			return from;
	}

	return NULL;
}


/*
=================
findradius

Returns entities that have origins within a spherical area

findradius (origin, radius)
=================
*/
edict_t *findradius (edict_t *from, vec3_t org, float rad)
{
	vec3_t	eorg;
	int		j;

	if (!from)
		from = g_edicts;
	else
		from++;
	for (; from < &g_edicts[globals.num_edicts]; from++)
	{
		if (!from->inuse)
			continue;
		if (from->solid == SOLID_NOT)
			continue;
		for (j=0; j<3; j++)
			eorg[j] = org[j] - (from->s.origin[j] + (from->mins[j] + from->maxs[j])*0.5);
		if (VectorLength(eorg) > rad)
			continue;
		return from;
	}

	return NULL;
}


/*
=================
findradius2

Returns entities that have origins within a spherical area

ROGUE - tweaks for performance for tesla specific code
only returns entities that can be damaged
only returns entities that are SVF_DAMAGEABLE

findradius2 (origin, radius)
=================
*/
edict_t *findradius2 (edict_t *from, vec3_t org, float rad)
{
	// rad must be positive
	vec3_t	eorg;
	int		j;

	if (!from)
		from = g_edicts;
	else
		from++;
	for (; from < &g_edicts[globals.num_edicts]; from++)
	{
		if (!from->inuse)
			continue;
		if (from->solid == SOLID_NOT)
			continue;
		if (!from->takedamage)
			continue;
		if (!(from->svflags & SVF_DAMAGEABLE))
			continue;
		for (j=0; j<3; j++)
			eorg[j] = org[j] - (from->s.origin[j] + (from->mins[j] + from->maxs[j])*0.5);
		if (VectorLength(eorg) > rad)
			continue;
		return from;
	}

	return NULL;
}


// Knightmare added
#define	MAX_LOCALIZE_ARGS		8
/*
==============================
G_CenterLocalPrint
==============================
*/
void G_CenterLocalPrint (edict_t *playerEnt, int level, size_t num_args, const char *base, ...)
{
	int				i;
	size_t			numArgs = 0;
	va_list			argPtr;
	const char		*argList[MAX_LOCALIZE_ARGS] = {0};
#ifdef KMQUAKE2_ENGINE_MOD
	char			argBuffers[MAX_LOCALIZE_ARGS][MAX_INFO_STRING];
	char			*bufPtrs[MAX_LOCALIZE_ARGS] = {0};
#else	// KMQUAKE2_ENGINE_MOD
	static char		string[MAX_STRING_CHARS];
	static char		extend[256];
#endif	// KMQUAKE2_ENGINE_MOD

	if ( !playerEnt || !playerEnt->inuse || !playerEnt->client || playerEnt->is_bot )
		return;

	numArgs = min(num_args, MAX_LOCALIZE_ARGS);

	va_start (argPtr, base);
	for (i = 0; i < numArgs; i++) {
		argList[i] = va_arg(argPtr, const char *);
	}
	va_end (argPtr);

#ifdef KMQUAKE2_ENGINE_MOD
	for (i = 0; i < numArgs; i++)
	{
		if ( !argList[i] )
			break;
		Q_strncpyz (argBuffers[i], sizeof(argBuffers[i]), argList[i]);
		bufPtrs[i] = argBuffers[i];
	}
	gi.locprintf (playerEnt, level, base, &bufPtrs[0], numArgs);
#else	// KMQUAKE2_ENGINE_MOD
	Q_strncpyz (string, sizeof(string), base);
	for (i = 0; i < numArgs; i++)
	{
		if ( !argList[i] )
			break;
		Com_sprintf (extend, sizeof(extend), " %s", argList[i]);
		Q_strncatz (string, sizeof(string), extend);
	}
	gi.centerprintf (playerEnt, "%s", string);
#endif	// KMQUAKE2_ENGINE_MOD
}


/*
=============
G_PickTarget

Searches all active entities for the next one that holds
the matching string at fieldofs (use the FOFS() macro) in the structure.

Searches beginning at the edict after from, or the beginning if NULL
NULL will be returned if the end of the list is reached.

=============
*/
#define MAXCHOICES	8

edict_t *G_PickTarget (char *targetname)
{
	edict_t	*ent = NULL;
	int		num_choices = 0;
	edict_t	*choice[MAXCHOICES];

	if (!targetname)
	{
		gi.dprintf("G_PickTarget called with NULL targetname\n");
		return NULL;
	}

	while (1)
	{
		ent = G_Find (ent, FOFS(targetname), targetname);
		if (!ent)
			break;
		choice[num_choices++] = ent;
		if (num_choices == MAXCHOICES)
			break;
	}

	if (!num_choices)
	{
		gi.dprintf("G_PickTarget: target %s not found\n", targetname);
		return NULL;
	}

	return choice[rand() % num_choices];
}


void Think_Delay (edict_t *ent)
{
	G_UseTargets (ent, ent->activator);
	G_FreeEdict (ent);
}


/*
==============================
G_UseTargets

the global "activator" should be set to the entity that initiated the firing.

If self.delay is set, a DelayedUse entity will be created that will actually
do the SUB_UseTargets after that many seconds have passed.

Centerprints any self.message to the activator.

Search for (string)targetname in all entities that
match (string)self.target and call their .use function

==============================
*/
void G_UseTargets (edict_t *ent, edict_t *activator)
{
	edict_t		*t;

	if (!ent)	// sanity check
		return;

//
// check for a delay
//
	if (ent->delay)
	{
	// create a temp object to fire at a later time
		t = G_Spawn();
		t->classname = "DelayedUse";
		t->nextthink = level.time + ent->delay;
		t->think = Think_Delay;
		t->activator = activator;
		if (!activator)
			gi.dprintf ("Think_Delay with no activator\n");
		t->message = ent->message;
		t->target = ent->target;
		t->killtarget = ent->killtarget;
		t->noise_index = ent->noise_index;
		return;
	}
	
//
// print the message
//
	if ( (ent->message) && (activator) && !(activator->svflags & SVF_MONSTER) )
	{
		// Lazarus - change so that noise_index < 0 means no sound
		// Knightmare- use localized print function
		if ( (level.maptype == MAPTYPE_N64) || (level.maptype == MAPTYPE_PSX) ||
			(level.maptype == MAPTYPE_Q2RR) || (g_use_localized_text->value >= 1.0f) )
			G_CenterLocalPrint (activator, PRINT_CENTER, 0, ent->message);
		else
			safe_centerprintf (activator, "%s", ent->message);
		if (ent->noise_index > 0)
			gi.sound (activator, CHAN_AUTO, ent->noise_index, 1, ATTN_NORM, 0);
		else if (ent->noise_index == 0)
			gi.sound (activator, CHAN_AUTO, gi.soundindex ("misc/talk1.wav"), 1, ATTN_NORM, 0);
	}

//
// kill killtargets
//
	if (ent->killtarget)
	{
		t = NULL;
		while ((t = G_Find (t, FOFS(targetname), ent->killtarget)))
		{
			// Lazarus: remove LIVE killtargeted monsters from total_monsters
			if ((t->svflags & SVF_MONSTER) && (t->deadflag == DEAD_NO))
			{
				if (!t->dmgteam || strcmp(t->dmgteam,"player"))
					if (!(t->monsterinfo.aiflags & AI_GOOD_GUY))
						level.total_monsters--;
			}
			// and decrement secret count if target_secret is removed
			else if (!Q_stricmp(t->classname,"target_secret"))
				level.total_secrets--;
			// same deal with target_goal, but also turn off CD music if applicable
			else if (!Q_stricmp(t->classname,"target_goal"))
			{
				level.total_goals--;
				if (level.found_goals >= level.total_goals)
				gi.configstring (CS_CDTRACK, "0");
			}
			G_FreeEdict (t);
			if (!ent->inuse)
			{
				gi.dprintf("entity was removed while using killtargets\n");
				return;
			}
		}
	}

//
// fire targets
//
	if (ent->target)
	{
		t = NULL;
		while ((t = G_Find (t, FOFS(targetname), ent->target)))
		{
			// doors fire area portals in a specific way
			if (!Q_stricmp(t->classname, "func_areaportal") &&
				(!Q_stricmp(ent->classname, "func_door") || !Q_stricmp(ent->classname, "func_door_rotating") 
				/*DWH*/ || !Q_stricmp(ent->classname,"func_door_rot_dh")))
				continue;

			if (t == ent)
			{
				gi.dprintf ("WARNING: Entity used itself.\n");
			}
			else
			{
				if (t->use)
					t->use (t, ent, activator);
			}
			if (!ent->inuse)
			{
				gi.dprintf("entity was removed while using targets\n");
				return;
			}
		}
	}
}


/*
=============
TempVector

This is just a convenience function
for making temporary vectors for function calls
=============
*/
float	*tv (float x, float y, float z)
{
	static	int		index;
	static	vec3_t	vecs[8];
	float	*v;

	// use an array so that multiple tempvectors won't collide
	// for a while
	v = vecs[index];
	index = (index + 1)&7;

	v[0] = x;
	v[1] = y;
	v[2] = z;

	return v;
}


/*
=============
VectorToString

This is just a convenience function
for printing vectors
=============
*/
char	*vtos (vec3_t v)
{
	static	int		index;
	static	char	str[8][32];
	char	*s;

	// use an array so that multiple vtos won't collide
	s = str[index];
	index = (index + 1)&7;

	Com_sprintf (s, 32, "(%i %i %i)", (int)v[0], (int)v[1], (int)v[2]);

	return s;
}


/*
=============
VectorToString2

This is just a convenience function
for printing vectors
=============
*/
char *vtos2 (vec3_t v)
{
	static	int		index;
	static	char	str[8][32];
	char	*s;

	// use an array so that multiple vtos won't collide
	s = str[index];
	index = (index + 1)&7;

	Com_sprintf (s, 32, "(%9.3f %9.3f %9.3f)", v[0], v[1], v[2]);

	return s;
}


vec3_t VEC_UP		= {0, -1, 0};
vec3_t MOVEDIR_UP	= {0, 0, 1};
vec3_t VEC_DOWN		= {0, -2, 0};
vec3_t MOVEDIR_DOWN	= {0, 0, -1};

void G_SetMovedir (vec3_t angles, vec3_t movedir)
{
	if (VectorCompare (angles, VEC_UP))
	{
		VectorCopy (MOVEDIR_UP, movedir);
	}
	else if (VectorCompare (angles, VEC_DOWN))
	{
		VectorCopy (MOVEDIR_DOWN, movedir);
	}
	else
	{
		AngleVectors (angles, movedir, NULL, NULL);
	}

	VectorClear (angles);
}


// Knightmare- this is almost the same as G_SetMovedir,
// only it doesn't clear the source vector
// useful for point entities that use movedir
void G_SetMovedir2 (vec3_t angles, vec3_t movedir)
{
	if ( VectorCompare (angles, VEC_UP) )
	{
		VectorCopy (MOVEDIR_UP, movedir);
	}
	else if ( VectorCompare (angles, VEC_DOWN) )
	{
		VectorCopy (MOVEDIR_DOWN, movedir);
	}
	else
	{
		AngleVectors (angles, movedir, NULL, NULL);
	}
}


// Knightmare added
qboolean G_SetMoveinfoCustomSounds (edict_t *self)
{
	if ( !self || !self->inuse )
		return false;

	if ( ( st.noise_start && st.noise_start[0] ) ||
		( st.noise_middle && st.noise_middle[0] ) ||
		( st.noise_end && st.noise_end[0] ) )
	{
		if ( st.noise_start && st.noise_start[0] )
			self->moveinfo.sound_start = gi.soundindex(st.noise_start);
		else
			self->moveinfo.sound_start = 0;

		if ( st.noise_middle && st.noise_middle[0] )
			self->moveinfo.sound_middle = gi.soundindex(st.noise_middle);
		else
			self->moveinfo.sound_middle = 0;

		if ( st.noise_end && st.noise_end[0] )
			self->moveinfo.sound_end = gi.soundindex(st.noise_end);
		else
			self->moveinfo.sound_end = 0;

		return true;
	}

	return false;
}


// Knightmare added
void VectorLerp (vec3_t from, vec3_t to, float t, vec3_t result)
{
	vec3_t	tmp1, tmp2;

	VectorScale (to, t, tmp1);
	VectorScale (from, (1.0f - t), tmp2);
	VectorAdd (tmp1, tmp2, result);
}


// Knightmare added
void VectorSLerp (vec3_t from, vec3_t to, float t, vec3_t result)
{
	float	dot, factor1, factor2;
	float	ang, sinOmega0, sinOmega1, sinOmega2;
	vec3_t	tmp1, tmp2, cross;

	dot = DotProduct (from, to);
	if (dot >= 0.9995f) {
		factor1 = 1.0f - t;
		factor2 = t;
	}
	else if (dot <= -0.9995f)
	{
		VectorSet (tmp1, 1.0f, 0.0f, 0.0f);
		CrossProduct (tmp1, to, cross);

		if (t <= 0.5f)
			VectorLerp (from, cross, t * 2, result);
		else
			VectorLerp (cross, to, (t - 0.5f) * 2, result);
		return;
	}
	else
	{
		ang = acos(dot);
		sinOmega0 = sin(ang);
		sinOmega1 = sin((1.0f - t) * ang);
		sinOmega2 = sin(t * ang);
		factor1 = sinOmega1 / sinOmega0;
		factor2 = sinOmega2 / sinOmega0;
	}
	VectorScale (from, factor1, tmp1);
	VectorScale (to, factor2, tmp2);
	VectorAdd (tmp1, tmp2, result);
}


// Knightmare added
void closest_point_to_box (vec3_t from, vec3_t absmin, vec3_t absmax, vec3_t result)
{
	result[0] = (from[0] < absmin[0]) ? absmin[0] : (from[0] > absmax[0]) ? absmax[0] : from[0];
	result[1] = (from[1] < absmin[1]) ? absmin[1] : (from[1] > absmax[1]) ? absmax[1] : from[1];
	result[2] = (from[2] < absmin[2]) ? absmin[2] : (from[2] > absmax[2]) ? absmax[2] : from[2];
}


// Knightmare added for Kex ents
qboolean boxes_intersect (vec3_t aMins, vec3_t aMaxs, vec3_t bMins, vec3_t bMaxs)
{
	return	(aMins[0] <= bMaxs[0]) &&
			(aMaxs[0] >= bMins[0]) &&
			(aMins[1] <= bMaxs[1]) &&
			(aMaxs[1] >= bMins[1]) &&
			(aMins[2] <= bMaxs[2]) &&
			(aMaxs[2] >= bMins[2]);
}


// Knightmare added
/*
====================
G_ClearEntityScale

Clears render scale in upper
16 bits of modelindex6
====================
*/
void G_ClearEntityScale (edict_t *ent)
{
#ifdef KMQUAKE2_ENGINE_MOD
	if ( !ent )
		return;

	ent->s.modelindex6 &= ~0xFFFF0000;
#endif	// KMQUAKE2_ENGINE_MOD
}


// Knightmare added
/*
====================
G_SetEntityScale

Sets render scale in upper
16 bits of modelindex6
====================
*/
void G_SetEntityScale (edict_t *ent, float scale)
{
#ifdef KMQUAKE2_ENGINE_MOD
	int		encoded_scale;

	if ( !ent )
		return;

	encoded_scale = (int)(min(max(scale, 0.0f), 655.35f) * 100.0f);
	ent->s.modelindex6 = (ent->s.modelindex6 & 0x0000FFFF) | (encoded_scale << 16);
#endif	// KMQUAKE2_ENGINE_MOD
}

// Knightmare added
/*
====================
G_GetModelScale

Gets render scale from upper
16 bits of modelindex6
====================
*/
float G_GetEntityScale (edict_t *ent)
{
#ifdef KMQUAKE2_ENGINE_MOD
	int		encoded_scale;

	if ( !ent )
		return 0.0f;

	encoded_scale = (ent->s.modelindex6 & 0xFFFF0000) >> 16;
	return (float)encoded_scale / 100.0f;
#else	// KMQUAKE2_ENGINE_MOD
	return 0.0f;
#endif	// KMQUAKE2_ENGINE_MOD
}


// Knightmare added
/*
====================
G_ClearModelindex6

Clears lower 16 bits of modelindex6
====================
*/
void G_ClearModelindex6 (edict_t *ent)
{
#ifdef KMQUAKE2_ENGINE_MOD
	if ( !ent )
		return;

	ent->s.modelindex6 &= ~0x0000FFFF;
#endif	// KMQUAKE2_ENGINE_MOD
}


// Knightmare added
/*
====================
G_SetModelindex6

Sets modelindex in lower 16 bits of modelindex6
====================
*/
void G_SetModelindex6 (edict_t *ent, int index)
{
#ifdef KMQUAKE2_ENGINE_MOD
	if ( !ent )
		return;

	ent->s.modelindex6 = (ent->s.modelindex6 & 0xFFFF0000) | index;
#endif	// KMQUAKE2_ENGINE_MOD
}


// Knightmare added
/*
====================
G_GetModelindex6

Gets modelindex from lower 16 bits of modelindex6
====================
*/
int G_GetModelindex6 (edict_t *ent)
{
#ifdef KMQUAKE2_ENGINE_MOD
	if ( !ent )
		return 0;

	return (ent->s.modelindex6 & 0x0000FFFF);
#else	// KMQUAKE2_ENGINE_MOD
	return 0;
#endif	// KMQUAKE2_ENGINE_MOD
}


// Knightmare added
/*
====================
G_SkillCheck

Returns true if skill check passes
====================
*/
qboolean G_SkillCheck (float easyChance, float normalChance, float hardChance, float hardPlusChance)
{
	float chance;
	
	if (skill->value < 1.0f)
		chance = easyChance;
	else if (skill->value < 2.0f)
		chance = normalChance;
	else if (skill->value < 3.0f)
		chance = hardChance;
	else
		chance = hardPlusChance;

	if (chance >= 1.0f)
		return true;

	return (random() < chance);
}


// Knightmare added
/*
====================
G_GetClipMask

Gets the correct clipmask for a given entity
====================
*/
int G_GetClipMask (edict_t *ent)
{
	int		mask;

	if ( !ent )
		return 0;

	mask = ent->clipmask;

	// set default mask if needed
	if ( !mask )
	{
		if (ent->svflags & SVF_MONSTER)
			mask = MASK_MONSTERSOLID;
	/*	else if (ent->svflags & SVF_PROJECTILE)
			mask = MASK_PROJECTILE; */
		else if ( (ent->solid == SOLID_TRIGGER) && (ent->item != NULL) )
			mask =  MASK_SOLID;
		else
			mask = MASK_SHOT & ~CONTENTS_DEADMONSTER;
	}

	if ( (ent->solid == SOLID_NOT) || (ent->solid == SOLID_TRIGGER) )
		mask &= ~(CONTENTS_MONSTER /*| CONTENTS_PLAYER*/);

	if ( (ent->svflags & (SVF_MONSTER /*| SVF_PLAYER*/)) && (ent->svflags & SVF_DEADMONSTER) )
		mask &= ~(CONTENTS_MONSTER /*| CONTENTS_PLAYER*/);

	mask &= ~CONTENTS_AREAPORTAL;

	return mask;
}


// Knightmare added
/*
====================
G_FixStuckGenericObject

Detects and fixes stuck objects
====================
*/
#define NUM_SIDE_CHECKS		6

stuck_result_t G_FixStuckGenericObject (vec3_t origin, vec3_t entMins, vec3_t entMaxs, edict_t *passEdict, int clipmask)
{
	int					i, j, k, bestGoodPos = -1;
	int					epsilonFix = -1, epsilonDir = 0;
	vec3_t				start, end, chkMins, chkMaxs;
	vec3_t				epStart, opStart, wallOfs, delta, newOrigin;
	trace_t				tr;
	stuck_good_pos_t	goodPositions[NUM_SIDE_CHECKS];
	unsigned int		numGoodPositions = 0;
	float				bestDistance = 999999.0f;	// 0.0f
	side_check_t		side, otherSide;
	const side_check_t	sideChecks[NUM_SIDE_CHECKS] =  {
		{ { 0, 0, 1 }, { -1, -1, 0 }, { 1, 1, 0 } },
		{ { 0, 0, -1 }, { -1, -1, 0 }, { 1, 1, 0 } },
		{ { 1, 0, 0 }, { 0, -1, -1 }, { 0, 1, 1 } },
		{ { -1, 0, 0 }, { 0, -1, -1 }, { 0, 1, 1 } },
		{ { 0, 1, 0 }, { -1, 0, -1 }, { 1, 0, 1 } },
		{ { 0, -1, 0 }, { -1, 0, -1 }, { 1, 0, 1 } },
	};

	tr = gi.trace (origin, entMins, entMaxs, origin, passEdict, clipmask);

	if ( !tr.startsolid )
		return STUCK_GOOD_POSITION;

//	gi.dprintf ("\nG_FixStuckGenericObject: origin=%s mins=%s maxs=%s clipmask=%i\n", vtos(origin), vtos(entMins), vtos(entMaxs), clipmask);

	for (i = 0; i < NUM_SIDE_CHECKS; i++)
	{
		side = sideChecks[i];
		VectorCopy (origin, start);
		VectorClear (chkMins);
		VectorClear (chkMaxs);

		for (j = 0; j < 3; j++)
		{
			if (side.normal[j] < 0)
				start[j] += entMins[j];
			else if (side.normal[j] > 0)
				start[j] += entMaxs[j];

			if (side.mins[j] == -1)
				chkMins[j] = entMins[j];
			else if (side.mins[j] == 1)
				chkMins[j] = entMaxs[j];

			if (side.maxs[j] == -1)
				chkMaxs[j] = entMins[j];
			else if (side.maxs[j] == 1)
				chkMaxs[j] = entMaxs[j];
		}

		epsilonFix = -1;
		tr = gi.trace (start, chkMins, chkMaxs, start, passEdict, clipmask);

		if (tr.startsolid)
		{
			for (k = 0; k < 3; k++)
			{
				if (side.normal[k] != 0)
					continue;

				VectorCopy (start, epStart);
				epStart[k] += 1.0f;
				tr = gi.trace (epStart, chkMins, chkMaxs, epStart, passEdict, clipmask);

				if ( !tr.startsolid ) {
					VectorCopy (epStart, start);
					epsilonFix = k;
					epsilonDir = 1;
					break;
				}

				epStart[k] -= 2.0f;
				tr = gi.trace (epStart, chkMins, chkMaxs, epStart, passEdict, clipmask);

				if ( !tr.startsolid ) {
					VectorCopy (epStart, start);
					epsilonFix = k;
					epsilonDir = -1;
					break;
				}
			}
		}

		// No good position on this side
		if (tr.startsolid)
			continue;

		VectorCopy (origin, opStart);
		otherSide = sideChecks[i ^ 1];

		for (j = 0; j < 3; j++) {
			if (otherSide.normal[j] < 0)
				opStart[j] += entMins[j];
			else if (otherSide.normal[j] > 0)
				opStart[j] += entMaxs[j];
		}

		if (epsilonFix >= 0)
			opStart[epsilonFix] += epsilonDir;

		// Check if this is a good side:
		// Trace from start to opposide side to see how much clearance is available
		tr = gi.trace (start, chkMins, chkMaxs, opStart, passEdict, clipmask);
		if (tr.startsolid)
			continue;

		// Push away on this side and calc delta
		VectorCopy (tr.endpos, end);
		VectorSet (wallOfs, (float)side.normal[0] * 0.125f, (float)side.normal[1] * 0.125f, (float)side.normal[2] * 0.125f);
		VectorAdd (end, wallOfs, end);
		VectorSubtract (end, opStart, delta);
		VectorAdd (origin, delta, newOrigin);

	/*	gi.dprintf ("G_FixStuckGenericObject(check %i): start=%s opStart=%s end=%s, delta=%s, newOrigin=%s\n",
					i, vtos(start), vtos(opStart), vtos(tr.endpos), vtos2(delta), vtos2(newOrigin)); */

		if (epsilonFix >= 0)
			newOrigin[epsilonFix] += epsilonDir;

		// Check if fix failed on this side
		tr = gi.trace (newOrigin, entMins, entMaxs, newOrigin, passEdict, clipmask);
		if (tr.startsolid)
			continue;

		VectorCopy (newOrigin, goodPositions[numGoodPositions].origin);
		goodPositions[numGoodPositions].distance = DotProduct(delta, delta);
		numGoodPositions++;
	}

	if (numGoodPositions > 0)
	{
		// find closest good position
		for (j = 0; j < numGoodPositions; j++)
		{
			// skip positions that are identical to start
			if ( VectorCompare(goodPositions[j].origin, origin) ) {
				continue;
			}
			if (goodPositions[j].distance < bestDistance) {		// was > bestDistance
				bestGoodPos = j;
				bestDistance = goodPositions[j].distance;
			}
		}
		if (bestGoodPos >= 0) {
			VectorCopy (goodPositions[bestGoodPos].origin, origin);
			return STUCK_FIXED;
		}

		// this shouldn't happen
		return STUCK_NO_GOOD_POSITION;
	}

	return STUCK_NO_GOOD_POSITION;
}


// Knightmare added
/*
====================
G_FixStuckEntity

Detects and fixes stuck entities
====================
*/
stuck_result_t G_FixStuckEntity (edict_t *self, vec3_t origin)
{
	stuck_result_t	result = STUCK_NO_GOOD_POSITION;
	int				mask;
	vec3_t			oldOrg;

	// check pointer
	if ( !self )
		return STUCK_NO_GOOD_POSITION;

	VectorCopy (self->s.origin, oldOrg);

	mask = G_GetClipMask(self);

//	gi.dprintf ("G_FixStuckEntity: %s in solid at %s, trying to fix...", self->classname, vtos(self->s.origin));

	result = G_FixStuckGenericObject (origin, self->mins, self->maxs, self, mask);

/*	if (result == STUCK_NO_GOOD_POSITION)
		gi.dprintf (" failed!\n");
	else if (result == STUCK_FIXED)
		gi.dprintf (" succeeded, shifted to %s.\n", vtos(origin));
	else // if (result == STUCK_GOOD_POSITION)
		gi.dprintf (" fix not needed.\n"); */

	if (result == STUCK_NO_GOOD_POSITION)
		return result;

	VectorCopy (origin, self->s.origin);

	if ( (result == STUCK_FIXED) /*&& (developer->value >= 1.0f)*/ ) {
		gi.dprintf ("fixed stuck %s at %s, shifted to %s\n", self->classname, vtos(oldOrg), vtos2(self->s.origin));
	}

	return result;
}


float vectoyaw (vec3_t vec)
{
	float	yaw;
	
	if (vec[PITCH] == 0) {
		if (vec[YAW] == 0)
			yaw = 0;
		else if (vec[YAW] > 0)
			yaw = 90;
		else
			yaw = 270;
	} else {
		yaw = (int) (atan2(vec[YAW], vec[PITCH]) * 180 / M_PI);
		if (yaw < 0)
			yaw += 360;
	}

	return yaw;
}


float vectoyaw2 (vec3_t vec)
{
	float	yaw;
	
	if (vec[PITCH] == 0) {
		if (vec[YAW] == 0)
			yaw = 0;
		else if (vec[YAW] > 0)
			yaw = 90;
		else
			yaw = 270;
	} else {
		yaw = (atan2(vec[YAW], vec[PITCH]) * 180 / M_PI);
		if (yaw < 0)
			yaw += 360;
	}

	return yaw;
}


// Knightmare added
float vectopitch (vec3_t vec)
{
	float	pitch;
	float forward;

	if (vec[2] == 0) //no pitch if vector has no vertical value
		pitch = 0;
	else if (vec[1] == 0 && vec[0] == 0) //if x & y components are zero
	{
		if (vec[2] > 0) //straight up
			pitch = 90;
		else				//straight down
			pitch = -90;
	}
	else
	{
		forward = sqrt (vec[0]*vec[0] + vec[1]*vec[1]); //get combined length of horizontal parts
		pitch = (int) (atan2(vec[2], forward) * 180 / M_PI);
		if (pitch < -90)
			pitch += 180;
	}

	return (pitch * -1);
}


char *G_CopyString (char *in)
{
	char	*out;
	size_t	outSize;
	
	outSize = strlen(in)+1;
	out = gi.TagMalloc (outSize, TAG_LEVEL);
//	strncpy (out, outSize, in);
	Q_strncpyz (out, outSize, in);
	return out;
}


// Knightmare added
mmove_t *G_NewCustomAnim (void)
{
	int	idx = 0;

	if (level.num_custom_anims < MAX_CUSTOM_ANIMS) {
		idx = level.num_custom_anims;
		level.num_custom_anims++;
		return &g_custom_anims[idx];
	}
	else {
	//	gi.dprintf ("G_NewCustomAnimIndex: no more custom anims available!\n");
		return NULL;
	}
}
// end Knightmare


void G_InitEdict (edict_t *e)
{
	e->inuse = true;
	e->classname = "noclass";
	e->gravity = 1.0;
	e->s.number = e - g_edicts;
	e->org_movetype = -1;
}

/*
=================
G_Spawn

Either finds a free edict, or allocates a new one.
Try to avoid reusing an entity that was recently freed, because it
can cause the client to think the entity morphed into something else
instead of being removed and recreated, which can cause interpolated
angles and bad trails.
=================
*/
edict_t *G_Spawn (void)
{
	int			i;
	edict_t		*e;

	e = &g_edicts[(int)maxclients->value+1];
	for ( i=maxclients->value+1; i<globals.num_edicts; i++, e++)
	{
		// the first couple seconds of server time can involve a lot of
		// freeing and allocating, so relax the replacement policy
		if (!e->inuse && ( e->freetime < 2 || level.time - e->freetime > 0.5 ) )
		{
			G_InitEdict (e);
			return e;
		}
	}

	if (i == game.maxentities)
		gi.error ("ED_Alloc: no free edicts");

	globals.num_edicts++;

	if (developer->value && readout->value)
		gi.dprintf("num_edicts = %d\n",globals.num_edicts);

	G_InitEdict (e);
	return e;
}

/*
=================
G_FreeEdict

Marks the edict as free
=================
*/
void G_FreeEdict (edict_t *ed)
{
	// Lazarus - if part of a movewith chain, remove from
	// the chain and repair broken links
	if (ed->movewith)
	{
		edict_t	*e;
		edict_t	*parent = NULL;
		int		i;

		for (i=1; i<globals.num_edicts && !parent; i++) {
			e = g_edicts + i;
			if (e->movewith_next == ed) parent = e;
		}
		if (parent) parent->movewith_next = ed->movewith_next;
	}

	if (ed->speaker) // recursively remove train's speaker entity
		G_FreeEdict (ed->speaker);

	gi.unlinkentity (ed);		// unlink from world

	// Lazarus: In SP we no longer reserve slots for bodyque's
	if (deathmatch->value || coop->value)
	{
		if ((ed - g_edicts) <= (maxclients->value + BODY_QUEUE_SIZE))
		{
		//	gi.dprintf("tried to free special edict\n");
			return;
		}
	}
	else {
		if ((ed - g_edicts) <= maxclients->value)
		{
			return;
		}
	}

	// Lazarus: actor muzzle flash
	if (ed->flash)
	{
		memset (ed->flash, 0, sizeof(*ed));
		ed->flash->classname = "freed";
		ed->flash->freetime  = level.time;
		ed->flash->inuse     = false;
	}

	// Lazarus: reflections
	if (!(ed->flags & FL_REFLECT))
		DeleteReflection(ed,-1);

	memset (ed, 0, sizeof(*ed));
	ed->classname = "freed";
	ed->freetime = level.time;
	ed->inuse = false;
}

/*
============
G_TouchTriggers

============
*/
void G_TouchTriggers (edict_t *ent)
{
	int				i, num;
	static edict_t	*touch[MAX_EDICTS];	// Knightmare- made static due to stack size
	edict_t			*hit;

	// Lazarus: nothing touches anything if game is frozen
	if (level.freeze)
		return;

	// dead things don't activate triggers!
	if ((ent->client || (ent->svflags & SVF_MONSTER)) && (ent->health <= 0))
		return;

	num = gi.BoxEdicts (ent->absmin, ent->absmax, touch, MAX_EDICTS, AREA_TRIGGERS);

	// be careful, it is possible to have an entity in this
	// list removed before we get to it (killtriggered)
	for (i=0; i<num; i++)
	{
		hit = touch[i];
		if (!hit->inuse)
			continue;
		if (!hit->touch)
			continue;
		if (ent->client && ent->client->spycam && !(hit->svflags & SVF_TRIGGER_CAMOWNER))
			continue;
		hit->touch (hit, ent, NULL, NULL, NULL);
	}
}

/*
============
G_TouchSolids

Call after linking a new trigger in during gameplay
to force all entities it covers to immediately touch it
============
*/
void G_TouchSolids (edict_t *ent)
{
	int				i, num;
	static edict_t	*touch[MAX_EDICTS];	// Knightmare- made static due to stack size
	edict_t			*hit;

	num = gi.BoxEdicts (ent->absmin, ent->absmax, touch, MAX_EDICTS, AREA_SOLID);

	// be careful, it is possible to have an entity in this
	// list removed before we get to it (killtriggered)
	for (i=0; i<num; i++)
	{
		hit = touch[i];
		if (!hit->inuse)
			continue;
		if (ent->touch)
			ent->touch (hit, ent, NULL, NULL, NULL);
		if (!ent->inuse)
			break;
	}
}




/*
==============================================================================

Kill box

==============================================================================
*/

/*
=================
KillBox

Kills all entities that would touch the proposed new positioning
of ent.  Ent should be unlinked before calling this!
=================
*/
qboolean KillBox (edict_t *ent)
{
	trace_t		tr;

	while (1)
	{
		tr = gi.trace (ent->s.origin, ent->mins, ent->maxs, ent->s.origin, NULL, MASK_PLAYERSOLID);
		if (!tr.ent)
			break;
		// nail it
		T_Damage (tr.ent, ent, ent, vec3_origin, ent->s.origin, vec3_origin, 100000, 0, DAMAGE_NO_PROTECTION, MOD_TELEFRAG);

		// if we didn't kill it, fail
		if (tr.ent->solid)
			return false;
	}

	return true;		// all clear
}

void AnglesNormalize(vec3_t vec)
{
	while (vec[0] > 180)
		vec[0] -= 360;
	while (vec[0] < -180)
		vec[0] += 360;
	while (vec[1] > 360)
		vec[1] -= 360;
	while (vec[1] < 0)
		vec[1] += 360;
}

float SnapToEights(float x)
{
	x *= 8.0;
	if (x > 0.0)
		x += 0.5;
	else
		x -= 0.5;
	return 0.125 * (int)x;
}


/* Lazarus - added functions */

void stuffcmd (edict_t *ent, char *command)
{
	gi.WriteByte (svc_stufftext);
	gi.WriteString (command);
	gi.unicast (ent, true);
}

qboolean point_infront (edict_t *self, vec3_t point)
{
	vec3_t	vec;
	float	dot;
	vec3_t	forward;
	
	AngleVectors (self->s.angles, forward, NULL, NULL);
	VectorSubtract (point, self->s.origin, vec);
	VectorNormalize (vec);
	dot = DotProduct (vec, forward);
	
	if (dot > 0.3)
		return true;
	return false;
}

float AtLeast (float x, float dx)
{
	float xx;

	xx = (float)(floor(x/dx - 0.5)+1.)*dx;
	if (xx < x) xx += dx;
	return xx;
}

edict_t	*LookingAt (edict_t *ent, int filter, vec3_t endpos, float *range)
{
	edict_t			*who;
	static edict_t	*trigger[MAX_EDICTS];	// Knightmare- made static due to stack size
	edict_t			*ignore;
	trace_t			tr;
	vec_t			r;
	vec3_t			end, forward, start;
	vec3_t			dir, entp, mins, maxs;
	int				i, num;

	if (!ent->client)
	{
		if (endpos) VectorClear (endpos);
		if (range) *range = 0;
		return NULL;
	}
	VectorClear(end);
	if (ent->client->chasetoggle)
	{
		AngleVectors (ent->client->v_angle, forward, NULL, NULL);
		VectorCopy (ent->client->chasecam->s.origin, start);
		ignore = ent->client->chasecam;
	}
	else if (ent->client->spycam)
	{
		AngleVectors(ent->client->ps.viewangles, forward, NULL, NULL);
		VectorCopy (ent->s.origin, start);
		ignore = ent->client->spycam;
	}
	else
	{
		AngleVectors (ent->client->v_angle, forward, NULL, NULL);
		VectorCopy (ent->s.origin, start);
		start[2] += ent->viewheight;
		ignore = ent;
	}

	VectorMA (start, WORLD_SIZE, forward, end);	// was 8192
	
	/* First check for looking directly at a pickup item */
	VectorSet (mins, MIN_WORLD_COORD, MIN_WORLD_COORD, MIN_WORLD_COORD);	// was -4096, -4096, -4096
	VectorSet (maxs, MAX_WORLD_COORD, MAX_WORLD_COORD, MAX_WORLD_COORD);	// was 4096, 4096, 4096
	num = gi.BoxEdicts (mins, maxs, trigger, MAX_EDICTS, AREA_TRIGGERS);
	for (i=0; i<num; i++)
	{
		who = trigger[i];
		if (!who->inuse)
			continue;
		if (!who->item)
			continue;
		if (!visible(ent,who))
			continue;
		if (!infront(ent,who))
			continue;
		VectorSubtract(who->s.origin,start,dir);
		r = VectorLength(dir);
		VectorMA (start, r, forward, entp);
		if (entp[0] < who->s.origin[0] - 17) continue;
		if (entp[1] < who->s.origin[1] - 17) continue;
		if (entp[2] < who->s.origin[2] - 17) continue;
		if (entp[0] > who->s.origin[0] + 17) continue;
		if (entp[1] > who->s.origin[1] + 17) continue;
		if (entp[2] > who->s.origin[2] + 17) continue;
		if (endpos)
			VectorCopy (who->s.origin, endpos);
		if (range)
			*range = r;
		return who;
	}

	tr = gi.trace (start, NULL, NULL, end, ignore, MASK_SHOT);
	if (tr.fraction == 1.0)
	{
		// too far away
		gi.sound (ent, CHAN_AUTO, gi.soundindex ("misc/talk1.wav"), 1, ATTN_NORM, 0);
		return NULL;
	}
	if (!tr.ent)
	{
		// no hit
		gi.sound (ent, CHAN_AUTO, gi.soundindex ("misc/talk1.wav"), 1, ATTN_NORM, 0);
		return NULL;
	}
	if (!tr.ent->classname)
	{
		// should never happen
		gi.sound (ent, CHAN_AUTO, gi.soundindex ("misc/talk1.wav"), 1, ATTN_NORM, 0);
		return NULL;
	}

	if ((strstr(tr.ent->classname,"func_") != NULL) && (filter & LOOKAT_NOBRUSHMODELS))
	{
		// don't hit on brush models
		gi.sound (ent, CHAN_AUTO, gi.soundindex ("misc/talk1.wav"), 1, ATTN_NORM, 0);
		return NULL;
	}
	if ((Q_stricmp(tr.ent->classname,"worldspawn") == 0) && (filter & LOOKAT_NOWORLD))
	{
		// world brush
		gi.sound (ent, CHAN_AUTO, gi.soundindex ("misc/talk1.wav"), 1, ATTN_NORM, 0);
		return NULL;
	}
	if (endpos) {
		endpos[0] = tr.endpos[0];
		endpos[1] = tr.endpos[1];
		endpos[2] = tr.endpos[2];
	}
	if (range) {
		VectorSubtract (tr.endpos, start, start);
		*range = VectorLength(start);
	}
	return tr.ent;
}

char *GameDir (void)
{
#ifdef KMQUAKE2_ENGINE_MOD
	return gi.GameDir();
#else	// KMQUAKE2_ENGINE_MOD
	static char	buffer[MAX_OSPATH];
	cvar_t		*basedir, *gamedir;

	basedir = gi.cvar("basedir", "", 0);
	gamedir = gi.cvar("gamedir", "", 0);
	if ( strlen(gamedir->string) > 0 )
		Com_sprintf (buffer, sizeof(buffer), "%s/%s", basedir->string, gamedir->string);
	else
		Com_sprintf (buffer, sizeof(buffer), "%s/baseq2", basedir->string);

	return buffer;
#endif	// KMQUAKE2_ENGINE_MOD
}

char *SavegameDir (void)
{
#ifdef KMQUAKE2_ENGINE_MOD
	return gi.SaveGameDir();
#else	// KMQUAKE2_ENGINE_MOD
	static char	buffer[MAX_OSPATH];
	cvar_t	*basedir, *gamedir, *savegamepath;

	basedir = gi.cvar("basedir", "", 0);
	gamedir = gi.cvar("gamedir", "", 0);
	savegamepath = gi.cvar("savegamepath", "", 0);
	// use Unofficial Q2 Patch's savegamepath cvar if set
	if ( strlen(savegamepath->string) > 0 ) {
		Q_strncpyz (buffer, sizeof(buffer), savegamepath->string);
	}
	else {
		if ( strlen(gamedir->string) > 0 )
			Com_sprintf (buffer, sizeof(buffer), "%s/%s", basedir->string, gamedir->string);
		else
			Com_sprintf (buffer, sizeof(buffer), "%s/baseq2", basedir->string);
	}

	return buffer;
#endif	// KMQUAKE2_ENGINE_MOD
}

void GameDirRelativePath (const char *filename, char *output, size_t outputSize)
{
#ifdef KMQUAKE2_ENGINE_MOD
	Com_sprintf(output, outputSize, "%s/%s", gi.GameDir(), filename);
#else	// KMQUAKE2_ENGINE_MOD
	cvar_t	*basedir, *gamedir;

	basedir = gi.cvar("basedir", "", 0);
	gamedir = gi.cvar("gamedir", "", 0);
	if ( strlen(gamedir->string) > 0 )
		Com_sprintf (output, outputSize, "%s/%s/%s", basedir->string, gamedir->string, filename);
	else
		Com_sprintf (output, outputSize, "%s/baseq2/%s", basedir->string, filename);
#endif	// KMQUAKE2_ENGINE_MOD
}

void SavegameDirRelativePath (const char *filename, char *output, size_t outputSize)
{
#ifdef KMQUAKE2_ENGINE_MOD
	Com_sprintf (output, outputSize, "%s/%s", gi.SaveGameDir(), filename);
#else	// KMQUAKE2_ENGINE_MOD
	cvar_t	*basedir, *gamedir, *savegamepath;

	basedir = gi.cvar("basedir", "", 0);
	gamedir = gi.cvar("gamedir", "", 0);
	savegamepath = gi.cvar("savegamepath", "", 0);
	// use Unofficial Q2 Patch's savegamepath cvar if set
	if ( strlen(savegamepath->string) > 0 ) {
		Com_sprintf (output, outputSize, "%s/%s", savegamepath->string, filename);
	}
	else {
		if ( strlen(gamedir->string) > 0 )
			Com_sprintf (output, outputSize, "%s/%s/%s", basedir->string, gamedir->string, filename);
		else
			Com_sprintf (output, outputSize, "%s/baseq2/%s", basedir->string, filename);
	}
#endif	// KMQUAKE2_ENGINE_MOD
}

void CreatePath (const char *path)
{
#ifdef KMQUAKE2_ENGINE_MOD
	gi.CreatePath (path);
#else	// KMQUAKE2_ENGINE_MOD
	char	tmpBuf[MAX_OSPATH];
	char	*ofs;

	if (strstr(path, "..") || strstr(path, "::") || strstr(path, "\\\\") || strstr(path, "//"))
	{
		gi.dprintf("WARNING: refusing to create relative path '%s'\n", path);
		return;
	}
	Q_strncpyz (tmpBuf, sizeof(tmpBuf), path);

	for (ofs = tmpBuf+1; *ofs; ofs++)
	{
		if (*ofs == '/' || *ofs == '\\')
		{	// create the directory
			*ofs = 0;
			_mkdir (tmpBuf);
			*ofs = '/';
		}
	}
#endif	// KMQUAKE2_ENGINE_MOD
}

qboolean LocalFileExists (const char *path)
{
	char	realPath[MAX_OSPATH];
	FILE	*f;

	SavegameDirRelativePath (path, realPath, sizeof(realPath));
	f = fopen (realPath, "rb");
	if (f) {
		fclose (f);
		return true;
	}
	return false;
}


// Knightmare added
/*
====================
AnyPlayerSpawned

Checks if any player has spawned.
Original code by Phatman.
====================
*/
qboolean AnyPlayerSpawned (void)
{
	int		i;

	for (i = 0; i < game.maxclients; i++) {
		if ( g_edicts[i + 1].inuse && g_edicts[i + 1].linkcount )
			return true;
	}

	return false;
}


/*
====================
AllPlayersSpawned

Checks if all players have spawned.
Original code by Phatman.
====================
*/
qboolean AllPlayersSpawned (void)
{
	int		i;

	for (i = 0; i < game.maxclients; i++) {
		if ( g_edicts[i + 1].inuse && !g_edicts[i + 1].linkcount )
			return false;
	}

	return true;
}


/*
====================
AllPlayersLinkcountCmp

Checks if all players linkcount matches value.
Returns true if any value matches.
cmp_linkcount is the value to compare against.
====================
*/
qboolean AllPlayersLinkcountCmp (int cmp_linkcount)
{
	int			i;
	qboolean	matched = false;

	for (i = 0; i < game.maxclients; i++) {
		if ( g_edicts[i + 1].inuse && (g_edicts[i + 1].linkcount == cmp_linkcount) )
			matched = true;
	}

	return matched;
}
// end Knightmare


/* Lazarus: G_UseTarget is similar to G_UseTargets, but only triggers
            a single target rather than all entities matching target
			criteria. It *does*, however, kill all killtargets */

void Think_Delay_Single (edict_t *ent)
{
	G_UseTarget (ent, ent->activator, ent->target_ent);
	G_FreeEdict (ent);
}

void G_UseTarget (edict_t *ent, edict_t *activator, edict_t *target)
{
	edict_t		*t;

//
// check for a delay
//
	if (ent->delay)
	{
	// create a temp object to fire at a later time
		t = G_Spawn();
		t->classname = "DelayedUse";
		t->nextthink = level.time + ent->delay;
		t->think = Think_Delay_Single;
		t->activator = activator;
		t->target_ent = target;
		if (!activator)
			gi.dprintf ("Think_Delay_Single with no activator\n");
		t->message = ent->message;
		t->target = ent->target;
		t->killtarget = ent->killtarget;
		t->noise_index = ent->noise_index;
		return;
	}
	
//
// print the message
//
	if ((ent->message) && !(activator->svflags & SVF_MONSTER))
	{
		// Knightmare- use localized print function
		if ( (level.maptype == MAPTYPE_N64) || (level.maptype == MAPTYPE_PSX) ||
			(level.maptype == MAPTYPE_Q2RR) || (g_use_localized_text->value >= 1.0f) )
			G_CenterLocalPrint (activator, PRINT_CENTER, 0, ent->message);
		else
			safe_centerprintf (activator, "%s", ent->message);
		if (ent->noise_index > 0)
			gi.sound (activator, CHAN_AUTO, ent->noise_index, 1, ATTN_NORM, 0);
		else if (ent->noise_index == 0)
			gi.sound (activator, CHAN_AUTO, gi.soundindex ("misc/talk1.wav"), 1, ATTN_NORM, 0);
	}

//
// kill killtargets
//
	if (ent->killtarget)
	{
		t = NULL;
		while ((t = G_Find (t, FOFS(targetname), ent->killtarget)))
		{
			// Lazarus: remove killtargeted monsters from total_monsters
			if (t->svflags & SVF_MONSTER) {
				if (!t->dmgteam || strcmp(t->dmgteam,"player"))
					if (!(t->monsterinfo.aiflags & AI_GOOD_GUY))
						level.total_monsters--;
			}
			G_FreeEdict (t);
			if (!ent->inuse)
			{
				gi.dprintf("entity was removed while using killtargets\n");
				return;
			}
		}
	}

//
// fire target
//
	if (target)
	{
		// doors fire area portals in a specific way
		if (!Q_stricmp(target->classname, "func_areaportal") &&
			(!Q_stricmp(ent->classname, "func_door") || !Q_stricmp(ent->classname, "func_door_rotating") 
			|| !Q_stricmp(ent->classname,"func_door_rot_dh")))
			return;

		if (target == ent)
		{
			gi.dprintf ("WARNING: Entity used itself.\n");
		}
		else
		{
			if (target->use)
				target->use (target, ent, activator);
		}
		if (!ent->inuse)
		{
			gi.dprintf("entity was removed while using target\n");
			return;
		}
	}
}


// Knightmare added
/*
====================
IsIdMap

Checks if the current map is a stock id map,
this is used for certain hacks.
====================
*/
qboolean IsIdMap (void)
{
	if (Q_stricmp(level.mapname, "base1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "base2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "base3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "biggun") == 0)
		return true;
	if (Q_stricmp(level.mapname, "boss1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "boss2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "bunk1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "city1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "city2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "city3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "command") == 0)
		return true;
	if (Q_stricmp(level.mapname, "cool1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "fact1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "fact2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "fact3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "hangar1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "hangar2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "jail1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "jail2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "jail3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "jail4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "jail5") == 0)
		return true;
	if (Q_stricmp(level.mapname, "lab") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mine1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mine2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mine3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mine4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mintro") == 0)
		return true;
	if (Q_stricmp(level.mapname, "power1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "power2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "security") == 0)
		return true;
	if (Q_stricmp(level.mapname, "space") == 0)
		return true;
	if (Q_stricmp(level.mapname, "strike") == 0)
		return true;
	if (Q_stricmp(level.mapname, "train") == 0)
		return true;
	if (Q_stricmp(level.mapname, "ware1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "ware2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "waste1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "waste2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "waste3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q2dm1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q2dm2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q2dm3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q2dm4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q2dm5") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q2dm6") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q2dm7") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q2dm8") == 0)
		return true;
	if (Q_stricmp(level.mapname, "base64") == 0)
		return true;
	if (Q_stricmp(level.mapname, "city64") == 0)
		return true;
	if (Q_stricmp(level.mapname, "sewer64") == 0)
		return true;

	return false;
}


// Knightmare added
/*
====================
IsXatrixMap

Checks if the current map is from the Xatrix mission pack.
This is used for certain hacks.
====================
*/
qboolean IsXatrixMap (void)
{
	if (Q_stricmp(level.mapname, "badlands") == 0)
		return true;
	if (Q_stricmp(level.mapname, "industry") == 0)
		return true;
	if (Q_stricmp(level.mapname, "outbase") == 0)
		return true;
	if (Q_stricmp(level.mapname, "refinery") == 0)
		return true;
	if (Q_stricmp(level.mapname, "w_treat") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xcompnd1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xcompnd2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xhangar1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xhangar2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xintell") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xmoon1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xmoon2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xreactor") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xsewer1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xsewer2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xship") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xswamp") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xware") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xdm1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xdm2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xdm3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xdm4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xdm5") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xdm6") == 0)
		return true;
	if (Q_stricmp(level.mapname, "xdm7") == 0)
		return true;

	return false;
}


// Knightmare added
/*
====================
IsRogueMap

Checks if the current map is from the Rogue mission pack.
This is used for certain hacks.
====================
*/
qboolean IsRogueMap (void)
{
	if (Q_stricmp(level.mapname, "rammo1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rammo2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rbase1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rbase2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rboss") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rhangar1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rhangar2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rlava1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rlava2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rmine1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rmine2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rsewer1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rsewer2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rware1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rware2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm5") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm6") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm7") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm8") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm9") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm10") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm11") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm12") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm13") == 0)
		return true;
	if (Q_stricmp(level.mapname, "rdm14") == 0)
		return true;

	return false;
}


// Knightmare added
/*
====================
IsN64Map

Checks if the current map is from the N64 campaign.
This is used for certain hacks.
====================
*/
qboolean IsN64Map (void)
{
	if (Q_stricmp(level.mapname, "q64/rtest") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/outpost") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/complex") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/intel") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/comm") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/orbit") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/station") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/ship") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/cargo") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/mines") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/storage") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/organic") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/process") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/geo-stat") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/jail") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/lab") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/bio") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/conduits") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/core") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/command") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/dm1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/dm2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/dm3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/dm4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/dm5") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/dm6") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/dm7") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/dm8") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/dm9") == 0)
		return true;
	if (Q_stricmp(level.mapname, "q64/dm10") == 0)
		return true;
	return false;
}


// Knightmare added
/*
====================
IsPSXMap

Checks if the current map is from the PSX campaign.
This is used for certain hacks.
====================
*/
qboolean IsPSXMap (void)
{
	if (Q_stricmp(level.mapname, "psx/base0") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/base1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/base2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/base3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/jail2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/jail3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/jail4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/jail5") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/security") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/power1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/power2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/waste1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/waste2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/waste3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/waste4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/command") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/lab") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/biggun") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/boss1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/boss2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_fragtowe") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_matrix1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_matrix2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_matrix3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_matrix4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_matrix5") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_matrix6") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_matrix7") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_matrix8") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_matrix9") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_podcity") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_thevat") == 0)
		return true;
	if (Q_stricmp(level.mapname, "psx/dm_tims") == 0)
		return true;
	return false;
}


// Knightmare added
/*
====================
IsCOTMMap

Checks if the current map is from the Call of the Machine campaign.
This is used for certain hacks.
====================
*/
qboolean IsCOTMMap (void)
{
	if (Q_stricmp(level.mapname, "mguhub") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu1m1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu1m2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu1m3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu1m4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu1m5") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu1trial") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu2m1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu2m2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu2m3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu3m1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu3m2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu3m3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu3m4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu3secret") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu4m1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu4m2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu4m3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu4trial") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu5m1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu5m2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu5m3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu5trial") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu6m1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu6m2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu6m3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgu6trial") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mguboss") == 0)
		return true;
	if (Q_stricmp(level.mapname, "mgdm1") == 0)
		return true;
	return false;
}


// Knightmare added
/*
====================
IsZaeroMap

Checks if the current map is from the Zaero mission pack.
This is used for certain hacks.
====================
*/
qboolean IsZaeroMap (void)
{
	if (Q_stricmp(level.mapname, "zbase1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "zbase2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "zboss") == 0)
		return true;
	if (Q_stricmp(level.mapname, "zdef1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "zdef2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "zdef3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "zdef4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "ztomb1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "ztomb2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "ztomb3") == 0)
		return true;
	if (Q_stricmp(level.mapname, "ztomb4") == 0)
		return true;
	if (Q_stricmp(level.mapname, "zwaste1") == 0)
		return true;
	if (Q_stricmp(level.mapname, "zwaste2") == 0)
		return true;
	if (Q_stricmp(level.mapname, "zwaste3") == 0)
		return true;
	return false;
}


// Knightmare added
/*
====================
IsQ2RRMap

Checks if the current map is mounted from a pak under Quake2 Rerelease.
Only available under KMQ2 builds.
This is used for certain hacks.
====================
*/
qboolean IsQ2RRMap (void)
{
#ifdef KMQUAKE2_ENGINE_MOD
	return gi.IsMapFromQ2RRPak();
#else	// KMQUAKE2_ENGINE_MOD
	return false;
#endif	// KMQUAKE2_ENGINE_MOD
}


// Knightmare added
/*
====================
IsQ2RRContentAvalable

Checks if the Q2 Rerelease pak is imported into the filesystem.
Only available under KMQ2 builds.
====================
*/
qboolean IsQ2RRContentAvalable (void)
{
#ifdef KMQUAKE2_ENGINE_MOD
	return gi.IsQ2RRMainPakLoaded();
#else	// KMQUAKE2_ENGINE_MOD
	return false;
#endif	// KMQUAKE2_ENGINE_MOD
}


// Knightmare added
/*
====================
IsMakronNoBFGHackMap

Checks if the current map is one where the Makon's BFG
attacks need to be disabled (map6 of COS3: The Final Objective).
====================
*/
qboolean IsMakronNoBFGHackMap (void)
{
	if (Q_stricmp(level.mapname, "grinsp3f") == 0)
		return true;
	return false;
}


// Knightmare added
/*
====================
IsMakronNoJumpHackMap

Checks if the current map is one where the Makon's jump animation
at spawn needs to be disabled (map6 of COS3: The Final Objective).
====================
*/
qboolean IsMakronNoJumpHackMap (void)
{
	if (Q_stricmp(level.mapname, "grinsp3f") == 0)
		return true;
	return false;
}


void my_bprintf (int printlevel, char *fmt, ...)
{
	int i;
	char	bigbuffer[0x10000];
	int		len;
	va_list	argptr;
	edict_t	*cl_ent;

	va_start (argptr, fmt);
	len = Q_vsnprintf (bigbuffer, sizeof(bigbuffer), fmt, argptr);
	va_end (argptr);

	if (dedicated->value)
		safe_cprintf(NULL, printlevel, bigbuffer);

	for (i=0; i<maxclients->value; i++)
	{
		cl_ent = g_edicts + 1 + i;
		if ( !cl_ent->inuse )
			continue;

		safe_cprintf(cl_ent, printlevel, bigbuffer);
	}
}

// Knightmare added
/*
====================
UseSpecialGoodGuyFlag

Checks the classname to see if a monster should use
a non-standard goodguy flag (e.g. gekk and stalker).
====================
*/
qboolean UseSpecialGoodGuyFlag (edict_t *monster)
{
	// check for bad entity reference
	if ( !monster || !monster->inuse || !monster->classname )
		return false;

/*	if ( !strcmp(monster->classname, "monster_gekk") ||
		!strcmp(monster->classname, "monster_guardian") ||
		!strcmp(monster->classname, "monster_guncmdr") ||
		!strcmp(monster->classname, "monster_stalker") ||
		!strcmp(monster->classname, "monster_spider") ||
		!strcmp(monster->classname, "monster_vulture") ||
		!strcmp(monster->classname, "monster_handler") )
		return true; */

	return false;
}

// Knightmare added
/*
====================
UseRegularGoodGuyFlag

Checks the classname to see if a monster should use
the standard goodguy flag (e.g. not a gekk, stalker, turret, or fixbot).
====================
*/
qboolean UseRegularGoodGuyFlag (edict_t *monster)
{
	// check for bad entity reference
	if (!monster || !monster->inuse || !monster->classname)
		return false;

	if ( /*strcmp(monster->classname, "monster_gekk") &&
		strcmp(monster->classname, "monster_guardian") &&
		strcmp(monster->classname, "monster_guncmdr") &&
		strcmp(monster->classname, "monster_stalker") &&
		strcmp(monster->classname, "monster_spider") &&
		strcmp(monster->classname, "monster_vulture") &&
		strcmp(monster->classname, "monster_turret") &&
		strcmp(monster->classname, "monster_fixbot") &&
		strcmp(monster->classname, "monster_handler") && */
		strcmp(monster->classname, "misc_insane") )
		return true;

	return false;
}
