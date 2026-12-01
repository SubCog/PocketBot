/*
===========================================================================
Copyright (C) 1997-2001 Id Software, Inc.

This file is part of Quake 2 source code.

Quake 2 source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake 2 source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake 2 source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// cmodel.c -- model loading

#include "qcommon.h"
#include "cmodel.h"

//=======================================================================

int				checkcount;

char			map_name[MAX_QPATH];

int				numbrushsides;
cbrushside_t	map_brushsides[MAX_MAP_BRUSHSIDES];

int				numtexinfo;
mapsurface_t	map_surfaces[MAX_MAP_TEXINFO];

int				numplanes;
cplane_t		map_planes[MAX_MAP_PLANES+6];		// extra for box hull

int				numnodes;
cnode_t			map_nodes[MAX_MAP_NODES+6];		// extra for box hull

int				numleafs = 1;	// allow leaf funcs to be called without a map
cleaf_t			map_leafs[MAX_MAP_LEAFS];
int				emptyleaf, solidleaf;

int				numleafbrushes;
unsigned short	map_leafbrushes[MAX_MAP_LEAFBRUSHES];	// change to int

int				numcmodels;
cmodel_t		map_cmodels[MAX_MAP_MODELS];

int				numbrushes;
cbrush_t		map_brushes[MAX_MAP_BRUSHES];

int				numvisibility;
byte			map_visibility[MAX_MAP_VISIBILITY];
dvis_t			*map_vis = (dvis_t *)map_visibility;

int				numentitychars;
char			map_entitystring[MAX_MAP_ENTSTRING];

int				numareas = 1;
carea_t			map_areas[MAX_MAP_AREAS];

int				numareaportals;
dareaportal_t	map_areaportals[MAX_MAP_AREAPORTALS];

int				numclusters = 1;

mapsurface_t	nullsurface;

int				floodvalid;

qboolean		portalopen[MAX_MAP_AREAPORTALS];

cvar_t			*map_noareas;
cvar_t			*map_uses_dk_flags;		// Knightmare added
cvar_t			*map_remap_dk_flags;	// Knightmare added

int				c_pointcontents;
int				c_traces, c_brush_traces;

int				map_bspVersion;				// Knightmare added

int				numWorldEpairs = 0;			// Knightmare added
epair_t			*map_worldEpairs = NULL;	// Knightmare added

/*
===============================================================================

	MAP LOADING

===============================================================================
*/

byte	*cmod_base;

/*
=================
CMod_LoadSubmodels
=================
*/
void CMod_LoadSubmodels (lump_t *l)
{
	dmodel_t	*in;
	cmodel_t	*out;
	int			i, j, count;

	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count < 1)
		Com_Error (ERR_DROP, "Map with no models");
	if (count > MAX_MAP_MODELS)
		Com_Error (ERR_DROP, "Map has too many models");

	numcmodels = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		out = &map_cmodels[i];

		for (j = 0; j < 3; j++)
		{	// spread the mins / maxs by a pixel
			out->mins[j] = LittleFloat (in->mins[j]) - 1;
			out->maxs[j] = LittleFloat (in->maxs[j]) + 1;
			out->origin[j] = LittleFloat (in->origin[j]);
		}
		out->headnode = LittleLong (in->headnode);
	}
}


#ifdef DK_BSP_SUPPORT
/*
=================
CMod_Remap_DK_SurfFlags
=================
*/
int CMod_Remap_DK_SurfFlags (int oldFlags)
{
	int	retFlags = oldFlags, newFlags = 0;
	
	if (map_uses_dk_flags->integer < 1) {
		return retFlags;
	}
	
	// remap surface flags
	if (oldFlags & DK_SURF_FULLBRIGHT)
		newFlags |= SURF_NOLIGHTENV;
	if (oldFlags & DK_SURF_WOOD)
		newFlags |= SURF_WOOD;
	if (oldFlags & DK_SURF_METAL)
		newFlags |= SURF_METAL;
	if (oldFlags & DK_SURF_STONE)
		newFlags |= SURF_STANDARD;
	if (oldFlags & DK_SURF_ICE)
		newFlags |= SURF_ICE;
	if (oldFlags & DK_SURF_SNOW)
		newFlags |= SURF_SNOW;
	if (oldFlags & DK_SURF_SAND)
		newFlags |= SURF_SAND;
	if (oldFlags & DK_SURF_MIDTEXTURE)
		newFlags |= SURF_ALPHATEST;
	if (oldFlags & DK_SURF_FOGPLANE)
		newFlags |= SURF_FOGPLANE;
	retFlags &= ~MASK_DK_SURF;
	retFlags |= newFlags;
	
	return retFlags;
}
#endif	// DK_BSP_SUPPORT


