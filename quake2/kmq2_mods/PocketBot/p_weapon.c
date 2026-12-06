// g_weapon.c

#include "g_local.h"
#include "m_player.h"
#include "bot_procs.h"

#include "aj_statusbars.h" // AJ
#include "aj_weaponbalancing.h" // AJ
#include "pb_tether.h"
#include "pb_loadout.h"

void	botPickBestWeapon(edict_t *self);

qboolean	is_quad;
qboolean	is_double;
// RAFAEL
/*static*/ qboolean is_quadfire;
/*static*/ byte		is_silenced;
//PGM
/*static*/ byte		damage_multiplier;
//PGM

void weapon_grenade_fire (edict_t *ent, qboolean held);
// RAFAEL
void weapon_trap_fire (edict_t *ent, qboolean held);

//========
//ROGUE
byte P_DamageModifier (edict_t *ent)
{
	is_quad = 0;
	is_double = 0;
	damage_multiplier = 1;

	if (ent->client->quad_framenum > level.framenum)
	{
		damage_multiplier *= 4;
		is_quad = 1;

		// if we're quad and DF_NO_STACK_DOUBLE is on, return now.
		if (((int)(dmflags->value) & DF_NO_STACK_DOUBLE))
			return damage_multiplier;
	}
	if (ent->client->double_framenum > level.framenum)
	{
		if ((deathmatch->value) || (damage_multiplier == 1))
		{
			damage_multiplier *= 2;
			is_double = 1;
		}
	}

	return damage_multiplier;
}
//ROGUE
//========

void P_ProjectSource (edict_t *client_ent, vec3_t point, vec3_t distance, vec3_t forward, vec3_t right, vec3_t result)
{
	gclient_t	*client = NULL;
	vec3_t	_distance;

	if ( !client_ent || !client_ent->client )
		return;

	client = client_ent->client;

	VectorCopy (distance, _distance);
	if (client->pers.hand == LEFT_HANDED)
		_distance[1] *= -1;
	else if (client->pers.hand == CENTER_HANDED)
		_distance[1] = 0;
	G_ProjectSource (point, _distance, forward, right, result);

	// Yamagi Q2/Berserker: fix - now the projectile hits exactly where the crosshair is pointing.
	if (g_aimfix->value)
	{
		vec3_t		start, end, rangeVec, forward2;
		vec_t		range, featherFrac;
		trace_t		tr;

		VectorSet (start, client_ent->s.origin[0], client_ent->s.origin[1], client_ent->s.origin[2] + client_ent->viewheight);
		VectorMA (start, WORLD_SIZE, forward, end);

		tr = gi.trace(start, NULL, NULL, end, client_ent, MASK_SHOT);
		// Knightmare- check against minimum range for aimfix so we can still shoot around corners
		VectorSubtract (start, tr.endpos, rangeVec);
		range = VectorLength(rangeVec);
		if ( (tr.fraction < 1) && (range >= g_aimfix_min_dist->value) )
		{
			if (range < (g_aimfix_min_dist->value + g_aimfix_taper_dist->value) )
			{	// within feathering range
				featherFrac = (range - g_aimfix_min_dist->value) / g_aimfix_taper_dist->value;
				VectorSubtract (tr.endpos, result, forward2);
				VectorNormalize (forward2);
				VectorScale (forward2, featherFrac, forward2);
				VectorScale (forward, 1.0f - featherFrac, forward);
				VectorAdd (forward, forward2, forward);
				VectorNormalize (forward);
			}
			else {	// regular aimfix
				VectorSubtract (tr.endpos, result, forward);
				VectorNormalize (forward);
			}
		}
	}
}

void P_ProjectSource2 (edict_t *client_ent, vec3_t point, vec3_t distance, vec3_t forward, vec3_t right, vec3_t up, vec3_t result)
{
	gclient_t	*client = NULL;
	vec3_t	_distance;

	if ( !client_ent || !client_ent->client )
		return;

	client = client_ent->client;

	VectorCopy (distance, _distance);
	if (client->pers.hand == LEFT_HANDED)
		_distance[1] *= -1;
	else if (client->pers.hand == CENTER_HANDED)
		_distance[1] = 0;
	G_ProjectSource2 (point, _distance, forward, right, up, result);

	// Yamagi Q2/Berserker: fix - now the projectile hits exactly where the scope is pointing.
	if (g_aimfix->value)
	{
		vec3_t		start, end, rangeVec, forward2;
		vec_t		range, featherFrac;
		trace_t		tr;

		VectorSet (start, client_ent->s.origin[0], client_ent->s.origin[1], client_ent->s.origin[2] + client_ent->viewheight);
		VectorMA (start, WORLD_SIZE, forward, end);

		tr = gi.trace(start, NULL, NULL, end, client_ent, MASK_SHOT);
		// Knightmare- check against minimum range for aimfix so we can still shoot around corners
		VectorSubtract (start, tr.endpos, rangeVec);
		range = VectorLength(rangeVec);
		if ( (tr.fraction < 1) && (range >= g_aimfix_min_dist->value) )
		{
			if (range < (g_aimfix_min_dist->value + g_aimfix_taper_dist->value) )
			{	// within feathering range
				featherFrac = (range - g_aimfix_min_dist->value) / g_aimfix_taper_dist->value;
				VectorSubtract (tr.endpos, result, forward2);
				VectorNormalize (forward2);
				VectorScale (forward2, featherFrac, forward2);
				VectorScale (forward, 1.0f - featherFrac, forward);
				VectorAdd (forward, forward2, forward);
				VectorNormalize (forward);
			}
			else {	// regular aimfix
				VectorSubtract (tr.endpos, result, forward);
				VectorNormalize (forward);
			}
		}
	}
}


/*
===============
PlayerNoise

Each player can have two noise objects associated with it:
a personal noise (jumping, pain, weapon firing), and a weapon
target noise (bullet wall impacts)

Monsters that don't directly see the player can move
to a noise in hopes of seeing the player from there.
===============
*/
void PlayerNoise(edict_t *who, vec3_t where, int type)
{
	edict_t		*noise;

	if (type == PNOISE_WEAPON)
	{
		if (who->client->silencer_shots)
		{
			who->client->silencer_shots--;
			return;
		}
	}

	// PocketBot forces deathmatch for bot slots, but SP monsters still
	// need PlayerNoise so they wake on nearby gunfire.
	if (deathmatch->value && !PocketBotsEnabled())
		return;

	if (who->flags & FL_NOTARGET)
		return;


	if (!who->mynoise)
	{
		noise = G_Spawn();
		noise->classname = "player_noise";
		VectorSet (noise->mins, -8, -8, -8);
		VectorSet (noise->maxs, 8, 8, 8);
		noise->owner = who;
		noise->svflags = SVF_NOCLIENT;
		who->mynoise = noise;

		noise = G_Spawn();
		noise->classname = "player_noise";
		VectorSet (noise->mins, -8, -8, -8);
		VectorSet (noise->maxs, 8, 8, 8);
		noise->owner = who;
		noise->svflags = SVF_NOCLIENT;
		who->mynoise2 = noise;
	}

	if (type == PNOISE_SELF || type == PNOISE_WEAPON)
	{
		noise = who->mynoise;
		level.sound_entity = noise;
		level.sound_entity_framenum = level.framenum;
	}
	else // type == PNOISE_IMPACT
	{
		noise = who->mynoise2;
		level.sound2_entity = noise;
		level.sound2_entity_framenum = level.framenum;
	}

	VectorCopy (where, noise->s.origin);
	VectorSubtract (where, noise->maxs, noise->absmin);
	VectorAdd (where, noise->maxs, noise->absmax);
	noise->teleport_time = level.time;
	gi.linkentity (noise);
}


qboolean Pickup_Weapon (edict_t *ent, edict_t *other)
{
	int			index;
	gitem_t		*ammo;
	gclient_t	*client;

	if (other->client)
		client = other->client;
	else
		return false;


	index = ITEM_INDEX(ent->item);

	if ( (((int)(dmflags->value) & DF_WEAPONS_STAY) || ItemUsesCoopStay())
		 && other->client->pers.inventory[index])
	{
		if (!(ent->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM)) )
			return false;	// leave the weapon for others to pickup
	}

	client->pers.inventory[index]++;

	if (!(ent->spawnflags & DROPPED_ITEM) )
	{
		// give them some ammo with it
		// PGM -- IF APPROPRIATE!
		if (ent->item->ammo)			//PGM
		{
			ammo = FindItem (ent->item->ammo);
			if ( (int)dmflags->value & DF_INFINITE_AMMO )
				Add_Ammo (other, ammo, 1000);
			else
				Add_Ammo (other, ammo, ammo->quantity);
		}

		if (! (ent->spawnflags & DROPPED_PLAYER_ITEM) )
		{
			if (ItemUsesDeathmatchRespawn())
			{
				if ((int)(dmflags->value) & DF_WEAPONS_STAY)
					ent->flags |= FL_RESPAWN;
				else
					SetRespawn (ent, 30);
			}
			if (ItemUsesCoopStay())
				ent->flags |= FL_RESPAWN;
		}
	}

	if (client->pers.weapon != ent->item &&
		(other->client->pers.inventory[index] == 1) &&
		( !ItemUsesDeathmatchRespawn() || client->pers.weapon == FindItem("blaster") ) )
		client->newweapon = ent->item;

	// check for bot change weapon
	if (other->bot_client)
	{
		botPickBestWeapon(other);

		/* PocketBot / weapons-stay: after grabbing, clear the weapon goal and
		   fall back to follow so the bot leaves the pad for humans/squad. */
		if (ItemUsesCoopStay ()
			|| ((int)dmflags->value & DF_WEAPONS_STAY))
		{
			if (!(ent->spawnflags & (DROPPED_ITEM | DROPPED_PLAYER_ITEM)))
			{
				other->movetarget = other->goalentity = NULL;
				other->last_nopaths_roam = 0;
				other->last_roam_time = 0;
				if (PocketBotsEnabled ())
					PocketBotAssertFollow (other);
			}
		}
	}

	return true;
}


// ### Hentai ### BEGIN
qboolean ViewWeaponSupported(char *model)
{
	int	i;

	for (i=0; i<num_view_weapons; i++)
	{
		if ( !Q_stricmp(model, view_weapon_models[i]) )
			return true;
	}

	return false;
}

