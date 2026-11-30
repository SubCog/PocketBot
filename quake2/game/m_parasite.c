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

/*
==============================================================================

parasite

==============================================================================
*/

#include "g_local.h"
#include "m_parasite.h"

#define	PARASITE_USE_PROBOSCIS

#define	PARASITE_MISS_CHANCE			0.1f
#define	PARASITE_PROBISCIS_SPEED		1250.0f
#define	PARASITE_PROBISCIS_RETRACT_MOD	2.0f

static int	sound_pain1;
static int	sound_pain2;
static int	sound_die;
static int	sound_launch;
static int	sound_impact;
static int	sound_suck;
static int	sound_reelin;
static int	sound_sight;
static int	sound_tap;
static int	sound_scratch;
static int	sound_search;

extern mmove_t parasite_move_fire_proboscis;

void parasite_stand (edict_t *self);
void parasite_start_run (edict_t *self);
void parasite_run (edict_t *self);
void parasite_walk (edict_t *self);
void parasite_start_walk (edict_t *self);
void parasite_end_fidget (edict_t *self);
void parasite_do_fidget (edict_t *self);
void parasite_refidget (edict_t *self);
void parasite_drain_attack (edict_t *self);
void parasite_proboscis_segment_draw (edict_t *segment);


void parasite_launch (edict_t *self)
{
	gi.sound (self, CHAN_WEAPON, sound_launch, 1, ATTN_NORM, 0);
}

void parasite_reel_in (edict_t *self)
{
	gi.sound (self, CHAN_WEAPON, sound_reelin, 1, ATTN_NORM, 0);
}

void parasite_sight (edict_t *self, edict_t *other)
{
	gi.sound (self, CHAN_WEAPON, sound_sight, 1, ATTN_NORM, 0);
}

void parasite_tap (edict_t *self)
{
	gi.sound (self, CHAN_WEAPON, sound_tap, 1, ATTN_IDLE, 0);
}

void parasite_scratch (edict_t *self)
{
	gi.sound (self, CHAN_WEAPON, sound_scratch, 1, ATTN_IDLE, 0);
}

void parasite_search (edict_t *self)
{
	gi.sound (self, CHAN_WEAPON, sound_search, 1, ATTN_IDLE, 0);
}


mframe_t parasite_frames_start_fidget [] =
{
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL
};
mmove_t parasite_move_start_fidget = {FRAME_stand18, FRAME_stand21, parasite_frames_start_fidget, parasite_do_fidget};

mframe_t parasite_frames_fidget [] =
{	
	ai_stand, 0, parasite_scratch,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, parasite_scratch,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL
};
mmove_t parasite_move_fidget = {FRAME_stand22, FRAME_stand27, parasite_frames_fidget, parasite_refidget};

mframe_t parasite_frames_end_fidget [] =
{
	ai_stand, 0, parasite_scratch,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL
};
mmove_t parasite_move_end_fidget = {FRAME_stand28, FRAME_stand35, parasite_frames_end_fidget, parasite_stand};

void parasite_end_fidget (edict_t *self)
{
	self->monsterinfo.currentmove = &parasite_move_end_fidget;
}

void parasite_do_fidget (edict_t *self)
{
	self->monsterinfo.currentmove = &parasite_move_fidget;
}

void parasite_refidget (edict_t *self)
{ 
	if (random() <= 0.8)
		self->monsterinfo.currentmove = &parasite_move_fidget;
	else
		self->monsterinfo.currentmove = &parasite_move_end_fidget;
}

void parasite_idle (edict_t *self)
{ 
	self->monsterinfo.currentmove = &parasite_move_start_fidget;
}


mframe_t parasite_frames_stand [] =
{
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, parasite_tap,
	ai_stand, 0, NULL,
	ai_stand, 0, parasite_tap,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, parasite_tap,
	ai_stand, 0, NULL,
	ai_stand, 0, parasite_tap,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, NULL,
	ai_stand, 0, parasite_tap,
	ai_stand, 0, NULL,
	ai_stand, 0, parasite_tap
};
mmove_t	parasite_move_stand = {FRAME_stand01, FRAME_stand17, parasite_frames_stand, parasite_stand};

void parasite_stand (edict_t *self)
{
	self->monsterinfo.currentmove = &parasite_move_stand;
}


mframe_t parasite_frames_run [] =
{
	ai_run, 30, NULL,
	ai_run, 30, NULL,
	ai_run, 22, NULL,
	ai_run, 19, NULL,
	ai_run, 24, NULL,
	ai_run, 28, NULL,
	ai_run, 25, NULL
};
mmove_t parasite_move_run = {FRAME_run03, FRAME_run09, parasite_frames_run, NULL};

mframe_t parasite_frames_start_run [] =
{
	ai_run, 0,	NULL,
	ai_run, 30, NULL,
};
mmove_t parasite_move_start_run = {FRAME_run01, FRAME_run02, parasite_frames_start_run, parasite_run};

mframe_t parasite_frames_stop_run [] =
{	
	ai_run, 20, NULL,
	ai_run, 20,	NULL,
	ai_run, 12, NULL,
	ai_run, 10, NULL,
	ai_run, 0,  NULL,
	ai_run, 0,  NULL
};
mmove_t parasite_move_stop_run = {FRAME_run10, FRAME_run15, parasite_frames_stop_run, NULL};