/*
=================
CMod_LoadSurfaces
=================
*/
void CMod_LoadSurfaces (lump_t *l)
{
	texinfo_t		*in;
	mapsurface_t	*out;
	int				i, j, count;

	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);
	if (count < 1)
		Com_Error (ERR_DROP, "Map with no surfaces");
	if (count > MAX_MAP_TEXINFO)
		Com_Error (ERR_DROP, "Map has too many surfaces");

	numtexinfo = count;
	out = map_surfaces;

	for (i = 0; i < count; i++, in++, out++)
	{
		strncpy (out->c.name, in->texture, sizeof(out->c.name)-1);
		strncpy (out->rname, in->texture, sizeof(out->rname)-1);

		// remap flags for DK BSPs
#ifdef DK_BSP_SUPPORT
		if ( (map_bspVersion == DK_BSPVERSION) && (map_uses_dk_flags->integer >= 1) )
			out->c.flags = CMod_Remap_DK_SurfFlags(LittleLong (in->flags));
		else
#endif	// DK_BSP_SUPPORT
			out->c.flags = LittleLong (in->flags);
		out->c.value = LittleLong (in->value);
		// Knightmare- set default color (black)
		for (j = 0; j < 3; j++)
			out->c.color[j] = 0;
		out->c.color[3] = 255;
	}
}


#ifdef DK_BSP_SUPPORT
/*
=================
CMod_DK_LoadExtSurfInfo

Must be called after CMod_LoadSurfaces()!
=================
*/
void CMod_DK_LoadExtSurfInfo (lump_t *l)
{
	dk_dextsurfinfo_t	*in;
	mapsurface_t		*out;
	int					i;	//, count;

	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadExtSurfInfo: funny lump size");
//	count = l->filelen / sizeof(*in);

	out = map_surfaces;

//	for (i = 0; i < count; i++, in++, out++)
	for (i = 0; i < numtexinfo; i++, in++, out++)
	{
		out->c.color[0] = ( (int)LittleFloat(in->color[0]) ) & 0xFF;
		out->c.color[1] = ( (int)LittleFloat(in->color[1]) ) & 0xFF;
		out->c.color[2] = ( (int)LittleFloat(in->color[2]) ) & 0xFF;
	}
}
#endif	// DK_BSP_SUPPORT


/*
=================
CMod_LoadNodes
=================
*/
void CMod_LoadNodes (lump_t *l)
{
	dnode_t		*in;
	int			child;
	cnode_t		*out;
	int			i, j, count;
	
	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count < 1)
		Com_Error (ERR_DROP, "Map has no nodes");
	if (count > MAX_MAP_NODES)
		Com_Error (ERR_DROP, "Map has too many nodes");

	out = map_nodes;

	numnodes = count;

	for (i = 0; i < count; i++, out++, in++)
	{
		out->plane = map_planes + LittleLong(in->planenum);
		for (j = 0; j < 2; j++)
		{
			child = LittleLong (in->children[j]);
			out->children[j] = child;
		}
	}

}


/*
=================
CMod_LoadBrushes
=================
*/
void CMod_LoadBrushes (lump_t *l)
{
	dbrush_t	*in;
	cbrush_t	*out;
	int			i, count;
	
	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count > MAX_MAP_BRUSHES)
		Com_Error (ERR_DROP, "Map has too many brushes");

	out = map_brushes;

	numbrushes = count;

	for (i = 0; i < count; i++, out++, in++)
	{
		out->firstbrushside = LittleLong(in->firstside);
		out->numsides = LittleLong(in->numsides);
		out->contents = LittleLong(in->contents);
	}

}


/*
=================
CMod_LoadLeafs
=================
*/
void CMod_LoadLeafs (lump_t *l)
{
	int			i;
	cleaf_t		*out;
	dleaf_t 	*in;
	int			count;
	
	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count < 1)
		Com_Error (ERR_DROP, "Map with no leafs");
	// need to save space for box planes
	if (count > MAX_MAP_PLANES)
		Com_Error (ERR_DROP, "Map has too many planes");

	out = map_leafs;	
	numleafs = count;
	numclusters = 0;

	for (i = 0; i < count; i++, in++, out++)
	{
		out->contents = LittleLong (in->contents);
		out->cluster = LittleShort (in->cluster);
		out->area = LittleShort (in->area);
		out->firstleafbrush = LittleShort (in->firstleafbrush);
		out->numleafbrushes = LittleShort (in->numleafbrushes);

		if (out->cluster >= numclusters)
			numclusters = out->cluster + 1;
	}

	if (map_leafs[0].contents != CONTENTS_SOLID)
		Com_Error (ERR_DROP, "Map leaf 0 is not CONTENTS_SOLID");
	solidleaf = 0;
	emptyleaf = -1;
	for (i = 1; i < numleafs; i++)
	{
		if (!map_leafs[i].contents)
		{
			emptyleaf = i;
			break;
		}
	}
	if (emptyleaf == -1)
		Com_Error (ERR_DROP, "Map does not have an empty leaf");
}