// AJ - apply a patch to use the 3.17 VWEP code
#ifdef USE_ID_VWEP
void ShowGun (edict_t *ent)
{
#ifdef USE_ITEMTABLE_VWEP
	if (ent->s.modelindex == (MAX_MODELS-1)) // was 255
	{
		int i=0;

		if (ent->client->pers.weapon)
			i = ((ent->client->pers.weapon->weapmodel & 0xff) << 8);
		else
			i = 0;
		ent->s.skinnum = (ent - g_edicts - 1) | i;
	}
#else	// USE_ITEMTABLE_VWEP
	int nIndex;
	char *pszIcon;

	// No weapon?
	if (!ent->client->pers.weapon)
	{
		ent->s.modelindex2 = 0;
		return;
	}

	// Determine the weapon's precache index.
	nIndex = 0;
	pszIcon = ent->client->pers.weapon->icon;

	if ( strcmp( pszIcon, "w_blaster") == 0)
		nIndex = 1;
	else if ( strcmp( pszIcon, "w_shotgun") == 0)
		nIndex = 2;
	else if ( strcmp( pszIcon, "w_sshotgun") == 0)
		nIndex = 3;
	else if ( strcmp( pszIcon, "w_machinegun") == 0)
		nIndex = 4;
	else if ( strcmp( pszIcon, "w_chaingun") == 0)
		nIndex = 5;
	else if ( strcmp( pszIcon, "a_grenades") == 0)
		nIndex = 6;
	else if ( strcmp( pszIcon, "w_glauncher") == 0)
		nIndex = 7;
	else if ( strcmp( pszIcon, "w_rlauncher") == 0)
		nIndex = 8;
	else if ( strcmp( pszIcon, "w_hyperblaster") == 0)
		nIndex = 9;
	else if ( strcmp( pszIcon, "w_railgun") == 0)
		nIndex = 10;
	else if ( strcmp( pszIcon, "w_bfg") == 0)
		nIndex = 11;
	else if ( strcmp( pszIcon, "w_grapple") == 0)
		nIndex = 12;
	else if ( strcmp( pszIcon, "w_phallanx") == 0)
		nIndex = 13;
	else if ( strcmp( pszIcon, "w_ripper") == 0)
		nIndex = 14;
	else if ( strcmp( pszIcon, "w_disintegrator") == 0)
		nIndex = 15;
	else if ( strcmp( pszIcon, "w_etf_rifle") == 0)
		nIndex = 16;
	else if ( strcmp( pszIcon, "w_heatbeam") == 0)
		nIndex = 17;
	else if ( strcmp( pszIcon, "w_proxlaunch") == 0)
		nIndex = 18;
	else if ( strcmp( pszIcon, "w_chainfist") == 0)
		nIndex = 19;
	else if ( strcmp( pszIcon, "w_plasma") == 0)	// SKWiD MOD
		nIndex = 20;

	else if ( strcmp( pszIcon, "a_tesla") == 0)
		nIndex = 6;
	else if ( strcmp( pszIcon, "a_trap") == 0)
		nIndex = 6;

	// Clear previous weapon model.
	ent->s.skinnum &= 255;

	// Set new weapon model.
	ent->s.skinnum |= (nIndex << 8);
	ent->s.modelindex2 = MAX_MODELS-1;	// was 255
#endif	// USE_ITEMTABLE_VWEP
}
#else	// USE_ID_VWEP
void ShowGun(edict_t *ent)
{
	char heldmodel[128], model[128];
	int len;

// AJ: added use_vwep clause
	if (!view_weapons->value && !use_vwep->value)
	{
		ent->s.modelindex2 = MAX_MODELS-1;	// was 255
		return;
	}

	if (!ent->client->pers.weapon)
	{
		ent->s.modelindex2 = 0;
		return;
	}

	// speed things up, set flags after checking, so we only check once
	if (!(ent->flags & (FL_NO_VWEAPON | FL_SUPPORTS_VWEAPON)))
	{
	//	strcpy(model, Info_ValueForKey (ent->client->pers.userinfo, "skin"));
		Com_strcpy (model, sizeof(model), Info_ValueForKey (ent->client->pers.userinfo, "skin"));

		for (len = 0; model[len]; len++)
		{
			if (model[len] == '/')
			{
				model[len] = '\0';
				break;
			}
		}

		ent->modelname = G_CopyString(model);

		if (!ViewWeaponSupported(model))
		{	// not supported
			ent->s.modelindex2 = MAX_MODELS-1; //was 255
			ent->flags |= FL_NO_VWEAPON;
			return;
		}
		else
		{
			ent->flags |= FL_SUPPORTS_VWEAPON;
		}
	}
	else if (ent->flags & FL_NO_VWEAPON)	// we already know that this model ain't supported
	{
		ent->s.modelindex2 = MAX_MODELS-1; //was 255
		return;
	}

	if (ent->bot_client)
	{
	//	strcpy(model, ent->modelname);
		Com_strcpy (model, sizeof(model), ent->modelname);
	}
	else	// clients can change models during play
	{
	//	strcpy(model, Info_ValueForKey (ent->client->pers.userinfo, "skin"));
		Com_strcpy (model, sizeof(model), Info_ValueForKey (ent->client->pers.userinfo, "skin"));

		for (len = 0; model[len]; len++)
		{
			if (model[len] == '/')
			{
				model[len] = '\0';
				break;
			}
		}
	}

	Com_strcat(model, sizeof(model), "/");

//	strcpy(heldmodel, "players/");
//	strcat(heldmodel, model);
	Com_strcpy (heldmodel, sizeof(heldmodel), "players/");
	Com_strcat (heldmodel, sizeof(heldmodel), model);

	// ScarFace- use grenade vwep model for tesla and trap
	if (!strcmp(ent->client->pers.weapon->icon, "a_tesla")
		|| !strcmp(ent->client->pers.weapon->icon, "a_trap"))
		Com_strcat (heldmodel, sizeof(heldmodel), "a_grenades");
	else if (!ent->bot_client || !ent->client->ctf_grapple)
		Com_strcat(heldmodel, sizeof(heldmodel), ent->client->pers.weapon->icon);
	else	// bot using grapple
		Com_strcat (heldmodel, sizeof(heldmodel), "w_grapple");

	Com_strcat (heldmodel, sizeof(heldmodel), ".md2");
//	gi.dprintf ("%s\n", heldmodel);
	ent->s.modelindex2 = gi.modelindex(heldmodel);	// Hentai's custom gun models
}
// ### Hentai ### END
#endif	// USE_ID_VWEP

/*
===============
ChangeWeapon

The old weapon has been dropped all the way, so make the new one
current
===============
*/
void ChangeWeapon (edict_t *ent)
{
	int		i;
#ifdef KMQUAKE2_ENGINE_MOD
	int		color;
#endif	// KMQUAKE2_ENGINE_MOD

	if (ent->client->grenade_time)
	{
		ent->client->grenade_time = level.time;
		ent->client->weapon_sound = 0;
		weapon_grenade_fire (ent, false);
		ent->client->grenade_time = 0;
	}

	// Knightmare- fast weapon switching
#ifdef KMQUAKE2_ENGINE_MOD
	if (g_quick_weapon_switch->value >= 2.0f) {
		if ( ent->client->newweapon && (ent->client->newweapon != ent->client->pers.weapon) )
			gi.sound (ent, CHAN_WEAPON, gi.soundindex("weapons/change.wav"), 1, ATTN_NORM, 0);
	}
#endif	// KMQUAKE2_ENGINE_MOD

	ent->client->pers.lastweapon = ent->client->pers.weapon;
	ent->client->pers.weapon = ent->client->newweapon;
	ent->client->newweapon = NULL;
	ent->client->machinegun_shots = 0;

#ifdef USE_ITEMTABLE_VWEP
	// set visible model
	if (ent->s.modelindex == (MAX_MODELS-1)) // was 255
	{
		if (ent->client->pers.weapon)
			i = ((ent->client->pers.weapon->weapmodel & 0xff) << 8);
		else
			i = 0;
		ent->s.skinnum = (ent - g_edicts - 1) | i;
	}
#endif	// USE_ITEMTABLE_VWEP

	if (ent->client->pers.weapon && ent->client->pers.weapon->ammo)
		ent->client->ammo_index = ITEM_INDEX(FindItem(ent->client->pers.weapon->ammo));
	else
		ent->client->ammo_index = 0;

	if (!ent->client->pers.weapon)
	{	// dead
		ent->client->ps.gunindex = 0;
		return;
	}

	ent->client->weaponstate = WEAPON_ACTIVATING;
	ent->client->ps.gunframe = 0;
	ent->client->ps.gunindex = gi.modelindex(ent->client->pers.weapon->view_model);

	// Knightmare- set blaster skin based on bolt color
#ifdef KMQUAKE2_ENGINE_MOD
	if (ITEM_INDEX(ent->client->pers.weapon) == blaster_index)
	{
		// select color
		color = (int)sk_blaster_color->value;
		// blaster_color could be any other value, so clamp it
		if ( ((int)sk_blaster_color->value < 1) || ((int)sk_blaster_color->value > 4) )
			color = BLASTER_ORANGE;
		// CTF color override
		if ( (int)ctf->value && (int)ctf_blastercolors->value && ent->client )
			color = (5 - ent->client->resp.ctf_team);
		ent->client->ps.gunskin = max((color - 1), 0);
	}
	else if (ITEM_INDEX(ent->client->pers.weapon) == rg_index)
	{
		// select color
		color = (int)sk_railgun_skin->value;
		// CTF color override
		if ( (int)ctf->value && (int)ctf_railcolors->value && ent->client )
			color = (ent->client->resp.ctf_team - 1);
		ent->client->ps.gunskin = min(max(color, 0), 3);
	}
	else
		ent->client->ps.gunskin = 0;
#endif	// KMQUAKE2_ENGINE_MOD

	// ScarFace- show change weapon animation
	ent->client->anim_priority = ANIM_PAIN;
	if (ent->client->ps.pmove.pm_flags & PMF_DUCKED)
	{
		ent->s.frame = FRAME_crpain1;
		ent->client->anim_end = FRAME_crpain4;
	}
	else
	{
		ent->s.frame = FRAME_pain301;
		ent->client->anim_end = FRAME_pain304;
	}
	// ### Hentai ### BEGIN
	ShowGun (ent);
	// ### Hentai ### END
}

