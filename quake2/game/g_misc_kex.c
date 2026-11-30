/*
===========================================================================
Copyright (C) 2023 Knightmare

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

// g_misc_kex.c
// misc entities added by Kex-based Q2 Rerelease

#include "g_local.h"

/*QUAKED misc_flare (1.0 1.0 0.0) (-8 -8 -8) (8 8 8) RED GREEN BLUE LOCK_ANGLE
Creates a flare as seen in the N64 Q2 version.
RED					specifies a red outer rim
GREEN				specifies a green outer rim
BLUE				specifies a blue outer rim
LOCK_ANGLE			forces flare sprite to be vertically oriented

"image"				path to custom flare image, default is "gfx/effects/flare.tga"
"radius"			size muliplier, scales default radius of 50
"rgba"				flare RGBA color separated by spaces, e.g. "20 160 192 255"
					4th component is used for outer color if RED, GREEN,
					or BLUE spawnflags is set
"alpha"				translucency of flare, is multiplied by 0.5
"fade_start_dist"	fade start distance, should be less than fade_end_dist
"fade_end_dist"		fade end distance, should be greater than fade_start_dist
"targetname"		used to toggle flare's visibility
*/

#define SF_FLARE_RED			1
#define SF_FLARE_GREEN			2
#define SF_FLARE_BLUE			4
#define SF_FLARE_LOCK_ANGLE		8

void misc_flare_use (edict_t *self, edict_t *other, edict_t *activator)
{
	self->svflags ^= SVF_NOCLIENT;
	gi.linkentity (self);
}

#ifndef KMQUAKE2_ENGINE_MOD
void SP_misc_flare (edict_t *self)
{
	// not supported in non-KMQ2 builds
	G_FreeEdict (self);
}
#else	// KMQUAKE2_ENGINE_MOD
void SP_misc_flare (edict_t *self)
{
	self->class_id = ENTITY_MISC_FLARE;
	self->common_name = "Flare";

	self->s.modelindex = 1;

	if (st.fade_start_dist != 0)
		self->s.modelindex2 = st.fade_start_dist;
	else
		self->s.modelindex2 = 96;

	if (st.fade_end_dist != 0)
		self->s.modelindex3 = st.fade_end_dist;
	else
		self->s.modelindex3 = 384;

	// next game API version will copy self->radius directly to self->s.scale
	if (self->radius != 0.0f)
		self->s.modelindex4 = (int)(self->radius * 50.0f);
	else
		self->s.modelindex4 = 50;

	self->s.renderfx = RF_FLARE;
	if (self->spawnflags & SF_FLARE_RED)
		self->s.renderfx |= RF_SHELL_RED;
	if (self->spawnflags & SF_FLARE_GREEN)
		self->s.renderfx |= RF_SHELL_GREEN;
	if (self->spawnflags & SF_FLARE_BLUE)
		self->s.renderfx |= RF_SHELL_BLUE;
	if (self->spawnflags & SF_FLARE_LOCK_ANGLE)
		self->s.renderfx |= RF_FLARE_LOCK_ANGLE;
	if ( st.image && (st.image[0] != 0) ) {
		self->s.renderfx |= RF_CUSTOMSKIN;
		self->s.frame = gi.imageindex(st.image);
	}
	self->s.skinnum = Com_ParseRGBAFieldPacked (st.rgba);
	if (self->alpha != 0.0f)
		self->s.alpha = self->alpha;

	self->solid = SOLID_NOT;
	VectorSet (self->mins, -32, -32, -32);
	VectorSet (self->maxs, 32, 32, 32);

	if (self->targetname)
		self->use = misc_flare_use;

//	gi.dprintf ("spawned misc_flare with radius %d, color (%d %d %d %d)\n", self->s.modelindex4,
//		self->s.skinnum & 255, (self->s.skinnum >> 8) & 255, (self->s.skinnum >> 16) & 255, (self->s.skinnum >> 24) & 255);

	gi.linkentity (self);
}
#endif	// KMQUAKE2_ENGINE_MOD


/*QUAKED misc_hologram (1 1 0) (-16 -16 0) (16 16 32)
Strogg ship hologram from the N64 campaign

"usermodel"		Overrides the model (models/ is already coded in path)
"startframe"	The starting frame : default 0
"framenumbers"  The number of frames you want to display after startframe
"solidstate"	1 = not solid, 2 = solid
"bleft"			Bottom left point of the bounding box, default = -16, -16, 0
"tright"		Top left point of the bounding box, default = 16, 16, 32
				NOTE: Both bleft and tright must be set to take effect.
"scale"			Sets render scale, defalt = 0.75
model="models/ships/strogg1/"
*/
void misc_hologram_think (edict_t *self)
{
	float	holoAlpha;

	self->s.frame++;
	if (self->s.frame >= (self->startframe + self->framenumbers) ) {
		self->s.frame = self->startframe;
	}

	self->s.angles[1] += 100 * 0.25f * FRAMETIME;
	holoAlpha = 0.2f + random() * 0.4f;
#ifdef KMQUAKE2_ENGINE_MOD
	self->s.alpha = holoAlpha;
#else
	self->s.effects &= ~EF_SPHERETRANS;
	self->s.renderfx &= ~RF_TRANSLUCENT;
	if (holoAlpha <= 0.5f)
		self->s.effects |= EF_SPHERETRANS;
	else if (holoAlpha <= 1.0f)
		self->s.renderfx |= RF_TRANSLUCENT;
#endif	// KMQUAKE2_ENGINE_MOD

	self->nextthink = level.time + FRAMETIME;
}