#ifdef DK_BSP_SUPPORT
/*
=================
CMod_DK_LoadLeafs
=================
*/
void CMod_DK_LoadLeafs (lump_t *l)
{
	int			i;
	cleaf_t		*out;
	dk_dleaf_t 	*in;
	int			count;	// newContents = 0
	
	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count < 1)
		Com_Error (ERR_DROP, "Map with no leafs");
	// need to save space for box planes
	if (count > MAX_MAP_PLANES)
		Com_Error (ERR_DROP, "Map has too many planes");

	out = map_leafs;	
	numleafs = count;
	numclusters = 0;

	for (i = 0; i < count; i++, in++, out++)
	{
		out->contents = LittleLong (in->contents);
		out->cluster = LittleShort (in->cluster);
		out->area = LittleShort (in->area);
		out->firstleafbrush = LittleShort (in->firstleafbrush);
		out->numleafbrushes = LittleShort (in->numleafbrushes);

		if (out->cluster >= numclusters)
			numclusters = out->cluster + 1;
	}

	if (map_leafs[0].contents != CONTENTS_SOLID)
		Com_Error (ERR_DROP, "Map leaf 0 is not CONTENTS_SOLID");
	solidleaf = 0;
	emptyleaf = -1;
	for (i = 1; i < numleafs; i++)
	{
		if (!map_leafs[i].contents)
		{
			emptyleaf = i;
			break;
		}
	}
	if (emptyleaf == -1)
		Com_Error (ERR_DROP, "Map does not have an empty leaf");
}
#endif	// DK_BSP_SUPPORT


/*
=================
CMod_LoadPlanes
=================
*/
void CMod_LoadPlanes (lump_t *l)
{
	int			i, j;
	cplane_t	*out;
	dplane_t 	*in;
	int			count;
	int			bits;
	
	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count < 1)
		Com_Error (ERR_DROP, "Map with no planes");
	// need to save space for box planes
	if (count > MAX_MAP_PLANES)
		Com_Error (ERR_DROP, "Map has too many planes");

	out = map_planes;	
	numplanes = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		bits = 0;
		for (j = 0; j < 3; j++)
		{
			out->normal[j] = LittleFloat (in->normal[j]);
			if (out->normal[j] < 0)
				bits |= 1<<j;
		}

		out->dist = LittleFloat (in->dist);
		out->type = LittleLong (in->type);
		out->signbits = bits;
	}
}


/*
=================
CMod_LoadLeafBrushes
=================
*/
void CMod_LoadLeafBrushes (lump_t *l)
{
	int			i;
	unsigned short	*out;	// change to int
	unsigned short 	*in;	// change to int
	int			count;
	
	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count < 1)
		Com_Error (ERR_DROP, "Map with no planes");
	// need to save space for box planes
	if (count > MAX_MAP_LEAFBRUSHES)
		Com_Error (ERR_DROP, "Map has too many leafbrushes");

	out = map_leafbrushes;
	numleafbrushes = count;

	for (i = 0; i < count; i++, in++, out++)
		*out = LittleShort (*in);
}


/*
=================
CMod_LoadBrushSides
=================
*/
void CMod_LoadBrushSides (lump_t *l)
{
	int			i, j;
	cbrushside_t	*out;
	dbrushside_t 	*in;
	int			count;
	int			num;

	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	// need to save space for box planes
	if (count > MAX_MAP_BRUSHSIDES)
		Com_Error (ERR_DROP, "Map has too many planes");

	out = map_brushsides;
	numbrushsides = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		num = LittleShort (in->planenum);
		out->plane = &map_planes[num];
		j = LittleShort (in->texinfo);
		if (j >= numtexinfo)
			Com_Error (ERR_DROP, "Bad brushside texinfo");
		out->surface = &map_surfaces[j];
	}
}


/*
=================
CMod_LoadAreas
=================
*/
void CMod_LoadAreas (lump_t *l)
{
	int			i;
	carea_t		*out;
	darea_t 	*in;
	int			count;

	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count > MAX_MAP_AREAS)
		Com_Error (ERR_DROP, "Map has too many areas");

	out = map_areas;
	numareas = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		out->numareaportals = LittleLong (in->numareaportals);
		out->firstareaportal = LittleLong (in->firstareaportal);
		out->floodvalid = 0;
		out->floodnum = 0;
	}
}


/*
=================
CMod_LoadAreaPortals
=================
*/
void CMod_LoadAreaPortals (lump_t *l)
{
	int			i;
	dareaportal_t		*out;
	dareaportal_t 	*in;
	int			count;

	in = (void *)(cmod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		Com_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count > MAX_MAP_AREAS)
		Com_Error (ERR_DROP, "Map has too many areas");

	out = map_areaportals;
	numareaportals = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		out->portalnum = LittleLong (in->portalnum);
		out->otherarea = LittleLong (in->otherarea);
	}
}


