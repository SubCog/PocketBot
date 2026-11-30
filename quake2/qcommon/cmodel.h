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

// cmodel.h- header for bsp loading functions

typedef struct
{
	cplane_t		*plane;
	int				children[2];		// negative numbers are leafs
} cnode_t;

typedef struct
{
	cplane_t		*plane;
	mapsurface_t	*surface;
} cbrushside_t;

typedef struct
{
	int				contents;
	int				cluster;
	int				area;
	unsigned short	firstleafbrush;		// change to int
	unsigned short	numleafbrushes;		// change to int
} cleaf_t;

typedef struct
{
	int				contents;
	int				numsides;
	int				firstbrushside;
	int				checkcount;			// to avoid repeated testings
} cbrush_t;

typedef struct
{
	int				numareaportals;
	int				firstareaportal;
	int				floodnum;			// if two areas have equal floodnums, they are connected
	int				floodvalid;
} carea_t;

typedef struct
{
	char			*keyName;
	char			*value;
} epair_t;

//=======================================================================

extern	int				checkcount;

extern	char			map_name[MAX_QPATH];

extern	int				numbrushsides;
extern	cbrushside_t	map_brushsides[MAX_MAP_BRUSHSIDES];

extern	int				numtexinfo;
extern	mapsurface_t	map_surfaces[MAX_MAP_TEXINFO];

extern	int				numplanes;
extern	cplane_t		map_planes[MAX_MAP_PLANES+6];		// extra for box hull

extern	int				numnodes;
extern	cnode_t			map_nodes[MAX_MAP_NODES+6];			// extra for box hull

extern	int				numleafs;	// = 1					// allow leaf funcs to be called without a map
extern	cleaf_t			map_leafs[MAX_MAP_LEAFS];
extern	int				emptyleaf, solidleaf;

extern	int				numleafbrushes;
extern	unsigned short	map_leafbrushes[MAX_MAP_LEAFBRUSHES];	// change to int

extern	int				numcmodels;
extern	cmodel_t		map_cmodels[MAX_MAP_MODELS];

extern	int				numbrushes;
extern	cbrush_t		map_brushes[MAX_MAP_BRUSHES];

extern	int				numvisibility;
extern	byte			map_visibility[MAX_MAP_VISIBILITY];
extern	dvis_t			*map_vis;	// = (dvis_t *)map_visibility;

extern	int				numentitychars;
extern	char			map_entitystring[MAX_MAP_ENTSTRING];

extern	int				numareas;	// = 1
extern	carea_t			map_areas[MAX_MAP_AREAS];

extern	int				numareaportals;
extern	dareaportal_t	map_areaportals[MAX_MAP_AREAPORTALS];

extern	int				numclusters;	// = 1

extern	mapsurface_t	nullsurface;

extern	int				floodvalid;

extern	qboolean		portalopen[MAX_MAP_AREAPORTALS];

extern	cvar_t			*map_noareas;
extern	cvar_t			*map_uses_dk_flags;			// Knightmare added
extern	cvar_t			*map_remap_dk_flags;		// Knightmare added

extern	int				c_pointcontents;
extern	int				c_traces, c_brush_traces;

extern	int				map_bspVersion;				// Knightmare added

extern	int				numWorldEpairs;				// Knightmare added
extern	epair_t			*map_worldEpairs;			// Knightmare added

extern	cplane_t		*box_planes;
extern	int				box_headnode;
extern	cbrush_t		*box_brush;
extern	cleaf_t			*box_leaf;

//=======================================================================

// cmodel_load.c
void		CM_Load_Q2_Map (char *name, unsigned *buf);
#ifdef DK_BSP_SUPPORT
void		CM_Load_DK_Map (char *name, unsigned *buf);
#endif	// DK_BSP_SUPPORT

// cmodel_utils.c
void		CM_FreeEpairs (epair_t **entEpairs);
const char	*CM_GetValueForKeyname (epair_t *inEpair, const char *keyName);
int			CM_GetEpairsForClassname (const char *entString, const char *className, epair_t **entEpairs);

int			CM_BoxLeafnums_headnode (vec3_t mins, vec3_t maxs, int *list, int listsize, int headnode, int *topnode);
void		CM_InitBoxHull (void);
void		FloodAreaConnections (void);