void SP_misc_hologram (edict_t *self)
{
	float	holoAlpha;
	char	modelname[MAX_QPATH];

	self->s.effects |= (EF_TAGTRAIL|EF_TRACKER);
	self->s.renderfx |= RF_FULLBRIGHT;
	self->think = misc_hologram_think;
	self->nextthink = level.time + FRAMETIME;
	holoAlpha = 0.2f + random() * 0.4f;
#ifdef KMQUAKE2_ENGINE_MOD
	self->s.alpha = holoAlpha;
#else
	self->s.effects &= ~EF_SPHERETRANS;
	self->s.renderfx &= ~RF_TRANSLUCENT;
	if (holoAlpha <= 0.5f)
		self->s.effects |= EF_SPHERETRANS;
	else if (holoAlpha <= 1.0f)
		self->s.renderfx |= RF_TRANSLUCENT;
#endif	// KMQUAKE2_ENGINE_MOD

	if ( self->usermodel && (self->usermodel[0] != 0) ){
		if ( !strncmp(self->usermodel, "models/", 7) )
			Com_sprintf(modelname, sizeof(modelname), "%s", self->usermodel);
		else
			Com_sprintf(modelname, sizeof(modelname), "models/%s", self->usermodel);
		self->s.modelindex = gi.modelindex (modelname);
	}
	else
		self->s.modelindex = gi.modelindex("models/ships/strogg1/tris.md2");

	if (self->startframe < 0)
		self->startframe = 0;
	self->s.frame = self->startframe;
	if ( !self->framenumbers )
		self->framenumbers = 1;

	if (self->solidstate == 2)
		self->solid = SOLID_BBOX;
	else
		self->solid = SOLID_NOT;

	if ( (VectorLength(self->bleft) != 0.0f) && (VectorLength(self->tright) != 0.0f) ) {
		VectorCopy (self->bleft, self->mins);
		VectorCopy (self->tright, self->maxs);
	}
	else {
		VectorSet (self->mins, -16, -16, 0);
		VectorSet (self->maxs, 16, 16, 32);
	}

	if (st.entity_scale != 0.0f)
		G_SetEntityScale (self, st.entity_scale);
	else
		G_SetEntityScale (self, 0.75f);

	self->class_id = ENTITY_N64_HOLOGRAM;
	self->common_name = "Strogg Ship Hologram";

	gi.linkentity (self);
}


/*QUAKED misc_lavaball (0 .5 .8) (-8 -8 -8) (8 8 8) NoExplode
Q1-style lavaball spawner from N64 campaign
model="models/objects/gibs/sm_meat/"
*/
#define		SF_N64_LAVABALL_NOEXPLODE	1
void n64_lavaball_touch (edict_t *self, edict_t *other, cplane_t *plane, csurface_t *surf, trace_t *trace)
{
	if (self->spawnflags & SF_N64_LAVABALL_NOEXPLODE) {
		G_FreeEdict (self);
		return;
	}

	if (other->takedamage)
		T_Damage (other, self, self, vec3_origin, self->s.origin, vec3_origin, 20, 0, 0, MOD_EXPLOSIVE);

	if (gi.pointcontents(self->s.origin) & CONTENTS_LAVA)
		G_FreeEdict (self);
	else
		BecomeExplosion1 (self);
}

void n64_lavaball_fly (edict_t *self)
{
	edict_t		*lavaball = NULL;

	lavaball = G_Spawn();
	VectorCopy (self->s.origin, lavaball->s.origin);
	lavaball->s.effects |= EF_ROCKET;
	lavaball->s.renderfx |= RF_GLOW;
	lavaball->solid = SOLID_BBOX;
	VectorSet (lavaball->mins, -4, -4, -4);
	VectorSet (lavaball->maxs, 4, 4, 4);
	lavaball->movetype = MOVETYPE_TOSS;
	lavaball->clipmask = MASK_SHOT;
	lavaball->velocity[0] = crandom() * 50.0f;
	lavaball->velocity[1] = crandom() * 50.0f;
	lavaball->velocity[2] = (self->speed * 1.75f) + random() * 200.0f;
	VectorSet (lavaball->avelocity, crandom() * 360.0f, crandom() * 360.0f, crandom() * 360.0f);
	lavaball->s.modelindex = gi.modelindex("models/objects/gibs/sm_meat/tris.md2");
	lavaball->nextthink = level.time + 5.0f;
	lavaball->think = G_FreeEdict;
	lavaball->touch = n64_lavaball_touch;
	lavaball->spawnflags = self->spawnflags;
	lavaball->classname = "n64_lavaball";

	lavaball->class_id = ENTITY_N64_LAVABALL;
	lavaball->common_name = "N64 Lavaball";

	gi.linkentity (lavaball);

	self->nextthink = level.time + (1.0f + (random() * 4.0f));
}

void SP_misc_lavaball (edict_t *self)
{
	self->nextthink = level.time + (1.0f + (random() * 4.0f));
	self->think = n64_lavaball_fly;
//	self->classname = "fireball";
	
	if ( !self->speed )
		self->speed = 185;

	self->class_id = ENTITY_N64_LAVABALL_SPAWNER;
	self->common_name = "N64 Lavaball Spawner";

	gi.linkentity (self);
}
