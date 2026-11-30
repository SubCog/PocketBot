// p_weapon_lmctf.c

#include "g_local.h"
#include "m_player.h"
#include "aj_statusbars.h" // AJ
#include "aj_weaponbalancing.h" // AJ

void Weapon_Generic (edict_t *ent, int FRAME_ACTIVATE_LAST, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_DEACTIVATE_LAST, int *pause_frames, int *fire_frames, void (*fire)(edict_t *ent, qboolean altfire));

// SKWiD MOD
/*
======================================================================

Plasma Rifle

======================================================================
*/

void weapon_plasma_rifle_fire (edict_t *ent, qboolean altfire)
{
	vec3_t	offset, start;
	vec3_t	forward, right;
	int		damage, muzzleflash;

	if ( ent->client->pers.plasma_mode ) {
		if (deathmatch->value)	// tone down for deathmatch
			damage = (int)sk_plasma_rifle_damage_spread_dm->value;
		else
			damage = (int)sk_plasma_rifle_damage_spread->value;
	}
	else {
		if (deathmatch->value)	// tone down for deathmatch
			damage = (int)sk_plasma_rifle_damage_bounce_dm->value;
		else
			damage = (int)sk_plasma_rifle_damage_bounce->value;
	}

	if (is_quad) {
		damage *= 4;
	}
	if (is_double) {
		damage *= 2;
	}

	// if outa ammo, don't fire
	if (ent->client->pers.inventory[ent->client->ammo_index] < PLASMA_CELLS_PER_SHOT)	// was < 1
	{
		ent->client->ps.gunframe++;

		if (level.time >= ent->pain_debounce_time)
		{
			gi.sound(ent, CHAN_VOICE, gi.soundindex(PLASMA_SOUND_EMPTY), 1, ATTN_NORM, 0);
			ent->pain_debounce_time = level.time + 1;
		}

		NoAmmoWeaponChange (ent);
		return;
	}

	if (ent->client->ps.gunframe == 4)
	{
		AngleVectors (ent->client->v_angle, forward, right, NULL);
		VectorScale (forward, -2, ent->client->kick_origin);

		// fire weapon
		VectorSet (offset, 8, 8, ent->viewheight-8);
		P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);	// Knightmare- changed parms for aimfix

		// Zaero add
	/*	if (EMPNukeCheck(ent, start))
		{
			ent->client->ps.gunframe++;
			gi.sound (ent, CHAN_AUTO, gi.soundindex("items/empnuke/emp_missfire.wav"), 1, ATTN_NORM, 0);
			return;
		} */
		// end Zaero

		if ( ent->client->pers.plasma_mode ) {
			muzzleflash = MZ_PLASMA_RIFLE_SPREAD;
#ifndef KMQUAKE2_ENGINE_MOD
			gi.sound( ent, CHAN_WEAPON, gi.soundindex(PLASMA_SOUND_FIRE2), 1, ATTN_NORM,0 );
#endif	// KMQUAKE2_ENGINE_MOD
			fire_plasma_rifle (ent, start, forward, damage, (int)sk_plasma_rifle_speed_spread->value, true);
		}
		else {
			muzzleflash = MZ_PLASMA_RIFLE_BOUNCE;
#ifndef KMQUAKE2_ENGINE_MOD
			gi.sound( ent, CHAN_WEAPON, gi.soundindex(PLASMA_SOUND_FIRE1), 1, ATTN_NORM,0 );
#endif	// KMQUAKE2_ENGINE_MOD
			fire_plasma_rifle (ent, start, forward, damage, (int)sk_plasma_rifle_speed_bounce->value, false);
		}

		if ( !( (int)dmflags->value & DF_INFINITE_AMMO ) )
			ent->client->pers.inventory[ent->client->ammo_index] -= PLASMA_CELLS_PER_SHOT;	// was -= 1

		// make a big pitch kick with an inverse fall
		ent->client->v_dmg_pitch = -2;
		ent->client->v_dmg_roll = crandom()*2;
		ent->client->v_dmg_time = level.time + DAMAGE_TIME;

		//-bat Silence??
		// send muzzle flash
#ifdef KMQUAKE2_ENGINE_MOD
		gi.WriteByte (svc_muzzleflash);
		gi.WriteShort (ent-g_edicts);
		gi.WriteByte (muzzleflash | is_silenced);
		gi.multicast (ent->s.origin, MULTICAST_PVS);
#endif	// KMQUAKE2_ENGINE_MOD
	}

	ent->client->ps.gunframe++;

	PlayerNoise(ent, start, PNOISE_WEAPON);
}

void Weapon_Plasma_Rifle (edict_t *ent)
{
	static int	pause_frames[]	= {16, 46, 0};
	static int	fire_frames[]	= {4, 5, 0};

	Weapon_Generic (ent, 3, 11, 46, 51, pause_frames, fire_frames, weapon_plasma_rifle_fire);

	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 3, 11, 46, 51, pause_frames, fire_frames, weapon_plasma_rifle_fire);
}
// end SKWiD MOD
