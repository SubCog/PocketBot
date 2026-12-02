#include "g_local.h"
#include "pb_loadout.h"

#define PB_MAX_LOADOUT_MAPS		96
#define PB_MAX_LOADOUT_ITEMS	24

typedef struct
{
	char	classname[32];
	int		count;
} pb_loadout_item_t;

typedef struct
{
	char				map[32];
	int					health;
	int					carry;		/* -1 = inherit default; max bots entering this map */
	int					num_items;
	pb_loadout_item_t	items[PB_MAX_LOADOUT_ITEMS];
	/* -1 = this map does not override the global enemy cvars / [enemy] kit. */
	int					enemy_num;
	int					enemy_leash;
	int					enemy_lives;
	int					enemy_health;
	int					enemy_pickup;
	int					num_enemy_items;
	pb_loadout_item_t	enemy_items[PB_MAX_LOADOUT_ITEMS];
} pb_loadout_t;

static pb_loadout_t	pb_loadouts[PB_MAX_LOADOUT_MAPS];
static int			pb_loadout_count;
static int			pb_loadout_default = -1;
static pb_loadout_t	pb_global_enemy_kit;
static qboolean		pb_global_enemy_kit_set;
static cvar_t		*pb_loadout;
static cvar_t		*pb_carry_default;
static qboolean		pb_inventory_carry;

/* Kit the human entered this map with, used when pb_loadout is 0. */
static qboolean		pb_entry_saved;
static char			pb_entry_map[32];
static int			pb_entry_inventory[MAX_ITEMS];
static int			pb_entry_health;
static int			pb_entry_max_health;
static int			pb_entry_selected;
static gitem_t		*pb_entry_weapon;
static gitem_t		*pb_entry_lastweapon;

static pb_loadout_t *PocketBotLoadoutFind (const char *mapname);

void PocketBotMarkInventoryCarry (qboolean carry)
{
	pb_inventory_carry = carry;
}

static qboolean PocketBotClientIsHuman (gclient_t *client)
{
	int			n;
	edict_t		*ent;

	if (!client || !game.clients || !maxclients)
		return false;
	n = (int)(client - game.clients);
	if (n < 0 || n >= (int)maxclients->value)
		return false;
	ent = &g_edicts[n + 1];
	return ent->client == client && !ent->bot_client;
}

static void PocketBotSaveEntryKit (gclient_t *client)
{
	PocketBotNormalizeMapName (level.mapname, pb_entry_map, sizeof(pb_entry_map));
	memcpy (pb_entry_inventory, client->pers.inventory, sizeof(pb_entry_inventory));
	pb_entry_health = client->pers.health > 0 ? client->pers.health : 100;
	pb_entry_max_health = client->pers.max_health > 0 ? client->pers.max_health : 100;
	pb_entry_selected = client->pers.selected_item;
	pb_entry_weapon = client->pers.weapon;
	pb_entry_lastweapon = client->pers.lastweapon;
	pb_entry_saved = true;
}

static qboolean PocketBotEntryKitMatchesMap (void)
{
	char	map[32];

	if (!pb_entry_saved)
		return false;
	PocketBotNormalizeMapName (level.mapname, map, sizeof(map));
	return !Q_stricmp (pb_entry_map, map);
}

static void PocketBotRestoreEntryKit (gclient_t *client)
{
	memcpy (client->pers.inventory, pb_entry_inventory, sizeof(client->pers.inventory));
	client->pers.health = pb_entry_health;
	client->pers.max_health = pb_entry_max_health;
	client->pers.selected_item = pb_entry_selected;
	client->pers.weapon = pb_entry_weapon;
	client->pers.lastweapon = pb_entry_lastweapon ? pb_entry_lastweapon : pb_entry_weapon;
}

void PocketBotCaptureEntryKit (gclient_t *client)
{
	if (!client || !pb_loadout || pb_loadout->value)
		return;
	if (!PocketBotClientIsHuman (client))
		return;
	PocketBotSaveEntryKit (client);
}