/*
=================
CMod_LoadVisibility
=================
*/
void CMod_LoadVisibility (lump_t *l)
{
	int		i;

	numvisibility = l->filelen;
	if (l->filelen > MAX_MAP_VISIBILITY)
		Com_Error (ERR_DROP, "Map has too large visibility lump");

	memcpy (map_visibility, cmod_base + l->fileofs, l->filelen);

	map_vis->numclusters = LittleLong (map_vis->numclusters);
	for (i = 0; i < map_vis->numclusters; i++)
	{
		map_vis->bitofs[i][0] = LittleLong (map_vis->bitofs[i][0]);
		map_vis->bitofs[i][1] = LittleLong (map_vis->bitofs[i][1]);
	}
}


/*
=================
CMod_LoadEntityString
=================
*/
void CMod_LoadEntityString (lump_t *l, char *name)
{
	int		nameLen;

	nameLen = (int)strlen(name);

	// Knightmare- .ent file support
	if ( (nameLen >= 5) && sv_entfile->integer )
	{
		char	s[MAX_QPATH];
		char	*buffer = NULL;
		int		bufLen;

		nameLen = (int)strlen(name);
		Q_strncpyz (s, sizeof(s), name);
		s[nameLen-3] = 'e';	s[nameLen-2] = 'n';	s[nameLen-1] = 't';
		bufLen = FS_LoadFile (s, (void **)&buffer);
		if (buffer != NULL && bufLen > 1)
		{
			if (bufLen + 1 > sizeof(map_entitystring)) // jit fix
			{
				Com_Printf ("CMod_LoadEntityString: .ent file %s too large: %i > %i.\n", s, bufLen, sizeof(map_entitystring));
				FS_FreeFile (buffer);
			}
			else
			{
				Com_Printf ("CMod_LoadEntityString: .ent file %s loaded.\n", s);
				numentitychars = bufLen;
				memcpy (map_entitystring, buffer, bufLen);
				map_entitystring[bufLen] = 0; // jit entity bug - null terminate the entity string! 
				FS_FreeFile (buffer);
				return;
			}
		}
		else if (bufLen != -1)	// catch too-small entfile
		{
			Com_Printf ("CMod_LoadEntityString: .ent file %s too small.\n", s);
			FS_FreeFile (buffer);
		}
		// fall back to bsp entity string if no .ent file loaded
	}
	// end Knightmare

	numentitychars = l->filelen;

	if (l->filelen + 1 > sizeof(map_entitystring)) // jit fix
	//if (l->filelen > MAX_MAP_ENTSTRING)
		Com_Error (ERR_DROP, "Map has too large entity lump");

	memcpy (map_entitystring, cmod_base + l->fileofs, l->filelen);
	map_entitystring[l->filelen] = 0; // jit entity bug - null terminate the entity string! 
}


#ifdef DK_BSP_SUPPORT
/*
==================
CMod_ScanForDKGameEntityString
==================
*/
void CMod_ScanForDKGameEntityString (lump_t *l, char *name)
{
	static char		temp_entitystring[MAX_MAP_ENTSTRING];
	const char		*paletteVal = NULL, *episodeVal = NULL;
	int				/*i,*/ numTempEpairs;
	epair_t			*tempEpairs = NULL;

	if ( !map_remap_dk_flags->integer )
		return;

	if (l->filelen + 1 > sizeof(temp_entitystring))
		Com_Error (ERR_DROP, "Map has too large entity lump");

	memcpy (temp_entitystring, cmod_base + l->fileofs, l->filelen);
	temp_entitystring[l->filelen] = 0;

//	Com_Printf ("CMod_ScanForDKGameEntityString: loaded entity string of size %i\n", l->filelen);

	// load temp worldspawn epairs
	numTempEpairs = CM_GetEpairsForClassname(temp_entitystring, "worldspawn", &tempEpairs);

	if (tempEpairs != NULL)
	{
		if (numTempEpairs > 0)
		{
		/*	Com_Printf ("CMod_ScanForDKGameEntityString: loaded %i worldspawn epairs\n", numTempEpairs);
			for (i = 0; i < numTempEpairs; i++) {
				Com_Printf ("  \"%s\" : \"%s\"\n", tempEpairs[i].keyName, tempEpairs[i].value);
			} */

			// search for palette or episode keys
			paletteVal = CM_GetValueForKeyname(tempEpairs, "palette");
			episodeVal = CM_GetValueForKeyname(tempEpairs, "episode");

			// if both palette and episode are set, this is indeed a map for Daikatana
			if ( ( paletteVal && (paletteVal[0] != 0) ) && ( episodeVal && (episodeVal[0] != 0) ) ) {
				Com_Printf ("Daikatana map detected, enabling surface/content flag remapping\n");
				Cvar_ForceSet ("map_uses_dk_flags", "1");
			}
		}

		CM_FreeEpairs (&tempEpairs);
		numTempEpairs = 0;
	}
}
#endif	// DK_BSP_SUPPORT