void parasite_start_run (edict_t *self)
{	
	if (self->monsterinfo.aiflags & AI_STAND_GROUND)
		self->monsterinfo.currentmove = &parasite_move_stand;
	else
		self->monsterinfo.currentmove = &parasite_move_start_run;
}

void parasite_run (edict_t *self)
{
	if (self->monsterinfo.aiflags & AI_STAND_GROUND)
		self->monsterinfo.currentmove = &parasite_move_stand;
	else
		self->monsterinfo.currentmove = &parasite_move_run;
}


mframe_t parasite_frames_walk [] =
{
	ai_walk, 30, NULL,
	ai_walk, 30, NULL,
	ai_walk, 22, NULL,
	ai_walk, 19, NULL,
	ai_walk, 24, NULL,
	ai_walk, 28, NULL,
	ai_walk, 25, NULL
};
mmove_t parasite_move_walk = {FRAME_run03, FRAME_run09, parasite_frames_walk, parasite_walk};

mframe_t parasite_frames_start_walk [] =
{
	ai_walk, 0,	NULL,
	ai_walk, 30, parasite_walk
};
mmove_t parasite_move_start_walk = {FRAME_run01, FRAME_run02, parasite_frames_start_walk, NULL};

mframe_t parasite_frames_stop_walk [] =
{	
	ai_walk, 20, NULL,
	ai_walk, 20,	NULL,
	ai_walk, 12, NULL,
	ai_walk, 10, NULL,
	ai_walk, 0,  NULL,
	ai_walk, 0,  NULL
};
mmove_t parasite_move_stop_walk = {FRAME_run10, FRAME_run15, parasite_frames_stop_walk, NULL};

void parasite_start_walk (edict_t *self)
{	
	self->monsterinfo.currentmove = &parasite_move_start_walk;
}

void parasite_walk (edict_t *self)
{
	self->monsterinfo.currentmove = &parasite_move_walk;
}


mframe_t parasite_frames_pain1 [] =
{
	ai_move, 0, NULL,
	ai_move, 0, NULL,
	ai_move, 0,	NULL,
	ai_move, 0,	NULL,
	ai_move, 0,	NULL,
	ai_move, 0,	NULL,
	ai_move, 6,	NULL,
	ai_move, 16, NULL,
	ai_move, -6, NULL,
	ai_move, -7, NULL,
	ai_move, 0, NULL
};
mmove_t parasite_move_pain1 = {FRAME_pain101, FRAME_pain111, parasite_frames_pain1, parasite_start_run};

void parasite_pain (edict_t *self, edict_t *other, float kick, int damage)
{
	if (self->health < (self->max_health / 2))
		self->s.skinnum |= 1;

	if (level.time < self->pain_debounce_time)
		return;

	self->pain_debounce_time = level.time + 3;

	if (skill->value == 3)
		return;		// no pain anims in nightmare

	if (random() < 0.5)
		gi.sound (self, CHAN_VOICE, sound_pain1, 1, ATTN_NORM, 0);
	else
		gi.sound (self, CHAN_VOICE, sound_pain2, 1, ATTN_NORM, 0);

	self->monsterinfo.currentmove = &parasite_move_pain1;
}

//
// probiscis attack
//

void parasite_proboscis_reset (edict_t *prob)
{
//	gi.dprintf ("parasite_proboscis_reset\n");

	prob->owner->probe = NULL;
	G_FreeEdict (prob->probe);
	G_FreeEdict (prob);
}

void parasite_proboscis_die (edict_t *prob, edict_t *inflictor, edict_t *attacker, int damage, vec3_t point)
{
//	if (mod == MOD_CRUSH)
	parasite_proboscis_reset (prob);
}

void parasite_break_wait (edict_t *self)
{
	if ( self->probe && (self->probe->style != 3) )
		self->monsterinfo.nextframe = FRAME_break19;
	else if ( crandom() > 0.0f )
	{
		parasite_reel_in (self);
		self->monsterinfo.nextframe = FRAME_break31;
	}
}

void parasite_proboscis_retract (edict_t *prob)
{
	if (prob->owner->monsterinfo.currentmove == &parasite_move_fire_proboscis)
		prob->owner->monsterinfo.nextframe = FRAME_drain12;

//	gi.dprintf ("parasite_proboscis_retract\n");

	// now retracting
	prob->movetype = MOVETYPE_NONE;
	prob->solid = SOLID_NOT;
	// retract very fast
	if (prob->style != 2)
		prob->speed *= PARASITE_PROBISCIS_SPEED;
	prob->style = 2;
	gi.linkentity (prob);
}

void parasite_break_retract (edict_t *self)
{
	if (self->probe)
		parasite_proboscis_retract (self->probe);
}

void parasite_break_whine (edict_t *self)
{
	float	r = random();

	if (r < 0.5f)
		gi.sound (self, CHAN_VOICE, sound_pain1, 1, ATTN_NORM, 0);
	else
		gi.sound (self, CHAN_VOICE, sound_pain2, 1, ATTN_NORM, 0);
	self->pain_debounce_time = level.time + 3;
}

void parasite_break_noise (edict_t *self)
{
	gi.sound (self, CHAN_VOICE, sound_search, 1, ATTN_NORM, 0);
}

