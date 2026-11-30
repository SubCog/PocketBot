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

// r_model_bsp.c -- BSP model loading

#include "r_local.h"

byte		mod_novis[MAX_MAP_LEAFS/8];

// the inline * models from the current map are kept seperate
model_t		mod_inline[MAX_MOD_KNOWN];

//===============================================================================

/*
===============
Mod_PointInLeaf
===============
*/
mleaf_t *Mod_PointInLeaf (vec3_t p, model_t *model)
{
	mnode_t		*node;
	float		d;
	cplane_t	*plane;
	
	if (!model || !model->nodes)
		VID_Error (ERR_DROP, "Mod_PointInLeaf: bad model");

	node = model->nodes;
	while (1)
	{
		if (node->contents != -1)
			return (mleaf_t *)node;
		plane = node->plane;
		d = DotProduct (p,plane->normal) - plane->dist;
		if (d > 0)
			node = node->children[0];
		else
			node = node->children[1];
	}
	
	return NULL;	// never reached
}


/*
===================
Mod_DecompressVis
===================
*/
byte *Mod_DecompressVis (byte *in, model_t *model)
{
	static byte	decompressed[MAX_MAP_LEAFS/8];
	int		c;
	byte	*out;
	int		row;

	row = (model->vis->numclusters+7)>>3;	
	out = decompressed;

	if (!in)
	{	// no vis info, so make all visible
		while (row)
		{
			*out++ = 0xff;
			row--;
		}
		return decompressed;		
	}

	do
	{
		if (*in)
		{
			*out++ = *in++;
			continue;
		}
	
		c = in[1];
		in += 2;
		while (c)
		{
			*out++ = 0;
			c--;
		}
	} while (out - decompressed < row);
	
	return decompressed;
}


/*
==============
Mod_ClusterPVS
==============
*/
byte *Mod_ClusterPVS (int cluster, model_t *model)
{
	if (cluster == -1 || !model->vis)
		return mod_novis;
	return Mod_DecompressVis ( (byte *)model->vis + model->vis->bitofs[cluster][DVIS_PVS],
		model);
}

/*
===============================================================================

					BRUSHMODEL LOADING

===============================================================================
*/

byte	*mod_base;

/*
=================
Mod_LoadLighting
=================
*/
void Mod_LoadLighting (lump_t *l)
{
	if ( !l->filelen )
	{
		loadmodel->lightdata = NULL;
		return;
	}
	loadmodel->lightdata = Hunk_Alloc ( l->filelen);	
	memcpy (loadmodel->lightdata, mod_base + l->fileofs, l->filelen);
}


/*
=================
Mod_LoadVisibility
=================
*/
void Mod_LoadVisibility (lump_t *l)
{
	int		i;

	if ( !l->filelen )
	{
		loadmodel->vis = NULL;
		return;
	}
	loadmodel->vis = Hunk_Alloc ( l->filelen);	
	memcpy (loadmodel->vis, mod_base + l->fileofs, l->filelen);

	loadmodel->vis->numclusters = LittleLong (loadmodel->vis->numclusters);
	for (i = 0; i < loadmodel->vis->numclusters; i++)
	{
		loadmodel->vis->bitofs[i][0] = LittleLong (loadmodel->vis->bitofs[i][0]);
		loadmodel->vis->bitofs[i][1] = LittleLong (loadmodel->vis->bitofs[i][1]);
	}
}


/*
=================
Mod_LoadVertexes
=================
*/
void Mod_LoadVertexes (lump_t *l)
{
	dvertex_t	*in;
	mvertex_t	*out;
	int			i, count;

	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s", loadmodel->name);
	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc ( count*sizeof(*out));	

	loadmodel->vertexes = out;
	loadmodel->numvertexes = count;

	for ( i = 0; i < count; i++, in++, out++)
	{
		out->position[0] = LittleFloat (in->point[0]);
		out->position[1] = LittleFloat (in->point[1]);
		out->position[2] = LittleFloat (in->point[2]);
	}
}


/*
=================
RadiusFromBounds
=================
*/
float RadiusFromBounds (vec3_t mins, vec3_t maxs)
{
	int		i;
	vec3_t	corner;

	for (i = 0; i < 3; i++)
	{
		corner[i] = fabs(mins[i]) > fabs(maxs[i]) ? fabs(mins[i]) : fabs(maxs[i]);
	}

	return VectorLength (corner);
}


/*
=================
Mod_LoadSubmodels
=================
*/
void Mod_LoadSubmodels (lump_t *l)
{
	dmodel_t	*in;
	mmodel_t	*out;
	int			i, j, count;

	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s", loadmodel->name);
	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc ( count*sizeof(*out));	

	// Knightmare- catch submodel overflow
	if (count >= MAX_MOD_KNOWN)
		VID_Error (ERR_DROP, "MOD_LoadBmodel: too many submodels (%i >= %i) in %s", count, MAX_MOD_KNOWN, loadmodel->name);

	loadmodel->submodels = out;
	loadmodel->numsubmodels = count;

	for ( i = 0; i < count; i++, in++, out++)
	{
		for (j = 0; j < 3; j++)
		{	// spread the mins / maxs by a pixel
			out->mins[j] = LittleFloat (in->mins[j]) - 1;
			out->maxs[j] = LittleFloat (in->maxs[j]) + 1;
			out->origin[j] = LittleFloat (in->origin[j]);
		}
		out->radius = RadiusFromBounds (out->mins, out->maxs);
		out->headnode = LittleLong (in->headnode);
		out->firstface = LittleLong (in->firstface);
		out->numfaces = LittleLong (in->numfaces);
	}
}


/*
=================
Mod_LoadEdges
=================
*/
void Mod_LoadEdges (lump_t *l)
{
	dedge_t *in;
	medge_t *out;
	int 	i, count;

	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s",loadmodel->name);
	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc ( (count + 1) * sizeof(*out));	

	loadmodel->edges = out;
	loadmodel->numedges = count;

	for ( i = 0; i < count; i++, in++, out++)
	{
		out->v[0] = (unsigned short)LittleShort(in->v[0]);
		out->v[1] = (unsigned short)LittleShort(in->v[1]);
	}
}

//=======================================================

#define NUM_FAIL_TEXTURES 512

// store the names of last textures that failed to load
imgNameList_t	mod_failedTextureList = {0};

/*
===============
Mod_AllocFailedTexList
===============
*/
void Mod_AllocFailedTexList (void)
{
	R_AllocImageNameList (&mod_failedTextureList, NUM_FAIL_TEXTURES);
}


/*
===============
Mod_ClearFailedTexList
===============
*/
void Mod_ClearFailedTexList (void)
{
	R_ClearImageNameList (&mod_failedTextureList);
}


/*
===============
Mod_FreeFailedTexList
===============
*/
void Mod_FreeFailedTexList (void)
{
	R_FreeImageNameList  (&mod_failedTextureList);
}


/*
===============
Mod_CheckTexFailed
===============
*/
qboolean Mod_CheckTexFailed (const char *name)
{
	return R_CheckImageNameList (&mod_failedTextureList, name, NULL, NULL);
}


/*
===============
Mod_AddToFailedTexList
===============
*/
void Mod_AddToFailedTexList (const char *name)
{
	R_AddToImageNameList (&mod_failedTextureList, name, -1, -1);
}


/*
===============
Mod_FindTexture
A wrapper function that uses a failed list
to speed map load times
===============
*/
image_t	*Mod_FindTexture (const char *name, imagetype_t type)
{
	image_t	*image;

	if ( !name || (name[0] == '\0') )
		return glMedia.noTexture;

	// don't try again to load a texture that just failed
	if (Mod_CheckTexFailed (name))
		return glMedia.noTexture;

	image = R_FindImage ((char *)name, type);

	// add to list if it failed to load
	if ( !image || (image == glMedia.noTexture) ) {
		Mod_AddToFailedTexList (name);
	//	VID_Printf (PRINT_DEVELOPER, "Added %s to failed texture list\n", name);
	}

	return image;
}

//=======================================================

#define NUM_FAIL_GLOWMAPS 512

// store the names of last glowmaps that failed to load
imgNameList_t	mod_failedGlowmapList = {0};