qboolean PocketBotShouldKeepInventory (edict_t *ent)
{
	gclient_t	*client;
	int			n;

	if (!PocketBotsEnabled () || !pb_inventory_carry)
		return false;
	if (!ent || ent->bot_client || !ent->client)
		return false;

	client = ent->client;
	if (client->pers.health <= 0)
		return false;

	/* Alive map transfer: keep full kit if we still have a weapon or any item. */
	if (client->pers.weapon)
		return true;
	for (n = 0; n < MAX_ITEMS; n++)
	{
		if (client->pers.inventory[n] > 0)
			return true;
	}
	return false;
}

void PocketBotNormalizeMapName (const char *in, char *out, size_t outSize)
{
	char	*plus;
	char	*dollar;
	char	*dot;

	if (!out || outSize < 1)
		return;
	out[0] = 0;
	if (!in || !in[0])
		return;

	Com_strcpy (out, outSize, in);

	/* Unit exits look like eou1_.cin+*bunk1$start — keep the real map after +. */
	plus = strchr (out, '+');
	if (plus && plus[1])
		memmove (out, plus + 1, strlen (plus + 1) + 1);

	if (out[0] == '*')
		memmove (out, out + 1, strlen (out));

	dollar = strchr (out, '$');
	if (dollar)
		*dollar = 0;

	/* Strip cinematic / pic extensions if somehow left. */
	dot = strrchr (out, '.');
	if (dot && (!Q_stricmp (dot, ".cin") || !Q_stricmp (dot, ".roq") || !Q_stricmp (dot, ".pcx")))
		*dot = 0;
}

int PocketBotLoadoutCarryLimit (const char *mapname)
{
	pb_loadout_t	*lo;
	char			map[32];
	int				fallback;

	fallback = pb_carry_default ? (int)pb_carry_default->value : 16;
	if (fallback < 0)
		fallback = 0;

	PocketBotNormalizeMapName (mapname, map, sizeof(map));
	lo = PocketBotLoadoutFind (map);
	if (lo && lo->carry >= 0)
		return lo->carry;

	if (pb_loadout_default >= 0 && pb_loadouts[pb_loadout_default].carry >= 0)
		return pb_loadouts[pb_loadout_default].carry;

	return fallback;
}

static void PocketBotLoadoutClearKit (gclient_t *client)
{
	extern gitem_t	*item_shotgun, *item_hyperblaster, *item_supershotgun, *item_grenadelauncher;
	extern gitem_t	*item_chaingun, *item_railgun, *item_machinegun, *item_bfg10k;
	extern gitem_t	*item_rocketlauncher, *item_blaster;
	extern gitem_t	*item_shells, *item_bullets, *item_cells, *item_rockets, *item_slugs, *item_grenades;
	extern gitem_t	*item_ionripper, *item_phalanx, *item_etfrifle, *item_proxlauncher;
	extern gitem_t	*item_plasmabeam, *item_disruptor, *item_chainfist, *item_plasmarifle, *item_shockwave;
	extern gitem_t	*item_magslugs, *item_trap, *item_flechettes, *item_rounds;

	if (!item_shells)
		return;

	client->pers.inventory[ITEM_INDEX(item_shells)] = 0;
	client->pers.inventory[ITEM_INDEX(item_bullets)] = 0;
	client->pers.inventory[ITEM_INDEX(item_cells)] = 0;
	client->pers.inventory[ITEM_INDEX(item_rockets)] = 0;
	client->pers.inventory[ITEM_INDEX(item_slugs)] = 0;
	client->pers.inventory[ITEM_INDEX(item_grenades)] = 0;
	if (item_magslugs)
		client->pers.inventory[ITEM_INDEX(item_magslugs)] = 0;
	if (item_trap)
		client->pers.inventory[ITEM_INDEX(item_trap)] = 0;
	if (item_flechettes)
		client->pers.inventory[ITEM_INDEX(item_flechettes)] = 0;
	if (item_rounds)
		client->pers.inventory[ITEM_INDEX(item_rounds)] = 0;

	client->pers.inventory[ITEM_INDEX(item_blaster)] = 0;
	client->pers.inventory[ITEM_INDEX(item_shotgun)] = 0;
	client->pers.inventory[ITEM_INDEX(item_supershotgun)] = 0;
	client->pers.inventory[ITEM_INDEX(item_machinegun)] = 0;
	client->pers.inventory[ITEM_INDEX(item_chaingun)] = 0;
	client->pers.inventory[ITEM_INDEX(item_grenadelauncher)] = 0;
	client->pers.inventory[ITEM_INDEX(item_rocketlauncher)] = 0;
	client->pers.inventory[ITEM_INDEX(item_hyperblaster)] = 0;
	client->pers.inventory[ITEM_INDEX(item_railgun)] = 0;
	client->pers.inventory[ITEM_INDEX(item_bfg10k)] = 0;
	if (item_ionripper)
		client->pers.inventory[ITEM_INDEX(item_ionripper)] = 0;
	if (item_phalanx)
		client->pers.inventory[ITEM_INDEX(item_phalanx)] = 0;
	if (item_etfrifle)
		client->pers.inventory[ITEM_INDEX(item_etfrifle)] = 0;
	if (item_proxlauncher)
		client->pers.inventory[ITEM_INDEX(item_proxlauncher)] = 0;
	if (item_plasmabeam)
		client->pers.inventory[ITEM_INDEX(item_plasmabeam)] = 0;
	if (item_disruptor)
		client->pers.inventory[ITEM_INDEX(item_disruptor)] = 0;
	if (item_chainfist)
		client->pers.inventory[ITEM_INDEX(item_chainfist)] = 0;
	if (item_plasmarifle)
		client->pers.inventory[ITEM_INDEX(item_plasmarifle)] = 0;
	if (item_shockwave)
		client->pers.inventory[ITEM_INDEX(item_shockwave)] = 0;
}