void parasite_charge_proboscis (edict_t *self, float dist)
{
	if ( (self->s.frame >= FRAME_break01) && (self->s.frame <= FRAME_break32) )
		ai_move (self, dist);
	else
		ai_charge (self, dist);

	if (self->probe && self->probe->probe)
		parasite_proboscis_segment_draw (self->probe->probe);
}

mframe_t parasite_frames_break [] =
{
	ai_charge, 0,	NULL,
	ai_charge, -3,	parasite_break_noise,
	ai_charge, 1,	NULL,
	ai_charge, 2,	NULL,
	ai_charge, -3,	NULL,
	ai_charge, 1,	NULL,
	ai_charge, 1,	NULL,
	ai_charge, 3,	NULL,
	ai_charge, 0,	parasite_break_noise,
	ai_charge, -18,	NULL,
	ai_charge, 3,	NULL,
	ai_charge, 9,	NULL,
	ai_charge, 6,	NULL,
	ai_charge, 0,	NULL,
	ai_charge, -18,	NULL,
	ai_charge, 0,	NULL,
	ai_charge, 8,	parasite_break_retract,
	ai_charge, 9,	NULL,
	ai_charge, 0,	parasite_break_wait,
	ai_charge, -18,	parasite_break_whine,
	ai_charge, 0,	NULL,
	ai_charge, 0,	NULL,		// airborne
	ai_charge, 0,	NULL,		// airborne
	ai_charge, 0,	NULL,		// slides
	ai_charge, 0,	NULL,		// slides
	ai_charge, 0,	NULL,		// slides
	ai_charge, 0,	NULL,		// slides
	ai_charge, 4,	NULL,
	ai_charge, 11,	NULL,		
	ai_charge, -2,	NULL,
	ai_charge, -5,	NULL,
	ai_charge, 1,	NULL
};
mmove_t parasite_move_break = {FRAME_break01, FRAME_break32, parasite_frames_break, parasite_start_run};

void parasite_proboscis_touch (edict_t *prob, edict_t *other, cplane_t *plane, csurface_t *surf, trace_t *trace)
{
	vec3_t	point, vec_tmp;

	// must have trace pointer
	if ( !trace ) {
	//	gi.dprintf ("parasite_proboscis_touch: NULL trace pointer\n");
		return;
	}
	// our parasite isn't trying to drain anymore, so don't interact with any other entity
	if (prob->owner->monsterinfo.currentmove != &parasite_move_fire_proboscis)
		return;

	// Did we hit our target?
	if ( (other->client) || (other == prob->owner->enemy) )
	{
		if (trace->startsolid) {
			VectorCopy (trace->endpos, point);
		}
		else {
			VectorSubtract (prob->s.origin, trace->endpos, vec_tmp);
			VectorNormalize (vec_tmp);
			VectorScale (vec_tmp, 12.0f, vec_tmp);
			VectorSubtract (trace->endpos, vec_tmp, point);
		}

	//	gi.dprintf ("parasite_proboscis_touch: hit out target, starting drain\n");

		prob->owner->monsterinfo.nextframe = FRAME_drain06;
		prob->movetype = MOVETYPE_NONE;
		prob->solid = SOLID_NOT;
		prob->style = 1;
		VectorSubtract (point, other->s.origin, prob->move_origin);
		prob->enemy = other;
#ifdef KMQUAKE2_ENGINE_MOD
		prob->s.alpha = 0.35f;
#endif
		gi.sound (prob, CHAN_WEAPON, sound_suck, 1, ATTN_NORM, 0);
	}
	else
	{
		VectorAdd (trace->endpos, plane->normal, point);

		if (other->svflags & (SVF_MONSTER | SVF_DEADMONSTER)) {	// hit a monster, so retract with minimal damage
		//	gi.dprintf ("parasite_proboscis_touch: hit a monster, retracting\n");
			parasite_proboscis_retract (prob);
		}
		else	// hit a wall, so we get stuck
		{
		//	gi.dprintf ("parasite_proboscis_touch: hit a wall, going into break move\n");
			prob->owner->monsterinfo.currentmove = &parasite_move_break;
			prob->movetype = MOVETYPE_NONE;
			prob->solid = SOLID_NOT;
			prob->style = 1;
			prob->owner->s.angles[YAW] = prob->s.angles[YAW];
		}
	}

	if (other->takedamage)
		T_Damage (other, prob, prob->owner, plane->normal, trace->endpos, plane->normal, 5, 0, DAMAGE_NO_KNOCKBACK, MOD_UNKNOWN);

	if ( prob->enemy && prob->enemy->inuse && (prob->enemy->health > 0) ) {
		gi.positioned_sound (prob->enemy->s.origin, prob->owner, CHAN_AUTO, sound_impact, 1, ATTN_NORM, 0);
	}

	VectorCopy (point, prob->s.origin);
	prob->nextthink = level.time + FRAMETIME;
	gi.linkentity (prob);
}