/*
===============
Mod_AllocFailedGlowmapList
===============
*/
void Mod_AllocFailedGlowmapList (void)
{
	R_AllocImageNameList (&mod_failedGlowmapList, NUM_FAIL_GLOWMAPS);
}


/*
===============
Mod_ClearFailedGlowmapList
===============
*/
void Mod_ClearFailedGlowmapList (void)
{
	R_ClearImageNameList (&mod_failedGlowmapList);
}


/*
===============
Mod_FreeFailedGlowmapList
===============
*/
void Mod_FreeFailedGlowmapList (void)
{
	R_FreeImageNameList  (&mod_failedGlowmapList);
}


/*
===============
Mod_CheckGlowmapFailed
===============
*/
qboolean Mod_CheckGlowmapFailed (const char *name)
{
	return R_CheckImageNameList (&mod_failedGlowmapList, name, NULL, NULL);
}


/*
===============
Mod_AddToFailedGlowmapList
===============
*/
void Mod_AddToFailedGlowmapList (const char *name)
{
	R_AddToImageNameList (&mod_failedGlowmapList, name, -1, -1);
}


/*
===============
Mod_FindGlowmap
A wrapper function that uses a failed list
to speed map load times
===============
*/
image_t	*Mod_FindGlowmap (const char *name, int checkWidth, int checkHeight, imagetype_t type)
{
	image_t		*glowMap;

	if ( !name || (name[0] == '\0') )
		return glMedia.noTexture;

	// don't try again to load a glowmap that just failed
	if ( Mod_CheckGlowmapFailed (name) )
		return glMedia.noTexture;

	glowMap = R_FindImage ((char *)name, type);

	// Check dimensions of glowmap against loaded texture size
	if ( r_glowmaps_size_check->integer && (glowMap != NULL) && (glowMap != glMedia.noTexture) )
	{
		if ( (glowMap->width != checkWidth) || (glowMap->height != checkHeight) ) {
			if (developer->integer >= 2) {
				VID_Printf (PRINT_DEVELOPER, "Glowmap %s has wrong size (%ix%i), should be (%ix%i)\n",
							glowMap->name, glowMap->width, glowMap->height, checkWidth, checkHeight);
			}
			glowMap = glMedia.noTexture;
		}
	}

	// add to list if it failed to load
	if ( !glowMap || (glowMap == glMedia.noTexture) ) {
		Mod_AddToFailedGlowmapList (name);
	//	VID_Printf (PRINT_DEVELOPER, "Added %s to failed glowmap list\n", name);
	}

	return glowMap;
}

//=======================================================

#define NUM_WALSIZES 1024

// store the names and sizes of size reference .wal files
imgNameList_t	mod_walSizeList = {0};

/*
===============
Mod_AllocWalSizeList
===============
*/
void Mod_AllocWalSizeList (void)
{
	R_AllocImageNameList (&mod_walSizeList, NUM_WALSIZES);
}


/*
===============
Mod_ClearWalSizeList
===============
*/
void Mod_ClearWalSizeList (void)
{
	R_ClearImageNameList (&mod_walSizeList);
}


/*
===============
Mod_FreeWalSizeList
===============
*/
void Mod_FreeWalSizeList (void)
{
	R_FreeImageNameList  (&mod_walSizeList);
}


/*
===============
Mod_CheckWalSizeList
===============
*/
qboolean Mod_CheckWalSizeList (const char *name, int *width, int *height)
{
	return R_CheckImageNameList (&mod_walSizeList, name, width, height);
}


/*
===============
Mod_AddToWalSizeList
===============
*/
void Mod_AddToWalSizeList (const char *name, int width, int height)
{
	R_AddToImageNameList (&mod_walSizeList, name, width, height);
}


/*
=================
Mod_GetWalSize
Adapted from Q2E
=================
*/
static void Mod_GetWalSize (const char *name, int *width, int *height)
{
	char			path[MAX_QPATH];
	byte			*data = NULL;
	miptex_t		*mt = NULL;
	dk_miptex_t		*dk_mt = NULL;
	miptex_t		json_mt = {0};
	color_t			json_color = {0};
	int				size;
	char			*jsonStr = NULL;
	qboolean		json_parsed = false;
	
	// check pointers
	if ( !name || (name[0] == '\0') || !width || !height )
		return;

	Com_sprintf (path, sizeof(path), "textures/%s.wal", name);

	if (Mod_CheckWalSizeList(name, width, height)) // check if already in list
		return;

	FS_LoadFile (path, &data); // load .wal file
	if (data != NULL)
	{
		if (*data == DK_MIPTEX_VERSION) {	// Daikatana .wal
			dk_mt = (dk_miptex_t *)data;
			*width = LittleLong (dk_mt->width);		// grab size from wal
			*height = LittleLong (dk_mt->height);
		}
		else {	// Q2 .wal
			mt = (miptex_t *)data;
			*width = LittleLong (mt->width);	// grab size from wal
			*height = LittleLong (mt->height);
		}
		FS_FreeFile ((void *)data); // free the wal
		data = NULL;
		mt = NULL;
		dk_mt = NULL;

		Mod_AddToWalSizeList (name, *width, *height); // add to list
	//	VID_Printf (PRINT_DEVELOPER, "Added %s (%ix%i) to wal size list\n", path, *width, *height);
	}
	else
	{	// Try loading .wal_json if .wal fails
		Com_sprintf (path, sizeof(path), "textures/%s.wal_json", name);
		size = FS_LoadFile (path, &data);
		jsonStr = (char *)data;
		if (jsonStr)
		{
			mt = &json_mt;
			json_parsed = Com_ParseWalJSON (path, jsonStr, size, mt, &json_color, false);
			if (json_parsed) {
				*width = mt->width;
				*height = mt->height;
				Mod_AddToWalSizeList (name, *width, *height); // add to list
			}
			FS_FreeFile (data);
			data = NULL;
			jsonStr = NULL;
		}

		if ( !json_parsed ) {
			// set null value to tell us to get actual size of texture
			*width = *height = -1;
			Mod_AddToWalSizeList (name, *width, *height); // add to list
		}
	}
}

//=======================================================