static const char *PocketBotLoadoutResolveName (const char *token)
{
	if (!Q_stricmp (token, "blaster"))
		return "Blaster";
	if (!Q_stricmp (token, "shotgun"))
		return "Shotgun";
	if (!Q_stricmp (token, "sshotgun") || !Q_stricmp (token, "supershotgun") || !Q_stricmp (token, "super_shotgun"))
		return "Super Shotgun";
	if (!Q_stricmp (token, "machinegun") || !Q_stricmp (token, "mg"))
		return "Machinegun";
	if (!Q_stricmp (token, "chaingun") || !Q_stricmp (token, "cg"))
		return "Chaingun";
	if (!Q_stricmp (token, "gl") || !Q_stricmp (token, "grenadelauncher") || !Q_stricmp (token, "grenade_launcher"))
		return "Grenade Launcher";
	if (!Q_stricmp (token, "rl") || !Q_stricmp (token, "rocketlauncher") || !Q_stricmp (token, "rocket_launcher"))
		return "Rocket Launcher";
	if (!Q_stricmp (token, "hyperblaster") || !Q_stricmp (token, "hb"))
		return "HyperBlaster";
	if (!Q_stricmp (token, "railgun") || !Q_stricmp (token, "rail"))
		return "Railgun";
	if (!Q_stricmp (token, "bfg") || !Q_stricmp (token, "bfg10k"))
		return "BFG10K";
	if (!Q_stricmp (token, "shells"))
		return "Shells";
	if (!Q_stricmp (token, "bullets"))
		return "Bullets";
	if (!Q_stricmp (token, "cells"))
		return "Cells";
	if (!Q_stricmp (token, "rockets"))
		return "Rockets";
	if (!Q_stricmp (token, "slugs"))
		return "Slugs";
	if (!Q_stricmp (token, "grenades"))
		return "Grenades";
	if (!Q_stricmp (token, "jacket") || !Q_stricmp (token, "jacket_armor"))
		return "Jacket Armor";
	if (!Q_stricmp (token, "combat") || !Q_stricmp (token, "combat_armor"))
		return "Combat Armor";
	if (!Q_stricmp (token, "body") || !Q_stricmp (token, "body_armor"))
		return "Body Armor";
	return token;
}

static pb_loadout_t *PocketBotLoadoutFind (const char *mapname)
{
	int	i;

	if (!mapname || !mapname[0])
		return NULL;

	for (i = 0; i < pb_loadout_count; i++)
	{
		if (!Q_stricmp (pb_loadouts[i].map, mapname))
			return &pb_loadouts[i];
	}
	return NULL;
}

static void PocketBotInfAmmoClear (gclient_t *client)
{
	if (!client)
		return;
	memset (client->pers.pb_inf_ammo, 0, sizeof(client->pers.pb_inf_ammo));
}