/*
=================
NoAmmoWeaponChange
=================
*/
void NoAmmoWeaponChange (edict_t *ent)
{
	gclient_t	*client;

	if (ent->client)
		client = ent->client;
	else
		return;

	//ScarFace
/*	if ( (client->pers.inventory[ITEM_INDEX(FindItem("rockets"))] >=5)
		&&  client->pers.inventory[ITEM_INDEX(FindItem("shockwave"))] )
	{
		client->newweapon = FindItem ("shockwave");
		return;
	}*/
	if ( client->pers.inventory[ITEM_INDEX(FindItem("slugs"))]
		&&  client->pers.inventory[ITEM_INDEX(FindItem("railgun"))] )
	{
		client->newweapon = FindItem ("railgun");
		return;
	}
	// RAFAEL
	if ( ent->client->pers.inventory[ITEM_INDEX (FindItem ("mag slug"))]
		&& ent->client->pers.inventory[ITEM_INDEX (FindItem ("phalanx"))])
	{
		ent->client->newweapon = FindItem ("phalanx");
		return;
	}
	// RAFAEL
	if ( ent->client->pers.inventory[ITEM_INDEX (FindItem ("cells"))] >= 2
		&& ent->client->pers.inventory[ITEM_INDEX (FindItem ("ionripper"))])
	{
		ent->client->newweapon = FindItem ("ionripper");
		return;
	}
/*	if ( ent->client->pers.inventory[ITEM_INDEX (FindItem ("cells"))] >= 2
		&& ent->client->pers.inventory[ITEM_INDEX (FindItem ("plasma beam"))])
	{
		ent->client->newweapon = FindItem ("plasma beam");
		return;
	}*/
	if ( client->pers.inventory[ITEM_INDEX(FindItem("cells"))]
		&&  client->pers.inventory[ITEM_INDEX(FindItem("hyperblaster"))] )
	{
		client->newweapon = FindItem ("hyperblaster");
		return;
	}
	if ( client->pers.inventory[ITEM_INDEX(FindItem("bullets"))]
		&&  client->pers.inventory[ITEM_INDEX(FindItem("chaingun"))] )
	{
		client->newweapon = FindItem ("chaingun");
		return;
	}
	if ( client->pers.inventory[ITEM_INDEX(FindItem("bullets"))]
		&&  client->pers.inventory[ITEM_INDEX(FindItem("machinegun"))] )
	{
		client->newweapon = FindItem ("machinegun");
		return;
	}
	if ( client->pers.inventory[ITEM_INDEX(FindItem("shells"))]
		&&  client->pers.inventory[ITEM_INDEX(FindItem("super shotgun"))] )
	{
		client->newweapon = FindItem ("super shotgun");
		return;
	}
	if ( client->pers.inventory[ITEM_INDEX(FindItem("shells"))]
		&&  client->pers.inventory[ITEM_INDEX(FindItem("shotgun"))] )
	{
		client->newweapon = FindItem ("shotgun");
		return;
	}
// AJ - added some optionality onto this thing, so that it wont change if you have no ammo...
	if ( client->pers.inventory[ITEM_INDEX(FindItem("blaster"))] )
	{
		client->newweapon = FindItem ("blaster");
	}
// end AJ
}

/*
=================
Think_Weapon

Called by ClientBeginServerFrame and ClientThink
=================
*/
void Think_Weapon (edict_t *ent)
{
	/* Freeze tag keeps the gun. Health stays at 0 while they stand there,
	   and holstering it every frame left them unarmed after a thaw. */
	if (FreezeTagFrozen (ent))
		return;

	// if just died, put the weapon away
	if (ent->health < 1)
	{
		ent->client->newweapon = NULL;
		ChangeWeapon (ent);
	}

	// call active weapon think routine
	if (ent->client->pers.weapon && ent->client->pers.weapon->weaponthink)
	{
		P_DamageModifier(ent);
	//	is_quad = (ent->client->quad_framenum > level.framenum);
		// RAFAEL
		is_quadfire = (ent->client->quadfire_framenum > level.framenum);
		if (ent->client->silencer_shots)
			is_silenced = MZ_SILENCED;
		else
			is_silenced = 0;
		ent->client->pers.weapon->weaponthink (ent);
	}
}


/*
================
Use_Weapon

Make the weapon ready if there is ammo
================
*/
void Use_Weapon (edict_t *ent, gitem_t *item)
{
	int			ammo_index;
	gitem_t		*ammo_item;
//	gitem_t		*item;
	int			index, current_weapon_index;

//	item = in_item;
	index = ITEM_INDEX(item);
	current_weapon_index = ITEM_INDEX(ent->client->pers.weapon);

	if (item && item->pickup_name && !Q_stricmp (item->pickup_name, "Grenades")
		&& PocketBotHandGrenadesBlocked ())
	{
		if (!ent->bot_client)
			gi.cprintf (ent, PRINT_HIGH, "Hand grenades are off this match.\n");
		return;
	}

	// see if we're already using it
	if (item == ent->client->pers.weapon)
	{
		// Knightmare- detprox command
		if (current_weapon_index == pl_index)
		{
			Cmd_DetProx_f (ent);
			return;
		}
		// Knightmare- fire mode selection for LMCTF Plasma rifle
		else if (current_weapon_index == pr_index)
		{
			ent->client->pers.plasma_mode = (!ent->client->pers.plasma_mode);
			if (ent->client->pers.plasma_mode)
				gi.cprintf (ent, PRINT_HIGH, "spread plasma\n");
			else
				gi.cprintf (ent, PRINT_HIGH, "bounce plasma\n");
			return;
		}
		return;
	}

	if (item->ammo && !g_select_empty->value && !(item->flags & IT_AMMO))
	{
		ammo_item = FindItem(item->ammo);
		ammo_index = ITEM_INDEX(ammo_item);

		if (!ent->client->pers.inventory[ammo_index])
		{
			if (!ent->bot_client)
				gi.cprintf (ent, PRINT_HIGH, "No %s for %s.\n", ammo_item->pickup_name, item->pickup_name);
			return;
		}

		if (ent->client->pers.inventory[ammo_index] < item->quantity)
		{
			if (!ent->bot_client)
				gi.cprintf (ent, PRINT_HIGH, "Not enough %s for %s.\n", ammo_item->pickup_name, item->pickup_name);
			return;
		}
	}

	// change to this weapon when down
	ent->client->newweapon = item;
}

// RAFAEL 14-APR-98
void Use_Weapon2 (edict_t *ent, gitem_t *item)
{
	int			ammo_index;
	gitem_t		*ammo_item;
	gitem_t		*nextitem;
	int			index;

	if (strcmp (item->pickup_name, "HyperBlaster") == 0)
	{
		if (item == ent->client->pers.weapon)
		{
			item = FindItem ("Ionripper");
			index = ITEM_INDEX (item);
			if (!ent->client->pers.inventory[index])
			{
				item = FindItem ("HyperBlaster");
			}
		}
	}

	else if (strcmp (item->pickup_name, "Railgun") == 0)
  	{
		ammo_item = FindItem(item->ammo);
		ammo_index = ITEM_INDEX(ammo_item);
		if (!ent->client->pers.inventory[ammo_index])
		{
			nextitem = FindItem ("Phalanx");
			ammo_item = FindItem(nextitem->ammo);
			ammo_index = ITEM_INDEX(ammo_item);
			if (ent->client->pers.inventory[ammo_index])
			{
				item = FindItem ("Phalanx");
				index = ITEM_INDEX (item);
				if (!ent->client->pers.inventory[index])
				{
					item = FindItem ("Railgun");
				}
			}
		}
		else if (item == ent->client->pers.weapon)
		{
			item = FindItem ("Phalanx");
			index = ITEM_INDEX (item);
			if (!ent->client->pers.inventory[index])
			{
				item = FindItem ("Railgun");
			}
		}

	}


	// see if we're already using it
	if (item == ent->client->pers.weapon)
		return;

	if (item->ammo)
	{
		ammo_item = FindItem(item->ammo);
		ammo_index = ITEM_INDEX(ammo_item);
		if (!ent->client->pers.inventory[ammo_index] && !g_select_empty->value)
		{
			gi.cprintf (ent, PRINT_HIGH, "No %s for %s.\n", ammo_item->pickup_name, item->pickup_name);
			return;
		}
	}

	// change to this weapon when down
	ent->client->newweapon = item;

}
// END 14-APR-98


/*
================
Drop_Weapon
================
*/
void Drop_Weapon (edict_t *ent, gitem_t *item)
{
	int		index;

	if ((int)(dmflags->value) & DF_WEAPONS_STAY)
		return;

	index = ITEM_INDEX(item);
	// see if we're already using it
	if ( ((item == ent->client->pers.weapon) || (item == ent->client->newweapon))&& (ent->client->pers.inventory[index] == 1) )
	{
		if (!ent->bot_client)
			gi.cprintf (ent, PRINT_HIGH, "Can't drop current weapon\n");
		return;
	}

	Drop_Item (ent, item);
	ent->client->pers.inventory[index]--;
}


/*
================
Weapon_Generic

A generic function to handle the basics of weapon thinking
================
*/
#define FRAME_FIRE_FIRST		(FRAME_ACTIVATE_LAST + 1)
#define FRAME_IDLE_FIRST		(FRAME_FIRE_LAST + 1)
#define FRAME_DEACTIVATE_FIRST	(FRAME_IDLE_LAST + 1)