#ifdef DK_BSP_SUPPORT
/*
=================
Mod_Remap_DK_SurfFlags
=================
*/
int Mod_Remap_DK_SurfFlags (int oldFlags)
{
	int	retFlags = oldFlags, newFlags = 0;
	
	if (mod_uses_dk_flags->integer < 1) {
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
Mod_IsClassicPriAnimationTexName
=================
*/
qboolean Mod_IsClassicPriAnimationTexName (const char *fullName)
{
	const char	*shortName = NULL;

	if ( !fullName || (fullName[0] == '\0') )
		return false;

	if ( strchr(fullName, '/') )
		shortName = strrchr (fullName, '/') + 1;
	else
		shortName = fullName;

	if (strlen(shortName) < 3)		// must be at least 3 chars
		return false;
	if (shortName[0] != '+')		// must start with '+'
		return false;
	if ( (shortName[1] >= '0') && (shortName[1] <= '9') )
		return true;

	return false;
}


/*
=================
Mod_IsClassicAltAnimationTexName
=================
*/
qboolean Mod_IsClassicAltAnimationTexName (const char *fullName)
{
	const char	*shortName = NULL;

	if ( !fullName || (fullName[0] == '\0') )
		return false;

	if ( strchr(fullName, '/') )
		shortName = strrchr (fullName, '/') + 1;
	else
		shortName = fullName;

	if (strlen(shortName) < 3)		// must be at least 3 chars
		return false;
	if (shortName[0] != '+')		// must start with '+'
		return false;
	if ( ( (shortName[1] >= 'a') && (shortName[1] <= 'z') ) || ( (shortName[1] >= 'A') && (shortName[1] <= 'Z') ) )
		return true;

	return false;
}


/*
=================
Mod_IsClassicAnimationTexName
=================
*/
qboolean Mod_IsClassicAnimationTexName (const char *name)
{
	return ( Mod_IsClassicPriAnimationTexName(name) || Mod_IsClassicAltAnimationTexName(name) );
}


/*
=================
Mod_ScanForClassicTextureAnimation
=================
*/
void Mod_ScanForClassicTextureAnimation (mtexinfo_t *tex)
{
	int			classicAnimPriCount = 0;
	int			classicAnimAltCount = 0;
	mtexinfo_t	*step = NULL;
	qboolean	correctClassicAnim = false;

	if ( !r_classic_tex_anims->integer )
		return;
	if (tex->image == glMedia.noTexture)
		return;
	// Is this an animation loop with proper Q1-style names?
	if ( !Mod_IsClassicAnimationTexName(tex->image->name) )
		return;
	if (tex->numframes < 2)
		return;
	// Skip textures in anim loops that have aleady been counted
	if ( (tex->numPriFrames != 0) || (tex->numAltFrames != 0) )
		return;

	if ( Mod_IsClassicPriAnimationTexName(tex->image->name) )
		classicAnimPriCount++;
	else if ( Mod_IsClassicAltAnimationTexName(tex->image->name) )
		classicAnimAltCount++;
	// Count primary and alternate animation frames
	for (step = tex->next; step && step != tex; step = step->next)
	{
		if ( (step->image == glMedia.noTexture) || !Mod_IsClassicAnimationTexName(step->image->name) )	// must have proper animation name
			continue;
		// No additional checks are necessary here, as we can safely assume that
		// texture set creators will link these correctly by name and order.
		if ( Mod_IsClassicPriAnimationTexName(step->image->name) )
			classicAnimPriCount++;
		else if ( Mod_IsClassicAltAnimationTexName(step->image->name) )
			classicAnimAltCount++;
	}
	// Assign frame counts to texinfo if they add up to texinfo's numframes
	if ( (classicAnimPriCount > 0) && (classicAnimAltCount > 0) && ((classicAnimPriCount + classicAnimAltCount) == tex->numframes) )
	{
		if (developer->integer >= 2) {
			VID_Printf (PRINT_DEVELOPER, "Texture (%s): found both primary (%i) and alternate (%i) classic animation frame names\n",
						tex->image->name, classicAnimPriCount, classicAnimAltCount);
		}
		correctClassicAnim = true;
		// Copy frame totals to each animation frame
		tex->numPriFrames = classicAnimPriCount;
		tex->numAltFrames = classicAnimAltCount;
		for (step = tex->next; step && step != tex; step = step->next) {
			step->numPriFrames = classicAnimPriCount;
			step->numAltFrames = classicAnimAltCount;
		}
	}

	if ( !correctClassicAnim ) {
		// Set invalid value for each animation frame so we don't scan them again
		tex->numPriFrames = tex->numAltFrames = -1;
		for (step = tex->next; step && step != tex; step = step->next) {
			step->numPriFrames = step->numAltFrames = -1;
		}
	}
}


/*
=================
Mod_LoadTexinfo
=================
*/
void Mod_LoadTexinfo (lump_t *l)
{
	texinfo_t *in;
	mtexinfo_t *out, *step;
	int 	i, j, count;
	char	name[MAX_QPATH];
	char	textureName[40];	// Knightmare added, keep this the same size or larger than texinfo_t.texture!
	int		next;

	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s",loadmodel->name);
	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc ( count*sizeof(*out));	

	loadmodel->texinfo = out;
	loadmodel->numtexinfo = count;

	for ( i = 0; i < count; i++, in++, out++)
	{
		for (j = 0; j < 8; j++)
			out->vecs[0][j] = LittleFloat (in->vecs[0][j]);

		// remap flags for DK BSPs
#ifdef DK_BSP_SUPPORT
		if ( (loadmodel->bspVersion == DK_BSPVERSION) && (mod_uses_dk_flags->integer >= 1) )
			out->flags = Mod_Remap_DK_SurfFlags (LittleLong (in->flags));
		else
#endif	// DK_BSP_SUPPORT
			out->flags = LittleLong (in->flags);
		out->value = LittleLong (in->value);	// added texinfo value

		// Knightmare- init Q1-style animation frame counters
		out->numPriFrames = out->numAltFrames = 0;

		next = LittleLong (in->nexttexinfo);
		if (next > 0)
			out->next = loadmodel->texinfo + next;
		else
		    out->next = NULL;

		Q_strncpyz (textureName, sizeof(textureName), in->texture);

		// Force texture name to lowercase for Unix builds
#if !defined (_WIN32) || (__APPLE__) || (MACOSX)
		Q_strlwr (textureName);
#endif	// !defined (_WIN32) || (__APPLE__) || (MACOSX)

		// Set SURF_N64_UV on warp faces with N64 water or lava texture
		// This specifies the appropriate-looking version of the pixel shader warp effect
		if ( (out->flags & SURF_WARP) &&
			( (Q_strcasestr(textureName, "n64/water") != NULL) || (Q_strcasestr(textureName, "n64/lava") != NULL) ) )
			out->flags |= SURF_N64_UV;

		// Handle N64/PSX sky textures specially (24/32-bit only)
		if ( (out->flags & SURF_SKY) && (Q_strcasestr(textureName, "env/sky") != NULL) ) {
			Com_sprintf (name, sizeof(name), "textures/%s.tga", textureName);
			out->image = R_FindImage (name, it_classic_sky);
		}
		// Handle Q1 sky textures specially (.wal may be used)
		else if ( ( (out->flags & (SURF_SKY | SURF_WARP | SURF_FLOWING)) == (SURF_SKY | SURF_WARP | SURF_FLOWING) )
			&& r_classic_sky->integer )
		{
			Com_sprintf (name, sizeof(name), "textures/%s.wal", textureName);
			out->image = R_FindImage (name, it_classic_sky);

			// catch classic sky image previously loaded as a different type
			if ( (out->image != NULL) && (out->image->type != it_classic_sky) ) {
				VID_Printf (PRINT_DEVELOPER, "Mod_LoadTexinfo: texture (%s) for classic sky surface previously loaded as type %i, reloading\n",
					out->image->name, out->image->type);
				R_FreeImage (out->image);
				out->image = R_FindImage (name, it_classic_sky);
			}
		}
		else {
			Com_sprintf (name, sizeof(name), "textures/%s.wal", textureName);
			out->image = Mod_FindTexture (name, it_wall); // was R_FindImage
		}

		if ( !out->image ) {
			VID_Printf (PRINT_ALL, "Couldn't load %s\n", name);
			out->image = glMedia.noTexture;
		}

		// Added glowmap support
		if (out->image != glMedia.noTexture) {
			Com_sprintf (name, sizeof(name), "textures/%s_glow.wal", textureName);
			out->glow = Mod_FindGlowmap (name, out->image->width, out->image->height, it_glowmap);
			if ( !out->glow )
				out->glow = glMedia.noTexture;
		}
		else {
			out->glow = glMedia.noTexture;
		}
		
		// Set default color (black)
		for (j = 0; j < 4; j++)
			out->color[j] = 0;
		out->color[3] = 255;

		// Q2E HACK: find .wal dimensions for texture coord generation
		// NOTE: Once Q3 map support is added, be be sure to disable this
		// for Q3 format maps, because they will be natively textured with
		// hi-res textures.
		if ( (out->image != glMedia.noTexture) && !out->image->is8Bit ) {
			Mod_GetWalSize (textureName, &out->texWidth, &out->texHeight);
		}
		else {
			out->texWidth = out->texHeight = -1;
		}

		// If no .wal texture was found, use width & height of actual texture
		if (out->texWidth == -1 || out->texHeight == -1)
		{
			out->texWidth = out->image->width;
			out->texHeight = out->image->height;
		}
	}

	// count animation frames
	for (i = 0; i < count; i++)
	{
		out = &loadmodel->texinfo[i];
		out->numframes = 1;
		for (step = out->next; step && step != out; step=step->next)
			out->numframes++;
	}

	// Knightmare- scan for Q1-style texture animations
	if (r_classic_tex_anims->integer) {
		for (i = 0; i < count; i++) {
			out = &loadmodel->texinfo[i];
			Mod_ScanForClassicTextureAnimation (out);
		}
	}
}


#ifdef DK_BSP_SUPPORT
/*
=================
Mod_DK_LoadExtTexinfo

Must be called after Mod_LoadTexinfo()!
=================
*/
void Mod_DK_LoadExtTexinfo (lump_t *l)
{
	dk_dextsurfinfo_t	*in;
	mtexinfo_t			*out;
	int 				i, count;

	in = (dk_dextsurfinfo_t *)(mod_base + l->fileofs);

	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s", loadmodel->name);

	count = loadmodel->numtexinfo;
	out = loadmodel->texinfo;

	for (i = 0; i < count; i++, in++, out++)
	{
		out->color[0] = ( (int)LittleFloat(in->color[0]) ) & 0xFF;
		out->color[1] = ( (int)LittleFloat(in->color[1]) ) & 0xFF;
		out->color[2] = ( (int)LittleFloat(in->color[2]) ) & 0xFF;
	}
}
#endif	// DK_BSP_SUPPORT


/*
================
Mod_CalcSurfaceExtents

Fills in s->texturemins[] and s->extents[]
================
*/
void Mod_CalcSurfaceExtents (msurface_t *s)
{
	float	mins[2], maxs[2], val;
	int		i,j, e;
	mvertex_t	*v;
	mtexinfo_t	*tex;
	int		bmins[2], bmaxs[2];

	mins[0] = mins[1] = 999999;
	maxs[0] = maxs[1] = -999999;

	tex = s->texinfo;
	
	for (i = 0; i < s->numedges; i++)
	{
		e = loadmodel->surfedges[s->firstedge+i];
		if (e >= 0)
			v = &loadmodel->vertexes[loadmodel->edges[e].v[0]];
		else
			v = &loadmodel->vertexes[loadmodel->edges[-e].v[1]];
		
		for (j = 0; j < 2; j++)
		{
			// Knightmare- precision fix for x64 builds
			// This calculation is sensitive to floating point precision.
			// For 32-bit builds, arithmetic is done in 80-bit x87 form and then
			// rounded down to 32-bit form to store in val.
			// Casting to long double should guarantee equivalent precision for x64.
		/*	val = v->position[0] * tex->vecs[j][0] + 
				v->position[1] * tex->vecs[j][1] +
				v->position[2] * tex->vecs[j][2] +
				tex->vecs[j][3]; */
			val = (long double)v->position[0] * (long double)tex->vecs[j][0] + 
				(long double)v->position[1] * (long double)tex->vecs[j][1] +
				(long double)v->position[2] * (long double)tex->vecs[j][2] +
				(long double)tex->vecs[j][3];
			if (val < mins[j])
				mins[j] = val;
			if (val > maxs[j])
				maxs[j] = val;
		}
	}

	for (i = 0; i < 2; i++)
	{	
	/*	bmins[i] = floor(mins[i]/16);
		bmaxs[i] = ceil(maxs[i]/16);

		s->texturemins[i] = bmins[i] * 16;
		s->extents[i] = (bmaxs[i] - bmins[i]) * 16; */

		// use lmShift for decoupled lightmaps
		bmins[i] = floor(mins[i] / (1 << s->lmShift));
		bmaxs[i] = ceil(maxs[i] / (1 << s->lmShift));

		s->texturemins[i] = bmins[i] * (1 << s->lmShift);
		s->extents[i] = (bmaxs[i] - bmins[i]) * (1 << s->lmShift);

	//	if ( !(tex->flags & TEX_SPECIAL) && s->extents[i] > 512 /* 256 */ )
	//		VID_Error (ERR_DROP, "Bad surface extents");
	}
}


/*
=================
Mod_LoadFaces
=================
*/
void Mod_LoadFaces (lump_t *l, bspx_dheader_t *xHeader)
{
	dface_t		*in;
	msurface_t 	*out;
	int			i, count, surfnum;
	int			planenum, side;
	int			ti;
	// Knightmare added
	dface_t		*testFace = NULL;
	mtexinfo_t	*testTexinfo = NULL;
	int			num_warp_zero_lightofs = 0, lightOfs = 0;
	qboolean	bad_warp_lightmaps = false;
	dlminfo_t	*lmInfo = NULL;
	size_t		lmInfoSize;
	// end Knightmare

	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s",loadmodel->name);
	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc (count * sizeof(*out));	

	loadmodel->surfaces = out;
	loadmodel->numsurfaces = count;

	currentmodel = loadmodel;

	// Knightmare- According to Paril, most maps with no warp lightmaps have a lightofs
	// value of 0 on all warp faces instead of -1. 
	// A -1 value would cause out->samples to be set to NULL, but a 0 value wouldn't.
	// So check for multiple warp faces with 0 lightofs, and disable warp lightmaps
	// if this is found.
	if ( !(loadmodel->bspFeatures & BSPF_WARPLIGHTMAPS) )	// check not needed if BSP format natively has warp lightmaps
	{
		testFace = in;
		for (surfnum = 0; surfnum < count; surfnum++, testFace++)
		{
			ti = LittleShort (testFace->texinfo);
			if (ti < 0 || ti >= loadmodel->numtexinfo)
				VID_Error (ERR_DROP, "MOD_LoadBmodel: bad texinfo number");
			testTexinfo = loadmodel->texinfo + ti;
			i = LittleLong(testFace->lightofs);
			if ( (testTexinfo->flags & SURF_WARP) && !(testTexinfo->flags & SURF_SKY) && (i == 0) )
			{
				num_warp_zero_lightofs++;
				if (num_warp_zero_lightofs >= 2) {
				//	VID_Printf (PRINT_DEVELOPER, "Mod_LoadFaces: %s has multiple warp faces with 0 lightofs.  Loading of warp lightmaps disabled.\n", loadmodel->name);
					bad_warp_lightmaps = true;
					break;
				}
			}
		}
	}
	// end Knightmare

	// check size of decoupled lightmap lump
	lmInfo = Mod_Load_BSPX_FindLump (xHeader, "DECOUPLED_LM", &lmInfoSize, mod_base);
	if ( (lmInfo != NULL) && (lmInfoSize / sizeof(dlminfo_t) != loadmodel->numsurfaces) ) {
		VID_Printf (PRINT_ALL, "Mod_LoadFaces: decoupled_lm size (%i) in %s does not match surface count %i\n",
					lmInfoSize / sizeof(dlminfo_t), loadmodel->name, loadmodel->numsurfaces);
		lmInfo = NULL;
	}
	else {
		loadmodel->bspFeatures |= BSPF_DECOUPLED_LIGHTMAPS;
	}

	R_BeginBuildingLightmaps (loadmodel);

	for ( surfnum = 0; surfnum < count; surfnum++, in++, out++)
	{
		out->firstedge = LittleLong(in->firstedge);
		out->numedges = LittleShort(in->numedges);		
		out->flags = 0;
		out->polys = NULL;

		planenum = LittleShort(in->planenum);
		side = LittleShort(in->side);
		if (side)
			out->flags |= SURF_PLANEBACK;			

		out->plane = loadmodel->planes + planenum;

		ti = LittleShort (in->texinfo);
		if (ti < 0 || ti >= loadmodel->numtexinfo)
			VID_Error (ERR_DROP, "MOD_LoadBmodel: bad texinfo number");
		out->texinfo = loadmodel->texinfo + ti;

		// lighting info
		for (i = 0; i < MAXLIGHTMAPS; i++)
			out->styles[i] = in->styles[i];

	/*	lightOfs = LittleLong(in->lightofs);
		if (lightOfs == -1) */
		// Knightmare- load decoupled lightmaps
		lightOfs = Mod_Load_BSPX_DecoupledLM (lmInfo, surfnum, out);
		if (lightOfs < 0)
		{	// set new fields for non-decoupled lightmaps
			memcpy (out->lmVecs, out->texinfo->vecs, sizeof(out->lmVecs));
			out->lmShift = DEFAULT_LM_SHIFT;
			out->lmVecScale[0] = 1.0f;
			out->lmVecScale[1] = 1.0f;

			Mod_CalcSurfaceExtents (out);

			lightOfs = LittleLong(in->lightofs);
		}
		if ( (lightOfs == -1) || (loadmodel->lightdata == NULL) )
			out->samples = NULL;
		else
			out->samples = loadmodel->lightdata + lightOfs;
		// end Knightmare
		
		// set the drawing flags
		// Knightmare- Q1-style classic sky
		if ( (out->texinfo->flags & SURF_SKY) && (out->texinfo->image->type == it_classic_sky) )
		{
			out->flags |= SURF_DRAWCLASSICSKY;
			out->samples = NULL;
			out->isLightmapped = false;
			R_SubdivideClassicSkySurface (out);	// cut up polygon for dome effect
		}
		else if (out->texinfo->flags & SURF_WARP)
		{
			out->flags |= SURF_DRAWTURB;
#ifdef WARP_LIGHTMAPS
			// Knightmare- create lightmaps if surface has light data and has properly subdivided size
			if ( ((loadmodel->bspFeatures & BSPF_WARPLIGHTMAPS) || ( r_load_warp_lightmaps->integer && !bad_warp_lightmaps ))
				&& (out->samples != NULL)
			//	&& ((out->extents[0]>>4)+1 <= LM_BLOCK_WIDTH)
			//	&& ((out->extents[1]>>4)+1 <= LM_BLOCK_HEIGHT) )
			// use lmShift for decoupled lightmaps
				&& ((out->extents[0] >> out->lmShift) + 1 <= LM_BLOCK_WIDTH)
				&& ((out->extents[1] >> out->lmShift) + 1 <= LM_BLOCK_HEIGHT) )
			{
				out->isLightmapped = true;
				R_CreateSurfaceLightmap (out);
				if ( !(loadmodel->bspFeatures & BSPF_WARPLIGHTMAPS) )
					loadmodel->warpLightmapOverride = true;		// warp lightmaps are now force-loaded
			}
			else	// Knightmare- only do this for unlit warp faces!
#endif	// WARP_LIGHTMAPS
			{
			/*	for (i = 0; i < 2; i++)
				{
					out->extents[i] = (WORLD_SIZE*2);	// was 16384
					out->texturemins[i] = -WORLD_SIZE;	// was -8192
				} */
				out->samples = NULL;
				out->isLightmapped = false;
			}
			// end Knightmare

			R_SubdivideSurface (out);	// cut up polygon for warps
		}
		// Knightmare- Psychospaz's envmapping
		// windows get glass (envmap) effect... -psychospaz
		// but warp surfaces and solid alphas don't
		else if ( out->texinfo->flags & (SURF_TRANS33|SURF_TRANS66) )
			 // && ( (out->texinfo->flags & (SURF_TRANS33|SURF_TRANS66)) != (SURF_TRANS33|SURF_TRANS66) ) )
		{
			if ( !(out->texinfo->flags & SURF_NOLIGHTENV) )
				out->flags |= SURF_ENVMAP;
		}

		// create lightmaps and polygons
		if ( !(out->texinfo->flags & (SURF_SKY|SURF_WARP) ) )
		{
			out->isLightmapped = true;
			R_CreateSurfaceLightmap (out);
		}

		// Warp and Q1-style classic sky surfaces are already subdivided
		if ( !(out->texinfo->flags & SURF_WARP) && !(out->flags & SURF_DRAWCLASSICSKY) ) {
			R_BuildPolygonFromSurface (out);
		}
	}

	R_EndBuildingLightmaps ();
}


/*
=================
Mod_SetParent
=================
*/
void Mod_SetParent (mnode_t *node, mnode_t *parent)
{
	node->parent = parent;
	if (node->contents != -1)
		return;
	Mod_SetParent (node->children[0], node);
	Mod_SetParent (node->children[1], node);
}


/*
=================
Mod_LoadNodes
=================
*/
void Mod_LoadNodes (lump_t *l)
{
	int			i, j, count, p;
	dnode_t		*in;
	mnode_t 	*out;

	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s",loadmodel->name);
	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc ( count*sizeof(*out));	

	loadmodel->nodes = out;
	loadmodel->numnodes = count;

	for ( i = 0; i < count; i++, in++, out++)
	{
		for (j = 0; j < 3; j++)
		{
			out->minmaxs[j] = LittleShort (in->mins[j]);
			out->minmaxs[3+j] = LittleShort (in->maxs[j]);
		}
	
		p = LittleLong(in->planenum);
		out->plane = loadmodel->planes + p;

		out->firstsurface = LittleShort (in->firstface);
		out->numsurfaces = LittleShort (in->numfaces);
		out->contents = -1;	// differentiate from leafs

		for (j = 0; j < 2; j++)
		{
			p = LittleLong (in->children[j]);
			if (p >= 0)
				out->children[j] = loadmodel->nodes + p;
			else
				out->children[j] = (mnode_t *)(loadmodel->leafs + (-1 - p));
		}
	}
	
	Mod_SetParent (loadmodel->nodes, NULL);	// sets nodes and leafs
}


/*
=================
Mod_LoadLeafs
=================
*/
void Mod_LoadLeafs (lump_t *l)
{
	dleaf_t 	*in;
	mleaf_t 	*out;
	int			i, j, count, p;
	glpoly_t	*poly;

	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s",loadmodel->name);
	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc ( count*sizeof(*out));	

	loadmodel->leafs = out;
	loadmodel->numleafs = count;

	for ( i = 0; i < count; i++, in++, out++)
	{
		for (j = 0; j < 3; j++)
		{
			out->minmaxs[j] = LittleShort (in->mins[j]);
			out->minmaxs[3+j] = LittleShort (in->maxs[j]);
		}

		p = LittleLong(in->contents);
		out->contents = p;

		out->cluster = LittleShort(in->cluster);
		out->area = LittleShort(in->area);

		out->firstmarksurface = loadmodel->marksurfaces +
			(unsigned short)LittleShort(in->firstleafface);	// Knightmare- make sure this doesn't turn negative!
		out->nummarksurfaces = LittleShort(in->numleaffaces);
		
		// underwater flag for caustics
		if (out->contents & (MASK_WATER) )
		{	unsigned int flag;
			if (out->contents & CONTENTS_LAVA)
				flag = SURF_UNDERLAVA;
			else if (out->contents & CONTENTS_SLIME)
				flag = SURF_UNDERSLIME;
			else
				flag = SURF_UNDERWATER;
			for (j = 0; j < out->nummarksurfaces; j++)
			{
				out->firstmarksurface[j]->flags |= flag;
				for (poly = out->firstmarksurface[j]->polys; poly; poly=poly->next)
					poly->flags |= flag;
			}
		}
	}	
}


#ifdef DK_BSP_SUPPORT
/*
=================
Mod_DK_LoadLeafs

Leaf loading for Daikatana BSPs
=================
*/
void Mod_DK_LoadLeafs (lump_t *l)
{
	dk_dleaf_t 		*in = NULL;
	mleaf_t 		*out = NULL;
	int				i, j, count = 0, p = 0;
	glpoly_t		*poly = NULL;

	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s",loadmodel->name);
	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc (count*sizeof(*out));	

	loadmodel->leafs = out;
	loadmodel->numleafs = count;

	for (i = 0; i < count; i++, in++, out++)
	{
		for (j = 0; j < 3; j++)
		{
			out->minmaxs[j] = LittleShort (in->mins[j]);
			out->minmaxs[3+j] = LittleShort (in->maxs[j]);
		}

		p = LittleLong(in->contents);
		out->contents = p;

		out->cluster = LittleShort(in->cluster);
		out->area = LittleShort(in->area);

		out->firstmarksurface = loadmodel->marksurfaces +
			(unsigned short)LittleShort(in->firstleafface);	// Knightmare- make sure this doesn't turn negative!
		out->nummarksurfaces = LittleShort(in->numleaffaces);
		
		// underwater flag for caustics
		if (out->contents & (MASK_WATER))
		{	unsigned int flag;
			if (out->contents & CONTENTS_LAVA)
				flag = SURF_UNDERLAVA;
			else if (out->contents & CONTENTS_SLIME)
				flag = SURF_UNDERSLIME;
			else
				flag = SURF_UNDERWATER;
			for (j = 0; j < out->nummarksurfaces; j++)
			{
				out->firstmarksurface[j]->flags |= flag;
				for (poly = out->firstmarksurface[j]->polys; poly; poly=poly->next)
					poly->flags |= flag;
			}
		}

	}
}
#endif	// DK_BSP_SUPPORT


/*
=================
Mod_LoadMarksurfaces
=================
*/
void Mod_LoadMarksurfaces (lump_t *l)
{	
	int				i, j, count;
	unsigned short	*in;	// Knightmare- changed to unsigned short
	msurface_t		**out;
	
	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s",loadmodel->name);
	count = l->filelen / sizeof(*in);
	out = Hunk_Alloc (count * sizeof(*out));	

	loadmodel->marksurfaces = out;
	loadmodel->nummarksurfaces = count;

	for (i = 0; i < count; i++)
	{
		j = (unsigned short)LittleShort(in[i]);	// Knightmare- make this unsigned!
		if ( (j < 0) || ( j >= loadmodel->numsurfaces) )
			VID_Error (ERR_DROP, "Mod_ParseMarksurfaces: bad surface number");
		out[i] = loadmodel->surfaces + j;
	}
}


/*
=================
Mod_LoadSurfedges
=================
*/
void Mod_LoadSurfedges (lump_t *l)
{	
	int		i, count;
	int		*in, *out;
	
	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s",loadmodel->name);
	count = l->filelen / sizeof(*in);
	if (count < 1 || count >= MAX_MAP_SURFEDGES)
		VID_Error (ERR_DROP, "MOD_LoadBmodel: bad surfedges count in %s: %i",
		loadmodel->name, count);

	out = Hunk_Alloc ( count*sizeof(*out));	

	loadmodel->surfedges = out;
	loadmodel->numsurfedges = count;

	for ( i = 0; i < count; i++)
		out[i] = LittleLong (in[i]);
}


/*
=================
Mod_LoadPlanes
=================
*/
void Mod_LoadPlanes (lump_t *l)
{
	int			i, j;
	cplane_t	*out;
	dplane_t 	*in;
	int			count;
	int			bits;
	
	in = (void *)(mod_base + l->fileofs);
	if (l->filelen % sizeof(*in))
		VID_Error (ERR_DROP, "MOD_LoadBmodel: funny lump size in %s",loadmodel->name);
	count = l->filelen / sizeof(*in);

//original bug- Quake2Max
//	out = Hunk_Alloc ( count*2*sizeof(*out));
	out = Hunk_Alloc ( count*sizeof(*out));	
	
	loadmodel->planes = out;
	loadmodel->numplanes = count;

	for ( i = 0; i < count; i++, in++, out++)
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
Mod_Load_Q2_BrushModel
=================
*/
void Mod_Load_Q2_BrushModel (model_t *mod, void *buffer)
{
	int				i;
	size_t			hunkSize = 0x4000000;
	size_t			lightGridSize = 0, decoupledLMSize = 0;	// faceNormalsSize = 0
	dheader_t		*header = NULL;
	bspx_dheader_t	*xHeader = NULL;
	mmodel_t 		*bm = NULL;
	qboolean		hasDecoupledLM = false;
	qboolean		hasLightgrid = false;
//	qboolean		hasFaceNormals = false;
	
	loadmodel->type = mod_brush;
	if (loadmodel != mod_known)
		VID_Error (ERR_DROP, "Loaded a brush model after the world");

	header = (dheader_t *)buffer;

	i = LittleLong (header->version);
	if (i != Q2_BSPVERSION) {
		VID_Error (ERR_DROP, "Mod_Load_Q2_BrushModel: %s has wrong version number (%i should be %i)", mod->name, i, Q2_BSPVERSION);
	}

	// check for BSPX header
	xHeader = Mod_Load_BSPX_Header (mod, (byte *)buffer, Q2_BSPVERSION);
/*	if (xHeader != NULL) {
		VID_Printf (PRINT_DEVELOPER, "Mod_Load_Q2_BrushModel: found BSPX header in map %s\n", mod->name);
	} */
	if ( Mod_Load_BSPX_FindLump(xHeader, "DECOUPLED_LM", &decoupledLMSize, mod_base) ) {
		hasDecoupledLM = true;
		VID_Printf (PRINT_DEVELOPER, "Mod_Load_Q2_BrushModel: found decoupled lightmap lump of size %i in %s\n", decoupledLMSize, mod->name);
	}
	if ( Mod_Load_BSPX_FindLump(xHeader, "LIGHTGRID_OCTREE", &lightGridSize, mod_base) ) {
		hunkSize += lightGridSize * 4;
		hasLightgrid = true;
	//	VID_Printf (PRINT_DEVELOPER, "Mod_Load_Q2_BrushModel: found lightgrid lump of size %i in %s\n", lightGridSize, mod->name);
	}
/*	if ( Mod_Load_BSPX_FindLump(xHeader, "FACENORMALS", &faceNormalsSize, mod_base) ) {
		hasFaceNormals = true;
		VID_Printf (PRINT_DEVELOPER, "Mod_Load_Q2_BrushModel: found facenormals lump of size %i in %s\n", faceNormalsSize, mod->name);
	} */

	loadmodel->extradata = Hunk_Begin (hunkSize);
	loadmodel->bspFeatures = 0;					// set BSP features flags
	loadmodel->warpLightmapOverride = false;	// starts as false, can be set to true in Mod_LoadFaces()

	// swap all the lumps
	mod_base = (byte *)header;

	for (i = 0; i < sizeof(dheader_t)/4; i++)
		((int *)header)[i] = LittleLong ( ((int *)header)[i]);

	// load into heap	
	Mod_LoadVertexes (&header->lumps[LUMP_VERTEXES]);
	Mod_LoadEdges (&header->lumps[LUMP_EDGES]);
	Mod_LoadSurfedges (&header->lumps[LUMP_SURFEDGES]);
	Mod_LoadLighting (&header->lumps[LUMP_LIGHTING]);
	Mod_LoadPlanes (&header->lumps[LUMP_PLANES]);

	Mod_LoadTexinfo (&header->lumps[LUMP_TEXINFO]);

	Mod_LoadFaces (&header->lumps[LUMP_FACES], xHeader);
	Mod_LoadMarksurfaces (&header->lumps[LUMP_LEAFFACES]);
	Mod_LoadVisibility (&header->lumps[LUMP_VISIBILITY]);
	Mod_LoadLeafs (&header->lumps[LUMP_LEAFS]);
	Mod_LoadNodes (&header->lumps[LUMP_NODES]);
	Mod_LoadSubmodels (&header->lumps[LUMP_MODELS]);
	mod->numframes = 2;		// regular and alternate animation

	// load the lightgrid
	if (hasLightgrid) {
		mod->lightGrid = Mod_Load_BSPX_Lightgrid(xHeader, mod_base);
		if (mod->lightGrid != NULL) {
			VID_Printf (PRINT_DEVELOPER, "Mod_Load_Q2_BrushModel: successfully loaded lightgrid lump of size %i in %s\n", lightGridSize, mod->name);
			loadmodel->bspFeatures |= BSPF_LIGHTGRID;
		}
	}
	else {
		mod->lightGrid = NULL;
	}

	//
	// set up the submodels
	//
	for (i = 0; i < mod->numsubmodels; i++)
	{
		model_t	*starmod;

		bm = &mod->submodels[i];
		starmod = &mod_inline[i];

		*starmod = *loadmodel;
		
		starmod->firstmodelsurface = bm->firstface;
		starmod->nummodelsurfaces = bm->numfaces;
		starmod->firstnode = bm->headnode;
		if (starmod->firstnode >= loadmodel->numnodes)
			VID_Error (ERR_DROP, "Inline model %i has bad firstnode", i);

		VectorCopy (bm->maxs, starmod->maxs);
		VectorCopy (bm->mins, starmod->mins);
		starmod->radius = bm->radius;
	
		if (i == 0)
			*loadmodel = *starmod;

		starmod->numleafs = bm->visleafs;
	}
}


#ifdef DK_BSP_SUPPORT
/*
=================
Mod_Load_DK_BrushModel

Variant of Mod_LoadBrushModel for Daikatana BSPs
=================
*/
void Mod_Load_DK_BrushModel (model_t *mod, void *buffer)
{
	int				i;
	size_t			hunkSize = 0x4800000;	// must be larger than Q2 format
	size_t			lightGridSize = 0, decoupledLMSize = 0;	// faceNormalsSize = 0
	dk_dheader_t	*header = NULL;
	bspx_dheader_t	*xHeader = NULL;
	mmodel_t 		*bm = NULL;
	qboolean		hasDecoupledLM = false;
	qboolean		hasLightgrid = false;
//	qboolean		hasFaceNormals = false;
	
	loadmodel->type = mod_brush;
	if (loadmodel != mod_known)
		VID_Error (ERR_DROP, "Loaded a brush model after the world");

	header = (dk_dheader_t *)buffer;

	i = LittleLong (header->version);
	if (i != DK_BSPVERSION) {
		VID_Error (ERR_DROP, "Mod_Load_DK_BrushModel: %s has wrong version number (%i should be %i)", mod->name, i, DK_BSPVERSION);
	}

	// check for BSPX header
	xHeader = Mod_Load_BSPX_Header (mod, (byte *)buffer, DK_BSPVERSION);
/*	if (xHeader != NULL) {
		VID_Printf (PRINT_DEVELOPER, "Mod_Load_DK_BrushModel: found BSPX header in map %s\n", mod->name);
	} */
	if ( Mod_Load_BSPX_FindLump(xHeader, "DECOUPLED_LM", &decoupledLMSize, mod_base) ) {
		hasDecoupledLM = true;
		VID_Printf (PRINT_DEVELOPER, "Mod_Load_DK_BrushModel: found decoupled lightmap lump of size %i in %s\n", decoupledLMSize, mod->name);
	}
	if ( Mod_Load_BSPX_FindLump(xHeader, "LIGHTGRID_OCTREE", &lightGridSize, mod_base) ) {
		hunkSize += lightGridSize * 4;
		hasLightgrid = true;
	//	VID_Printf (PRINT_DEVELOPER, "Mod_Load_DK_BrushModel: found lightgrid lump of size %i in %s\n", lightGridSize, mod->name);
	}
/*	if ( Mod_Load_BSPX_FindLump(xHeader, "FACENORMALS", &faceNormalsSize, mod_base) ) {
		hasFaceNormals = true;
		VID_Printf (PRINT_DEVELOPER, "Mod_Load_DK_BrushModel: found facenormals lump of size %i in %s\n", faceNormalsSize, mod->name);
	} */

	loadmodel->extradata = Hunk_Begin (hunkSize);
	loadmodel->bspFeatures = (BSPF_WARPLIGHTMAPS|BSPF_FOGVOLUMES);	// set BSP features flags
	loadmodel->warpLightmapOverride = false;						// this is always false for DK BSPs

	// swap all the lumps
	mod_base = (byte *)header;

	for (i = 0; i < sizeof(dk_dheader_t)/4; i++)
		((int *)header)[i] = LittleLong ( ((int *)header)[i]);

	// load into heap	
	Mod_LoadVertexes (&header->lumps[LUMP_VERTEXES]);
	Mod_LoadEdges (&header->lumps[LUMP_EDGES]);
	Mod_LoadSurfedges (&header->lumps[LUMP_SURFEDGES]);
	Mod_LoadLighting (&header->lumps[LUMP_LIGHTING]);
	Mod_LoadPlanes (&header->lumps[LUMP_PLANES]);

	Mod_LoadTexinfo (&header->lumps[LUMP_TEXINFO]);
	Mod_DK_LoadExtTexinfo (&header->lumps[DK_LUMP_EXTSURFINFO]);

	Mod_LoadFaces (&header->lumps[LUMP_FACES], xHeader);
	Mod_LoadMarksurfaces (&header->lumps[LUMP_LEAFFACES]);
	Mod_LoadVisibility (&header->lumps[LUMP_VISIBILITY]);
	Mod_DK_LoadLeafs (&header->lumps[LUMP_LEAFS]);
	Mod_LoadNodes (&header->lumps[LUMP_NODES]);
	Mod_LoadSubmodels (&header->lumps[LUMP_MODELS]);
	mod->numframes = 2;		// regular and alternate animation

	// load the lightgrid
	if (hasLightgrid) {
		mod->lightGrid = Mod_Load_BSPX_Lightgrid(xHeader, mod_base);
		if (mod->lightGrid != NULL) {
			VID_Printf (PRINT_DEVELOPER, "Mod_Load_DK_BrushModel: successfully loaded lightgrid lump of size %i in %s\n", lightGridSize, mod->name);
			loadmodel->bspFeatures |= BSPF_LIGHTGRID;
		}
	}
	else {
		mod->lightGrid = NULL;
	}

	//
	// set up the submodels
	//
	for (i = 0; i < mod->numsubmodels; i++)
	{
		model_t	*starmod;

		bm = &mod->submodels[i];
		starmod = &mod_inline[i];

		*starmod = *loadmodel;
		
		starmod->firstmodelsurface = bm->firstface;
		starmod->nummodelsurfaces = bm->numfaces;
		starmod->firstnode = bm->headnode;
		if (starmod->firstnode >= loadmodel->numnodes)
			VID_Error (ERR_DROP, "Inline model %i has bad firstnode", i);

		VectorCopy (bm->maxs, starmod->maxs);
		VectorCopy (bm->mins, starmod->mins);
		starmod->radius = bm->radius;
	
		if (i == 0)
			*loadmodel = *starmod;

		starmod->numleafs = bm->visleafs;
	}

}
#endif	// DK_BSP_SUPPORT

/*
===============================================================================

					BSPX LOADING

===============================================================================
*/

/*
=================
Mod_Load_BSPX_ReadByte
=================
*/
byte Mod_Load_BSPX_ReadByte (readContext_t *rContext)
{
	if ( (rContext->offset < 0) || (rContext->offset >= rContext->size) ) {
		VID_Error (ERR_DROP, "Mod_Load_BSPX_ReadByte: read from outside %i\n", rContext->offset);
		return 0;
	}
	return rContext->data[rContext->offset++];
}


/*
=================
Mod_Load_BSPX_ReadInt
=================
*/
int Mod_Load_BSPX_ReadInt (readContext_t *rContext)
{
	int		r;

	r = (int)Mod_Load_BSPX_ReadByte(rContext) << 0;
	r |= (int)Mod_Load_BSPX_ReadByte(rContext) << 8;
	r |= (int)Mod_Load_BSPX_ReadByte(rContext) << 16;
	r |= (int)Mod_Load_BSPX_ReadByte(rContext) << 24;
	return r;
}


/*
=================
Mod_Load_BSPX_ReadFloat
=================
*/
float Mod_Load_BSPX_ReadFloat (readContext_t *rContext)
{
	union
	{
		float	f;
		int		i;
	} dat;
	dat.i = Mod_Load_BSPX_ReadInt(rContext);
	return dat.f;
}


/*
=================
Mod_Load_BSPX_Header
=================
*/
bspx_dheader_t *Mod_Load_BSPX_Header (model_t *mod, byte *mod_base, int bspVersion)
{
	int				i, numLumps, xOfs = 0;
	int				xLumpOfs, xLumpLen;
	dheader_t		*Q2_bspHeader = NULL;
	dk_dheader_t	*DK_bspHeader = NULL;
	bspx_dheader_t	*xHeader = NULL;
	bspx_lump_t		*xLump = NULL;

	if ( !mod || !mod_base )
		return NULL;

	// find end of last lump in BSP
	if (bspVersion == Q2_BSPVERSION) {
		Q2_bspHeader = (dheader_t *)mod_base;
		for (i = 0; i < HEADER_LUMPS; i++) {
			xOfs = max(xOfs, (Q2_bspHeader->lumps[i].fileofs + Q2_bspHeader->lumps[i].filelen + 3) & ~3);
		}
	}
	else if (bspVersion == DK_BSPVERSION) {
		DK_bspHeader = (dk_dheader_t *)mod_base;
		for (i = 0; i < DK_HEADER_LUMPS; i++) {
			xOfs = max(xOfs, (DK_bspHeader->lumps[i].fileofs + DK_bspHeader->lumps[i].filelen + 3) & ~3);
		}
	}
	else {	// unsupported BSP format
		return NULL;
	}

	if (xOfs + sizeof(bspx_dheader_t) > modfilelen) {
		// past end of BSP file, so no BSPX
		return NULL;
	}

	xHeader = (bspx_dheader_t *)(mod_base + xOfs);
	if (LittleLong (xHeader->ident) != BSPXHEADER) {
		VID_Printf (PRINT_ALL, "Mod_Load_BSPX_Header: incorrect BSPX header identifier in %s\n", mod->name);
		return NULL;
	}

	numLumps = LittleLong (xHeader->numlumps);

	if ( (numLumps < 0) || ((xOfs + sizeof(bspx_dheader_t) + numLumps * sizeof(bspx_lump_t)) >  modfilelen ) ) {
		VID_Printf (PRINT_ALL, "Mod_Load_BSPX_Header: funny BSPX lump size\n", mod->name);
		return NULL;
	}

	// byte-swap lump data and sanity check
	xLump = (bspx_lump_t *)(xHeader + 1);
	for (i = 0; i < numLumps; i++, xLump++)
	{
		xLumpOfs = LittleLong (xLump->fileofs);
		xLumpLen = LittleLong (xLump->filelen);
		if ( (xLumpOfs < 0) || (xLumpLen < 0) || ((xLumpOfs + xLumpLen) > modfilelen) ) {
			VID_Printf (PRINT_ALL, "Mod_Load_BSPX_Header: BSPX lump %i has bad offset or size\n", i);
			return NULL;
		}
	}

	return xHeader;
}


/*
=================
Mod_Load_BSPX_FindLump
=================
*/
void *Mod_Load_BSPX_FindLump (bspx_dheader_t *xHeader, const char *lumpName, size_t *lumpSize, byte *mod_base)
{
	int				i, numLumps;
	bspx_lump_t		*xLump = NULL;

	if ( !xHeader )
		return NULL;

	numLumps = LittleLong (xHeader->numlumps);
	xLump = (bspx_lump_t *)(xHeader + 1);

	for (i = 0; i < numLumps; i++, xLump++)
	{
		if ( !strncmp(xLump->lumpname, lumpName, sizeof(xLump->lumpname)) ) {
			if (lumpSize) {
				*lumpSize = LittleLong (xLump->filelen);
			}
			return mod_base + LittleLong (xLump->fileofs);
		}
	}

	return NULL;
}


/*
=================
Mod_Load_BSPX_DecoupledLM
=================
*/
int Mod_Load_BSPX_DecoupledLM (dlminfo_t *lmInfo, int surfNum, msurface_t *out)
{
	int			i, j, lmWidth, lmHeight;
	float		v0, v1;
	dlminfo_t	*pLMInfo = NULL;

	if ( !lmInfo ) {
		return -1;
	}

	pLMInfo = lmInfo + surfNum;
	lmWidth = LittleShort (pLMInfo->lmwidth);
	lmHeight = LittleShort (pLMInfo->lmheight);

	if ( (lmWidth <= 0) || (lmHeight <= 0) ) {
		return -1;
	}

	for (i = 0; i < 2; i++) {
		for (j = 0; j < 4; j++) {
			out->lmVecs[i][j] = LittleFloat (pLMInfo->vecs[i][j]);
		}
	}
	out->extents[0] = (short)(lmWidth - 1);
	out->extents[1] = (short)(lmHeight - 1);
	out->lmShift = 0;
	out->texturemins[0] = 0;
	out->texturemins[1] = 0;

	v0 = VectorLength(out->lmVecs[0]);
	out->lmVecScale[0] = (v0 > 0.0f) ? 1.0f / v0 : 0.0f;
	v1 = VectorLength(out->lmVecs[1]);
	out->lmVecScale[1] = (v1 > 0.0f) ? 1.0f / v1 : 0.0f;

	return LittleLong (pLMInfo->lightofs);
}


/*
=================
Mod_Load_BSPX_Lightgrid
=================
*/
lightgrid_t *Mod_Load_BSPX_Lightgrid (bspx_dheader_t *xHeader, byte *mod_base)
{
	int					size[3], discard;
	unsigned int		numStyles, numNodes, numLeafs, rootNode, numLeafSamples = 0, leafSize[3];
	size_t				nodeStart, lightGridSize;
	unsigned int		i, j, k, s;
	vec3_t				step, mins;
	lightgrid_sample_t	*lgSamples = NULL;
	lightgrid_t			*lightGrid = NULL;
	readContext_t		rContext = {0};

	rContext.data = Mod_Load_BSPX_FindLump(xHeader, "LIGHTGRID_OCTREE", &rContext.size, mod_base);
	if ( !rContext.data) {
		return NULL;
	}

	for (i = 0; i < 3; i++) {
		step[i] = Mod_Load_BSPX_ReadFloat (&rContext);
	}
	for (i = 0; i < 3; i++) {
		size[i] = Mod_Load_BSPX_ReadInt (&rContext);
	}
	for (i = 0; i < 3; i++) {
		mins[i] = Mod_Load_BSPX_ReadFloat (&rContext);
	}

	numStyles = Mod_Load_BSPX_ReadByte (&rContext);
	rootNode = Mod_Load_BSPX_ReadInt (&rContext);
	numNodes = Mod_Load_BSPX_ReadInt (&rContext);
	nodeStart = rContext.offset;
	rContext.offset += 11 * 4 * numNodes;
	numLeafs = Mod_Load_BSPX_ReadInt (&rContext);

	for (i = 0; i < numLeafs; i++)
	{
		rContext.offset += 12;
		for (j = 0; j < 3; j++) {
			leafSize[j] = Mod_Load_BSPX_ReadInt (&rContext);
		}

		j = leafSize[0] * leafSize[1] * leafSize[2];
		numLeafSamples += j;
		while (j-- > 0) {
			s = Mod_Load_BSPX_ReadByte (&rContext);
			if (s == 255)
				continue;
			rContext.offset += s * 4;
		}

	}

	// alloc and zero lightgrid
	lightGridSize = sizeof(lightgrid_t) +
					sizeof(lightgrid_leaf_t) * numLeafs +
					sizeof(lightgrid_node_t) * numNodes +
					sizeof(lightgrid_sample_t) * numLeafSamples;
	lightGrid = Hunk_Alloc (lightGridSize);
	memset (lightGrid, 0xCC, lightGridSize);

	lightGrid->numLeafs = numLeafs;
	lightGrid->numNodes = numNodes;
	lightGrid->leafs = (lightgrid_leaf_t *)(lightGrid + 1);
	lightGrid->nodes = (lightgrid_node_t *)(lightGrid->leafs + numLeafs);
	lightGrid->rootNode = rootNode;
	VectorCopy (mins, lightGrid->mins);
	VectorCopy (size, lightGrid->count);

	lgSamples = (lightgrid_sample_t *)(lightGrid->nodes + numNodes);

	for (i = 0; i < 3; i++) {
		lightGrid->gridScale[i] = 1.0f / step[i];
	}

	rContext.offset = nodeStart;

	for (i = 0; i < numNodes; i++)
	{
		for (j = 0; j < 3; j++) {
			lightGrid->nodes[i].mid[j] = Mod_Load_BSPX_ReadInt (&rContext);
		}
		for (j = 0; j < 8; j++) {
			lightGrid->nodes[i].child[j] = Mod_Load_BSPX_ReadInt (&rContext);
		}
	}

	rContext.offset += 4;
	for (i = 0; i < numLeafs; i++)
	{
		for (j = 0; j < 3; j++) {
			lightGrid->leafs[i].mins[j] = Mod_Load_BSPX_ReadInt (&rContext);
		}
		for (j = 0; j < 3; j++) {
			lightGrid->leafs[i].size[j] = Mod_Load_BSPX_ReadInt (&rContext);
		}
		lightGrid->leafs[i].rgbValues = lgSamples;

		j = lightGrid->leafs[i].size[0] * lightGrid->leafs[i].size[1] * lightGrid->leafs[i].size[2];
		while (j-- > 0)
		{
			s = Mod_Load_BSPX_ReadByte (&rContext);
			if (s == 0xFF) {
				memset (lgSamples, 0, sizeof(lightgrid_sample_t));
			}
			else
			{
				for (k = 0; k < s; k++)
				{
					if (k >= 4) {
						discard = Mod_Load_BSPX_ReadInt (&rContext);
					}
					else {
						lgSamples->map[k].style = Mod_Load_BSPX_ReadByte (&rContext);
						lgSamples->map[k].rgb[0] = Mod_Load_BSPX_ReadByte (&rContext);
						lgSamples->map[k].rgb[1] = Mod_Load_BSPX_ReadByte (&rContext);
						lgSamples->map[k].rgb[2] = Mod_Load_BSPX_ReadByte (&rContext);
					}
				}
				for (; k < 4; k++) {
					lgSamples->map[k].style = (byte) ~0u;
					lgSamples->map[k].rgb[0] = 0;
					lgSamples->map[k].rgb[1] = 0;
					lgSamples->map[k].rgb[2] = 0;
				}
			}
			lgSamples++;
		}
	}

	if (rContext.offset != rContext.size) {
		// we can't use Hunk_Free() here, so just clear the pointer
		lightGrid = NULL;
	}

	return lightGrid;
}