/*
==================
CM_Load_Q2_Map
==================
*/
void CM_Load_Q2_Map (char *name, unsigned *buf)
{
	int				i;
	dheader_t		header;
	static unsigned	last_checksum;

	if ( !name || !name[0] ) {
		Com_Error (ERR_DROP, "CM_Load_Q2_Map: null map name");
	}
	if ( !buf ) {
		Com_Error (ERR_DROP, "CM_Load_Q2_Map: null buffer for %s", name);
	}

	header = *(dheader_t *)buf;
	for (i = 0; i < sizeof(dheader_t) / 4; i++) {
		((int *)&header)[i] = LittleLong ( ((int *)&header)[i]);
	}

	if (header.version != Q2_BSPVERSION) {
		Com_Error (ERR_DROP, "CM_Load_Q2_Map: %s has wrong version number (%i should be %i)", name, header.version, Q2_BSPVERSION);
	}

	cmod_base = (byte *)buf;

	// make sure this is off for Q2 format maps
	Cvar_ForceSet ("map_uses_dk_flags", "0");

	// load into heap
	CMod_LoadSurfaces (&header.lumps[LUMP_TEXINFO]);
	CMod_LoadLeafs (&header.lumps[LUMP_LEAFS]);
	CMod_LoadLeafBrushes (&header.lumps[LUMP_LEAFBRUSHES]);
	CMod_LoadPlanes (&header.lumps[LUMP_PLANES]);
	CMod_LoadBrushes (&header.lumps[LUMP_BRUSHES]);
	CMod_LoadBrushSides (&header.lumps[LUMP_BRUSHSIDES]);
	CMod_LoadSubmodels (&header.lumps[LUMP_MODELS]);
	CMod_LoadNodes (&header.lumps[LUMP_NODES]);
	CMod_LoadAreas (&header.lumps[LUMP_AREAS]);
	CMod_LoadAreaPortals (&header.lumps[LUMP_AREAPORTALS]);
	CMod_LoadVisibility (&header.lumps[LUMP_VISIBILITY]);
	CMod_LoadEntityString (&header.lumps[LUMP_ENTITIES], name);

	// load worldspawn epairs
/*	if (map_worldEpairs != NULL) {
		CM_FreeEpairs (&map_worldEpairs);
		numWorldEpairs = 0;
	}
	numWorldEpairs = CM_GetEpairsForClassname(map_entitystring, "worldspawn", &map_worldEpairs); */
}


#ifdef DK_BSP_SUPPORT
/*
==================
CM_Load_DK_Map
==================
*/
void CM_Load_DK_Map (char *name, unsigned *buf)
{
	int				i;
	dk_dheader_t	header;
	static unsigned	last_checksum;

	if ( !name || !name[0] ) {
		Com_Error (ERR_DROP, "CM_Load_DK_Map: null map name");
	}
	if ( !buf ) {
		Com_Error (ERR_DROP, "CM_Load_DK_Map: null buffer for %s", name);
	}

	header = *(dk_dheader_t *)buf;
	for (i = 0; i < sizeof(dk_dheader_t) / 4; i++) {
		((int *)&header)[i] = LittleLong ( ((int *)&header)[i]);
	}

	if (header.version != DK_BSPVERSION) {
		Com_Error (ERR_DROP, "CM_Load_DK_Map: %s has wrong version number (%i should be %i)", name, header.version, DK_BSPVERSION);
	}

	cmod_base = (byte *)buf;

	// scan entity string for DK game-exclusive epairs
	// to enable DK->Q2 surface flag remapping
	Cvar_ForceSet ("map_uses_dk_flags", "0");
	CMod_ScanForDKGameEntityString (&header.lumps[LUMP_ENTITIES], name);

	// load into heap
	CMod_LoadSurfaces (&header.lumps[LUMP_TEXINFO]);
	CMod_DK_LoadExtSurfInfo (&header.lumps[DK_LUMP_EXTSURFINFO]);
	CMod_DK_LoadLeafs (&header.lumps[LUMP_LEAFS]);
	CMod_LoadLeafBrushes (&header.lumps[LUMP_LEAFBRUSHES]);
	CMod_LoadPlanes (&header.lumps[LUMP_PLANES]);
	CMod_LoadBrushes (&header.lumps[LUMP_BRUSHES]);
	CMod_LoadBrushSides (&header.lumps[LUMP_BRUSHSIDES]);
	CMod_LoadSubmodels (&header.lumps[LUMP_MODELS]);
	CMod_LoadNodes (&header.lumps[LUMP_NODES]);
	CMod_LoadAreas (&header.lumps[LUMP_AREAS]);
	CMod_LoadAreaPortals (&header.lumps[LUMP_AREAPORTALS]);
	CMod_LoadVisibility (&header.lumps[LUMP_VISIBILITY]);
	CMod_LoadEntityString (&header.lumps[LUMP_ENTITIES], name);

	// load worldspawn epairs
/*	if (map_worldEpairs != NULL) {
		CM_FreeEpairs (&map_worldEpairs);
		numWorldEpairs = 0;
	}
	numWorldEpairs = CM_GetEpairsForClassname(map_entitystring, "worldspawn", &map_worldEpairs); */
}
#endif	// DK_BSP_SUPPORT