static void Weapon_Generic2 (edict_t *ent, int FRAME_ACTIVATE_LAST, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_DEACTIVATE_LAST, int *pause_frames, int *fire_frames, void (*fire)(edict_t *ent, qboolean altfire))
{
	int		n;
	int		current_weapon_index = ITEM_INDEX(ent->client->pers.weapon);
	qboolean	isFrameDeactivateLast, isFrameActivateLast;
	qboolean	canChangeWhileFiring;
	qboolean	quickSwap = (g_quick_weapon_switch->value >= 1.0f);

#ifdef KMQUAKE2_ENGINE_MOD
	if (!strcmp (ent->client->pers.weapon->pickup_name, "Ionripper") && sk_ionripper_extra_sounds->value)
	{
		if (ent->client->ps.gunframe == 0)
			gi.sound (ent, CHAN_AUTO, gi.soundindex("weapons/ionactive.wav"), 1.0, ATTN_NORM, 0);
		else if (ent->client->ps.gunframe == 37)
			gi.sound (ent, CHAN_AUTO, gi.soundindex("weapons/ionaway.wav"), 1.0, ATTN_NORM, 0);
	}
	if (!strcmp (ent->client->pers.weapon->pickup_name, "Shockwave"))
	{
		if (ent->client->ps.gunframe == 0)
			gi.sound (ent, CHAN_AUTO, gi.soundindex("weapons/shockactive.wav"), 1.0, ATTN_NORM, 0);
		if (ent->client->ps.gunframe == 62)
			gi.sound (ent, CHAN_AUTO, gi.soundindex("weapons/shockaway.wav"), 1.0, ATTN_NORM, 0);
	}
#endif	// KMQUAKE2_ENGINE_MOD

	if (ent->client->weaponstate == WEAPON_DROPPING)
	{
		// Knightmare- fast weapon switching
		if (quickSwap)
			isFrameDeactivateLast = (ent->client->ps.gunframe >= FRAME_DEACTIVATE_LAST);
		else
			isFrameDeactivateLast = (ent->client->ps.gunframe == FRAME_DEACTIVATE_LAST);

	//	if (ent->client->ps.gunframe == FRAME_DEACTIVATE_LAST)
		if (isFrameDeactivateLast)
		{
			ChangeWeapon (ent);
			return;
		}
		else if ((FRAME_DEACTIVATE_LAST - ent->client->ps.gunframe) == 4)
		{
			ent->client->anim_priority = ANIM_REVERSE;
			if (ent->client->ps.pmove.pm_flags & PMF_DUCKED)
			{
				ent->s.frame = FRAME_crpain4+1;
				ent->client->anim_end = FRAME_crpain1;
			}
			else
			{
				ent->s.frame = FRAME_pain304+1;
				ent->client->anim_end = FRAME_pain301;
				
			}
		}

		// Knightmare- fast weapon switching
		if (quickSwap) {
			ent->client->ps.gunframe += 2;
			// clamp to last deactivate frame
			ent->client->ps.gunframe = min(ent->client->ps.gunframe, FRAME_DEACTIVATE_LAST);
		}
		else {
			ent->client->ps.gunframe++;
		}
		return;
	}

	if (ent->client->weaponstate == WEAPON_ACTIVATING)
	{
		// Knightmare- fast weapon switching
		if (quickSwap)
			isFrameActivateLast = (ent->client->ps.gunframe >= FRAME_ACTIVATE_LAST);
		else
			isFrameActivateLast = (ent->client->ps.gunframe == FRAME_ACTIVATE_LAST);

	//	if (ent->client->ps.gunframe == FRAME_ACTIVATE_LAST)
		if (isFrameActivateLast)
		{
			ent->client->weaponstate = WEAPON_READY;
			ent->client->ps.gunframe = FRAME_IDLE_FIRST;
			if (current_weapon_index == pr_index)	// -bat plasma rifle bounce/spread switch
			{
				if (ent->client->pers.plasma_mode)
					gi.cprintf(ent, PRINT_HIGH, "spread plasma\n");
				else
					gi.cprintf(ent, PRINT_HIGH, "bounce plasma\n");
			}
			return;
		}

		// Knightmare- fast weapon switching
		if (quickSwap) {
			ent->client->ps.gunframe += 2;
			// clamp to last activate frame
			ent->client->ps.gunframe = min(ent->client->ps.gunframe, FRAME_ACTIVATE_LAST);
		}
		else {
			ent->client->ps.gunframe++;
		}
		return;
	}

	// Knightmare- fast weapon switching
	if (quickSwap)
		canChangeWhileFiring = ( ( (current_weapon_index == chaingun_index) || (current_weapon_index == hyperblaster_index) )
								&& (ent->client->weaponstate == WEAPON_FIRING) ) ? false : true;
	else
		canChangeWhileFiring = (ent->client->weaponstate != WEAPON_FIRING);

//	if ((ent->client->newweapon) && (ent->client->weaponstate != WEAPON_FIRING))
	if ( (ent->client->newweapon) && canChangeWhileFiring )
	{
		ent->client->weaponstate = WEAPON_DROPPING;
		ent->client->ps.gunframe = FRAME_DEACTIVATE_FIRST;
		return;
	}

	if (ent->client->weaponstate == WEAPON_READY)
	{
		// Knightmare- catch alt fire commands
		if ( ((ent->client->latched_buttons|ent->client->buttons) & BUTTON_ATTACK2) )
		{
			if (current_weapon_index == pl_index)
			{
				Cmd_DetProx_f (ent);
				ent->client->latched_buttons &= ~BUTTONS_ATTACK;
				ent->client->buttons &= ~BUTTONS_ATTACK;
			}
			else if (current_weapon_index == pr_index) // plasma rifle bounce/spread switch
			{
				ent->client->pers.plasma_mode = (!ent->client->pers.plasma_mode);
				if (ent->client->pers.plasma_mode)
					gi.cprintf (ent, PRINT_HIGH, "spread plasma\n");
				else
					gi.cprintf (ent, PRINT_HIGH, "bounce plasma\n");

				ent->client->latched_buttons &= ~BUTTONS_ATTACK;
				ent->client->buttons &= ~BUTTONS_ATTACK;
			}
		}

		if ( ((ent->client->latched_buttons|ent->client->buttons) & BUTTONS_ATTACK) )
		{
			ent->client->latched_buttons &= ~BUTTONS_ATTACK;
			if ((!ent->client->ammo_index) ||
				( ent->client->pers.inventory[ent->client->ammo_index] >= ent->client->pers.weapon->quantity))
			{
				ent->client->ps.gunframe = FRAME_FIRE_FIRST;
				ent->client->weaponstate = WEAPON_FIRING;

				// start the animation
				ent->client->anim_priority = ANIM_ATTACK;
				if (ent->client->ps.pmove.pm_flags & PMF_DUCKED)
				{
					ent->s.frame = FRAME_crattak1-1;
					ent->client->anim_end = FRAME_crattak9;
				}
				else
				{
					ent->s.frame = FRAME_attack1-1;
					ent->client->anim_end = FRAME_attack8;
				}
			}
			else
			{
				if (level.time >= ent->pain_debounce_time)
				{
					gi.sound (ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
					ent->pain_debounce_time = level.time + 1;
				}
				NoAmmoWeaponChange (ent);
			}
		}
		else
		{
			if (ent->client->ps.gunframe == FRAME_IDLE_LAST)
			{
				ent->client->ps.gunframe = FRAME_IDLE_FIRST;
				return;
			}

			if (pause_frames)
			{
				for (n = 0; pause_frames[n]; n++)
				{
					if (ent->client->ps.gunframe == pause_frames[n])
					{
						if (rand()&15)
							return;
					}
				}
			}

			// SKWiD MOD
			if (current_weapon_index == pr_index)
			{
				if ( ent->client->ps.gunframe == 35 )
					gi.sound (ent, CHAN_WEAPON, gi.soundindex(PLASMA_SOUND_VENT), 1, ATTN_NORM, 0 );
			}

			ent->client->ps.gunframe++;
			return;
		}
	}

	if (ent->client->weaponstate == WEAPON_FIRING)
	{
		for (n = 0; fire_frames[n]; n++)
		{
			if (ent->client->ps.gunframe == fire_frames[n])
			{
				// FIXME - double should use different sound
				if (ent->client->quad_framenum > level.framenum)
					gi.sound (ent, CHAN_ITEM, gi.soundindex("items/damage3.wav"), 1, ATTN_NORM, 0);
				else if (ent->client->double_framenum > level.framenum)
					gi.sound (ent, CHAN_ITEM, gi.soundindex("misc/ddamage3.wav"), 1, ATTN_NORM, 0);
				if (ent->client->quadfire_framenum > level.framenum)
					gi.sound (ent, CHAN_ITEM, gi.soundindex("items/quadfire3.wav"), 1, ATTN_NORM, 0);
				if (ent->client->latency > 0)
				{	// simulate lag
					int i;
					vec3_t	oldorg, oldangles;

					// find the best lag_trail location to use
					i = (int) (ent->client->latency/100);
					if (i > 9)
						i = 9;

					VectorCopy(ent->s.origin, oldorg);
					VectorCopy(ent->client->v_angle, oldangles);

					VectorCopy((*ent->client->lag_trail)[i], ent->s.origin);
					VectorCopy((*ent->client->lag_angles)[i], ent->client->v_angle);
					gi.linkentity(ent);

// ZOID
					if ( !CTFApplyStrengthSound(ent) )
// ZOID
						if (ent->client->quad_framenum > level.framenum)
							gi.sound (ent, CHAN_ITEM, gi.soundindex("items/damage3.wav"), 1, ATTN_NORM, 0);
// ZOID
					CTFApplyHasteSound(ent);
// ZOID

// AJ - end of safety as firing...
					if (ent->client->safety_mode)
					{
						ent->takedamage = DAMAGE_YES;
						ent->client->safety_mode = false;
					//	if (!ent->bot_client)
					//		gi.centerprintf(ent, "End of safety.");
						ent->client->ps.stats[STAT_LITHIUM_MODE] = 0;
					//	ent->s.effects &= 0xF7FFFFFF; // clear the yellow shell
						ent->s.effects &= ~EF_HALF_DAMAGE; // clear safety shell
					}
// end AJ

					fire (ent, ((ent->client->latched_buttons|ent->client->buttons) & BUTTON_ATTACK2));

					VectorCopy(oldorg, ent->s.origin);
					VectorCopy(oldangles, ent->client->v_angle);

					gi.linkentity(ent);

					break;
				}
				else
				{
// AJ - end of safety as firing...
					if (ent->client->safety_mode)
					{
						ent->takedamage = DAMAGE_YES;
						ent->client->safety_mode = false;
					//	if (!ent->bot_client)
					//		gi.centerprintf(ent, "End of safety.");
						ent->client->ps.stats[STAT_LITHIUM_MODE] = 0;
						ent->s.effects &= 0xF7FFFFFF; // clear the yellow shell
					}
// end AJ

// AJ - here are the missing CTF sounds!
					if (!CTFApplyStrengthSound(ent))
						if (ent->client->quad_framenum > level.framenum)
							gi.sound (ent, CHAN_ITEM, gi.soundindex("items/damage3.wav"), 1, ATTN_NORM, 0);
					CTFApplyHasteSound (ent);
// end AJ

					fire (ent, ((ent->client->latched_buttons|ent->client->buttons) & BUTTON_ATTACK2));
					break;
				}

			}
		}

		if (!fire_frames[n])
			ent->client->ps.gunframe++;

		if (ent->client->ps.gunframe == FRAME_IDLE_FIRST+1)
			ent->client->weaponstate = WEAPON_READY;
	}
}

// ZOID
void Weapon_Generic (edict_t *ent, int FRAME_ACTIVATE_LAST, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_DEACTIVATE_LAST, int *pause_frames, int *fire_frames, void (*fire)(edict_t *ent, qboolean altfire))
{
	int oldstate = ent->client->weaponstate;

	Weapon_Generic2 (ent, FRAME_ACTIVATE_LAST, FRAME_FIRE_LAST,
		FRAME_IDLE_LAST, FRAME_DEACTIVATE_LAST, pause_frames,
		fire_frames, fire);

	// run the weapon frame again if hasted
	if ( (Q_stricmp(ent->client->pers.weapon->pickup_name, "Grapple") == 0) &&
		(ent->client->weaponstate == WEAPON_FIRING) )
		return;

	if ( (CTFApplyHaste(ent) ||
		( (Q_stricmp(ent->client->pers.weapon->pickup_name, "Grapple") == 0) &&
		ent->client->weaponstate != WEAPON_FIRING) )
		&& (oldstate == ent->client->weaponstate) ) {
		Weapon_Generic2 (ent, FRAME_ACTIVATE_LAST, FRAME_FIRE_LAST,
			FRAME_IDLE_LAST, FRAME_DEACTIVATE_LAST, pause_frames,
			fire_frames, fire);
	}
}
// ZOID

/*
======================================================================

GRENADE

======================================================================
*/

void weapon_grenade_fire (edict_t *ent, qboolean held)
{
	vec3_t	offset;
	vec3_t	forward, right, up;
	vec3_t	start;
	int		damage = 125;
	float	timer;
	int		speed;
	float	radius;

	radius = damage+40;
	if (is_quad)
		damage *= 4;
	if (is_double)	//ScarFace
		damage *= 2;
//		damage *= damage_multiplier;		// PGM

	AngleVectors (ent->client->v_angle, forward, right, up);
	if (ent->client->pers.weapon->tag == AMMO_TESLA)
	{
	//	VectorSet (offset, 0, -12, ent->viewheight-26);
		VectorSet (offset, 0, -4, ent->viewheight-22);
	}
	else
	{
	//	VectorSet (offset, 8, 8, ent->viewheight-8);
		VectorSet (offset, 2, 6, ent->viewheight-14);
	}
	P_ProjectSource2 (ent, ent->s.origin, offset, forward, right, up, start);	// Knightmare- changed parms for aimfix

	timer = ent->client->grenade_time - level.time;
	speed = GRENADE_MINSPEED + (GRENADE_TIMER - timer) * ((GRENADE_MAXSPEED - GRENADE_MINSPEED) / GRENADE_TIMER);
	if (speed > GRENADE_MAXSPEED)
		speed = GRENADE_MAXSPEED;

//	fire_grenade2 (ent, start, forward, damage, speed, timer, radius, held);

// ============
// PGM
	switch(ent->client->pers.weapon->tag)
	{
		case AMMO_GRENADES:
			fire_grenade2 (ent, start, forward, damage, speed, timer, radius, held);
			break;
		case AMMO_TESLA:
			fire_tesla (ent, start, forward, 4, speed);
			break;
		default:
		//	fire_prox (ent, start, forward, 4, speed);
			fire_prox (ent, start, forward, (int)sk_prox_damage->value, damage_multiplier, speed, (int)sk_prox_health->value, sk_prox_life->value, sk_prox_radius->value);
			break;
	}
// PGM
// ============

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index]--;

	ent->client->grenade_time = level.time + 1.0;

	if (ent->deadflag || ent->s.modelindex != (MAX_MODELS-1)) // VWep animations screw up corpses, was 255
	{
		return;
	}

	if (ent->health <= 0)
		return;

	if (ent->client->ps.pmove.pm_flags & PMF_DUCKED)
	{
		ent->client->anim_priority = ANIM_ATTACK;
		ent->s.frame = FRAME_crattak1-1;
		ent->client->anim_end = FRAME_crattak3;
	}
	else
	{
		ent->client->anim_priority = ANIM_REVERSE;
		ent->s.frame = FRAME_wave08;
		ent->client->anim_end = FRAME_wave01;
	}
}
/*
void Weapon_Grenade (edict_t *ent)
{
	if ((ent->client->newweapon) && (ent->client->weaponstate == WEAPON_READY))
	{
		ChangeWeapon (ent);
		return;
	}

	if (ent->client->weaponstate == WEAPON_ACTIVATING)
	{
		ent->client->weaponstate = WEAPON_READY;
		ent->client->ps.gunframe = 16;
		return;
	}

	if (ent->client->weaponstate == WEAPON_READY)
	{
		if ( ((ent->client->latched_buttons|ent->client->buttons) & BUTTON_ATTACK) )
		{
			ent->client->latched_buttons &= ~BUTTON_ATTACK;
			if (ent->client->pers.inventory[ent->client->ammo_index])
			{
				ent->client->ps.gunframe = 1;
				ent->client->weaponstate = WEAPON_FIRING;
				ent->client->grenade_time = 0;
			}
			else
			{
				if (level.time >= ent->pain_debounce_time)
				{
					gi.sound (ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
					ent->pain_debounce_time = level.time + 1;
				}
				NoAmmoWeaponChange (ent);
			}
			return;
		}

		if ((ent->client->ps.gunframe == 29) || (ent->client->ps.gunframe == 34) || (ent->client->ps.gunframe == 39) || (ent->client->ps.gunframe == 48))
		{
			if (rand()&15)
				return;
		}

		if (++ent->client->ps.gunframe > 48)
			ent->client->ps.gunframe = 16;
		return;
	}

	if (ent->client->weaponstate == WEAPON_FIRING)
	{
		if (ent->client->ps.gunframe == 5)
			gi.sound (ent, CHAN_WEAPON, gi.soundindex("weapons/hgrena1b.wav"), 1, ATTN_NORM, 0);

		if (ent->client->ps.gunframe == 11)
		{
			if (!ent->client->grenade_time)
			{
				ent->client->grenade_time = level.time + GRENADE_TIMER + 0.2;
				ent->client->weapon_sound = gi.soundindex("weapons/hgrenc1b.wav");
			}

			// they waited too long, detonate it in their hand
			if (!ent->client->grenade_blew_up && level.time >= ent->client->grenade_time)
			{
				ent->client->weapon_sound = 0;
				weapon_grenade_fire (ent, true);
				ent->client->grenade_blew_up = true;
			}

			if (ent->client->buttons & BUTTON_ATTACK)
				return;

			if (ent->client->grenade_blew_up)
			{
				if (level.time >= ent->client->grenade_time)
				{
					ent->client->ps.gunframe = 15;
					ent->client->grenade_blew_up = false;
				}
				else
				{
					return;
				}
			}
		}

		if (ent->client->ps.gunframe == 12)
		{
			ent->client->weapon_sound = 0;
			weapon_grenade_fire (ent, false);
		}

		if ((ent->client->ps.gunframe == 15) && (level.time < ent->client->grenade_time))
			return;

		ent->client->ps.gunframe++;

		if (ent->client->ps.gunframe == 16)
		{
			ent->client->grenade_time = 0;
			ent->client->weaponstate = WEAPON_READY;
		}
	}
}
*/