// extracted from frames break01 thru break20
vec3_t parasite_break_offsets[] =
{
	{ 7.0f, 0.0f, 7.0f },
	{ 6.3f, 14.5f, 4.0f },
	{ 8.5f, 0.0f, 5.6f },
	{ 5.0f, -15.25f, 4.0f },
	{ 9.5f, -1.8f, 5.9f },
	{ 6.2f, 14.0f, 4.0f },
	{ 12.25f, 7.5f, 1.4f },
	{ 13.8f, 0.0f, -2.4f },
	{ 13.8f, 0.0f, -4.0f },
	{ 0.1f, 0.0f, -0.7f },
	{ 5.0f, 0.0f, 3.7f },
	{ 11.0f, 0.0f, 4.0f },
	{ 13.5f, 0.0f, -4.0f },
	{ 13.5f, 0.0f, -4.0f },
	{ 0.2f, 0.0f, -0.7f },
	{ 3.9f, 0.0f, 3.6f },
	{ 8.5f, 0.0f, 5.0f },
	{ 14.0f, 0.0f, -4.0f },
	{ 14.0f, 0.0f, -4.0f },
	{ 0.1f, 0.0f, -0.5f }
};

// extracted from frames drain01 thru drain13
vec3_t parasite_drain_offsets[] =
{
	{ -1.7f, 0.0f, 1.2f },
	{ -2.2f, 0.0f, -0.6f },
	{ 7.7f, 0.0f, 7.2f },
	{ 7.2f, 0.0f, 5.7f },
	{ 6.2f, 0.0f, 7.8f },
	{ 4.7f, 0.0f, 6.7f },
	{ 5.0f, 0.0f, 9.0f },
	{ 5.0f, 0.0f, 7.0f },
	{ 5.0f, 0.0f, 10.5f },
	{ 4.5f, 0.0f, 9.7f },
	{ 1.5f, 0.0f, 12.0f },
	{ 2.9f, 0.0f, 11.0f },
	{ 2.1f, 0.0f, 7.6f }
};

void parasite_get_proboscis_start (edict_t *self, vec3_t start)
{
	vec3_t	forward, right, offset;
	size_t	num_break_offsets, num_drain_offsets;

	num_break_offsets = sizeof(parasite_break_offsets) / sizeof(vec3_t);
	num_drain_offsets = sizeof(parasite_drain_offsets) / sizeof(vec3_t);
	AngleVectors (self->s.angles, forward, right, NULL);
	if ( (self->s.frame >= FRAME_break01) && (self->s.frame < FRAME_break01 + num_break_offsets) )
		VectorCopy (parasite_break_offsets[self->s.frame - FRAME_break01], offset);
	else if ( (self->s.frame >= FRAME_drain01) && (self->s.frame < FRAME_drain01 + num_drain_offsets) )
		VectorCopy (parasite_drain_offsets[self->s.frame - FRAME_drain01], offset);
	else
		VectorSet (offset, 8.0f, 0.0f, 6.0f);

//	M_ProjectSource (self->s.origin, offset, forward, right, start);
	M_ProjectFlashSource (self, offset, forward, right, start);
}

void parasite_proboscis_think (edict_t *prob)
{
	vec3_t	start, vec_temp, dir, targetOfs, ownerOfs;
	float	dist, distToTarget, dot;
	trace_t	tr;

	prob->nextthink = level.time + FRAMETIME;

	if (prob->style == 0)	// flying out
	{
		// check if enemy is gone
		if ( !prob->owner->enemy || !prob->owner->enemy->inuse || (prob->owner->enemy->health <= 0) ) {
		//	gi.dprintf ("parasite_proboscis_think: target is dead/gone, retracting\n");
			parasite_proboscis_retract (prob);
			return;
		}

		// Check if prob is past the target and missed by double the speed,
		// so retract it automatically
		VectorSubtract (prob->s.origin, prob->owner->enemy->s.origin, targetOfs);
		distToTarget = VectorNormalize (targetOfs);
		if ( distToTarget > (prob->speed * 2.0f) / 15.0f)
		{
		//	gi.dprintf ("parasite_proboscis_think: missed target, retracting\n");
			VectorSubtract (prob->s.origin, prob->owner->s.origin, ownerOfs);
			VectorNormalize (ownerOfs);
			dot = DotProduct (targetOfs, ownerOfs);
			if (dot > 0.0f) {
				parasite_proboscis_retract (prob);
				return;
			}
		}
	}
	else if (prob->style == 1)	// stuck in target, check if target gone/dead, and drain target
	{
		if ( !prob->enemy ) {
			// do nothing if stuck in wall
		//	gi.dprintf ("parasite_proboscis_think: stuck in wall\n");
		}
		else if ( !prob->enemy->inuse || (prob->enemy->health <= 0) || !prob->enemy->takedamage ) {
			// target is gone, retract now
		//	gi.dprintf ("parasite_proboscis_think: target is dead/gone, retracting\n");
			parasite_proboscis_retract (prob);
		}
		else
		{
			// update prob position
			VectorAdd (prob->enemy->s.origin, prob->move_origin, prob->s.origin);
			parasite_get_proboscis_start (prob->owner, start);
			VectorSubtract (prob->s.origin, start, vec_temp);
			VectorNormalize (vec_temp);
			vectoangles (vec_temp, prob->s.angles);

			// check if we got blocked by map geometry
			tr = gi.trace (start, NULL, NULL, prob->s.origin, prob, MASK_SOLID); 
			if (tr.fraction != 1.0f) {	// we got blocked, so retract it
			//	gi.dprintf ("parasite_proboscis_think: failed to hit target due to hitting world, retracting\n");
				parasite_proboscis_retract (prob);
				VectorCopy (prob->s.old_origin, prob->s.origin);
			}
			else if (prob->timestamp < level.time)	// drain target
			{
			//	gi.dprintf ("parasite_proboscis_think: draining target\n");
				T_Damage (prob->enemy, prob, prob->owner, tr.plane.normal, tr.endpos, tr.plane.normal, 2, 0, 0, MOD_UNKNOWN);
				prob->owner->health = min(prob->owner->health + 2, prob->owner->max_health);
				// remove pain skin if half healed
				if ( prob->owner->health >= (prob->owner->max_health / 2) ) {
					prob->owner->s.skinnum &= ~1;
				}
				prob->timestamp = level.time + FRAMETIME;
			}
			gi.linkentity (prob);
		}
	}
	else if (prob->style == 2)	// retracting
	{
		parasite_get_proboscis_start (prob->owner, start);
		VectorSubtract (prob->s.origin, start, dir);
		dist = VectorNormalize (dir);

		if (dist <= (prob->speed * 2) * FRAMETIME)	// if we reached our host, remove on next frame
		{
		//	gi.dprintf ("parasite_proboscis_think: retraction complete\n");
			prob->style = 3;
			prob->think = parasite_proboscis_reset;
			VectorCopy (start, prob->s.origin);
			gi.linkentity (prob);
			return;
		}

		// pull it in
		VectorMA (prob->s.origin,  prob->speed * FRAMETIME, dir, prob->s.origin);
		gi.linkentity (prob);
	}
}