/*
==================
CM_LoadMap

Loads in the map and all submodels
==================
*/
cmodel_t *CM_LoadMap (char *name, qboolean clientload, unsigned *checksum)
{
	unsigned		*buf;
	int				i;
	dheader_t		header;
	int				length;
	static unsigned	last_checksum;

	map_noareas = Cvar_Get ("map_noareas", "0", 0);
	Cvar_SetDescription ("map_noareas", "Areaportal disable option.  Disables areaportals when set to 1.");
	// Knightmare added
	map_uses_dk_flags = Cvar_Get ("map_uses_dk_flags", "0", CVAR_NOSET);
	Cvar_SetDescription ("map_uses_dk_flags", "Internal NOSET cvar for remapping of surface flags for Daikatana BSPs.  Use map_remap_dk_flags to enable this feature.");
	map_remap_dk_flags = Cvar_Get ("map_remap_dk_flags", "1", CVAR_ARCHIVE);
	Cvar_SetDescription ("map_remap_dk_flags", "Enables remapping of surface flags for Daikatana BSPs.");
	// end Knightmare

	if ( !strcmp (map_name, name) && (clientload || !Cvar_VariableValue ("flushmap")) )
	{
		*checksum = last_checksum;
		if (!clientload)
		{
			memset (portalopen, 0, sizeof(portalopen));
			FloodAreaConnections ();
		}
		return &map_cmodels[0];		// still have the right version
	}

	// free old stuff
	numplanes = 0;
	numnodes = 0;
	numleafs = 0;
	numcmodels = 0;
	numvisibility = 0;
	numentitychars = 0;
	map_entitystring[0] = 0;
	map_name[0] = 0;

	if ( !name || !name[0] )
	{
		/* Cutscenes (eou1_.cin+train) load no BSP. Leave the world as leaf 0.
		   A stale headnode from the previous map makes SV_LinkEdict call
		   CM_LeafCluster with a leaf that no longer exists. */
		numleafs = 1;
		numclusters = 1;
		numareas = 1;
		numcmodels = 1;
		memset (map_cmodels, 0, sizeof(map_cmodels));
		memset (map_leafs, 0, sizeof(map_leafs[0]));
		map_cmodels[0].headnode = -1;
		*checksum = 0;
		return &map_cmodels[0];			// cinematic servers won't have anything at all
	}

	//
	// load the file
	//
	length = FS_LoadFile (name, (void **)&buf);
	if (!buf) {
		Com_Error (ERR_DROP, "Couldn't load %s", name);
	}

	last_checksum = LittleLong (Com_BlockChecksum (buf, length));
	*checksum = last_checksum;
	header = *(dheader_t *)buf;

	// Knightmare- refactored main BSP loading
	i = LittleLong (header.version);
	map_bspVersion = i;
	switch (i)
	{
	case Q2_BSPVERSION:
		CM_Load_Q2_Map (name, buf);
		break;
#ifdef DK_BSP_SUPPORT	// Knightmare- load DK version BSPs
	case DK_BSPVERSION:
		CM_Load_DK_Map (name, buf);
		break;
#endif	// DK_BSP_SUPPORT
	default:
		Com_Error (ERR_DROP, "CMod_LoadBrushModel: %s has unsupported version number (%i should be %i or %i)", name, i, Q2_BSPVERSION, DK_BSPVERSION);
		break;
	}
	// end Knightmare

	FS_FreeFile (buf);

	CM_InitBoxHull ();

	memset (portalopen, 0, sizeof(portalopen));
	FloodAreaConnections ();

	Q_strncpyz (map_name, sizeof(map_name), name);

	return &map_cmodels[0];
}


/*
==================
CM_InlineModel
==================
*/
cmodel_t *CM_InlineModel (char *name)
{
	int		num;

	if (!name || name[0] != '*')
		Com_Error (ERR_DROP, "CM_InlineModel: bad name");
	num = atoi (name+1);
	if (num < 1 || num >= numcmodels)
		Com_Error (ERR_DROP, "CM_InlineModel: bad number");

	return &map_cmodels[num];
}