#define FRAME_IDLE_FIRST		(FRAME_FIRE_LAST + 1)

//void Weapon_Generic (edict_t *ent, int FRAME_ACTIVATE_LAST, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_DEACTIVATE_LAST, int *pause_frames, int *fire_frames, void (*fire)(edict_t *ent))
//									15                      48						5						11					12				29,34,39,48
void Throw_Generic (edict_t *ent, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_THROW_SOUND,
					int FRAME_THROW_HOLD, int FRAME_THROW_FIRE, int *pause_frames, int EXPLODE,
					void (*fire)(edict_t *ent, qboolean held))
{
	int n;

	if ((ent->client->newweapon) && (ent->client->weaponstate == WEAPON_READY))
	{
		ChangeWeapon (ent);
		return;
	}

	if (ent->client->weaponstate == WEAPON_ACTIVATING)
	{
		ent->client->weaponstate = WEAPON_READY;
		ent->client->ps.gunframe = FRAME_IDLE_FIRST;
		return;
	}

	if (ent->client->weaponstate == WEAPON_READY)
	{
		if ( ((ent->client->latched_buttons|ent->client->buttons) & BUTTON_ATTACK) )
		{
			ent->client->latched_buttons &= ~BUTTON_ATTACK;
			if (ent->client->pers.inventory[ent->client->ammo_index])
			{
				ent->client->ps.gunframe = 1;
				ent->client->weaponstate = WEAPON_FIRING;
				ent->client->grenade_time = 0;
			}
			else
			{
				if (level.time >= ent->pain_debounce_time)
				{
					gi.sound (ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
					ent->pain_debounce_time = level.time + 1;
				}
				NoAmmoWeaponChange (ent);
			}
			return;
		}

		if (ent->client->ps.gunframe == FRAME_IDLE_LAST)
		{
			ent->client->ps.gunframe = FRAME_IDLE_FIRST;
			return;
		}

		if (pause_frames)
		{
			for (n = 0; pause_frames[n]; n++)
			{
				if (ent->client->ps.gunframe == pause_frames[n])
				{
					if (rand()&15)
						return;
				}
			}
		}

		ent->client->ps.gunframe++;
		return;
	}

	if (ent->client->weaponstate == WEAPON_FIRING)
	{
		if (ent->client->ps.gunframe == FRAME_THROW_SOUND)
			gi.sound (ent, CHAN_WEAPON, gi.soundindex("weapons/hgrena1b.wav"), 1, ATTN_NORM, 0);

		if (ent->client->ps.gunframe == FRAME_THROW_HOLD)
		{
			if (!ent->client->grenade_time)
			{
				ent->client->grenade_time = level.time + GRENADE_TIMER + 0.2;
				switch(ent->client->pers.weapon->tag)
				{
					case AMMO_GRENADES:
						ent->client->weapon_sound = gi.soundindex("weapons/hgrenc1b.wav");
						break;
				}
			}

			// they waited too long, detonate it in their hand
			if (EXPLODE && !ent->client->grenade_blew_up && level.time >= ent->client->grenade_time)
			{
				ent->client->weapon_sound = 0;
				fire (ent, true);
				ent->client->grenade_blew_up = true;
			}

			if (ent->client->buttons & BUTTON_ATTACK)
				return;

			if (ent->client->grenade_blew_up)
			{
				if (level.time >= ent->client->grenade_time)
				{
					ent->client->ps.gunframe = FRAME_FIRE_LAST;
					ent->client->grenade_blew_up = false;
				}
				else
				{
					return;
				}
			}
		}

		if (ent->client->ps.gunframe == FRAME_THROW_FIRE)
		{
			ent->client->weapon_sound = 0;
			fire (ent, true);
		}

		if ((ent->client->ps.gunframe == FRAME_FIRE_LAST) && (level.time < ent->client->grenade_time))
			return;

		ent->client->ps.gunframe++;

		if (ent->client->ps.gunframe == FRAME_IDLE_FIRST)
		{
			ent->client->grenade_time = 0;
			ent->client->weaponstate = WEAPON_READY;
		}
	}
}

//void Throw_Generic (edict_t *ent, int FRAME_FIRE_LAST, int FRAME_IDLE_LAST, int FRAME_THROW_SOUND,
//						int FRAME_THROW_HOLD, int FRAME_THROW_FIRE, int *pause_frames,
//						int EXPLOSION_TIME, void (*fire)(edict_t *ent))

void Weapon_Grenade (edict_t *ent)
{
	static int	pause_frames[]	= {29,34,39,48,0};

	if (PocketBotHandGrenadesBlocked ())
	{
		if (ent->client)
		{
			gitem_t	*blaster = FindItem ("Blaster");
			if (blaster)
				ent->client->newweapon = blaster;
		}
		return;
	}

	Throw_Generic (ent, 15, 48, 5, 11, 12, pause_frames, GRENADE_TIMER, weapon_grenade_fire);
}

void Weapon_Prox (edict_t *ent)
{
	static int	pause_frames[]	= {22, 29, 0};

	Throw_Generic (ent, 7, 27, 99, 2, 4, pause_frames, 0, weapon_grenade_fire);
}

void Weapon_Tesla (edict_t *ent)
{
	static int	pause_frames[]	= {21, 0};

	if ((ent->client->ps.gunframe > 1) && (ent->client->ps.gunframe < 9))
	{
		ent->client->ps.gunindex = gi.modelindex  ("models/weapons/v_tesla2/tris.md2");
	}
	else
	{
		ent->client->ps.gunindex = gi.modelindex  ("models/weapons/v_tesla/tris.md2");
	}

	Throw_Generic (ent, 8, 32, 99, 1, 2, pause_frames, 0, weapon_grenade_fire);
}



/*
======================================================================

GRENADE LAUNCHER

======================================================================
*/

void weapon_grenadelauncher_fire (edict_t *ent, qboolean altfire)
{
	vec3_t	offset;
	vec3_t	forward, right;
	vec3_t	start;
//	int		damage = 120;
	int		damage;			// PGM
	float	radius;
	int		multiplier = 1;

// =====
// PGM
	switch (ent->client->pers.weapon->tag)
	{
		case AMMO_PROX:
			damage = 90;
			break;
		default:
			damage = 120;
			break;
	}
// PGM
// =====

	radius = sk_grenade_radius->value;	// damage + 40
	if (is_quad) {
	//	damage *= 4;
		damage *= 4;		// pgm
		multiplier *= 4;
	}
	if (is_double) {	// ScarFace
		damage *= 2;
		multiplier *= 2;
	}

	VectorSet (offset, 8, 8, ent->viewheight-8);
	AngleVectors (ent->client->v_angle, forward, right, NULL);
	P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);	// Knightmare- changed parms for aimfix

	VectorScale (forward, -2, ent->client->kick_origin);
	ent->client->kick_angles[0] = -1;

//	fire_grenade (ent, start, forward, damage, 600, 2.5, radius);
// =====
// PGM
	switch (ent->client->pers.weapon->tag)
	{
		case AMMO_PROX:
		//	fire_prox (ent, start, forward, 4, 600);
			fire_prox (ent, start, forward, damage, multiplier, (int)sk_prox_speed->value, (int)sk_prox_health->value, sk_prox_life->value, sk_prox_radius->value);
			break;
		default:
			fire_grenade (ent, start, forward, damage, (int)sk_grenade_speed->value, 2.5, radius, altfire);
			break;
	}
// PGM
// =====

	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_GRENADE | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	ent->client->ps.gunframe++;

	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_GrenadeLauncher (edict_t *ent)
{
	static int	pause_frames[]	= {34, 51, 59, 0};
	static int	fire_frames[]	= {6, 0};

	Weapon_Generic (ent, 5, 16, 59, 64, pause_frames, fire_frames, weapon_grenadelauncher_fire);
	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 5, 16, 59, 64, pause_frames, fire_frames, weapon_grenadelauncher_fire);
}