void parasite_proboscis_segment_draw (edict_t *segment)
{
	vec3_t start, vec_tmp, end;

	// catch bad pointers
	if ( !segment->owner || !segment->owner->owner )
		return;

	parasite_get_proboscis_start (segment->owner->owner, start);
	VectorSubtract (segment->owner->s.origin, start, vec_tmp);
	VectorNormalize (vec_tmp);
	VectorScale (vec_tmp, 8.0f, vec_tmp);
	VectorSubtract (segment->owner->s.origin, vec_tmp, end);
//	VectorCopy (start, segment->s.origin);
//	VectorCopy (end, segment->s.old_origin);
//	gi.linkentity (segment);

	gi.WriteByte (svc_temp_entity);
	gi.WriteByte (TE_PARASITE_ATTACK);
	gi.WriteShort (segment - g_edicts);
	gi.WritePosition (start);
	gi.WritePosition (end);
	gi.multicast (segment->owner->owner->s.origin, MULTICAST_PVS);
}

void monster_fire_proboscis (edict_t *self, vec3_t start, vec3_t dir, float speed)
{
	vec3_t		end;	// vec_temp
	edict_t		*tip = NULL, *segment = NULL;
	trace_t		tr;

	tip = G_Spawn();
	tip->s.modelindex = gi.modelindex("models/monsters/parasite/tip/tris.md2");
	VectorCopy (start, tip->s.origin);
	VectorCopy (start, tip->s.old_origin);
	vectoangles (dir, tip->s.angles);
	tip->speed = speed;
	VectorScale (dir, speed, tip->velocity);
	tip->movetype = MOVETYPE_FLYMISSILE;
	tip->solid = SOLID_BBOX;
	tip->owner = self;
	self->probe = tip;
	tip->clipmask = MASK_SHOT & ~CONTENTS_DEADMONSTER;
	tip->takedamage = DAMAGE_YES;
	tip->flags |= FL_NO_KNOCKBACK;
//	tip->svflags |= SVF_PROJECTILE;
	tip->die = parasite_proboscis_die;
	tip->touch = parasite_proboscis_touch;
	tip->think = parasite_proboscis_think;
	tip->nextthink = level.time + FRAMETIME;

	segment = G_Spawn();
//	segment->s.modelindex = gi.modelindex("models/monsters/parasite/segment/tris.md2");
//	segment->s.renderfx |= RF_BEAM | RF_NOSHADOW;
	segment->svflags |= SVF_NOCLIENT;
	segment->postthink = parasite_proboscis_segment_draw;
	tip->probe = segment;
	segment->owner = tip;

	VectorMA (start, FRAMETIME, tip->velocity, end);
	tr = gi.trace (start, NULL, NULL, end, self, tip->clipmask);
	if (tr.startsolid) {
		 VectorNegate (dir, tr.plane.normal);
		 VectorCopy (start, tr.endpos);
		 tip->touch (tip, tr.ent, &tr.plane, tr.surface, &tr);
	}
	else if (tr.fraction < 1.0f) {
		 tip->touch (tip, tr.ent, &tr.plane, tr.surface, &tr);
	}
	VectorCopy (start, segment->s.origin);
	VectorCopy (start, segment->s.old_origin);
//	VectorSubtract (tip->s.origin, start, vec_temp);
//	VectorNormalize (vec_temp);
//	VectorMA (tip->s.origin, 8.0f, vec_temp, segment->s.old_origin);

	gi.linkentity (tip);
//	gi.linkentity (segment);
}

void parasite_fire_proboscis (edict_t *self)
{
	vec3_t	start, dir, point;

	if ( self->probe && (self->probe->style != 2) ) {
		parasite_proboscis_reset (self->probe);
	}

	parasite_get_proboscis_start (self, start);

	PredictAim (self->enemy, start, PARASITE_PROBISCIS_SPEED, false, crandom() * PARASITE_MISS_CHANCE, dir, point);

	monster_fire_proboscis (self, start, dir, PARASITE_PROBISCIS_SPEED);
}