/*
==================
CM_NumClusters
==================
*/
int CM_NumClusters (void)
{
	return numclusters;
}

/*
==================
CM_NumInlineModels
==================
*/
int CM_NumInlineModels (void)
{
	return numcmodels;
}


/*
==================
CM_EntityString
==================
*/
char *CM_EntityString (void)
{
	return map_entitystring;
}


/*
==================
CM_LeafContents
==================
*/
int CM_LeafContents (int leafnum)
{
	if (leafnum < 0 || leafnum >= numleafs)
		Com_Error (ERR_DROP, "CM_LeafContents: bad number");
	return map_leafs[leafnum].contents;
}


/*
==================
CM_LeafCluster
==================
*/
int CM_LeafCluster (int leafnum)
{
	if (leafnum < 0 || leafnum >= numleafs)
		Com_Error (ERR_DROP, "CM_LeafCluster: bad number");
	return map_leafs[leafnum].cluster;
}


/*
==================
CM_LeafArea
==================
*/
int CM_LeafArea (int leafnum)
{
	if (leafnum < 0 || leafnum >= numleafs)
		Com_Error (ERR_DROP, "CM_LeafArea: bad number");
	return map_leafs[leafnum].area;
}

//=======================================================================

cplane_t	*box_planes;
int			box_headnode;
cbrush_t	*box_brush;
cleaf_t		*box_leaf;

/*
===================
CM_InitBoxHull

Set up the planes and nodes so that the six floats of a bounding box
can just be stored out and get a proper clipping hull structure.
===================
*/
void CM_InitBoxHull (void)
{
	int			i;
	int			side;
	cnode_t		*c;
	cplane_t	*p;
	cbrushside_t	*s;

	box_headnode = numnodes;
	box_planes = &map_planes[numplanes];
	if (numnodes+6 > MAX_MAP_NODES
		|| numbrushes+1 > MAX_MAP_BRUSHES
		|| numleafbrushes+1 > MAX_MAP_LEAFBRUSHES
		|| numbrushsides+6 > MAX_MAP_BRUSHSIDES
		|| numplanes+12 > MAX_MAP_PLANES)
		Com_Error (ERR_DROP, "Not enough room for box tree");

	box_brush = &map_brushes[numbrushes];
	box_brush->numsides = 6;
	box_brush->firstbrushside = numbrushsides;
	box_brush->contents = CONTENTS_MONSTER;

	box_leaf = &map_leafs[numleafs];
	box_leaf->contents = CONTENTS_MONSTER;
	box_leaf->firstleafbrush = numleafbrushes;
	box_leaf->numleafbrushes = 1;

	map_leafbrushes[numleafbrushes] = numbrushes;

	for (i = 0; i < 6; i++)
	{
		side = i&1;

		// brush sides
		s = &map_brushsides[numbrushsides+i];
		s->plane = 	map_planes + (numplanes+i*2+side);
		s->surface = &nullsurface;

		// nodes
		c = &map_nodes[box_headnode+i];
		c->plane = map_planes + (numplanes+i*2);
		c->children[side] = -1 - emptyleaf;
		if (i != 5)
			c->children[side^1] = box_headnode+i + 1;
		else
			c->children[side^1] = -1 - numleafs;

		// planes
		p = &box_planes[i*2];
		p->type = i>>1;
		p->signbits = 0;
		VectorClear (p->normal);
		p->normal[i>>1] = 1;

		p = &box_planes[i*2+1];
		p->type = 3 + (i>>1);
		p->signbits = 0;
		VectorClear (p->normal);
		p->normal[i>>1] = -1;
	}	
}


/*
===================
CM_HeadnodeForBox

To keep everything totally uniform, bounding boxes are turned into small
BSP trees instead of being compared directly.
===================
*/
int	CM_HeadnodeForBox (vec3_t mins, vec3_t maxs)
{
	box_planes[0].dist = maxs[0];
	box_planes[1].dist = -maxs[0];
	box_planes[2].dist = mins[0];
	box_planes[3].dist = -mins[0];
	box_planes[4].dist = maxs[1];
	box_planes[5].dist = -maxs[1];
	box_planes[6].dist = mins[1];
	box_planes[7].dist = -mins[1];
	box_planes[8].dist = maxs[2];
	box_planes[9].dist = -maxs[2];
	box_planes[10].dist = mins[2];
	box_planes[11].dist = -mins[2];

	return box_headnode;
}


/*
==================
CM_PointLeafnum_r

==================
*/
int CM_PointLeafnum_r (vec3_t p, int num)
{
	float		d;
	cnode_t		*node;
	cplane_t	*plane;

	while (num >= 0)
	{
		node = map_nodes + num;
		plane = node->plane;
		
		if (plane->type < 3)
			d = p[plane->type] - plane->dist;
		else
			d = DotProduct (plane->normal, p) - plane->dist;
		if (d < 0)
			num = node->children[1];
		else
			num = node->children[0];
	}

	c_pointcontents++;		// optimize counter

	return -1 - num;
}