static void PocketBotInfAmmoSet (gclient_t *client, int index, qboolean on)
{
	if (!client || index < 0 || index >= MAX_ITEMS)
		return;
	if (on)
		client->pers.pb_inf_ammo[index / 8] |= (byte)(1 << (index & 7));
	else
		client->pers.pb_inf_ammo[index / 8] &= (byte)~(1 << (index & 7));
}

static qboolean PocketBotInfAmmoGet (gclient_t *client, int index)
{
	if (!client || index < 0 || index >= MAX_ITEMS)
		return false;
	return (client->pers.pb_inf_ammo[index / 8] & (1 << (index & 7))) != 0;
}

void PocketBotRefreshInfiniteAmmo (edict_t *ent)
{
	gclient_t	*client;
	int			i;

	if (!ent || !ent->client || !ent->inuse)
		return;
	client = ent->client;

	if ((int)dmflags->value & DF_INFINITE_AMMO)
	{
		if (client->ammo_index > 0)
			client->pers.inventory[client->ammo_index] = 999;
		return;
	}

	for (i = 0; i < MAX_ITEMS; i++)
	{
		if (PocketBotInfAmmoGet (client, i))
			client->pers.inventory[i] = 999;
	}
}

static void PocketBotLoadoutAddItem (pb_loadout_t *lo, const char *name, int count, qboolean allow_zero)
{
	if (!lo || lo->num_items >= PB_MAX_LOADOUT_ITEMS || !name || !name[0])
		return;
	if (count < 0)
		count = 0;
	if (count < 1 && !allow_zero)
		count = 1;

	Com_strcpy (lo->items[lo->num_items].classname, sizeof(lo->items[0].classname), name);
	lo->items[lo->num_items].count = count;
	lo->num_items++;
}

static void PocketBotLoadoutAddEnemyItem (pb_loadout_t *lo, const char *name, int count, qboolean allow_zero)
{
	if (!lo || lo->num_enemy_items >= PB_MAX_LOADOUT_ITEMS || !name || !name[0])
		return;
	if (count < 0)
		count = 0;
	if (count < 1 && !allow_zero)
		count = 1;

	Com_strcpy (lo->enemy_items[lo->num_enemy_items].classname,
		sizeof(lo->enemy_items[0].classname), name);
	lo->enemy_items[lo->num_enemy_items].count = count;
	lo->num_enemy_items++;
}

static void PocketBotLoadoutResetEnemyFields (pb_loadout_t *lo)
{
	if (!lo)
		return;
	lo->enemy_num = -1;
	lo->enemy_leash = -1;
	lo->enemy_lives = -1;
	lo->enemy_health = -1;
	lo->enemy_pickup = -1;
	lo->num_enemy_items = 0;
}