//==========
//PGM
void Weapon_ProxLauncher (edict_t *ent)
{
	static int      pause_frames[]  = {34, 51, 59, 0};
	static int      fire_frames[]   = {6, 0};

	Weapon_Generic (ent, 5, 16, 59, 64, pause_frames, fire_frames, weapon_grenadelauncher_fire);
	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 5, 16, 59, 64, pause_frames, fire_frames, weapon_grenadelauncher_fire);
}
//PGM
//==========

/*
======================================================================

ROCKET

======================================================================
*/

void Weapon_RocketLauncher_Fire (edict_t *ent, qboolean altfire)
{
	vec3_t	offset, start;
	vec3_t	forward, right;
	int		damage;
	float	damage_radius;
	int		radius_damage;

	// AJ changed damage constant (100) and modifer (20) to cvars
	damage = sk_rocket_damage->value + (int)(random() * sk_rocket_damage2->value);
	// AJ changed constant (120) to cvar
	radius_damage = sk_rocket_rdamage->value;
	// AJ changed constant (120) to cvar
	damage_radius = sk_rocket_radius->value;

	if (is_quad)
	{
		damage *= 4;
		radius_damage *= 4;
	}

	if (is_double)	//ScarFace
	{
		damage *= 2;
		radius_damage *= 2;
	}
	AngleVectors (ent->client->v_angle, forward, right, NULL);

	VectorScale (forward, -2, ent->client->kick_origin);
	ent->client->kick_angles[0] = -1;

	VectorSet (offset, 8, 8, ent->viewheight-8);
	P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);	// Knightmare- changed parms for aimfix

	// AJ changed constant 650 for cvar rocket_speed->value
	fire_rocket (ent, start, forward, damage, sk_rocket_speed->value, damage_radius, radius_damage);

	// send muzzle flash
	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
//	gi.WriteByte (MZ2_CHICK_ROCKET_1);
	gi.WriteByte (MZ_ROCKET | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	ent->client->ps.gunframe++;
	PlayerNoise (ent, start, PNOISE_WEAPON);

	if ( !((int)dmflags->value & DF_INFINITE_AMMO) )
		ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_RocketLauncher (edict_t *ent)
{
	static int	pause_frames[]	= {25, 33, 42, 50, 0};
	static int	fire_frames[]	= {5, 0};

	Weapon_Generic (ent, 4, 12, 50, 54, pause_frames, fire_frames, Weapon_RocketLauncher_Fire);

	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 4, 12, 50, 54, pause_frames, fire_frames, Weapon_RocketLauncher_Fire);
}


/*
======================================================================

BLASTER / HYPERBLASTER

======================================================================
*/

void Blaster_Fire (edict_t *ent, vec3_t g_offset, int damage, qboolean hyper, int effect, int color)
{
	vec3_t	forward, right;
	vec3_t	start;
	vec3_t	offset;
	int		muzzleflash;

	if (is_quad)
		damage *= 4;
	if (is_double)	//ScarFace
		damage *= 2;

	AngleVectors (ent->client->v_angle, forward, right, NULL);
	VectorSet (offset, 24, 8, ent->viewheight-8);
	VectorAdd (offset, g_offset, offset);
	P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);	// Knightmare- changed parms for aimfix

	VectorScale (forward, -2, ent->client->kick_origin);
	ent->client->kick_angles[0] = -1;

// AJ dupilciated fire_blaster so can separate hyperblaster/blaster speeds
// default speed is 1000 (changed to cvars)
	if (effect == EF_BLASTER)
		fire_blaster (ent, start, forward, damage, sk_blaster_speed->value, effect, hyper, color);
	else
		fire_blaster (ent, start, forward, damage, sk_hyperblaster_speed->value, effect, hyper, color);
// end AJ

	if (hyper)
	{
		// Knightmare- blaster colors
		if (color == BLASTER_GREEN)
	#ifdef KMQUAKE2_ENGINE_MOD
			muzzleflash = MZ_GREENHYPERBLASTER;
	#else
			muzzleflash = MZ_HYPERBLASTER;
	#endif
		else if (color == BLASTER_BLUE)
			muzzleflash = MZ_BLUEHYPERBLASTER;
	#ifdef KMQUAKE2_ENGINE_MOD
		else if (color == BLASTER_RED)
			muzzleflash = MZ_REDHYPERBLASTER;
	#endif
		else //standard orange
			muzzleflash = MZ_HYPERBLASTER;
	}
	else
	{
		// Knightmare- blaster colors
		if (color == BLASTER_GREEN)
			muzzleflash = MZ_BLASTER2;
		else if (color == BLASTER_BLUE)
	#ifdef KMQUAKE2_ENGINE_MOD
			muzzleflash = MZ_BLUEBLASTER;
	#else
			muzzleflash = MZ_BLASTER;
	#endif
	#ifdef KMQUAKE2_ENGINE_MOD
		else if (color == BLASTER_RED)
			muzzleflash = MZ_REDBLASTER;
	#endif
		else //standard orange
			muzzleflash = MZ_BLASTER;
	}

	// send muzzle flash
	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (muzzleflash | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	PlayerNoise(ent, start, PNOISE_WEAPON);
}


void Weapon_Blaster_Fire (edict_t *ent, qboolean altfire)
{
	int		damage;
	int		effect;
	int		color;

	if (deathmatch->value)
// AJ - changed damage constant (15) to cvar
		damage = sk_blaster_damage->value;
	else
		damage = 10;

	// select color
	color = (int)sk_blaster_color->value;
	// blaster_color could be any other value, so clamp it
	if ( ((int)sk_blaster_color->value < 1) || ((int)sk_blaster_color->value > 4) )
		color = BLASTER_ORANGE;
	// CTF color override
	if ( (int)ctf->value && (int)ctf_blastercolors->value && ent->client )
		color = (5 - ent->client->resp.ctf_team);
#ifndef KMQUAKE2_ENGINE_MOD
	if (color == BLASTER_RED) color = BLASTER_ORANGE;
#endif

	if (color == BLASTER_GREEN)
		effect = (EF_BLASTER|EF_TRACKER);
	else if (color == BLASTER_BLUE)
#ifdef KMQUAKE2_ENGINE_MOD
		effect = EF_BLASTER|EF_BLUEHYPERBLASTER;
#else
		effect = EF_BLUEHYPERBLASTER;
#endif
	else if (color == BLASTER_RED)
		effect = EF_BLASTER|EF_IONRIPPER;
	else // standard orange
		effect = EF_BLASTER;

	Blaster_Fire (ent, vec3_origin, damage, false, effect, color);
	ent->client->ps.gunframe++;
}