/*
==================
CM_PointLeafnum
==================
*/
int CM_PointLeafnum (vec3_t p)
{
	if (!numplanes)
		return 0;		// sound may call this without map loaded
	return CM_PointLeafnum_r (p, 0);
}


/*
=============
CM_BoxLeafnums

Fills in a list of all the leafs touched
=============
*/
int		leaf_count, leaf_maxcount;
int		*leaf_list;
float	*leaf_mins, *leaf_maxs;
int		leaf_topnode;

void CM_BoxLeafnums_r (int nodenum)
{
	cplane_t	*plane;
	cnode_t		*node;
	int		s;

	while (1)
	{
		if (nodenum < 0)
		{
			if (leaf_count >= leaf_maxcount)
			{
//				Com_Printf ("CM_BoxLeafnums_r: overflow\n");
				return;
			}
			leaf_list[leaf_count++] = -1 - nodenum;
			return;
		}
	
		node = &map_nodes[nodenum];
		plane = node->plane;
//		s = BoxOnPlaneSide (leaf_mins, leaf_maxs, plane);
		s = BOX_ON_PLANE_SIDE(leaf_mins, leaf_maxs, plane);
		if (s == 1)
			nodenum = node->children[0];
		else if (s == 2)
			nodenum = node->children[1];
		else
		{	// go down both
			if (leaf_topnode == -1)
				leaf_topnode = nodenum;
			CM_BoxLeafnums_r (node->children[0]);
			nodenum = node->children[1];
		}

	}
}


/*
==================
CM_BoxLeafnums_headnode
==================
*/
int	CM_BoxLeafnums_headnode (vec3_t mins, vec3_t maxs, int *list, int listsize, int headnode, int *topnode)
{
	leaf_list = list;
	leaf_count = 0;
	leaf_maxcount = listsize;
	leaf_mins = mins;
	leaf_maxs = maxs;

	leaf_topnode = -1;

	CM_BoxLeafnums_r (headnode);

	if (topnode)
		*topnode = leaf_topnode;

	return leaf_count;
}


/*
==================
CM_BoxLeafnums
==================
*/
int	CM_BoxLeafnums (vec3_t mins, vec3_t maxs, int *list, int listsize, int *topnode)
{
	if (!numplanes || !numnodes)
	{
		if (list && listsize > 0)
			list[0] = 0;
		if (topnode)
			*topnode = -1;
		return (list && listsize > 0) ? 1 : 0;
	}
	return CM_BoxLeafnums_headnode (mins, maxs, list,
		listsize, map_cmodels[0].headnode, topnode);
}


/*
==================
CM_PointContents
==================
*/
int CM_PointContents (vec3_t p, int headnode)
{
	int		l;

	if (!numnodes)	// map not loaded
		return 0;

	l = CM_PointLeafnum_r (p, headnode);

	return map_leafs[l].contents;
}


/*
==================
CM_TransformedPointContents

Handles offseting and rotation of the end points for moving and
rotating entities
==================
*/
int	CM_TransformedPointContents (vec3_t p, int headnode, vec3_t origin, vec3_t angles)
{
	vec3_t		p_l;
	vec3_t		temp;
	vec3_t		forward, right, up;
	int			l;

	// subtract origin offset
	VectorSubtract (p, origin, p_l);

	// rotate start and end into the models frame of reference
	if (headnode != box_headnode && 
	(angles[0] || angles[1] || angles[2]) )
	{
		AngleVectors (angles, forward, right, up);

		VectorCopy (p_l, temp);
		p_l[0] = DotProduct (temp, forward);
		p_l[1] = -DotProduct (temp, right);
		p_l[2] = DotProduct (temp, up);
	}

	l = CM_PointLeafnum_r (p_l, headnode);

	return map_leafs[l].contents;
}


// Knightmare added
/*
==================
CM_ContentsForLeaf
==================
*/
int CM_ContentsForLeaf (int leaf)
{
	return map_leafs[leaf].contents;
}


/*
==================
CM_ColorForLeaf
==================
*/
unsigned int CM_ColorForLeaf (int leaf)
{
	int				firstLeafBrush, brush, firstBrushSide;
	mapsurface_t	*pSurf = NULL;
	unsigned int	color;

	firstLeafBrush = map_leafs[leaf].firstleafbrush;
	brush = map_leafbrushes[firstLeafBrush];
	firstBrushSide = map_brushes[brush].firstbrushside;
	pSurf = map_brushsides[firstBrushSide].surface;

	color = (pSurf->c.color[3] << 24) + (pSurf->c.color[2] << 16) + (pSurf->c.color[1] << 8) + (pSurf->c.color[0]);

	return color;
}
// end Knightmare