void parasite_proboscis_wait (edict_t *self)
{
	// did the proboscis die?
	if ( !self->probe || (self->probe->style == 3) ) {
		self->monsterinfo.nextframe = FRAME_drain06;
		return;
	}

//	gi.dprintf ("parasite looping between frames drain04 and drain05\n");

	// loop between frames drain04 and drain05
	if (self->s.frame == FRAME_drain04)
		self->monsterinfo.nextframe = FRAME_drain05;
	else
		self->monsterinfo.nextframe = FRAME_drain04;
}

void parasite_proboscis_pull_wait (edict_t *self)
{
	// did the proboscis die?
	if ( !self->probe || (self->probe->style == 3) ) {
		self->monsterinfo.nextframe = FRAME_drain14;
		return;
	}

//	gi.dprintf ("parasite looping between frames drain12 and drain13\n");

	// loop between frames drain12 and drain13
	if (self->s.frame == FRAME_drain12)
		self->monsterinfo.nextframe = FRAME_drain13;
	else
		self->monsterinfo.nextframe = FRAME_drain12;

	if (self->probe->style !=  2)
		parasite_proboscis_retract (self->probe);
}

mframe_t parasite_frames_fire_proboscis [] =
{
	ai_charge, 0,	parasite_launch,
	ai_charge, 0,	NULL,
	ai_charge, 15,	parasite_fire_proboscis,			// Target hits
	ai_charge, 0,	parasite_proboscis_wait,			// drain
	ai_charge, 0,	parasite_proboscis_wait,			// drain
	ai_charge, 0,	NULL,								// drain
	ai_charge, 0,	NULL,								// drain
	ai_charge, -2,  NULL,								// drain
	ai_charge, -2,	NULL,								// drain
	ai_charge, -3,	NULL,								// drain
	ai_charge, -2,	NULL,								// drain
	ai_charge, 0,	parasite_proboscis_pull_wait,		// drain
	ai_charge, -1,  parasite_proboscis_pull_wait,		// drain
	ai_charge, 0,	parasite_reel_in,					// let go
	ai_charge, -2,	NULL,
	ai_charge, -2,	NULL,
	ai_charge, -3,	NULL,
	ai_charge, 0,	NULL
};
mmove_t parasite_move_fire_proboscis = {FRAME_drain01, FRAME_drain18, parasite_frames_fire_proboscis, parasite_start_run};

//
// old drain attack
//

qboolean parasite_drain_attack_ok (vec3_t start, vec3_t end)
{
	vec3_t	dir, angles;

	// check for max distance
	VectorSubtract (start, end, dir);
	if (VectorLength(dir) > 256)
		return false;

	// check for min/max pitch
	vectoangles (dir, angles);
	if (angles[0] < -180)
		angles[0] += 360;
	if (fabs(angles[0]) > 30)
		return false;

	return true;
}

void parasite_drain_attack (edict_t *self)
{
	vec3_t	offset, start, f, r, end, dir;
	trace_t	tr;
	int damage;

	AngleVectors (self->s.angles, f, r, NULL);
	VectorSet (offset, 24, 0, 6);
//	M_ProjectSource (self->s.origin, offset, f, r, start);
	M_ProjectFlashSource (self, offset, f, r, start);

	VectorCopy (self->enemy->s.origin, end);
	if (!parasite_drain_attack_ok(start, end))
	{
		end[2] = self->enemy->s.origin[2] + self->enemy->maxs[2] - 8;
		if (!parasite_drain_attack_ok(start, end))
		{
			end[2] = self->enemy->s.origin[2] + self->enemy->mins[2] + 8;
			if (!parasite_drain_attack_ok(start, end))
				return;
		}
	}
	VectorCopy (self->enemy->s.origin, end);

	tr = gi.trace (start, NULL, NULL, end, self, MASK_SHOT);
	if (tr.ent != self->enemy)
		return;

	if (self->s.frame == FRAME_drain03)
	{
		damage = 5;
		gi.sound (self->enemy, CHAN_AUTO, sound_impact, 1, ATTN_NORM, 0);
	}
	else
	{
		if (self->s.frame == FRAME_drain04)
			gi.sound (self, CHAN_WEAPON, sound_suck, 1, ATTN_NORM, 0);
		damage = 2;
	}

	gi.WriteByte (svc_temp_entity);
	gi.WriteByte (TE_PARASITE_ATTACK);
	gi.WriteShort (self - g_edicts);
	gi.WritePosition (start);
	gi.WritePosition (end);
	gi.multicast (self->s.origin, MULTICAST_PVS);

	VectorSubtract (start, end, dir);
	T_Damage (self->enemy, self, self, dir, self->enemy->s.origin, vec3_origin, damage, 0, DAMAGE_NO_KNOCKBACK, MOD_UNKNOWN);
}