void Weapon_Blaster (edict_t *ent)
{
	static int	pause_frames[]	= {19, 32, 0};
	static int	fire_frames[]	= {5, 0};

	Weapon_Generic (ent, 4, 8, 52, 55, pause_frames, fire_frames, Weapon_Blaster_Fire);

		// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 4, 8, 52, 55, pause_frames, fire_frames, Weapon_Blaster_Fire);

}


void Weapon_HyperBlaster_Fire (edict_t *ent, qboolean altfire)
{
	float	rotation;
	vec3_t	offset;
	int		effect;
	int		damage;
	int		color;

	ent->client->weapon_sound = gi.soundindex("weapons/hyprbl1a.wav");

	if (!(ent->client->buttons & BUTTON_ATTACK))
	{
		ent->client->ps.gunframe++;
	}
	else
	{
		if (! ent->client->pers.inventory[ent->client->ammo_index] )
		{
			if (level.time >= ent->pain_debounce_time)
			{
				gi.sound (ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
				ent->pain_debounce_time = level.time + 1;
			}
			NoAmmoWeaponChange (ent);
		}
		else
		{
			rotation = (ent->client->ps.gunframe - 5) * 2*M_PI/6;
			offset[0] = -4 * sin(rotation);
			offset[1] = 0;
			offset[2] = 4 * cos(rotation);

			// Knightmare- select color
			color = (int)sk_hyperblaster_color->value;
			// hyperblaster_color could be any other value, so clamp it
			if ( ((int)sk_hyperblaster_color->value < 1) || ((int)sk_hyperblaster_color->value > 4) )
				color = BLASTER_ORANGE;
			// CTF color override
			if ( (int)ctf->value && (int)ctf_blastercolors->value && ent->client )
				color = 5-ent->client->resp.ctf_team;
		#ifndef KMQUAKE2_ENGINE_MOD
			if (color == BLASTER_RED) color = BLASTER_ORANGE;
		#endif

			if ((ent->client->ps.gunframe == 6) || (ent->client->ps.gunframe == 9))
			{
				// Knightmare- blaster colors
				if (color == BLASTER_GREEN)
					effect = (EF_HYPERBLASTER|EF_TRACKER);
				else if (color == BLASTER_BLUE)
					effect = EF_BLUEHYPERBLASTER;
				else if (color == BLASTER_RED)
					effect = EF_HYPERBLASTER|EF_IONRIPPER;
				else // standard orange
					effect = EF_HYPERBLASTER;
			}
			else
				effect = 0;
			if (deathmatch->value)
// AJ - changed damage constant from 15 to a cvar
				damage = sk_hyperblaster_damage->value;
			else
				damage = 20;
			Blaster_Fire (ent, offset, damage, true, effect, color);
			if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
				ent->client->pers.inventory[ent->client->ammo_index]--;
		}

		ent->client->ps.gunframe++;
		if (ent->client->ps.gunframe == 12 && ent->client->pers.inventory[ent->client->ammo_index])
			ent->client->ps.gunframe = 6;
	}

	if (ent->client->ps.gunframe == 12)
	{
		gi.sound (ent, CHAN_AUTO, gi.soundindex("weapons/hyprbd1a.wav"), 1, ATTN_NORM, 0);
		ent->client->weapon_sound = 0;
	}

}

void Weapon_HyperBlaster (edict_t *ent)
{
	static int	pause_frames[]	= {0};
	static int	fire_frames[]	= {6, 7, 8, 9, 10, 11, 0};

	Weapon_Generic (ent, 5, 20, 49, 53, pause_frames, fire_frames, Weapon_HyperBlaster_Fire);

	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 5, 20, 49, 53, pause_frames, fire_frames, Weapon_HyperBlaster_Fire);

}

/*
======================================================================

MACHINEGUN / CHAINGUN

======================================================================
*/

void Machinegun_Fire (edict_t *ent, qboolean altfire)
{
	int	i;
	vec3_t		start;
	vec3_t		forward, right;
	vec3_t		angles;
// AJ changed default damage constant (8) to cvar
	int			damage = sk_machinegun_damage->value;
	int			kick = 2;
	vec3_t		offset;

	if (!(ent->client->buttons & BUTTON_ATTACK))
	{
		ent->client->machinegun_shots = 0;
		ent->client->ps.gunframe++;
		return;
	}

	if (ent->client->ps.gunframe == 5)
		ent->client->ps.gunframe = 4;
	else
		ent->client->ps.gunframe = 5;

	if (ent->client->pers.inventory[ent->client->ammo_index] < 1)
	{
		ent->client->ps.gunframe = 6;
		if (level.time >= ent->pain_debounce_time)
		{
			gi.sound (ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
			ent->pain_debounce_time = level.time + 1;
		}
		NoAmmoWeaponChange (ent);
		return;
	}

	if (is_quad)
	{
		damage *= 4;
		kick *= 4;
	}
	if (is_double)	//ScarFace
	{
		damage *= 2;
		kick *= 2;
	}
	for (i=1 ; i<3 ; i++)
	{
		ent->client->kick_origin[i] = crandom() * 0.35;
		ent->client->kick_angles[i] = crandom() * 0.7;
	}
	ent->client->kick_origin[0] = crandom() * 0.35;
	ent->client->kick_angles[0] = ent->client->machinegun_shots * -1.5;

	// raise the gun as it is firing
	if (!deathmatch->value)
	{
		ent->client->machinegun_shots++;
		if (ent->client->machinegun_shots > 9)
			ent->client->machinegun_shots = 9;
	}

	// get start / end positions
	VectorAdd (ent->client->v_angle, ent->client->kick_angles, angles);
	AngleVectors (angles, forward, right, NULL);
	VectorSet (offset, 0, 8, ent->viewheight-8);
	P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);	// Knightmare- changed parms for aimfix
// AJ changed h/vspread constants to cvar's
	fire_bullet (ent, start, forward, damage, kick, sk_machinegun_hspread->value, sk_machinegun_vspread->value, MOD_MACHINEGUN);

	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_MACHINEGUN | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_Machinegun (edict_t *ent)
{
	static int	pause_frames[]	= {23, 45, 0};
	static int	fire_frames[]	= {4, 5, 0};

	Weapon_Generic (ent, 3, 5, 45, 49, pause_frames, fire_frames, Machinegun_Fire);

	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 3, 5, 45, 49, pause_frames, fire_frames, Machinegun_Fire);
}

void Chaingun_Fire (edict_t *ent, qboolean altfire)
{
	int			i;
	int			shots;
	vec3_t		start;
	vec3_t		forward, right, up;
	float		r, u;
	vec3_t		offset;
	int			damage;
	int			kick = 2;

	if (deathmatch->value)
// AJ - changed default damage constant to cvar
		damage = sk_chaingun_damage->value;
	else
		damage = 8;

	if (ent->client->ps.gunframe == 5)
		gi.sound (ent, CHAN_AUTO, gi.soundindex("weapons/chngnu1a.wav"), 1, ATTN_IDLE, 0);
	//stop firing if they released the trigger
	if ((ent->client->ps.gunframe == 14) && !(ent->client->buttons & BUTTON_ATTACK))
	{
		ent->client->ps.gunframe = 32;
		ent->client->weapon_sound = 0;
		return;
	}
	//loop back to start of full spin frames
	else if ((ent->client->ps.gunframe == 21) && (ent->client->buttons & BUTTON_ATTACK)
		&& ent->client->pers.inventory[ent->client->ammo_index])
	{
		ent->client->ps.gunframe = 15;
	}
	else
	{
		ent->client->ps.gunframe++;
	}
	//stop firing if on end frames and play wind down sound
	if (ent->client->ps.gunframe == 22)
	{
		ent->client->weapon_sound = 0;
		gi.sound (ent, CHAN_AUTO, gi.soundindex("weapons/chngnd1a.wav"), 1, ATTN_IDLE, 0);
	}
	else //play rotating sound
	{
		ent->client->weapon_sound = gi.soundindex("weapons/chngnl1a.wav");
	}

	if (ent->client->ps.gunframe <= 9) //1 shot per frame on wind up
		shots = 1;
	else if (ent->client->ps.gunframe <= 14)
	{  //2 rounds per frame on frames 10 thru 14
		if (ent->client->buttons & BUTTON_ATTACK)
			shots = 2;
		else //one shot per frame if trigger released
			shots = 1;
	}
	else //3 rounds per frame on frames 15 thru 20
		shots = 3;
	//if at end of ammo supply, only fire the remaining 1 or 2 bullets
	if (ent->client->pers.inventory[ent->client->ammo_index] < shots)
		shots = ent->client->pers.inventory[ent->client->ammo_index];
	//check for no ammo
	if (!shots)
	{
		if (level.time >= ent->pain_debounce_time)
		{
			gi.sound (ent, CHAN_VOICE, gi.soundindex("weapons/noammo.wav"), 1, ATTN_NORM, 0);
			ent->pain_debounce_time = level.time + 1;
		}
		NoAmmoWeaponChange (ent);
		return;
	}

	if (is_quad)
	{
		damage *= 4;
		kick *= 4;
	}
	if (is_double)	//ScarFace
	{
		damage *= 2;
		kick *= 2;
	}
	for (i=0 ; i<3 ; i++)
	{
		ent->client->kick_origin[i] = crandom() * 0.35;
		ent->client->kick_angles[i] = crandom() * 0.7;
	}

	for (i=0 ; i<shots ; i++)
	{
		// get start / end positions
		AngleVectors (ent->client->v_angle, forward, right, up);
		r = 7 + crandom()*4;
		u = crandom()*4;
		VectorSet (offset, 0, r, u + ent->viewheight-8);
		P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);	// Knightmare- changed parms for aimfix

// AJ changed h/vspread constants to cvar's
		fire_bullet (ent, start, forward, damage, kick, sk_chaingun_hspread->value, sk_chaingun_vspread->value, MOD_CHAINGUN);
	}

	// send muzzle flash
	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte ((MZ_CHAINGUN1 + shots - 1) | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index] -= shots;
}