void PocketBotLoadoutReload (void)
{
	char	path[MAX_OSPATH];
	char	line[256];
	FILE	*f;
	pb_loadout_t	*cur = NULL;
	char	*p;
	char	*tok;
	char	*val;

	pb_loadout_count = 0;
	pb_loadout_default = -1;
	pb_global_enemy_kit_set = false;
	memset (pb_loadouts, 0, sizeof(pb_loadouts));
	memset (&pb_global_enemy_kit, 0, sizeof(pb_global_enemy_kit));
	PocketBotLoadoutResetEnemyFields (&pb_global_enemy_kit);

	GameDirRelativePath ("loadouts.cfg", path, sizeof(path));
	f = fopen (path, "r");
	if (!f)
	{
		gi.dprintf ("PocketBot: loadouts.cfg not found (%s) — using blaster default\n", path);
		return;
	}

	while (fgets (line, sizeof(line), f))
	{
		p = line;
		while (*p == ' ' || *p == '\t')
			p++;
		if (*p == '#' || *p == ';' || *p == '\n' || *p == '\r' || !*p)
			continue;

		/* Strip trailing comments / newline */
		tok = strpbrk (p, "#;\r\n");
		if (tok)
			*tok = 0;
		while (*p && (p[strlen(p)-1] == ' ' || p[strlen(p)-1] == '\t'))
			p[strlen(p)-1] = 0;

		if (*p == '[')
		{
			char	*end;

			end = strchr (p, ']');
			if (!end || pb_loadout_count >= PB_MAX_LOADOUT_MAPS)
			{
				cur = NULL;
				continue;
			}
			*end = 0;
			/* [enemy] is the fallback hostile kit, not a map named enemy. */
			if (!Q_stricmp (p + 1, "enemy"))
			{
				cur = &pb_global_enemy_kit;
				memset (cur, 0, sizeof(*cur));
				Com_strcpy (cur->map, sizeof(cur->map), "enemy");
				cur->health = 100;
				cur->carry = -1;
				PocketBotLoadoutResetEnemyFields (cur);
				pb_global_enemy_kit_set = true;
				continue;
			}
			cur = &pb_loadouts[pb_loadout_count];
			memset (cur, 0, sizeof(*cur));
			Com_strcpy (cur->map, sizeof(cur->map), p + 1);
			cur->health = 100;
			cur->carry = -1;
			PocketBotLoadoutResetEnemyFields (cur);
			if (!Q_stricmp (cur->map, "default"))
				pb_loadout_default = pb_loadout_count;
			pb_loadout_count++;
			continue;
		}

		if (!cur)
			continue;

		tok = strtok (p, " \t");
		if (!tok)
			continue;
		val = strtok (NULL, " \t");

		if (!Q_stricmp (tok, "health"))
		{
			if (val)
				cur->health = atoi (val);
			continue;
		}

		if (!Q_stricmp (tok, "carry") || !Q_stricmp (tok, "max_bots") || !Q_stricmp (tok, "bots"))
		{
			if (val)
				cur->carry = atoi (val);
			if (cur->carry < 0)
				cur->carry = 0;
			continue;
		}

		if (!Q_stricmp (tok, "enemy"))
		{
			cur->enemy_num = val ? atoi (val) : 0;
			if (cur->enemy_num < 0)
				cur->enemy_num = 0;
			if (cur->enemy_num > 24)
				cur->enemy_num = 24;
			continue;
		}
		if (!Q_stricmp (tok, "enemy_leash"))
		{
			if (val)
			{
				cur->enemy_leash = atoi (val);
				if (cur->enemy_leash < 1)
					cur->enemy_leash = 1;
				if (cur->enemy_leash > 10)
					cur->enemy_leash = 10;
			}
			continue;
		}
		if (!Q_stricmp (tok, "enemy_lives"))
		{
			if (val)
			{
				cur->enemy_lives = atoi (val);
				if (cur->enemy_lives < 0)
					cur->enemy_lives = 0;
				if (cur->enemy_lives > 99)
					cur->enemy_lives = 99;
			}
			continue;
		}
		if (!Q_stricmp (tok, "enemy_health"))
		{
			if (val)
			{
				cur->enemy_health = atoi (val);
				if (cur->enemy_health < 0)
					cur->enemy_health = 0;
				if (cur->enemy_health > 9999)
					cur->enemy_health = 9999;
			}
			continue;
		}
		if (!Q_stricmp (tok, "enemy_pickup"))
		{
			if (val)
				cur->enemy_pickup = atoi (val) ? 1 : 0;
			continue;
		}
		if (!Q_stricmp (tok, "enemy_weapon") || !Q_stricmp (tok, "enemy_ammo")
			|| !Q_stricmp (tok, "enemy_item") || !Q_stricmp (tok, "enemy_armor"))
		{
			int			count = 1;
			const char	*resolved;
			char		*countTok;
			qboolean	ammo_line;

			if (!val)
				continue;
			countTok = strtok (NULL, " \t");
			if (countTok)
				count = atoi (countTok);
			ammo_line = !Q_stricmp (tok, "enemy_ammo");
			if (!ammo_line && count < 1)
				count = 1;
			resolved = PocketBotLoadoutResolveName (val);
			PocketBotLoadoutAddEnemyItem (cur, resolved, count, ammo_line);
			continue;
		}

		if (!Q_stricmp (tok, "weapon") || !Q_stricmp (tok, "ammo") || !Q_stricmp (tok, "item") || !Q_stricmp (tok, "armor"))
		{
			int			count = 1;
			const char	*resolved;
			char		*countTok;
			qboolean	ammo_line;

			if (!val)
				continue;
			countTok = strtok (NULL, " \t");
			if (countTok)
				count = atoi (countTok);
			ammo_line = !Q_stricmp (tok, "ammo");
			/* ammo 0 = unlimited; weapons/armor still need at least 1. */
			if (!ammo_line && count < 1)
				count = 1;
			resolved = PocketBotLoadoutResolveName (val);
			PocketBotLoadoutAddItem (cur, resolved, count, ammo_line);
			continue;
		}

		/* Shorthand: blaster / shells 25 (or shells 0 = unlimited) */
		{
			const char	*resolved = PocketBotLoadoutResolveName (tok);
			int			count = val ? atoi (val) : 1;
			qboolean	looks_ammo;

			looks_ammo = (!Q_stricmp (tok, "shells") || !Q_stricmp (tok, "bullets")
				|| !Q_stricmp (tok, "cells") || !Q_stricmp (tok, "rockets")
				|| !Q_stricmp (tok, "slugs") || !Q_stricmp (tok, "grenades"));
			if (!looks_ammo && count < 1)
				count = 1;
			PocketBotLoadoutAddItem (cur, resolved, count, looks_ammo);
		}
	}

	fclose (f);
	gi.dprintf ("PocketBot: loaded %d loadout entries from loadouts.cfg\n", pb_loadout_count);
}