mframe_t parasite_frames_drain [] =
{
	ai_charge, 0,	parasite_launch,
	ai_charge, 0,	NULL,
	ai_charge, 15,	parasite_drain_attack,			// Target hits
	ai_charge, 0,	parasite_drain_attack,			// drain
	ai_charge, 0,	parasite_drain_attack,			// drain
	ai_charge, 0,	parasite_drain_attack,			// drain
	ai_charge, 0,	parasite_drain_attack,			// drain
	ai_charge, -2,  parasite_drain_attack,			// drain
	ai_charge, -2,	parasite_drain_attack,			// drain
	ai_charge, -3,	parasite_drain_attack,			// drain
	ai_charge, -2,	parasite_drain_attack,			// drain
	ai_charge, 0,	parasite_drain_attack,			// drain
	ai_charge, -1,  parasite_drain_attack,			// drain
	ai_charge, 0,	parasite_reel_in,				// let go
	ai_charge, -2,	NULL,
	ai_charge, -2,	NULL,
	ai_charge, -3,	NULL,
	ai_charge, 0,	NULL
};
mmove_t parasite_move_drain = {FRAME_drain01, FRAME_drain18, parasite_frames_drain, parasite_start_run};


/*
=== 
Break Stuff Ends
===
*/

void parasite_attack (edict_t *self)
{
#ifdef PARASITE_USE_PROBOSCIS
	if ( !M_CheckClearShot (self, parasite_drain_offsets[0]) )
		return;

	if ( self->probe && (self->probe->style != 2) )
		parasite_proboscis_retract (self->probe);

	self->monsterinfo.currentmove = &parasite_move_fire_proboscis;

#else	// PARASITE_USE_PROBOSCIS
//	if (random() <= 0.2)
//		self->monsterinfo.currentmove = &parasite_move_break;
//	else
		self->monsterinfo.currentmove = &parasite_move_drain;
#endif	// PARASITE_USE_PROBOSCIS
}



/*
===
Death Stuff Starts
===
*/

void parasite_dead (edict_t *self)
{
	VectorSet (self->mins, -16, -16, -24);
	VectorSet (self->maxs, 16, 16, -8);
//	self->movetype = MOVETYPE_TOSS;
//	self->svflags |= SVF_DEADMONSTER;
	self->nextthink = 0;
//	gi.linkentity (self);
	M_SetDead (self, true);
	M_FlyCheck (self);

	// Lazarus monster fade
	if (world->effects & FX_WORLDSPAWN_CORPSEFADE)
	{
		self->think = FadeDieSink;
		self->nextthink = level.time + corpse_fadetime->value;
	}
}

mframe_t parasite_frames_death [] =
{
	ai_move, 0,	 NULL,
	ai_move, 0,	 NULL,
	ai_move, 0,	 NULL,
	ai_move, 0,	 NULL,
	ai_move, 0,	 NULL,
	ai_move, 0,	 NULL,
	ai_move, 0,	 NULL
};
mmove_t parasite_move_death = {FRAME_death101, FRAME_death107, parasite_frames_death, parasite_dead};

void parasite_die (edict_t *self, edict_t *inflictor, edict_t *attacker, int damage, vec3_t point)
{
	int		n;
	float	entScale;

#ifdef PARASITE_USE_PROBOSCIS
	if ( self->probe && (self->probe->style != 2) ) {
		parasite_proboscis_reset (self->probe);
	}
#endif	// PARASITE_USE_PROBOSCIS

	self->monsterinfo.power_armor_type = POWER_ARMOR_NONE;
	entScale = G_GetEntityScale(self);

	// check for gib
	if ( (self->health <= self->gib_health) && !(self->spawnflags & SF_MONSTER_NOGIB) )
	{
		gi.sound (self, CHAN_VOICE, gi.soundindex ("misc/udeath.wav"), 1, ATTN_NORM, 0);
		// Throw Q2RR gibs (if available)
		if ( IsQ2RRContentAvalable() )
		{
			ThrowGib (self, "models/objects/gibs/bone/tris.md2", entScale, 0, 0, damage, GIB_ORGANIC);
			for (n = 0; n < 3; n++)
				ThrowGib (self, "models/objects/gibs/sm_meat/tris.md2", entScale, 0, 0, damage, GIB_ORGANIC);
			for (n = 0; n < 2; n++)
				ThrowGib (self, "models/monsters/parasite/gibs/bleg.md2", entScale, 0, 0, damage, GIB_METALLIC);
			for (n = 0; n < 2; n++)
				ThrowGib (self, "models/monsters/parasite/gibs/fleg.md2", entScale, 0, 0, damage, GIB_METALLIC);
			ThrowGib (self, "models/monsters/parasite/gibs/chest.md2", entScale, 0, 0, damage, GIB_METALLIC);
			ThrowHead (self, "models/monsters/parasite/gibs/head.md2", entScale, 0, 0, damage, GIB_ORGANIC);
		}
		else
		{
			for (n = 0; n < 2; n++)
				ThrowGib (self, "models/objects/gibs/bone/tris.md2", entScale, 0, 0, damage, GIB_ORGANIC);
			for (n = 0; n < 4; n++)
				ThrowGib (self, "models/objects/gibs/sm_meat/tris.md2", entScale, 0, 0, damage, GIB_ORGANIC);
			ThrowHead (self, "models/objects/gibs/head2/tris.md2", entScale, 0, 0, damage, GIB_ORGANIC);
		}
		self->deadflag = DEAD_DEAD;
		return;
	}

	if (self->deadflag == DEAD_DEAD)
		return;

	// regular death
	gi.sound (self, CHAN_VOICE, sound_die, 1, ATTN_NORM, 0);
	self->s.skinnum |= 1;
	self->deadflag = DEAD_DEAD;
	self->takedamage = DAMAGE_YES;
	self->monsterinfo.currentmove = &parasite_move_death;
}