void Weapon_Chaingun (edict_t *ent)
{
	static int	pause_frames[]	= {38, 43, 51, 61, 0};
	static int	fire_frames[]	= {5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 0};

	Weapon_Generic (ent, 4, 31, 61, 64, pause_frames, fire_frames, Chaingun_Fire);

	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 4, 31, 61, 64, pause_frames, fire_frames, Chaingun_Fire);
}


/*
======================================================================

SHOTGUN / SUPERSHOTGUN

======================================================================
*/

void weapon_shotgun_fire (edict_t *ent, qboolean altfire)
{
	vec3_t		start;
	vec3_t		forward, right;
	vec3_t		offset;
// AJ changed default damage from constant (4) to cvar
	int			damage = sk_shotgun_damage->value;
	int			kick = 8;

	if (ent->client->ps.gunframe == 9)
	{
		ent->client->ps.gunframe++;
		return;
	}

	AngleVectors (ent->client->v_angle, forward, right, NULL);

	VectorScale (forward, -2, ent->client->kick_origin);
	ent->client->kick_angles[0] = -2;

	VectorSet (offset, 0, 8,  ent->viewheight-8);
	P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);	// Knightmare- changed parms for aimfix

	if (is_quad)
	{
		damage *= 4;
		kick *= 4;
	}
	if (is_double)	//ScarFace
	{
		damage *= 2;
		kick *= 2;
	}

	if (deathmatch->value)
// AJ changed h/vspread constants (500) and count constant to cvars
		fire_shotgun (ent, start, forward, damage, kick, sk_shotgun_hspread->value, sk_shotgun_vspread->value, sk_shotgun_count->value, MOD_SHOTGUN);
	else
		fire_shotgun (ent, start, forward, damage, kick, 500, 500, DEFAULT_SHOTGUN_COUNT, MOD_SHOTGUN);

	// send muzzle flash
	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_SHOTGUN | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	ent->client->ps.gunframe++;
	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index]--;
}

void Weapon_Shotgun (edict_t *ent)
{
	static int	pause_frames[]	= {22, 28, 34, 0};
	static int	fire_frames[]	= {8, 9, 0};

	Weapon_Generic (ent, 7, 18, 36, 39, pause_frames, fire_frames, weapon_shotgun_fire);

	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 7, 18, 36, 39, pause_frames, fire_frames, weapon_shotgun_fire);
}


void weapon_supershotgun_fire (edict_t *ent, qboolean altfire)
{
	vec3_t		start;
	vec3_t		forward, right;
	vec3_t		offset;
	vec3_t		v;
// AJ - changed damage constant (6) to cvar
	int			damage = sk_sshotgun_damage->value;
	int			kick = 12;

	AngleVectors (ent->client->v_angle, forward, right, NULL);

	VectorScale (forward, -2, ent->client->kick_origin);
	ent->client->kick_angles[0] = -2;

	VectorSet (offset, 0, 8,  ent->viewheight-8);
	P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);	// Knightmare- changed parms for aimfix

	if (is_quad)
	{
		damage *= 4;
		kick *= 4;
	}
	if (is_double)	//ScarFace
	{
		damage *= 2;
		kick *= 2;
	}
	v[PITCH] = ent->client->v_angle[PITCH];
	v[YAW]   = ent->client->v_angle[YAW] - 5;
	v[ROLL]  = ent->client->v_angle[ROLL];
	AngleVectors (v, forward, NULL, NULL);

	// from Yamagi Q2
	if (g_aimfix->value)
	{
		AngleVectors (v, forward, right, NULL);

		VectorScale (forward, -2, ent->client->kick_origin);
		ent->client->kick_angles[0] = -2;

		VectorSet (offset, 0, 8, ent->viewheight - 8);
		P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);
	}

	// from Yamagi Q2
	if (g_aimfix->value)
	{
		AngleVectors (v, forward, right, NULL);

		VectorScale (forward, -2, ent->client->kick_origin);
		ent->client->kick_angles[0] = -2;

		VectorSet (offset, 0, 8, ent->viewheight - 8);
		P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);
	}
// AJ - h/vspread and count constants change to cvar's
	fire_shotgun (ent, start, forward, damage, kick, sk_sshotgun_hspread->value, sk_sshotgun_vspread->value, sk_sshotgun_count->value/2, MOD_SSHOTGUN);

	v[YAW]   = ent->client->v_angle[YAW] + 5;
	AngleVectors (v, forward, NULL, NULL);

// AJ - h/vspread and count constants change to cvar's
	fire_shotgun (ent, start, forward, damage, kick, sk_sshotgun_hspread->value, sk_sshotgun_vspread->value, sk_sshotgun_count->value/2, MOD_SSHOTGUN);

	// send muzzle flash
	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_SSHOTGUN | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	ent->client->ps.gunframe++;
	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index] -= 2;
}

void Weapon_SuperShotgun (edict_t *ent)
{
	static int	pause_frames[]	= {29, 42, 57, 0};
	static int	fire_frames[]	= {7, 0};

	Weapon_Generic (ent, 6, 17, 57, 61, pause_frames, fire_frames, weapon_supershotgun_fire);

	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 6, 17, 57, 61, pause_frames, fire_frames, weapon_supershotgun_fire);
}



/*
======================================================================

RAILGUN

======================================================================
*/

void weapon_railgun_fire (edict_t *ent, qboolean altfire)
{
	vec3_t		start;
	vec3_t		forward, right;
	vec3_t		offset;
	int			damage;
	int			kick;
	int			red=20, green=48, blue=176;
	qboolean	useColor=false;

	if (deathmatch->value)
	{	// normal damage is too extreme in dm
// AJ changed damage constant (100) to cvar
		damage = sk_railgun_damage->value;
		kick = 200;
	}
	else
	{
		damage = 150;
		kick = 250;
	}

	if (is_quad)
	{
		damage *= 4;
		kick *= 4;
	}
	if (is_double)	//ScarFace
	{
		damage *= 2;
		kick *= 2;
	}

	// CTF color override
	if ( (int)ctf->value && (int)ctf_railcolors->value && ent->client )
	{
		useColor = true;
		if (ent->client->resp.ctf_team == CTF_TEAM1) {
			red = 176;	green = 20;	blue = 20;
		}
		else if (ent->client->resp.ctf_team == CTF_TEAM2) {
			red = 20;	green = 20;	blue = 176;
		}
		else if (ent->client->resp.ctf_team == CTF_TEAM3) {
			red = 20;	green = 176;	blue = 20;
		}
	}
	// custom client color
	else if ( ent->client && (ent->client->pers.color1[3] != 0) )
	{
		useColor = true;
		red = ent->client->pers.color1[0];
		green = ent->client->pers.color1[1];
		blue = ent->client->pers.color1[2];
	}

	AngleVectors (ent->client->v_angle, forward, right, NULL);

	VectorScale (forward, -3, ent->client->kick_origin);
	ent->client->kick_angles[0] = -3;

	VectorSet (offset, 0, 7,  ent->viewheight-8);
	P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);	// Knightmare- changed parms for aimfix
	fire_rail (ent, start, forward, damage, kick, useColor, red, green, blue);

	// send muzzle flash
	gi.WriteByte (svc_muzzleflash);
	gi.WriteShort (ent-g_edicts);
	gi.WriteByte (MZ_RAILGUN | is_silenced);
	gi.multicast (ent->s.origin, MULTICAST_PVS);

	ent->client->ps.gunframe++;
	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index]--;
}


void Weapon_Railgun (edict_t *ent)
{
	static int	pause_frames[]	= {56, 0};
	static int	fire_frames[]	= {4, 0};

	Weapon_Generic (ent, 3, 18, 56, 61, pause_frames, fire_frames, weapon_railgun_fire);

	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 3, 18, 56, 61, pause_frames, fire_frames, weapon_railgun_fire);

}


/*
======================================================================

BFG10K

======================================================================
*/

void weapon_bfg_fire (edict_t *ent, qboolean altfire)
{
	vec3_t	offset, start;
	vec3_t	forward, right;
	int		damage;
// AJ changed radius constant (1000) to cvar
	float	damage_radius = sk_bfg_radius->value;

	if (deathmatch->value)
// AJ changed damage constant (200) to cvar
		damage = sk_bfg_damage->value;
	else
		damage = 500;

	if (ent->client->ps.gunframe == 9)
	{
		// send muzzle flash
		gi.WriteByte (svc_muzzleflash);
		gi.WriteShort (ent-g_edicts);
		gi.WriteByte (MZ_BFG | is_silenced);
		gi.multicast (ent->s.origin, MULTICAST_PVS);

		ent->client->ps.gunframe++;

		PlayerNoise(ent, start, PNOISE_WEAPON);
		return;
	}

	// cells can go down during windup (from power armor hits), so
	// check again and abort firing if we don't have enough now
	if (ent->client->pers.inventory[ent->client->ammo_index] < 50)
	{
		ent->client->ps.gunframe++;
		return;
	}

	if (is_quad)
		damage *= 4;
	if (is_double)	//ScarFace
		damage *= 2;

	AngleVectors (ent->client->v_angle, forward, right, NULL);

	VectorScale (forward, -2, ent->client->kick_origin);

	// make a big pitch kick with an inverse fall
	ent->client->v_dmg_pitch = -40;
	ent->client->v_dmg_roll = crandom()*8;
	ent->client->v_dmg_time = level.time + DAMAGE_TIME;

	VectorSet (offset, 8, 8, ent->viewheight-8);
	P_ProjectSource (ent, ent->s.origin, offset, forward, right, start);	// Knightmare- changed parms for aimfix
//	fire_bfg (ent, start, forward, damage, 400, damage_radius);
	fire_bfg (ent, start, forward, damage, (int)sk_bfg_speed->value, damage_radius);

	ent->client->ps.gunframe++;

	PlayerNoise(ent, start, PNOISE_WEAPON);

	if (! ( (int)dmflags->value & DF_INFINITE_AMMO ) )
		ent->client->pers.inventory[ent->client->ammo_index] -= 50;
}

void Weapon_BFG (edict_t *ent)
{
	static int	pause_frames[]	= {39, 45, 50, 55, 0};
	static int	fire_frames[]	= {9, 17, 0};

	Weapon_Generic (ent, 8, 32, 55, 58, pause_frames, fire_frames, weapon_bfg_fire);

	// RAFAEL
	if (is_quadfire)
		Weapon_Generic (ent, 8, 32, 55, 58, pause_frames, fire_frames, weapon_bfg_fire);
}

//======================================================================