void PocketBotLoadoutInit (void)
{
	pb_loadout = gi.cvar ("pb_loadout", "1", CVAR_ARCHIVE);
	pb_carry_default = gi.cvar ("pb_carry_default", "16", CVAR_ARCHIVE);
	pb_inventory_carry = false;
	pb_entry_saved = false;
	pb_entry_map[0] = 0;
	PocketBotLoadoutReload ();
}

static void PocketBotLoadoutGrant (gclient_t *client, pb_loadout_item_t *items, int num, const char *maplabel)
{
	gitem_t		*item;
	int			i;
	int			idx;
	qboolean	gave_weapon = false;

	if (!client || !items || num < 1)
		return;

	for (i = 0; i < num; i++)
	{
		item = FindItem (items[i].classname);
		if (!item)
			item = FindItemByClassname (items[i].classname);
		if (!item)
		{
			gi.dprintf ("PocketBot loadout: unknown item '%s' for %s\n",
				items[i].classname, maplabel ? maplabel : "kit");
			continue;
		}
		idx = ITEM_INDEX(item);
		/* ammo count 0 => unlimited (refreshed each frame). */
		if ((item->flags & IT_AMMO) && items[i].count == 0)
		{
			PocketBotInfAmmoSet (client, idx, true);
			client->pers.inventory[idx] = 999;
		}
		else
			client->pers.inventory[idx] = items[i].count;
		if (item->flags & IT_WEAPON)
			gave_weapon = true;
	}

	if (!gave_weapon)
	{
		item = FindItem ("Blaster");
		if (item)
			client->pers.inventory[ITEM_INDEX(item)] = 1;
	}

	/* Weapons without ammo can't be selected (Use_Weapon: "No shells for Shotgun").
	   If the loadout checked a gun but not its ammo, grant a starter pack so the
	   kit is actually usable — map pickups are unrelated. */
	{
		gitem_t	*weap;
		gitem_t	*ammo;
		int		ammo_idx;
		int		starter;

		for (i = 1; i < game.num_items; i++)
		{
			weap = itemlist + i;
			if (!(weap->flags & IT_WEAPON))
				continue;
			if (!client->pers.inventory[i])
				continue;
			if (!weap->ammo || !weap->ammo[0])
				continue;
			ammo = FindItem (weap->ammo);
			if (!ammo)
				continue;
			ammo_idx = ITEM_INDEX(ammo);
			if (client->pers.inventory[ammo_idx] > 0)
				continue;
			if (PocketBotInfAmmoGet (client, ammo_idx))
				continue;
			if (!Q_stricmp (ammo->pickup_name, "Shells"))
				starter = 25;
			else if (!Q_stricmp (ammo->pickup_name, "Bullets"))
				starter = 50;
			else if (!Q_stricmp (ammo->pickup_name, "Cells"))
				starter = 50;
			else if (!Q_stricmp (ammo->pickup_name, "Rockets"))
				starter = 10;
			else if (!Q_stricmp (ammo->pickup_name, "Slugs"))
				starter = 10;
			else if (!Q_stricmp (ammo->pickup_name, "Grenades"))
				starter = 5;
			else
				starter = weap->quantity > 0 ? weap->quantity * 10 : 10;
			if (starter < 1)
				starter = 1;
			client->pers.inventory[ammo_idx] = starter;
		}
	}
}