/*
===
End Death Stuff
===
*/
mframe_t parasite_frames_jump [] =
{
	ai_move, 0, NULL,
	ai_move, 0, NULL,
	ai_move, 0, NULL,
	ai_move, 0, NULL,
	ai_move, 0, NULL,
	ai_move, 0, NULL,
	ai_move, 0, NULL,
	ai_move, 0, NULL
};
mmove_t parasite_move_jump = { FRAME_run01, FRAME_run08, parasite_frames_jump, parasite_run };

void parasite_jump (edict_t *self)
{
	self->monsterinfo.currentmove = &parasite_move_jump;
}

qboolean parasite_blocked (edict_t *self, float range)
{
	if ( check_shot_blocked(self, 0.25 + (skill->value/20)) )
		return true;
	if ( check_plat_blocked (self, range) )
		return true;
	return false;
}


// Knightmare- added soundcache function
void monster_parasite_soundcache (edict_t *self)
{
	sound_pain1 = gi.soundindex ("parasite/parpain1.wav");	
	sound_pain2 = gi.soundindex ("parasite/parpain2.wav");	
	sound_die = gi.soundindex ("parasite/pardeth1.wav");	
	sound_launch = gi.soundindex("parasite/paratck1.wav");
	sound_impact = gi.soundindex("parasite/paratck2.wav");
	sound_suck = gi.soundindex("parasite/paratck3.wav");
	sound_reelin = gi.soundindex("parasite/paratck4.wav");
	sound_sight = gi.soundindex("parasite/parsght1.wav");
	sound_tap = gi.soundindex("parasite/paridle1.wav");
	sound_scratch = gi.soundindex("parasite/paridle2.wav");
	sound_search = gi.soundindex("parasite/parsrch1.wav");
}


/*QUAKED monster_parasite (1 .5 0) (-16 -16 -24) (16 16 32) Ambush Trigger_Spawn Sight
*/
void SP_monster_parasite (edict_t *self)
{
	if (deathmatch->value)
	{
		G_FreeEdict (self);
		return;
	}

	// Knightmare- use soundcache function
	monster_parasite_soundcache (self);

	// Lazarus: special purpose skins
	if ( self->style )
	{
		PatchMonsterModel("models/monsters/parasite/tris.md2");
		self->s.skinnum = self->style * 2;
	}

	self->s.modelindex = gi.modelindex ("models/monsters/parasite/tris.md2");

	// Precache Q2RR gibs (if available)
	if ( IsQ2RRContentAvalable() )
	{
		gi.modelindex ("models/monsters/parasite/gibs/chest.md2");
		gi.modelindex ("models/monsters/parasite/gibs/bleg.md2");
		gi.modelindex ("models/monsters/parasite/gibs/fleg.md2");
		gi.modelindex ("models/monsters/parasite/gibs/head.md2");
	}

	VectorSet (self->mins, -16, -16, -24);
	VectorSet (self->maxs, 16, 16, 24);
	self->movetype = MOVETYPE_STEP;
	self->solid = SOLID_BBOX;

	// Lazarus: mapper-configurable health
	if ( !self->health )
		self->health = 175 * st.health_multiplier;
	if ( !self->gib_health )
		self->gib_health = -100;	// Knightmare- was -50
	if ( !self->mass )
		self->mass = 250;

	self->pain = parasite_pain;
	self->die = parasite_die;

	self->monsterinfo.stand = parasite_stand;
	self->monsterinfo.walk = parasite_start_walk;
	self->monsterinfo.run = parasite_start_run;
	self->monsterinfo.attack = parasite_attack;
	self->monsterinfo.sight = parasite_sight;
	self->monsterinfo.idle = parasite_idle;
	self->monsterinfo.blocked = parasite_blocked;

	// Knightmare- added sparks and blood type
	if ( !self->blood_type )
		self->blood_type = 3; //sparks and blood

	// Lazarus
	if (self->powerarmor)
	{
		if (self->powerarmortype == 1)
			self->monsterinfo.power_armor_type = POWER_ARMOR_SCREEN;
		else
			self->monsterinfo.power_armor_type = POWER_ARMOR_SHIELD;
		self->monsterinfo.power_armor_power = self->powerarmor;
	}

	if ( !self->monsterinfo.flies )
		self->monsterinfo.flies = 0.35;

	if (monsterjump->value)
	{
		self->monsterinfo.jump = parasite_jump;
		self->monsterinfo.jumpup = 32;
		self->monsterinfo.jumpdn = 160;
	}

	self->common_name = "Parasite";
	self->class_id = ENTITY_MONSTER_PARASITE;

	gi.linkentity (self);

	self->monsterinfo.currentmove = &parasite_move_stand;	
	if (self->health < 0)
	{
		mmove_t	*deathmoves[] = {&parasite_move_death,
								 NULL};
		M_SetDeath (self, (mmove_t **)&deathmoves);
	}
	self->monsterinfo.scale = MODEL_SCALE;

	walkmonster_start (self);
}