void PocketBotApplyLoadout (gclient_t *client)
{
	pb_loadout_t	*lo;
	gitem_t			*item;

	if (!client)
		return;

	PocketBotLoadoutClearKit (client);
	PocketBotInfAmmoClear (client);

	if (!pb_loadout || !pb_loadout->value)
	{
		/* Stock rules: death on this map restores the kit you entered with.
		   A new map with nothing carried starts on the blaster. */
		if (PocketBotClientIsHuman (client) && PocketBotEntryKitMatchesMap ())
		{
			PocketBotRestoreEntryKit (client);
			return;
		}
		item = FindItem ("Blaster");
		if (item)
		{
			client->pers.inventory[ITEM_INDEX(item)] = 1;
			client->pers.weapon = item;
			client->pers.lastweapon = item;
			client->pers.selected_item = ITEM_INDEX(item);
		}
		client->pers.health = 100;
		if (PocketBotClientIsHuman (client))
			PocketBotSaveEntryKit (client);
		return;
	}

	lo = PocketBotLoadoutFind (level.mapname);
	if (!lo && pb_loadout_default >= 0)
		lo = &pb_loadouts[pb_loadout_default];

	if (!lo)
	{
		item = FindItem ("Blaster");
		if (item)
		{
			client->pers.inventory[ITEM_INDEX(item)] = 1;
			client->pers.weapon = item;
			client->pers.lastweapon = item;
			client->pers.selected_item = ITEM_INDEX(item);
		}
		client->pers.health = 100;
		return;
	}

	client->pers.health = lo->health > 0 ? lo->health : 100;
	PocketBotLoadoutGrant (client, lo->items, lo->num_items, lo->map);

	/* Selected weapon left to lithium_choosestartweap / best available. */
	item = FindItem ("Blaster");
	if (item && client->pers.inventory[ITEM_INDEX(item)])
	{
		client->pers.weapon = item;
		client->pers.lastweapon = item;
		client->pers.selected_item = ITEM_INDEX(item);
	}
}

static pb_loadout_t *PocketBotCurrentMapLoadout (void)
{
	if (!level.mapname[0])
		return NULL;
	return PocketBotLoadoutFind (level.mapname);
}

int PocketBotLoadoutMapEnemyCount (void)
{
	pb_loadout_t	*lo;

	lo = PocketBotCurrentMapLoadout ();
	if (!lo)
		return -1;
	return lo->enemy_num;
}

int PocketBotLoadoutMapEnemyLeash (void)
{
	pb_loadout_t	*lo;

	lo = PocketBotCurrentMapLoadout ();
	if (!lo)
		return -1;
	return lo->enemy_leash;
}

int PocketBotLoadoutMapEnemyLives (void)
{
	pb_loadout_t	*lo;

	lo = PocketBotCurrentMapLoadout ();
	if (!lo)
		return -1;
	return lo->enemy_lives;
}

int PocketBotLoadoutMapEnemyHealth (void)
{
	pb_loadout_t	*lo;

	lo = PocketBotCurrentMapLoadout ();
	if (!lo)
		return -1;
	return lo->enemy_health;
}

int PocketBotLoadoutMapEnemyPickup (void)
{
	pb_loadout_t	*lo;

	lo = PocketBotCurrentMapLoadout ();
	if (!lo)
		return -1;
	return lo->enemy_pickup;
}

void lithium_choosestartweap (edict_t *ent);

void PocketBotApplyEnemyLoadout (edict_t *ent)
{
	pb_loadout_t	*maplo;
	pb_loadout_t	*kit = NULL;

	if (!ent || !ent->client)
		return;

	maplo = PocketBotCurrentMapLoadout ();
	if (maplo && maplo->num_enemy_items > 0)
		kit = maplo;
	else if (pb_global_enemy_kit_set && pb_global_enemy_kit.num_items > 0)
		kit = &pb_global_enemy_kit;
	if (!kit)
		return;

	PocketBotLoadoutClearKit (ent->client);
	PocketBotInfAmmoClear (ent->client);
	if (kit == maplo)
		PocketBotLoadoutGrant (ent->client, maplo->enemy_items, maplo->num_enemy_items, maplo->map);
	else
		PocketBotLoadoutGrant (ent->client, kit->items, kit->num_items, "enemy");
	lithium_choosestartweap (ent);
}
