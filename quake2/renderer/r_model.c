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

// r_model.c -- model loading and caching

#include "r_local.h"

model_t		*loadmodel;
int			modfilelen;

void *ModChunk_Begin (size_t maxsize);
void *ModChunk_Alloc (size_t size);
size_t ModChunk_End (void);
void ModChunk_Free (void *base);

size_t Mod_GetAllocSizeMDL (model_t *mod, void *buffer);
void Mod_LoadAliasMDLModel (model_t *mod, void *buffer);
size_t Mod_GetAllocSizeMD2 (model_t *mod, void *buffer);
void Mod_LoadAliasMD2Model (model_t *mod, void *buffer);
size_t Mod_GetAllocSizeMD3 (model_t *mod, void *buffer);
void Mod_LoadAliasMD3Model (model_t *mod, void *buffer);
size_t Mod_GetAllocSizeSPR (model_t *mod, void *buffer);
void Mod_LoadSPRModel (model_t *mod, void *buffer);
size_t Mod_GetAllocSizeSP2 (model_t *mod, void *buffer);
void Mod_LoadSP2Model (model_t *mod, void *buffer);

model_t *Mod_LoadModel (model_t *mod, qboolean crash);

model_t		mod_known[MAX_MOD_KNOWN];
int			mod_numknown;

int			registration_sequence;
qboolean	registration_active;	// map registration flag

//===============================================================================

/*
================
Mod_Modellist_f
================
*/
void Mod_Modellist_f (void)
{
	int		i;
	model_t	*mod;
	size_t	total;

	total = 0;
	VID_Printf (PRINT_ALL,"Loaded models:\n");
	for (i = 0, mod=mod_known; i < mod_numknown; i++, mod++)
	{
		if (!mod->name[0])
			continue;
		VID_Printf (PRINT_ALL, "%8i : %s\n",mod->extradatasize, mod->name);
		total += mod->extradatasize;
	}
	VID_Printf (PRINT_ALL, "Total resident: %i\n", total);
}


/*
===============
Mod_Init
===============
*/
void Mod_Init (void)
{
	memset (mod_novis, 0xff, sizeof(mod_novis));

	Mod_AllocFailedTexList ();		// alloc failed texture list
	Mod_AllocFailedGlowmapList ();	// alloc failed glowmap list
	Mod_AllocWalSizeList ();		// alloc wal size list 

	registration_active = false;	// map registration flag
}


/*
==================
Mod_ForName

Loads in a model for the given name
==================
*/
model_t *Mod_ForName (char *name, qboolean crash)
{
	model_t			*mod;
	unsigned int	*buf;
	int				i, modHeader;
	int				version;
	dheader_t		*header;
//	size_t			predictedSize = 0;
	
	if ( !name[0] )
		VID_Error (ERR_DROP, "Mod_ForName: NULL name");
		
	//
	// inline models are grabbed only from worldmodel
	//
	if (name[0] == '*')
	{
		i = atoi(name+1);
		if (i < 1 || !r_worldmodel || i >= r_worldmodel->numsubmodels)
			VID_Error (ERR_DROP, "bad inline model number");
		return &mod_inline[i];
	}

	//
	// search the currently loaded models
	//
	for (i = 0, mod = mod_known; i < mod_numknown; i++, mod++)
	{
		if ( !mod->name[0] )
			continue;
		if ( !strcmp (mod->name, name) )
			return mod;
	}
	
	//
	// find a free model slot spot
	//
	for (i = 0, mod = mod_known; i < mod_numknown; i++, mod++)
	{
		if ( !mod->name[0] )
			break;	// free spot
	}
	if (i == mod_numknown)
	{
		if (mod_numknown == MAX_MOD_KNOWN)
			VID_Error (ERR_DROP, "mod_numknown == MAX_MOD_KNOWN");
		mod_numknown++;
	}
//	strncpy (mod->name, name);
	Q_strncpyz (mod->name, sizeof(mod->name), name);
	
	//
	// load the file
	//
	modfilelen = FS_LoadFile (mod->name, &buf);
	if ( !buf )
	{
		if (crash)
			VID_Error (ERR_DROP, "Mod_NumForName: %s not found", mod->name);
		memset (mod->name, 0, sizeof(mod->name));
		return NULL;
	}
	
	loadmodel = mod;

	//
	// fill it in
	//

	// call the apropriate loader
	
	modHeader = LittleLong(*(unsigned int *)buf);
	switch (modHeader)
	{
	case IDMDLHEADER:
	//	predictedSize = Mod_GetAllocSizeMDL (mod, buf);
	//	loadmodel->extradata = Hunk_Begin (0x800000);
		loadmodel->extradata = ModChunk_Begin (Mod_GetAllocSizeMDL (mod, buf));
		Mod_LoadAliasMDLModel (mod, buf);
		loadmodel->extradatasize = ModChunk_End ();
		break;

	case IDMD2HEADER:
	//	predictedSize = Mod_GetAllocSizeMD2 (mod, buf);
	//	loadmodel->extradata = Hunk_Begin (0x800000); // was 0x500000
		loadmodel->extradata = ModChunk_Begin (Mod_GetAllocSizeMD2 (mod, buf));
		Mod_LoadAliasMD2Model (mod, buf);
		loadmodel->extradatasize = ModChunk_End ();
		break;

	case IDMD3HEADER:
	//	predictedSize = Mod_GetAllocSizeMD3 (mod, buf);
	//	loadmodel->extradata = Hunk_Begin (0x800000);
		loadmodel->extradata = ModChunk_Begin (Mod_GetAllocSizeMD3 (mod, buf));
		Mod_LoadAliasMD3Model (mod, buf);
		loadmodel->extradatasize = ModChunk_End ();
		break;

	case IDSPRHEADER:
	//	predictedSize = Mod_GetAllocSizeSPR (mod, buf);
	//	loadmodel->extradata = Hunk_Begin (0x10000);
		loadmodel->extradata = ModChunk_Begin (Mod_GetAllocSizeSPR (mod, buf));
		Mod_LoadSPRModel (mod, buf);
		loadmodel->extradatasize = ModChunk_End ();
		break;

	case IDSP2HEADER:
	//	predictedSize = Mod_GetAllocSizeSP2 (mod, buf);
	//	loadmodel->extradata = Hunk_Begin (0x10000);
		loadmodel->extradata = ModChunk_Begin (Mod_GetAllocSizeSP2 (mod, buf));
		Mod_LoadSP2Model (mod, buf);
		loadmodel->extradatasize = ModChunk_End ();
		break;
	
	case IDBSPHEADER:
		// Knightmare- refactored main BSP model loading
		header = (dheader_t *)buf;
		version = LittleLong (header->version);
		mod->bspVersion = version;
		mod->isQ2RRMap = FS_MapFromQ2RRPak();
		mod->isDaikatanaMap = (mod->bspVersion == DK_BSPVERSION) && (mod_uses_dk_flags->integer >= 1);
		switch (version)
		{
		case Q2_BSPVERSION:
		//	loadmodel->extradata = Hunk_Begin (0x4000000);
			Mod_Load_Q2_BrushModel (mod, buf);
			break;
#ifdef DK_BSP_SUPPORT
		case DK_BSPVERSION:
		//	loadmodel->extradata = Hunk_Begin (0x4800000);	// must be larger than Q2 format
			Mod_Load_DK_BrushModel (mod, buf);
			break;
#endif	// DK_BSP_SUPPORT
		default:
			VID_Error (ERR_DROP, "Mod_NumForName: %s has unsupported version number (%i should be %i or %i)", mod->name, version, Q2_BSPVERSION, DK_BSPVERSION);
			break;
		}
	// end Knightmare
		loadmodel->extradatasize = Hunk_End ();
		break;

	default:
		VID_Error (ERR_DROP,"Mod_NumForName: unknown fileid for %s", mod->name);
		break;
	}

//	loadmodel->extradatasize = Hunk_End ();

	// Knightmare- test our predicted alloc size
/*	if (modHeader != IDBSPHEADER)
//	if ( (modHeader == IDMDLHEADER) || (modHeader == IDSPRHEADER) )
	{
		if (predictedSize != loadmodel->extradatasize)
			ri.Con_Printf (PRINT_DEVELOPER, "Mod_ForName: predicted alloc size mismatch for model %s, %i != %i\n", mod->name, predictedSize, loadmodel->extradatasize);
		else
			ri.Con_Printf (PRINT_DEVELOPER, "Mod_ForName: predicted alloc size match for model %s, %i == %i\n",  mod->name, predictedSize, loadmodel->extradatasize);
	} */

	FS_FreeFile (buf);

	return mod;
}

/*
===============================================================================

					MODEL MEMORY ALLOCATION

===============================================================================
*/

// It turns out that the Hunk_Begin(), Hunk_Alloc(), and Hunk_Free()
// functions used for BSP, alias model, and sprite loading are a wrapper around
// VirtualAlloc()/VirtualFree() on Win32 and they should only be used
// rarely and for large blocks of memory.  After about 185-190 VirtualAlloc()
// reserve calls are made on Win7 x64, the subsequent call fails.  Bad Carmack, bad!

// These ModChunk_ functions are a replacement that wrap around Z_Malloc()/Z_Free()
// and return pointers into sections aligned on cache lines.
// The only caveat is that the allocation size passed to ModChunk_Begin() is
// immediately allocated, not reserved.  Calling it with a maximum memory size
// for each model type would be hugely wasteful.  So a size equal or greater to
// the total amount requested via ModChunk_Alloc() calls in the model loading
// functions must be calculated first.

int		modChunkCount;

byte	*modChunkMemBase;
size_t	modChunkMaxSize;
size_t	modChunkCurSize;


void *ModChunk_Begin (size_t maxsize)
{
	// alocate a chunk of memory, should be exact size needed!
	modChunkCurSize = 0;
	modChunkMaxSize = maxsize;

	modChunkMemBase = Z_Malloc (maxsize);

	if (!modChunkMemBase)
		Sys_Error ("ModChunk_Begin: malloc of size %i failed, %i chunks already allocated", maxsize, modChunkCount);

	memset (modChunkMemBase, 0, maxsize);
	
	return (void *)modChunkMemBase;
}

void *ModChunk_Alloc (size_t size)
{
	// round to cacheline
	size = (size+31)&~31;

	modChunkCurSize += size;
	if (modChunkCurSize > modChunkMaxSize)
		Sys_Error ("ModChunk_Alloc: overflow");

	return (void *)(modChunkMemBase + modChunkCurSize - size);
}

size_t ModChunk_End (void)
{
	// free the remaining unused virtual memory

	modChunkCount++;
//	VID_Printf (PRINT_ALL, "modChunkCount: %i\n", modChunkCount);
	return modChunkCurSize;
}

void ModChunk_Free (void *base)
{
	if ( base )
		Z_Free (base);

	modChunkCount--;
}

/*
==============================================================================

ALIAS MODELS

==============================================================================
*/

//
// Some Vic code here not fully used
//

/*
===============
Mod_FindTriangleWithEdge
===============
*/
int Mod_FindTriangleWithEdge (maliasmesh_t *mesh, index_t p1, index_t p2, int ignore)
{
	int		i, match, count;
	index_t *indexes;

	count = 0;
	match = -1;
	
	for (i = 0, indexes=mesh->indexes; i < mesh->num_tris; i++, indexes+=3)
	{
		if ( (indexes[0] == p2 && indexes[1] == p1)
			|| (indexes[1] == p2 && indexes[2] == p1)
			|| (indexes[2] == p2 && indexes[0] == p1) ) {
			if (i != ignore)
				match = i;
			count++;
		}
		else if ( (indexes[0] == p1 && indexes[1] == p2)
			|| (indexes[1] == p1 && indexes[2] == p2)
			|| (indexes[2] == p1 && indexes[0] == p2) )
			count++;
	}

	// detect edges shared by three triangles and make them seams
	if (count > 2)
		match = -1;

	return match;
}

/*
===============
Mod_BuildTriangleNeighbors
===============
*/
void Mod_BuildTriangleNeighbors (maliasmesh_t *mesh)
{
	int		i, *n;
	index_t	*index;

	for (i = 0, n=mesh->trneighbors, index=mesh->indexes; i < mesh->num_tris; i++, n+=3, index+=3)
	{
		n[0] = Mod_FindTriangleWithEdge (mesh, index[0], index[1], i);
		n[1] = Mod_FindTriangleWithEdge (mesh, index[1], index[2], i);
		n[2] = Mod_FindTriangleWithEdge (mesh, index[2], index[0], i);
	}
}


/*
=================
NormalToLatLong
=================
*/
void NormalToLatLong (const vec3_t normal, byte bytes[2])
{
	int		lat, lng;

	if (normal[0] == 0 && normal[1] == 0){
		if (normal[2] > 0){
			// Lattitude = 0, Longitude = 0
			bytes[0] = 0;
			bytes[1] = 0;
		}
		else {
			// Lattitude = 0, Longitude = 128
			bytes[0] = 128;
			bytes[1] = 0;
		}
	}
	else {
		lat = RAD2DEG(atan2(normal[1], normal[0])) * (255.0 / 360.0);
		lng = RAD2DEG(acos(normal[2])) * (255.0 / 360.0);

		bytes[0] = lng & 0xff;
		bytes[1] = lat & 0xff;
	}
}


int				mdlTotalSkins, mdlTotalFrames;
int				mdlIndRemap[MDL_MAX_TRIANGLES*3];
unsigned int	mdlTempXYZIndex[MDL_MAX_TRIANGLES*3];
unsigned int	mdlTempSTIndex[MDL_MAX_TRIANGLES*3];
int				mdlTempFacesFront[MDL_MAX_TRIANGLES*3];
/*
=================
Mod_GetAllocSizeMDL

Calc exact alloc size for MDL in memory
=================
*/
size_t Mod_GetAllocSizeMDL (model_t *mod, void *buffer)
{
	int					i, j, numFramesInitial, numFrames, numMeshes, numTris, numIndex, numVerts, numSkinsInitial, numSkins;
	dmdl_t				*pinModel;
	dmdl_triangle_t		*pinTri;
	dmdl_stvert_t		*pinSTVert;
	dmdl_skintype_t		*pinSkinType, *inSkinTypePtr;
	dmdl_skingroup_t	*pinSkinGroup;
	dmdl_skininterval_t	*pinSkinInterval;
	dmdl_frametype_t	*pinFrameType, *inFrameTypePtr;
	dmdl_group_t		*pinFrameGroup;
	dmdl_interval_t		*pinFrameInterval;
	byte				*skinData, *frameData;
//	int					mdlTotalSkins, mdlTotalFrames;
//	int					mdlIndRemap[MDL_MAX_TRIANGLES*3];
//	unsigned int		mdlTempXYZIndex[MDL_MAX_TRIANGLES*3], mdlTempSTIndex[MDL_MAX_TRIANGLES*3];
//	int					mdlTempFacesFront[MDL_MAX_TRIANGLES*3];
	size_t				skinStride, frameStride;
	size_t				headerSize, meshSize, indexSize, coordSize, frameSize, vertSize, trNeighborsSize, skinSize;
	size_t				allocSize;

	pinModel = (dmdl_t *)buffer;

	numMeshes = 1;
	numTris = LittleLong(pinModel->num_tris);
	numFramesInitial = LittleLong (pinModel->num_frames);
	numSkinsInitial = LittleLong(pinModel->num_skins);
	skinStride = LittleLong(pinModel->skin_width) * LittleLong(pinModel->skin_height);
	frameStride = sizeof(dmdl_frame_t) + (sizeof(dmdl_trivertx_t) * LittleLong(pinModel->num_verts));

	// count total skins
	pinSkinType = (dmdl_skintype_t *)(pinModel + 1);
	inSkinTypePtr = pinSkinType;
	mdlTotalSkins = 0;
	for (i = 0; i < numSkinsInitial; i++)
	{
		switch ( LittleLong(inSkinTypePtr->type) )
		{
		case MDL_SKIN_SINGLE:
			numSkins = 1;
			inSkinTypePtr++;
			break;

		case MDL_SKIN_GROUP:
		default:
			pinSkinGroup = (dmdl_skingroup_t *)(inSkinTypePtr + 1);
			numSkins = LittleLong(pinSkinGroup->num_skins);
			pinSkinInterval = (dmdl_skininterval_t *)(pinSkinGroup + 1);
			skinData = (byte *)(pinSkinInterval + numSkins);
			inSkinTypePtr = (dmdl_skintype_t *)skinData;
			break;
		}
		mdlTotalSkins += numSkins;
		inSkinTypePtr = (dmdl_skintype_t *)((byte *)inSkinTypePtr + numSkins * skinStride);	// skip over raw skin data
	}
	numSkins = mdlTotalSkins;

	// count unique verts
	numVerts = 0;
	numIndex = numTris * 3;
	pinSTVert = (dmdl_stvert_t *)(inSkinTypePtr);
	pinTri = (dmdl_triangle_t *)&pinSTVert[LittleLong(pinModel->num_verts)];	// skip over ST verts

	for (i = 0; i < numTris; i++)
	{
		mdlTempXYZIndex[i*3+0] = (unsigned int)LittleLong(pinTri[i].vertIndex[0]);
		mdlTempXYZIndex[i*3+1] = (unsigned int)LittleLong(pinTri[i].vertIndex[1]);
		mdlTempXYZIndex[i*3+2] = (unsigned int)LittleLong(pinTri[i].vertIndex[2]);

		mdlTempSTIndex[i*3+0] = (unsigned int)LittleLong(pinTri[i].vertIndex[0]);
		mdlTempSTIndex[i*3+1] = (unsigned int)LittleLong(pinTri[i].vertIndex[1]);
		mdlTempSTIndex[i*3+2] = (unsigned int)LittleLong(pinTri[i].vertIndex[2]);

		mdlTempFacesFront[i*3+0] = LittleLong(pinTri[i].facesFront);
		mdlTempFacesFront[i*3+1] = LittleLong(pinTri[i].facesFront);
		mdlTempFacesFront[i*3+2] = LittleLong(pinTri[i].facesFront);
	}
	memset(mdlIndRemap, -1, MDL_MAX_TRIANGLES * 3 * sizeof(int));
	for (i = 0; i < numIndex; i++)
	{
		if (mdlIndRemap[i] != -1)	continue;
		for (j = 0; j < numIndex; j++)
		{
			if (j == i)	continue;
			if ( (mdlTempXYZIndex[j] == mdlTempXYZIndex[i]) && (mdlTempSTIndex[j] == mdlTempSTIndex[i])
				&& (mdlTempFacesFront[j] == mdlTempFacesFront[i]) )
				mdlIndRemap[j] = i;
		}
	}
	for (i = 0; i < numIndex; i++)
	{
		if (mdlIndRemap[i] == -1)	numVerts++;
	}

	// count total frames
	pinFrameType = (dmdl_frametype_t *)&pinTri[LittleLong(pinModel->num_tris)];
	inFrameTypePtr = pinFrameType;
	mdlTotalFrames = 0;
	for (i = 0; i < numFramesInitial; i++)
	{
		switch ( LittleLong(inFrameTypePtr->type) )
		{
		case MDL_SINGLE:
			numFrames = 1;
			inFrameTypePtr++;
			break;
		case MDL_GROUP:
		default:
			pinFrameGroup = (dmdl_group_t *)(inFrameTypePtr + 1);
			numFrames = LittleLong(pinFrameGroup->num_frames);
			pinFrameInterval = (dmdl_interval_t *)(pinFrameGroup + 1);
			frameData = (byte *)(pinFrameInterval + numFrames);
			inFrameTypePtr = (dmdl_frametype_t *)frameData; 
			break;
		}
		mdlTotalFrames += numFrames;
		inFrameTypePtr = (dmdl_frametype_t *)((byte *)inFrameTypePtr + numFrames * frameStride); 	// skip over raw frame data
	}
	numFrames = mdlTotalFrames;

	// calc sizes rounded to cacheline
	headerSize = (sizeof(maliasmodel_t) + 31) & ~31;
	meshSize = ((sizeof(maliasmesh_t) * numMeshes) + 31) & ~31;
	indexSize = ((sizeof(index_t) * numTris * 3) + 31) & ~31;
	coordSize = ((sizeof(maliascoord_t) * numVerts) + 31) & ~31;
	frameSize = ((sizeof(maliasframe_t) * numFrames) + 31) & ~31;
	vertSize = ((numFrames * numVerts * sizeof(maliasvertex_t)) + 31) & ~31;
	trNeighborsSize = ((sizeof(int) * numTris * 3) + 31) & ~31;
	skinSize = ((sizeof(maliasskin_t) * numSkins) + 31) & ~31;

	allocSize = headerSize + meshSize + indexSize + coordSize + frameSize + vertSize + trNeighborsSize + skinSize;

	return allocSize;
}


/*
=================
Mod_LoadAliasMDLModel
Loosely based on md2 loading code in Q2E 0.40

Mod_GetAllocSizeMDL() must be called first to init
index and remap arrays.
=================
*/
void Mod_LoadAliasMDLModel (model_t *mod, void *buffer)
{
	int					i, j, nCurSkin, nCurFrame;
	int					version, numVertsOnSeam;
	int					numSkinsInitial, numSkins;
	int					numFramesInitial, numFrames;
	size_t				skinStride, frameStride;
	dmdl_t				*pinModel;
	dmdl_frame_t		*pinFrame, **pinFrameList = NULL;
	dmdl_triangle_t		*pinTri;
	dmdl_stvert_t		*pinSTVert;
	dmdl_trivertx_t		*pinTriVertx;
	dmdl_skintype_t		*pinSkinType, *inSkinTypePtr;
	dmdl_skingroup_t	*pinSkinGroup;
	dmdl_skininterval_t	*pinSkinInterval;
	dmdl_frametype_t	*pinFrameType, *inFrameTypePtr;
	dmdl_group_t		*pinFrameGroup;
	dmdl_interval_t		*pinFrameInterval;
	byte				*skinData, *frameData;
	maliasmodel_t		*poutModel;
	maliasframe_t		*poutFrame, *outFramePtr;
	maliasmesh_t		*poutMesh;
	maliasskin_t		*poutSkin, *outSkinPtr;
	maliasvertex_t		*poutVert, *outVertPtr;
	maliascoord_t		*poutCoord;
	index_t				*poutIndex;
	char				name[MD3_MAX_PATH];
//	int					mdlTotalSkins, mdlTotalFrames;
//	int					mdlIndRemap[MDL_MAX_TRIANGLES*3];
//	unsigned int		mdlTempXYZIndex[MDL_MAX_TRIANGLES*3], mdlTempSTIndex[MDL_MAX_TRIANGLES*3];
//	int					mdlTempFacesFront[MDL_MAX_TRIANGLES*3];
	int					numIndices, numVertices, numVerticesInitial;
	int					skinWidth, skinHeight;
	double				invSkinWidth, invSkinHeight;
	vec3_t				normal;

	pinModel = (dmdl_t *)buffer;
//	poutModel = Hunk_Alloc (sizeof(maliasmodel_t));
	poutModel = ModChunk_Alloc (sizeof(maliasmodel_t));

	// byte swap the header fields and sanity check
	version = LittleLong (pinModel->version);
	if (version != MDL_ALIAS_VERSION)
		VID_Error (ERR_DROP, "%s has wrong version number (%i should be %i)", mod->name, version, MDL_ALIAS_VERSION);

	numFramesInitial = LittleLong (pinModel->num_frames);
	if ( (numFramesInitial > MDL_MAX_FRAMES) || (numFramesInitial <= 0) )
		VID_Error (ERR_DROP, "model %s has invalid number of initial frames (%i)", mod->name, numFramesInitial);

	poutModel->num_tags = 0;
	poutModel->num_meshes = 1;

	skinWidth = LittleLong(pinModel->skin_width);
	skinHeight = LittleLong(pinModel->skin_height);
	invSkinWidth = 1.0 / (double)LittleLong(pinModel->skin_width);
	invSkinHeight = 1.0 / (double)LittleLong(pinModel->skin_height);
	skinStride = LittleLong(pinModel->skin_width) * LittleLong(pinModel->skin_height);
	frameStride = sizeof(dmdl_frame_t) + (sizeof(dmdl_trivertx_t) * LittleLong(pinModel->num_verts));

	//
	// load mesh info
	//
//	poutMesh = poutModel->meshes = Hunk_Alloc (sizeof(maliasmesh_t));
	poutMesh = poutModel->meshes = ModChunk_Alloc (sizeof(maliasmesh_t));

	Com_sprintf (poutMesh->name, sizeof(poutMesh->name), "mdlmesh");	// mesh name in script must match this

	poutMesh->num_tris = LittleLong(pinModel->num_tris);
	if ( (poutMesh->num_tris > MDL_MAX_TRIANGLES) || (poutMesh->num_tris <= 0) )
		VID_Error (ERR_DROP, "model %s has invalid number of triangles (%i)", mod->name, poutMesh->num_tris);

	numVerticesInitial = LittleLong(pinModel->num_verts);
	if ( (numVerticesInitial > MDL_MAX_VERTS) || (numVerticesInitial <= 0) )
		VID_Error (ERR_DROP, "model %s has invalid number of vertices (%i)", mod->name, numVerticesInitial);

	numSkinsInitial = LittleLong(pinModel->num_skins);
	if ( (numSkinsInitial > MDL_MAX_SKINS) || (numSkinsInitial < 0) )
		VID_Error (ERR_DROP, "model %s has invalid number of initial skins (%i)", mod->name, numSkinsInitial);

	// MDL has no ofs in header, so each segment is read in linear order

	//
	// count total skins
	//
	pinSkinType = (dmdl_skintype_t *)(pinModel + 1);
//	DO NOT DELETE!!!  Needed if Mod_GetAllocSizeMDL() is removed!
/*	inSkinTypePtr = pinSkinType;
	mdlTotalSkins = 0;
	for (i = 0; i < numSkinsInitial; i++)
	{
		switch ( LittleLong(inSkinTypePtr->type) )
		{
		case MDL_SKIN_SINGLE:
			numSkins = 1;
			inSkinTypePtr++;
			break;

		case MDL_SKIN_GROUP:
		default:
			pinSkinGroup = (dmdl_skingroup_t *)(inSkinTypePtr + 1);
			numSkins = LittleLong(pinSkinGroup->num_skins);
			pinSkinInterval = (dmdl_skininterval_t *)(pinSkinGroup + 1);
			skinData = (byte *)(pinSkinInterval + numSkins);
			inSkinTypePtr = (dmdl_skintype_t *)skinData;
			break;
		}
		mdlTotalSkins += numSkins;
		inSkinTypePtr = (dmdl_skintype_t *)((byte *)inSkinTypePtr + numSkins * skinStride);	// skip over raw skin data
	} */

	poutMesh->num_skins = mdlTotalSkins;
	if ( (poutMesh->num_skins > MD2_MAX_SKINS) || (poutMesh->num_skins < 0) )
		VID_Error (ERR_DROP, "model %s has invalid number of total skins (%i)", mod->name, poutMesh->num_skins);

	//
	// load all skins
	//
	inSkinTypePtr = pinSkinType;
//	poutSkin = poutMesh->skins = Hunk_Alloc (sizeof(maliasskin_t) * poutMesh->num_skins);
	poutSkin = poutMesh->skins = ModChunk_Alloc (sizeof(maliasskin_t) * poutMesh->num_skins);
	outSkinPtr = poutSkin;
	nCurSkin = 0;
	for (i = 0; i < numSkinsInitial; i++)
	{
		switch ( LittleLong(inSkinTypePtr->type) )
		{
		case MDL_SKIN_SINGLE:
			skinData = (byte *)(inSkinTypePtr + 1);
			Com_sprintf (name, sizeof(name), "%s_%i.pcx", mod->name, i);
			Q_strncpyz (outSkinPtr->name, sizeof(outSkinPtr->name), name);
			Com_sprintf (outSkinPtr->glowname, sizeof(outSkinPtr->glowname), "\0");	// set null glowskin
			mod->skins[0][nCurSkin] = R_LoadQuakePic (name, skinData, skinWidth, skinHeight, it_skin, 8);
			outSkinPtr++;
			nCurSkin++;
			inSkinTypePtr = (dmdl_skintype_t *)(skinData + skinStride);
			break;

		case MDL_SKIN_GROUP:
		default:
			pinSkinGroup = (dmdl_skingroup_t *)(inSkinTypePtr + 1);
			numSkins = LittleLong(pinSkinGroup->num_skins);
			pinSkinInterval = (dmdl_skininterval_t *)(pinSkinGroup + 1);
			skinData = (byte *)(pinSkinInterval + numSkins);
			for (j = 0; j < numSkins; j++, skinData += skinStride)
			{
				Com_sprintf (name, sizeof(name), "%s_%i_%i.pcx", mod->name, i, j);
				Q_strncpyz (outSkinPtr->name, sizeof(outSkinPtr->name), name);
				Com_sprintf (outSkinPtr->glowname, sizeof(outSkinPtr->glowname), "\0");	// set null glowskin
				mod->skins[0][nCurSkin] = R_LoadQuakePic (name, skinData, skinWidth, skinHeight, it_skin, 8);
				outSkinPtr++;
				nCurSkin++;
			}
			inSkinTypePtr = (dmdl_skintype_t *)skinData;
			break;
		}
	}

	pinSTVert = (dmdl_stvert_t *)(inSkinTypePtr);
	pinTri = (dmdl_triangle_t *)&pinSTVert[LittleLong(pinModel->num_verts)];	// skip over ST verts

//	DO NOT DELETE!!!  Needed if Mod_GetAllocSizeMDL() is removed!
/*	for (i = 0; i < poutMesh->num_tris; i++)
	{
		mdlTempXYZIndex[i*3+0] = (unsigned int)LittleLong(pinTri[i].vertIndex[0]);
		mdlTempXYZIndex[i*3+1] = (unsigned int)LittleLong(pinTri[i].vertIndex[1]);
		mdlTempXYZIndex[i*3+2] = (unsigned int)LittleLong(pinTri[i].vertIndex[2]);

		mdlTempSTIndex[i*3+0] = (unsigned int)LittleLong(pinTri[i].vertIndex[0]);
		mdlTempSTIndex[i*3+1] = (unsigned int)LittleLong(pinTri[i].vertIndex[1]);
		mdlTempSTIndex[i*3+2] = (unsigned int)LittleLong(pinTri[i].vertIndex[2]);

		mdlTempFacesFront[i*3+0] = LittleLong(pinTri[i].facesFront);
		mdlTempFacesFront[i*3+1] = LittleLong(pinTri[i].facesFront);
		mdlTempFacesFront[i*3+2] = LittleLong(pinTri[i].facesFront);
	} */

	//
	// build list of unique vertices
	//
	numIndices = poutMesh->num_tris * 3;
	numVertices = 0;

//	poutIndex = poutMesh->indexes = Hunk_Alloc (sizeof(index_t) * poutMesh->num_tris * 3 );
	poutIndex = poutMesh->indexes = ModChunk_Alloc (sizeof(index_t) * poutMesh->num_tris * 3 );

//	DO NOT DELETE!!!  Needed if Mod_GetAllocSizeMDL() is removed!
/*	memset(mdlIndRemap, -1, MDL_MAX_TRIANGLES * 3 * sizeof(int));
	for (i = 0; i < numIndices; i++)
	{
		if (mdlIndRemap[i] != -1)
			continue;
		for (j = 0; j < numIndices; j++)
		{
			if (j == i)
				continue;
			if ( (mdlTempXYZIndex[j] == mdlTempXYZIndex[i]) && (mdlTempSTIndex[j] == mdlTempSTIndex[i])
				&& (mdlTempFacesFront[j] == mdlTempFacesFront[i]) )
				mdlIndRemap[j] = i;
		}
	} */

	//
	// count onseam vertices
	//
	numVertsOnSeam = 0;
	for (i = 0; i < numVerticesInitial; i++) {
		if (LittleLong(pinSTVert[i].onSeam) != 0)
			numVertsOnSeam++;
	}

	//
	// count unique vertices
	//
	for (i = 0; i < numIndices; i++)
	{
		if (mdlIndRemap[i] != -1)
			continue;
		poutIndex[i] = numVertices++;
		mdlIndRemap[i] = i;
	}
//	VID_Printf (PRINT_ALL, "%s: extracted %i unique vertices from %i original and %i onseam\n", mod->name, numVertices, numVerticesInitial, numVertsOnSeam);
	poutMesh->num_verts = numVertices;

	//
	// remap remaining indices
	//
	for (i = 0; i < numIndices; i++) {
		if (mdlIndRemap[i] != i)
			poutIndex[i] = poutIndex[mdlIndRemap[i]];
	}

	//
	// load base S and T vertices
	//
//	poutCoord = poutMesh->stcoords = Hunk_Alloc (sizeof(maliascoord_t) * poutMesh->num_verts);
	poutCoord = poutMesh->stcoords = ModChunk_Alloc (sizeof(maliascoord_t) * poutMesh->num_verts);

	for (i = 0; i < numIndices; i++)
	{
		poutCoord[poutIndex[i]].st[0] = (float)(((double)LittleLong(pinSTVert[mdlTempSTIndex[mdlIndRemap[i]]].s) + 0.5) * invSkinWidth);
		poutCoord[poutIndex[i]].st[1] = (float)(((double)LittleLong(pinSTVert[mdlTempSTIndex[mdlIndRemap[i]]].t) + 0.5) * invSkinHeight);
		// adjust coords for onseam verts if not facing front
		if (LittleLong(pinSTVert[mdlTempSTIndex[mdlIndRemap[i]]].onSeam) != 0) {
			if (mdlTempFacesFront[mdlIndRemap[i]] == 0)
				poutCoord[poutIndex[i]].st[0] += 0.5f;
		}
	}

	//
	// count total frames
	//
	pinFrameType = (dmdl_frametype_t *)&pinTri[LittleLong(pinModel->num_tris)];
//	DO NOT DELETE!!!  Needed if Mod_GetAllocSizeMDL() is removed!
/*	inFrameTypePtr = pinFrameType;
	mdlTotalFrames = 0;
	for (i = 0; i < numFramesInitial; i++)
	{
		switch ( LittleLong(inFrameTypePtr->type) )
		{
		case MDL_SINGLE:
			numFrames = 1;
			inFrameTypePtr++;
			break;
		case MDL_GROUP:
		default:
			pinFrameGroup = (dmdl_group_t *)(inFrameTypePtr + 1);
			numFrames = LittleLong(pinFrameGroup->num_frames);
			pinFrameInterval = (dmdl_interval_t *)(pinFrameGroup + 1);
			frameData = (byte *)(pinFrameInterval + numFrames);
			inFrameTypePtr = (dmdl_frametype_t *)frameData; 
		//	VID_Printf (PRINT_DEVELOPER, "MDL: %s: framenum: %i, type: MDL_GROUP numFrames: %i interval: %f\n", mod->name, i, numFrames, LittleFloat(pinFrameInterval->interval));
			break;
		}
		mdlTotalFrames += numFrames;
		inFrameTypePtr = (dmdl_frametype_t *)((byte *)inFrameTypePtr + numFrames * frameStride); 	// skip over raw frame data
	} */

	poutModel->num_frames = mdlTotalFrames;
	if ( (poutModel->num_frames > MD3_MAX_FRAMES) || (poutModel->num_frames <= 0) )
		VID_Error (ERR_DROP, "model %s has invalid number of total frames (%i)", mod->name, poutModel->num_frames);

	//
	// load the frames
	//
	inFrameTypePtr = pinFrameType;
	pinFrameList = Z_Malloc (sizeof(dmdl_frame_t *) * poutModel->num_frames);
//	poutFrame = poutModel->frames = Hunk_Alloc (sizeof(maliasframe_t) * poutModel->num_frames);
//	poutVert = poutMesh->vertexes = Hunk_Alloc (poutModel->num_frames * sizeof(maliasvertex_t) * poutMesh->num_verts);
	poutFrame = poutModel->frames = ModChunk_Alloc (sizeof(maliasframe_t) * poutModel->num_frames);
	poutVert = poutMesh->vertexes = ModChunk_Alloc (poutModel->num_frames * sizeof(maliasvertex_t) * poutMesh->num_verts);

	mod->radius = 0;
	ClearBounds (mod->mins, mod->maxs);

	nCurFrame = 0;
	for (i = 0; i < numFramesInitial; i++)
	{
		switch ( LittleLong(inFrameTypePtr->type) )
		{
		case MDL_SINGLE:
			frameData = (byte *)(inFrameTypePtr + 1);
			pinFrameList[nCurFrame] = (dmdl_frame_t *)frameData;
			nCurFrame++;
			inFrameTypePtr = (dmdl_frametype_t *)(frameData + frameStride);
			break;
		case MDL_GROUP:
		default:
			pinFrameGroup = (dmdl_group_t *)(inFrameTypePtr + 1);
			numFrames = LittleLong(pinFrameGroup->num_frames);
			pinFrameInterval = (dmdl_interval_t *)(pinFrameGroup + 1);
			frameData = (byte *)(pinFrameInterval + numFrames);
			for (j = 0; j < numFrames; j++, frameData += frameStride) {
				pinFrameList[nCurFrame] = (dmdl_frame_t *)frameData;
				nCurFrame++;
			}
			inFrameTypePtr = (dmdl_frametype_t *)frameData; 
			break;
		}
	}

	outFramePtr = poutFrame;
	outVertPtr = poutVert;
	for (i = 0; i < poutModel->num_frames; i++, outFramePtr++, outVertPtr += numVertices)
	{
		pinFrame = pinFrameList[i];
		pinTriVertx = (dmdl_trivertx_t *)(pinFrame + 1);

		outFramePtr->scale[0] = LittleFloat(pinModel->scale[0]);
		outFramePtr->scale[1] = LittleFloat(pinModel->scale[1]);
		outFramePtr->scale[2] = LittleFloat(pinModel->scale[2]);

		outFramePtr->translate[0] = LittleFloat(pinModel->scale_origin[0]);
		outFramePtr->translate[1] = LittleFloat(pinModel->scale_origin[1]);
		outFramePtr->translate[2] = LittleFloat(pinModel->scale_origin[2]);

		VectorCopy (outFramePtr->translate, outFramePtr->mins);
		VectorMA (outFramePtr->translate, 255, outFramePtr->scale, outFramePtr->maxs);
	//	VectorCopy (pinFrame->bbox_min.v, outFramePtr->mins);
	//	VectorCopy (pinFrame->bbox_max.v, outFramePtr->maxs);

	//	outFramePtr->radius = RadiusFromBounds(outFramePtr->mins, outFramePtr->maxs);
		outFramePtr->radius = LittleFloat(pinModel->bounding_radius);

		mod->radius = max (mod->radius, outFramePtr->radius);
		AddPointToBounds (outFramePtr->mins, mod->mins, mod->maxs);
		AddPointToBounds (outFramePtr->maxs, mod->mins, mod->maxs);

		//
		// load the vertexes and normals
		//
		for (j = 0; j < numIndices; j++)
		{
			outVertPtr[poutIndex[j]].xyz[0] = (short)pinTriVertx[mdlTempXYZIndex[mdlIndRemap[j]]].v[0];
			outVertPtr[poutIndex[j]].xyz[1] = (short)pinTriVertx[mdlTempXYZIndex[mdlIndRemap[j]]].v[1];
			outVertPtr[poutIndex[j]].xyz[2] = (short)pinTriVertx[mdlTempXYZIndex[mdlIndRemap[j]]].v[2];

			outVertPtr[poutIndex[j]].lightnormalindex = pinTriVertx[mdlTempXYZIndex[mdlIndRemap[j]]].lightnormalindex;

			normal[0] = r_avertexnormals[poutVert[poutIndex[j]].lightnormalindex][0];
			normal[1] = r_avertexnormals[poutVert[poutIndex[j]].lightnormalindex][1];
			normal[2] = r_avertexnormals[poutVert[poutIndex[j]].lightnormalindex][2];

			NormalToLatLong (normal, outVertPtr[poutIndex[j]].normal);			
		}
	}

	//
	// build triangle neighbors
	//
//	poutMesh->trneighbors = Hunk_Alloc (sizeof(int) * poutMesh->num_tris * 3);
	poutMesh->trneighbors = ModChunk_Alloc (sizeof(int) * poutMesh->num_tris * 3);
	Mod_BuildTriangleNeighbors (poutMesh);

	mod->hasAlpha = false;
	Mod_LoadModelScript (mod, poutModel); // md3 skin scripting

//	if (mod->hasAlpha)
//		VID_Printf (PRINT_ALL, "Mod_LoadAliasMDLModel: model %s has trans mesh\n", mod->name);

	Z_Free (pinFrameList);
	pinFrameList = NULL;

	mod->usingModChunk = true;
	mod->type = mod_alias;
}


int					md2IndRemap[MD2_MAX_TRIANGLES*3];
unsigned int		md2TempXYZIndex[MD2_MAX_TRIANGLES*3];
unsigned int		md2TempSTIndex[MD2_MAX_TRIANGLES*3];
/*
=================
Mod_GetAllocSizeMD2
Calc exact alloc size for MD2 in memory
=================
*/
size_t Mod_GetAllocSizeMD2 (model_t *mod, void *buffer)
{
	int					i, j, numFrames, numMeshes, numTris, numIndex, numVerts, numSkins;
	dmd2_t				*pinModel;
	dmd2triangle_t		*pinTri;
//	int					md2IndRemap[MD2_MAX_TRIANGLES*3];
//	unsigned int		md2TempXYZIndex[MD2_MAX_TRIANGLES*3], md2TempSTIndex[MD2_MAX_TRIANGLES*3];
	size_t				headerSize, meshSize, indexSize, coordSize, frameSize, vertSize, trNeighborsSize, skinSize;
	size_t				allocSize;
	
	pinModel = (dmd2_t *)buffer;

	numFrames = LittleLong(pinModel->num_frames);
	numMeshes = 1;
	numTris = LittleLong(pinModel->num_tris);

	// count unique verts
//	numVerts = LittleLong(pinModel->num_xyz);
	numVerts = 0;
	numIndex = numTris * 3;
	pinTri = (dmd2triangle_t *)((byte *)pinModel + LittleLong(pinModel->ofs_tris));

	for (i = 0; i < numTris; i++)
	{
		md2TempXYZIndex[i*3+0] = (unsigned int)LittleShort(pinTri[i].index_xyz[0]);
		md2TempXYZIndex[i*3+1] = (unsigned int)LittleShort(pinTri[i].index_xyz[1]);
		md2TempXYZIndex[i*3+2] = (unsigned int)LittleShort(pinTri[i].index_xyz[2]);

		md2TempSTIndex[i*3+0] = (unsigned int)LittleShort(pinTri[i].index_st[0]);
		md2TempSTIndex[i*3+1] = (unsigned int)LittleShort(pinTri[i].index_st[1]);
		md2TempSTIndex[i*3+2] = (unsigned int)LittleShort(pinTri[i].index_st[2]);
	}
	memset(md2IndRemap, -1, MD2_MAX_TRIANGLES * 3 * sizeof(int));
	for (i = 0; i < numIndex; i++)
	{
		if (md2IndRemap[i] != -1)	continue;
		for (j = 0; j < numIndex; j++)
		{
			if (j == i)	continue;
			if ((md2TempXYZIndex[j] == md2TempXYZIndex[i]) && (md2TempSTIndex[j] == md2TempSTIndex[i]))
				md2IndRemap[j] = i;
		}
	}
	for (i = 0; i < numIndex; i++)
	{
		if (md2IndRemap[i] == -1)	numVerts++;
	}

	numSkins = max(LittleLong(pinModel->num_skins), 1);	// hack because player models have no skin refs
	
	// calc sizes rounded to cacheline
	headerSize = (sizeof(maliasmodel_t) + 31) & ~31;
	meshSize = ((sizeof(maliasmesh_t) * numMeshes) + 31) & ~31;
	indexSize = ((sizeof(index_t) * numTris * 3) + 31) & ~31;
	coordSize = ((sizeof(maliascoord_t) * numVerts) + 31) & ~31;
	frameSize = ((sizeof(maliasframe_t) * numFrames) + 31) & ~31;
	vertSize = ((numFrames * numVerts * sizeof(maliasvertex_t)) + 31) & ~31;
	trNeighborsSize = ((sizeof(int) * numTris * 3) + 31) & ~31;
	skinSize = ((sizeof(maliasskin_t) * numSkins) + 31) & ~31;

	allocSize = headerSize + meshSize + indexSize + coordSize + frameSize + vertSize + trNeighborsSize + skinSize;
	
	return allocSize;
}


/*
=================
Mod_LoadAliasMD2Model
Based on md2 loading code in Q2E 0.40

Mod_GetAllocSizeMD2() must be called first to init
index and remap arrays.
=================
*/
void Mod_LoadAliasMD2Model (model_t *mod, void *buffer)
{
	int					i, j;
	int					version;
	dmd2_t				*pinModel;
	dmd2frame_t			*pinFrame;
	dmd2triangle_t		*pinTri;
	dmd2coord_t			*pinCoord;
	maliasmodel_t		*poutModel;
	maliasframe_t		*poutFrame;
	maliasmesh_t		*poutMesh;
	maliasskin_t		*poutSkin;
	maliasvertex_t		*poutVert;
	maliascoord_t		*poutCoord;
	index_t				*poutIndex;
	char				name[MD3_MAX_PATH];
//	int					md2IndRemap[MD2_MAX_TRIANGLES*3];
//	unsigned int		md2TempXYZIndex[MD2_MAX_TRIANGLES*3], md2TempSTIndex[MD2_MAX_TRIANGLES*3];
	int					numIndices, numVertices;
	double				invSkinWidth, invSkinHeight;
	vec3_t				normal;

	pinModel = (dmd2_t *)buffer;
//	poutModel = Hunk_Alloc (sizeof(maliasmodel_t));
	poutModel = ModChunk_Alloc (sizeof(maliasmodel_t));

	// byte swap the header fields and sanity check
	version = LittleLong (pinModel->version);
	if (version != MD2_ALIAS_VERSION)
		VID_Error (ERR_DROP, "%s has wrong version number (%i should be %i)",  mod->name, version, MD2_ALIAS_VERSION);

	poutModel->num_frames = LittleLong (pinModel->num_frames);
	if ( (poutModel->num_frames > MD2_MAX_FRAMES) || (poutModel->num_frames <= 0) )
		VID_Error (ERR_DROP, "model %s has invalid number of frames (%i)", mod->name, poutModel->num_frames);

	poutModel->num_tags = 0;
	poutModel->num_meshes = 1;

	invSkinWidth = 1.0 / (double)LittleLong(pinModel->skinwidth);
	invSkinHeight = 1.0 / (double)LittleLong(pinModel->skinheight);

	//
	// load mesh info
	//
//	poutMesh = poutModel->meshes = Hunk_Alloc (sizeof(maliasmesh_t));
	poutMesh = poutModel->meshes = ModChunk_Alloc (sizeof(maliasmesh_t));

	Com_sprintf (poutMesh->name, sizeof(poutMesh->name), "md2mesh");	// mesh name in script must match this

	poutMesh->num_tris = LittleLong(pinModel->num_tris);
	if ( (poutMesh->num_tris > MD2_MAX_TRIANGLES) || (poutMesh->num_tris <= 0) )
		VID_Error (ERR_DROP, "model %s has invalid number of triangles (%i)", mod->name, poutMesh->num_tris);

	poutMesh->num_verts = LittleLong(pinModel->num_xyz);
	if ( (poutMesh->num_verts > MD2_MAX_VERTS) || (poutMesh->num_verts <= 0) )
		VID_Error (ERR_DROP, "model %s has invalid number of vertices (%i)", mod->name, poutMesh->num_verts);

	poutMesh->num_skins = LittleLong(pinModel->num_skins);
	if ( (poutMesh->num_skins > MD2_MAX_SKINS) || (poutMesh->num_skins < 0) )
		VID_Error (ERR_DROP, "model %s has invalid number of skins (%i)", mod->name, poutMesh->num_skins);

	pinTri = (dmd2triangle_t *)((byte *)pinModel + LittleLong(pinModel->ofs_tris));

//	DO NOT DELETE!!!  Needed if Mod_GetAllocSizeMD2() is removed!
/*	for (i = 0; i < poutMesh->num_tris; i++)
	{
		md2TempXYZIndex[i*3+0] = (unsigned int)LittleShort(pinTri[i].index_xyz[0]);
		md2TempXYZIndex[i*3+1] = (unsigned int)LittleShort(pinTri[i].index_xyz[1]);
		md2TempXYZIndex[i*3+2] = (unsigned int)LittleShort(pinTri[i].index_xyz[2]);

		md2TempSTIndex[i*3+0] = (unsigned int)LittleShort(pinTri[i].index_st[0]);
		md2TempSTIndex[i*3+1] = (unsigned int)LittleShort(pinTri[i].index_st[1]);
		md2TempSTIndex[i*3+2] = (unsigned int)LittleShort(pinTri[i].index_st[2]);
	} */

	//
	// build list of unique vertices
	//
	numIndices = poutMesh->num_tris * 3;
	numVertices = 0;

//	poutIndex = poutMesh->indexes = Hunk_Alloc (sizeof(index_t) * poutMesh->num_tris * 3 );
	poutIndex = poutMesh->indexes = ModChunk_Alloc (sizeof(index_t) * poutMesh->num_tris * 3 );

//	DO NOT DELETE!!!  Needed if Mod_GetAllocSizeMD2() is removed!
/*	memset(md2IndRemap, -1, MD2_MAX_TRIANGLES * 3 * sizeof(int));
	for (i = 0; i < numIndices; i++)
	{
		if (md2IndRemap[i] != -1)
			continue;
		for (j = 0; j < numIndices; j++)
		{
			if (j == i)
				continue;
			if ((md2TempXYZIndex[j] == md2TempXYZIndex[i]) && (md2TempSTIndex[j] == md2TempSTIndex[i]))
				md2IndRemap[j] = i;
		}
	} */

	//
	// count unique vertices
	//
	for (i = 0; i < numIndices; i++)
	{
		if (md2IndRemap[i] != -1)
			continue;
		poutIndex[i] = numVertices++;
		md2IndRemap[i] = i;
	}
//	VID_Printf (PRINT_ALL, "Mod_LoadAliasMD2Model: extracted %i unique vertices from %i in %s\n", numVertices, poutMesh->num_verts, mod->name);
	poutMesh->num_verts = numVertices;

	//
	// remap remaining indices
	//
	for (i = 0; i < numIndices; i++) {
		if (md2IndRemap[i] != i)
			poutIndex[i] = poutIndex[md2IndRemap[i]];
	}

	//
	// load base S and T vertices
	//
	pinCoord = (dmd2coord_t *)((byte *)pinModel + LittleLong(pinModel->ofs_st));
//	poutCoord = poutMesh->stcoords = Hunk_Alloc (sizeof(maliascoord_t) * poutMesh->num_verts);
	poutCoord = poutMesh->stcoords = ModChunk_Alloc (sizeof(maliascoord_t) * poutMesh->num_verts);

	for (i = 0; i < numIndices; i++) {
		poutCoord[poutIndex[i]].st[0] = (float)(((double)LittleShort(pinCoord[md2TempSTIndex[md2IndRemap[i]]].s) + 0.5) * invSkinWidth);
		poutCoord[poutIndex[i]].st[1] = (float)(((double)LittleShort(pinCoord[md2TempSTIndex[md2IndRemap[i]]].t) + 0.5) * invSkinHeight);
	}

	//
	// load the frames
	//
//	poutFrame = poutModel->frames = Hunk_Alloc (sizeof(maliasframe_t) * poutModel->num_frames);
//	poutVert = poutMesh->vertexes = Hunk_Alloc (poutModel->num_frames * poutMesh->num_verts * sizeof(maliasvertex_t));
	poutFrame = poutModel->frames = ModChunk_Alloc (sizeof(maliasframe_t) * poutModel->num_frames);
	poutVert = poutMesh->vertexes = ModChunk_Alloc (poutModel->num_frames * poutMesh->num_verts * sizeof(maliasvertex_t));

	mod->radius = 0;
	ClearBounds (mod->mins, mod->maxs);

	for (i = 0; i < poutModel->num_frames; i++, pinFrame++, poutFrame++, poutVert += numVertices)
	{
		pinFrame = (dmd2frame_t *)((byte *)pinModel + LittleLong(pinModel->ofs_frames) + i*LittleLong(pinModel->framesize));

		poutFrame->scale[0] = LittleFloat(pinFrame->scale[0]);	// crashes here
		poutFrame->scale[1] = LittleFloat(pinFrame->scale[1]);
		poutFrame->scale[2] = LittleFloat(pinFrame->scale[2]);

		poutFrame->translate[0] = LittleFloat(pinFrame->translate[0]);
		poutFrame->translate[1] = LittleFloat(pinFrame->translate[1]);
		poutFrame->translate[2] = LittleFloat(pinFrame->translate[2]);

		VectorCopy (poutFrame->translate, poutFrame->mins);
		VectorMA (poutFrame->translate, 255, poutFrame->scale, poutFrame->maxs);

		poutFrame->radius = RadiusFromBounds(poutFrame->mins, poutFrame->maxs);

		mod->radius = max (mod->radius, poutFrame->radius);
		AddPointToBounds (poutFrame->mins, mod->mins, mod->maxs);
		AddPointToBounds (poutFrame->maxs, mod->mins, mod->maxs);

		//
		// load the vertexes and normals
		//
		for (j = 0; j < numIndices; j++)
		{
			poutVert[poutIndex[j]].xyz[0] = (short)pinFrame->verts[md2TempXYZIndex[md2IndRemap[j]]].v[0];
			poutVert[poutIndex[j]].xyz[1] = (short)pinFrame->verts[md2TempXYZIndex[md2IndRemap[j]]].v[1];
			poutVert[poutIndex[j]].xyz[2] = (short)pinFrame->verts[md2TempXYZIndex[md2IndRemap[j]]].v[2];

			poutVert[poutIndex[j]].lightnormalindex = pinFrame->verts[md2TempXYZIndex[md2IndRemap[j]]].lightnormalindex;

			normal[0] = r_avertexnormals[poutVert[poutIndex[j]].lightnormalindex][0];
			normal[1] = r_avertexnormals[poutVert[poutIndex[j]].lightnormalindex][1];
			normal[2] = r_avertexnormals[poutVert[poutIndex[j]].lightnormalindex][2];

			NormalToLatLong (normal, poutVert[poutIndex[j]].normal);			
		}
	}

	//
	// build triangle neighbors
	//
//	poutMesh->trneighbors = Hunk_Alloc (sizeof(int) * poutMesh->num_tris * 3);
	poutMesh->trneighbors = ModChunk_Alloc (sizeof(int) * poutMesh->num_tris * 3);
	Mod_BuildTriangleNeighbors (poutMesh);

	//
	// register all skins
	//
	if (poutMesh->num_skins <= 0) // hack for player models with no skin refs
	{
	//	poutSkin = poutMesh->skins = Hunk_Alloc (sizeof(maliasskin_t) * 1);
		poutSkin = poutMesh->skins = ModChunk_Alloc (sizeof(maliasskin_t) * 1);
		poutMesh->num_skins = 1;
		Com_sprintf (name, sizeof(name), "players/male/grunt.pcx");
		memcpy (poutSkin->name, name, MD3_MAX_PATH);
		Com_sprintf (poutSkin->glowname, sizeof(poutSkin->glowname), "\0"); // set null glowskin
		mod->skins[0][0] = R_FindImage (name, it_skin);
	}
	else
	{
	//	poutSkin = poutMesh->skins = Hunk_Alloc (sizeof(maliasskin_t) * poutMesh->num_skins);
		poutSkin = poutMesh->skins = ModChunk_Alloc (sizeof(maliasskin_t) * poutMesh->num_skins);
		for (i = 0; i < poutMesh->num_skins; i++, poutSkin++)
		{
			memcpy (name, ((char *)pinModel + LittleLong(pinModel->ofs_skins) + i*MD2_MAX_SKINNAME), MD3_MAX_PATH);
			memcpy (poutSkin->name, name, MD3_MAX_PATH);
			Com_sprintf (poutSkin->glowname, sizeof(poutSkin->glowname), "\0"); // set null glowskin
			mod->skins[0][i] = R_FindImage (name, it_skin);
		}
	}

	mod->hasAlpha = false;
	Mod_LoadModelScript (mod, poutModel); // md3 skin scripting

//	if (mod->hasAlpha)
//		VID_Printf (PRINT_ALL, "Mod_LoadAliasMD2Model: model %s has trans mesh\n", mod->name);

	mod->usingModChunk = true;
	mod->type = mod_alias;
}


//
// And here some Vic and some my (Harven)
//

/*
=================
Mod_GetAllocSizeMD3
Calc exact alloc size for MD3 in memory
=================
*/
size_t Mod_GetAllocSizeMD3 (model_t *mod, void *buffer)
{
	int					i, numFrames, numTags, numMeshes, numSkins, numTris, numVerts;
	dmd3_t				*pinModel;
	dmd3mesh_t			*pinMesh;
	size_t				headerSize, frameSize, tagSize, meshSize;
	size_t				skinSize=0, indexSize=0, coordSize=0, vertSize=0, trNeighborsSize=0;
	size_t				allocSize;
	
	pinModel = (dmd3_t *)buffer;
	numFrames = LittleLong(pinModel->num_frames);
	numTags = LittleLong(pinModel->num_tags);
	numMeshes = LittleLong(pinModel->num_meshes);
	
	// calc sizes rounded to cacheline
	headerSize = (sizeof(maliasmodel_t) + 31) & ~31;
	frameSize = ((sizeof(maliasframe_t) * numFrames) + 31) & ~31;
	tagSize = ((sizeof(maliastag_t) * numFrames * numTags) + 31) & ~31;
	meshSize = ((sizeof(maliasmesh_t) * numMeshes) + 31) & ~31;

	pinMesh = (dmd3mesh_t *)((byte *)pinModel + LittleLong (pinModel->ofs_meshes));
	for (i = 0; i < numMeshes; i++)
	{
		numSkins = LittleLong(pinMesh->num_skins);
		numTris = LittleLong(pinMesh->num_tris);
		numVerts = LittleLong(pinMesh->num_verts);

		skinSize += ((sizeof(maliasskin_t) * numSkins) + 31) & ~31;
		indexSize += ((sizeof(index_t) * numTris * 3) + 31) & ~31;
		coordSize += ((sizeof(maliascoord_t) * numVerts) + 31) & ~31;
		vertSize += ((numFrames * numVerts * sizeof(maliasvertex_t)) + 31) & ~31;
		trNeighborsSize += ((sizeof(int) * numTris * 3) + 31) & ~31;

		pinMesh = (dmd3mesh_t *)((byte *)pinMesh + LittleLong (pinMesh->meshsize));
	}
	allocSize = headerSize + frameSize + tagSize + meshSize + skinSize + indexSize + coordSize + vertSize + trNeighborsSize;
	
	return allocSize;
}


/*
=================
Mod_LoadAliasMD3Model
=================
*/
void Mod_LoadAliasMD3Model (model_t *mod, void *buffer)
{
	int					i, j, l, k;
	int					version, maxDotIndex;
	dmd3_t				*pinModel;
	dmd3frame_t			*pinFrame;
	dmd3tag_t			*pinTag;
	dmd3mesh_t			*pinMesh;
	dmd3skin_t			*pinSkin;
	dmd3coord_t			*pinCoord;
	dmd3vertex_t		*pinVert;
	index_t				*pinIndex, *poutIndex;
	maliasvertex_t		*poutVert;
	maliascoord_t		*poutCoord;
	maliasskin_t		*poutSkin;
	maliasmesh_t		*poutMesh;
	maliastag_t			*poutTag;
	maliasframe_t		*poutFrame;
	maliasmodel_t		*poutModel;
	char				name[MD3_MAX_PATH];
	float				lat, lng, maxdot;
	vec3_t				normal;

	pinModel = ( dmd3_t * )buffer;
	version = LittleLong( pinModel->version );

	if ( version != MD3_ALIAS_VERSION )
		VID_Error (ERR_DROP, "%s has wrong version number (%i should be %i)", mod->name, version, MD3_ALIAS_VERSION);

//	poutModel = Hunk_Alloc (sizeof(maliasmodel_t));
	poutModel = ModChunk_Alloc (sizeof(maliasmodel_t));

	// byte swap the header fields and sanity check
	poutModel->num_frames = LittleLong ( pinModel->num_frames );
	poutModel->num_tags = LittleLong ( pinModel->num_tags );
	poutModel->num_meshes = LittleLong ( pinModel->num_meshes );

	if ( poutModel->num_frames <= 0 )
		VID_Error ( ERR_DROP, "model %s has no frames", mod->name );
	else if ( poutModel->num_frames > MD3_MAX_FRAMES )
		VID_Error ( ERR_DROP, "model %s has too many frames", mod->name );

	if ( poutModel->num_tags > MD3_MAX_TAGS )
		VID_Error ( ERR_DROP, "model %s has too many tags", mod->name );
	else if ( poutModel->num_tags < 0 )
		VID_Error ( ERR_DROP, "model %s has invalid number of tags", mod->name );

	if ( poutModel->num_meshes <= 0 )
		VID_Error ( ERR_DROP, "model %s has no meshes", mod->name );
	else if ( poutModel->num_meshes > MD3_MAX_MESHES )
		VID_Error ( ERR_DROP, "model %s has too many meshes", mod->name );

	//
	// load the frames
	//
	pinFrame = (dmd3frame_t *)((byte *)pinModel + LittleLong (pinModel->ofs_frames));
//	poutFrame = poutModel->frames = Hunk_Alloc ( sizeof(maliasframe_t) * poutModel->num_frames);
	poutFrame = poutModel->frames = ModChunk_Alloc ( sizeof(maliasframe_t) * poutModel->num_frames);

	mod->radius = 0;
	ClearBounds ( mod->mins, mod->maxs );

	for ( i = 0; i < poutModel->num_frames; i++, pinFrame++, poutFrame++ )
	{
		for ( j = 0; j < 3; j++ )
		{
			poutFrame->mins[j] = LittleFloat ( pinFrame->mins[j] );
			poutFrame->maxs[j] = LittleFloat ( pinFrame->maxs[j] );
			poutFrame->scale[j] = MD3_XYZ_SCALE;
			poutFrame->translate[j] = LittleFloat ( pinFrame->translate[j] );
		}

		poutFrame->radius = LittleFloat ( pinFrame->radius );

		mod->radius = max (mod->radius, poutFrame->radius);
		AddPointToBounds (poutFrame->mins, mod->mins, mod->maxs);
		AddPointToBounds (poutFrame->maxs, mod->mins, mod->maxs);
	}

	//
	// load the tags
	//
	pinTag = (dmd3tag_t *)((byte *)pinModel + LittleLong (pinModel->ofs_tags));
//	poutTag = poutModel->tags = Hunk_Alloc (sizeof(maliastag_t) * poutModel->num_frames * poutModel->num_tags);
	poutTag = poutModel->tags = ModChunk_Alloc (sizeof(maliastag_t) * poutModel->num_frames * poutModel->num_tags);

	for ( i = 0; i < poutModel->num_frames; i++ )
	{
		for ( l = 0; l < poutModel->num_tags; l++, pinTag++, poutTag++ )
		{
			memcpy ( poutTag->name, pinTag->name, MD3_MAX_PATH );
			for ( j = 0; j < 3; j++ ) {
				poutTag->orient.origin[j] = LittleFloat ( pinTag->orient.origin[j] );
				poutTag->orient.axis[0][j] = LittleFloat ( pinTag->orient.axis[0][j] );
				poutTag->orient.axis[1][j] = LittleFloat ( pinTag->orient.axis[1][j] );
				poutTag->orient.axis[2][j] = LittleFloat ( pinTag->orient.axis[2][j] );
			}
		/*	VID_Printf (PRINT_ALL, "Tag origin: (%f %f %f) axis X: (%f %f %f) Y: (%f %f %f) Z: (%f %f %f)\n",
						poutTag->orient.origin[0], poutTag->orient.origin[1], poutTag->orient.origin[2],
						poutTag->orient.axis[0][0], poutTag->orient.axis[0][1], poutTag->orient.axis[0][2],
						poutTag->orient.axis[1][0], poutTag->orient.axis[1][1], poutTag->orient.axis[1][2],
						poutTag->orient.axis[2][0], poutTag->orient.axis[2][1], poutTag->orient.axis[2][2]);
		*/
		}
	}

	//
	// load the meshes
	//
	pinMesh = (dmd3mesh_t *)((byte *)pinModel + LittleLong (pinModel->ofs_meshes));
//	poutMesh = poutModel->meshes = Hunk_Alloc (sizeof(maliasmesh_t)*poutModel->num_meshes);
	poutMesh = poutModel->meshes = ModChunk_Alloc (sizeof(maliasmesh_t)*poutModel->num_meshes);

	for ( i = 0; i < poutModel->num_meshes; i++, poutMesh++)
	{
		memcpy (poutMesh->name, pinMesh->name, MD3_MAX_PATH);

		if (LittleLong((int)pinMesh->id) != IDMD3HEADER) {
			VID_Error ( ERR_DROP, "mesh %s in model %s has wrong id (%i should be %i)",
					 poutMesh->name, mod->name, LittleLong((int)pinMesh->id), IDMD3HEADER );
		}

		poutMesh->num_tris = LittleLong ( pinMesh->num_tris );
		poutMesh->num_skins = LittleLong ( pinMesh->num_skins );
		poutMesh->num_verts = LittleLong ( pinMesh->num_verts );

		if ( poutMesh->num_skins <= 0 )
			VID_Error ( ERR_DROP, "mesh %i in model %s has no skins", i, mod->name );
		else if ( poutMesh->num_skins > MD3_MAX_SHADERS )
			VID_Error ( ERR_DROP, "mesh %i in model %s has too many skins", i, mod->name );

		if ( poutMesh->num_tris <= 0 )
			VID_Error ( ERR_DROP, "mesh %i in model %s has no triangles", i, mod->name );
		else if ( poutMesh->num_tris > MD3_MAX_TRIANGLES )
			VID_Error ( ERR_DROP, "mesh %i in model %s has too many triangles", i, mod->name );

		if ( poutMesh->num_verts <= 0 )
			VID_Error ( ERR_DROP, "mesh %i in model %s has no vertices", i, mod->name );
		else if ( poutMesh->num_verts > MD3_MAX_VERTS )
			VID_Error ( ERR_DROP, "mesh %i in model %s has too many vertices", i, mod->name );

		//
		// register all skins
		//
		pinSkin = (dmd3skin_t *)((byte *)pinMesh + LittleLong (pinMesh->ofs_skins));
	//	poutSkin = poutMesh->skins = Hunk_Alloc (sizeof(maliasskin_t) * poutMesh->num_skins);
		poutSkin = poutMesh->skins = ModChunk_Alloc (sizeof(maliasskin_t) * poutMesh->num_skins);

		for ( j = 0; j < poutMesh->num_skins; j++, pinSkin++, poutSkin++ )
		{
			memcpy (name, pinSkin->name, MD3_MAX_PATH);
			if (name[1] == 'o')
				name[0] = 'm';
			if (name[1] == 'l')
				name[0] = 'p';
			memcpy (poutSkin->name, name, MD3_MAX_PATH);
			Com_sprintf(poutSkin->glowname, sizeof(poutSkin->glowname), "\0"); // set null glowskin
			mod->skins[i][j] = R_FindImage (name, it_skin);
		}

		//
		// load the indexes
		//
		pinIndex = (index_t *)((byte *)pinMesh + LittleLong (pinMesh->ofs_tris));
	//	poutIndex = poutMesh->indexes = Hunk_Alloc (sizeof(index_t) * poutMesh->num_tris * 3);
		poutIndex = poutMesh->indexes = ModChunk_Alloc (sizeof(index_t) * poutMesh->num_tris * 3);

		for ( j = 0; j < poutMesh->num_tris; j++, pinIndex += 3, poutIndex += 3 )
		{
			poutIndex[0] = (index_t)LittleLong ( pinIndex[0] );
			poutIndex[1] = (index_t)LittleLong ( pinIndex[1] );
			poutIndex[2] = (index_t)LittleLong ( pinIndex[2] );
		}

		//
		// load the texture coordinates
		//
		pinCoord = (dmd3coord_t *)((byte *)pinMesh + LittleLong (pinMesh->ofs_tcs));
	//	poutCoord = poutMesh->stcoords = Hunk_Alloc (sizeof(maliascoord_t) * poutMesh->num_verts);
		poutCoord = poutMesh->stcoords = ModChunk_Alloc (sizeof(maliascoord_t) * poutMesh->num_verts);

		for ( j = 0; j < poutMesh->num_verts; j++, pinCoord++, poutCoord++ )
		{
			poutCoord->st[0] = LittleFloat ( pinCoord->st[0] );
			poutCoord->st[1] = LittleFloat ( pinCoord->st[1] );
		}

		//
		// load the vertexes and normals
		//
		pinVert = (dmd3vertex_t *)((byte *)pinMesh + LittleLong (pinMesh->ofs_verts));
	//	poutVert = poutMesh->vertexes = Hunk_Alloc (poutModel->num_frames * poutMesh->num_verts * sizeof(maliasvertex_t));
		poutVert = poutMesh->vertexes = ModChunk_Alloc (poutModel->num_frames * poutMesh->num_verts * sizeof(maliasvertex_t));

		for ( l = 0; l < poutModel->num_frames; l++ )
		{
			for ( j = 0; j < poutMesh->num_verts; j++, pinVert++, poutVert++ )
			{
				poutVert->xyz[0] = LittleShort(pinVert->point[0]);
				poutVert->xyz[1] = LittleShort(pinVert->point[1]);
				poutVert->xyz[2] = LittleShort(pinVert->point[2]);

				poutVert->normal[0] = (LittleShort(pinVert->norm) >> 0) & 0xff;
				poutVert->normal[1] = (LittleShort(pinVert->norm) >> 8) & 0xff;

				lat = (pinVert->norm >> 8) & 0xff;
				lng = (pinVert->norm & 0xff);
				
				lat *= M_PI/128;
				lng *= M_PI/128;

				normal[0] = cos(lat) * sin(lng);
				normal[1] = sin(lat) * sin(lng);
				normal[2] = cos(lng);

				// use ye olde quantized normals for shading
				maxdot = -999999.0;
				maxDotIndex = -1;

				for (k=0; k<NUMVERTEXNORMALS; k++)
				{
					float dot = DotProduct (normal, r_avertexnormals[k]);
					if (dot > maxdot) {
						maxdot = dot;
						maxDotIndex = k;
					}
				}
				poutVert->lightnormalindex = maxDotIndex;
			}
		}
		pinMesh = (dmd3mesh_t *)((byte *)pinMesh + LittleLong (pinMesh->meshsize));

		//
		// build triangle neighbors
		//
	//	poutMesh->trneighbors = Hunk_Alloc (sizeof(int) * poutMesh->num_tris * 3);
		poutMesh->trneighbors = ModChunk_Alloc (sizeof(int) * poutMesh->num_tris * 3);
		Mod_BuildTriangleNeighbors (poutMesh);
	}

	mod->hasAlpha = false;
	Mod_LoadModelScript (mod, poutModel); // md3 skin scripting

//	if (mod->hasAlpha)
//		VID_Printf (PRINT_ALL, "Mod_LoadAliasMD3Model: model %s has trans mesh\n", mod->name);

	mod->usingModChunk = true;
	mod->type = mod_alias;
}


/*
==============================================================================

SPRITE MODELS

==============================================================================
*/

int		sprTotalFrames;
/*
=================
Mod_GetAllocSizeSPR 

Calc exact alloc size for sprite  in memory
=================
*/
size_t Mod_GetAllocSizeSPR (model_t *mod, void *buffer)
{
	int					i, j;
	int					version;
	int					numFramesInitial, numFrames;
	dspr1_t				*pinSprite;
	dspr1_frame_t		*pinFrame;
	dspr1_frametype_t	*pinFrameType, *inFrameTypePtr;
	dspr1_group_t		*pinFrameGroup;
	dspr1_interval_t	*pinFrameInterval;
	byte				*frameData;
//	int					sprTotalFrames;
	size_t				headerSize, frameSize;
	size_t				allocSize;

	pinSprite = (dspr1_t *)buffer;
	version = LittleLong (pinSprite->version);
	numFramesInitial = LittleLong(pinSprite->num_frames);

	// count total frames
	pinFrameType = (dspr1_frametype_t *)(pinSprite + 1);
	inFrameTypePtr = pinFrameType;
	sprTotalFrames = 0;
	for (i = 0; i < numFramesInitial; i++)
	{
		switch ( LittleLong(inFrameTypePtr->type) )
		{
		case SPR_SINGLE:
			frameData = (byte *)(inFrameTypePtr + 1);
			numFrames = 1;
			break;
		case SPR_GROUP:
		default:
			pinFrameGroup = (dspr1_group_t *)(inFrameTypePtr + 1);
			numFrames = LittleLong(pinFrameGroup->num_frames);
			pinFrameInterval = (dspr1_interval_t *)(pinFrameGroup + 1);
			frameData = (byte *)(pinFrameInterval + numFrames);
			break;
		}
		for (j = 0; j < numFrames; j++)
		{
			pinFrame = (dspr1_frame_t *)frameData;
			if (version == SPR32_VERSION)
				frameData += sizeof(dspr1_frame_t) + LittleLong(pinFrame->width) * LittleLong(pinFrame->height) * 4;
			else
				frameData += sizeof(dspr1_frame_t) + LittleLong(pinFrame->width) * LittleLong(pinFrame->height);
		}
		sprTotalFrames += numFrames;
	}

	// calc sizes rounded to cacheline
	headerSize = (sizeof(mspritemodel_t) + 31) & ~31;
	frameSize = ((sizeof(mspriteframe_t) * sprTotalFrames) + 31) & ~31;

	allocSize = headerSize + frameSize;
	
	return allocSize;
}


/*
=================
Mod_LoadSPRModel
=================
*/
void Mod_LoadSPRModel (model_t *mod, void *buffer)
{
	int					i, j, nCurFrame;
	int					version;
	int					numFramesInitial, numFrames;
	dspr1_t				*pinSprite;
	dspr1_frame_t		*pinFrame;
	dspr1_frametype_t	*pinFrameType, *inFrameTypePtr;
	dspr1_group_t		*pinFrameGroup;
	dspr1_interval_t	*pinFrameInterval;
	byte				*frameData;
	mspritemodel_t		*poutSprite;
	mspriteframe_t		*poutFrame, *outFramePtr;
	char				name[MD2_MAX_SKINNAME];
//	int					sprTotalFrames;

	pinSprite = (dspr1_t *)buffer;
//	poutSprite = Hunk_Alloc (sizeof(mspritemodel_t));
	poutSprite = ModChunk_Alloc (sizeof(mspritemodel_t));

	// byte swap the header fields and sanity check
	version = LittleLong (pinSprite->version);
	if ( (version != SPR_VERSION) && (version != SPR32_VERSION) )
		VID_Error (ERR_DROP, "%s has wrong version number (%i should be %i or %i)", mod->name, version, SPR_VERSION, SPR32_VERSION);

	numFramesInitial = LittleLong (pinSprite->num_frames);
	if (numFramesInitial <= 0)
		VID_Error (ERR_DROP, "model %s has invalid number of initial frames (%i)", mod->name, numFramesInitial);

	//
	// count total frames
	//
	pinFrameType = (dspr1_frametype_t *)(pinSprite + 1);
//	DO NOT DELETE!!!  Needed if Mod_GetAllocSizeSPR() is removed!
/*	inFrameTypePtr = pinFrameType;
	sprTotalFrames = 0;
	for (i = 0; i < numFramesInitial; i++)
	{
		switch ( LittleLong(inFrameTypePtr->type) )
		{
		case SPR_SINGLE:
			frameData = (byte *)(inFrameTypePtr + 1);
			numFrames = 1;
			break;
		case SPR_GROUP:
		default:
			pinFrameGroup = (dspr1_group_t *)(inFrameTypePtr + 1);
			numFrames = LittleLong(pinFrameGroup->num_frames);
			pinFrameInterval = (dspr1_interval_t *)(pinFrameGroup + 1);
			frameData = (byte *)(pinFrameInterval + numFrames);
			break;
		}
		for (j = 0; j < numFrames; j++)
		{
			pinFrame = (dspr1_frame_t *)frameData;
			if (version == SPR32_VERSION)
				frameData += sizeof(dspr1_frame_t) + LittleLong(pinFrame->width) * LittleLong(pinFrame->height) * 4;
			else
				frameData += sizeof(dspr1_frame_t) + LittleLong(pinFrame->width) * LittleLong(pinFrame->height);
		}
		sprTotalFrames += numFrames;
	} */
	poutSprite->num_frames = sprTotalFrames;

//	VID_Printf (PRINT_ALL, "Mod_LoadAliasSPRModel: sprite %s has %i frames\n", mod->name, poutSprite->num_frames);

	//
	// load all frames
	//
	inFrameTypePtr = pinFrameType;
//	poutFrame = poutSprite->frames = Hunk_Alloc (sizeof(mspriteframe_t) * poutSprite->num_frames);
	poutFrame = poutSprite->frames = ModChunk_Alloc (sizeof(mspriteframe_t) * poutSprite->num_frames);
	outFramePtr = poutFrame;
	nCurFrame = 0;
	for (i = 0; i < numFramesInitial; i++)
	{
		switch ( LittleLong(inFrameTypePtr->type) )
		{
		case SPR_SINGLE:
			frameData = (byte *)(inFrameTypePtr + 1);
			numFrames = 1;
			break;
		case SPR_GROUP:
		default:
			pinFrameGroup = (dspr1_group_t *)(inFrameTypePtr + 1);
			numFrames = LittleLong(pinFrameGroup->num_frames);
			pinFrameInterval = (dspr1_interval_t *)(pinFrameGroup + 1);
			frameData = (byte *)(pinFrameInterval + numFrames);
			break;
		}
		for (j = 0; j < numFrames; j++)
		{
			pinFrame = (dspr1_frame_t *)frameData;
			frameData += sizeof(dspr1_frame_t);
			outFramePtr->width = LittleLong(pinFrame->height);
			outFramePtr->height = LittleLong(pinFrame->height);
			outFramePtr->origin_x = LittleLong(pinFrame->origin[0]) * -1;
			outFramePtr->origin_y = LittleLong(pinFrame->origin[1]);
			if (version == SPR32_VERSION)
			{
				Com_sprintf (name, sizeof(name), "%s_%i_%i.tga", mod->name, i, j);
				Q_strncpyz (outFramePtr->name, sizeof(outFramePtr->name), name);
				mod->skins[0][nCurFrame] = R_LoadQuakePic (name, frameData, outFramePtr->width, outFramePtr->height, it_skin, 32);
				frameData += LittleLong(pinFrame->width) * LittleLong(pinFrame->height) * 4;
			}
			else {
				Com_sprintf (name, sizeof(name), "%s_%i_%i.pcx", mod->name, i, j);
				Q_strncpyz (outFramePtr->name, sizeof(outFramePtr->name), name);
				mod->skins[0][nCurFrame] = R_LoadQuakePic (name, frameData, outFramePtr->width, outFramePtr->height, it_skin, 8);
				frameData += LittleLong(pinFrame->width) * LittleLong(pinFrame->height);
			}
			outFramePtr++;
			nCurFrame++;
		}
		inFrameTypePtr = (dspr1_frametype_t *)frameData;
	}

	mod->usingModChunk = true;
	mod->type = mod_sprite;
}


/*
=================
Mod_GetAllocSizeSP2 

Calc exact alloc size for sprite  in memory
=================
*/
size_t Mod_GetAllocSizeSP2 (model_t *mod, void *buffer)
{
	int			numFrames;
	dspr2_t		*pinSprite;
	size_t		headerSize, frameSize;
	size_t		allocSize;
		
	pinSprite = (dspr2_t *)buffer;
	numFrames = LittleLong(pinSprite->numframes);

	// calc sizes rounded to cacheline
	headerSize = (sizeof(mspritemodel_t) + 31) & ~31;
	frameSize = ((sizeof(mspriteframe_t) * numFrames) + 31) & ~31;

	allocSize = headerSize + frameSize;
	
	return allocSize;
}


/*
=================
Mod_LoadSP2Model
=================
*/
void Mod_LoadSP2Model (model_t *mod, void *buffer)
{
	dspr2_t			*pinSprite;
	mspritemodel_t	*poutSprite;
	mspriteframe_t	*poutFrame;
	int				i, ident, version;

	pinSprite = (dspr2_t *)buffer;
//	poutSprite = Hunk_Alloc (sizeof(mspritemodel_t));
	poutSprite = ModChunk_Alloc (sizeof(mspritemodel_t));

	ident = LittleLong(pinSprite->ident);
	version = LittleLong(pinSprite->version);
	poutSprite->num_frames = LittleLong (pinSprite->numframes);

	if (version != SP2_VERSION)
		VID_Error (ERR_DROP, "%s has wrong version number (%i should be %i)", mod->name, version, SP2_VERSION);

	if (poutSprite->num_frames > MD2_MAX_SKINS)
		VID_Error (ERR_DROP, "%s has too many frames (%i > %i)", mod->name, poutSprite->num_frames, MD2_MAX_SKINS);
	
//	poutFrame = poutSprite->frames = Hunk_Alloc (sizeof(mspriteframe_t) * poutSprite->num_frames);
	poutFrame = poutSprite->frames = ModChunk_Alloc (sizeof(mspriteframe_t) * poutSprite->num_frames);

	// byte swap everything
	for (i = 0; i < poutSprite->num_frames; i++)
	{
		poutSprite->frames[i].width = LittleLong(pinSprite->frames[i].width);
		poutSprite->frames[i].height = LittleLong(pinSprite->frames[i].height);
		poutSprite->frames[i].origin_x = LittleLong(pinSprite->frames[i].origin_x);
		poutSprite->frames[i].origin_y = LittleLong(pinSprite->frames[i].origin_y);
		memcpy (poutSprite->frames[i].name, pinSprite->frames[i].name, MD2_MAX_SKINNAME);
		mod->skins[0][i] = R_FindImage (poutSprite->frames[i].name, it_sprite);
	}

	mod->usingModChunk = true;
	mod->type = mod_sprite;
}

//=============================================================================

/*
@@@@@@@@@@@@@@@@@@@@@
R_BeginRegistration

Specifies the model that will be used as the world
@@@@@@@@@@@@@@@@@@@@@
*/
void R_BeginRegistration (char *model)
{
	char	fullname[MAX_QPATH];
	cvar_t	*flushmap;

	registration_sequence++;
	r_oldviewcluster = -1;		// force markleafs

	Mod_ClearFailedTexList ();		// clear failed texture list
	Mod_ClearFailedGlowmapList ();	// clear failed glowmap list
	Mod_ClearWalSizeList ();		// clear wal size list

	Com_sprintf (fullname, sizeof(fullname), "maps/%s.bsp", model);

	// explicitly free the old map if different
	// this guarantees that mod_known[0] is the world map
	flushmap = Cvar_Get ("flushmap", "0", 0);
	Cvar_SetDescription ("flushmap", "Forces reload of same map when set to 1.");
	if ( strcmp(mod_known[0].name, fullname) || flushmap->integer ) {
		Mod_Free (&mod_known[0]);
		// clear this on map change (case of different server and autodownloading)
		R_ClearFailedImgList ();	// clear failed image list
	}
	r_worldmodel = Mod_ForName(fullname, true);

	r_viewcluster = -1;

	registration_active = true;	// map registration flag
}


/*
@@@@@@@@@@@@@@@@@@@@@
R_RegisterModel

@@@@@@@@@@@@@@@@@@@@@
*/
struct model_s *R_RegisterModel (char *name)
{
	model_t			*mod;
	int				i, k, nameLen;
	mspritemodel_t	*pSprite;
	maliasmodel_t	*pAlias;

	// Knightmare- MD3 autoreplace code
	nameLen = (int)strlen(name);
	if ( (nameLen >= 5) && !strcmp(name+nameLen-4, ".md2") ) // look if we have a .md2 file
	{
		char s[128];
		Q_strncpyz (s, sizeof(s), name);
		s[nameLen-1]='3';
		mod = R_RegisterModel (s);
		if (mod)
			return mod;
	}
	// end Knightmare

	mod = Mod_ForName (name, false);
	if (mod)
	{
		mod->registration_sequence = registration_sequence;

		// register any images used by the models
		if (mod->type == mod_sprite)
		{
			pSprite = (mspritemodel_t *)mod->extradata;
			for (i = 0; i < pSprite->num_frames; i++)
				mod->skins[0][i] = R_FindImage (pSprite->frames[i].name, it_sprite);
		}
		// Harven++ MD3
		else if (mod->type == mod_alias)
		{
			pAlias = (maliasmodel_t *)mod->extradata;

			for (i = 0; i < pAlias->num_meshes; i++)
			{
				for (k = 0; k < pAlias->meshes[i].num_skins; k++) {
					mod->skins[i][k] = R_FindImage(pAlias->meshes[i].skins[k].name, it_skin);
				//	if (strlen(pAlias->meshes[i].skins[k].glowname) > 0)
					if (pAlias->meshes[i].skins[k].glowname[0] != 0)
						pAlias->meshes[i].skins[k].glowimage = R_FindImage(pAlias->meshes[i].skins[k].glowname, it_skin);
				}
			}
			mod->numframes = pAlias->num_frames;
		}
		// Harven-- MD3
		else if (mod->type == mod_brush)
		{
			for (i = 0; i < mod->numtexinfo; i++) {
				mod->texinfo[i].image->registration_sequence = registration_sequence;
				mod->texinfo[i].glow->registration_sequence = registration_sequence;
			}
		}
	}
	return mod;
}


/*
@@@@@@@@@@@@@@@@@@@@@
R_EndRegistration

@@@@@@@@@@@@@@@@@@@@@
*/
void R_EndRegistration (void)
{
	int		i;
	model_t	*mod;

	for (i = 0, mod = mod_known; i < mod_numknown; i++, mod++)
	{
		if ( !mod->name[0] )
			continue;
		if (mod->registration_sequence != registration_sequence)
		{	// don't need this model
			Mod_Free (mod);
		}
	}

	R_FreeUnusedImages ();

	registration_active = false;	// map registration flag
}


/*
@@@@@@@@@@@@@@@@@@@@@
R_RegistrationIsActive

@@@@@@@@@@@@@@@@@@@@@
*/
qboolean R_RegistrationIsActive (void)
{
	return registration_active;
}


/*
@@@@@@@@@@@@@@@@@@@@@
R_ModelIsValid

@@@@@@@@@@@@@@@@@@@@@
*/
qboolean R_ModelIsValid (struct model_s *model)
{
	if ( !model )
		return false;

	// This shouldn't be possible due to re-registration by UI_RefreshMenuItems(),
	// which is called from CL_PrepRefresh(), but just to be sure...
	if (model->registration_sequence != registration_sequence)
		return false;

	switch (model->type)
	{
	case mod_alias:
	case mod_sprite:
		return ((model->skins[0][0] != NULL) && (model->extradata != NULL));
	case mod_brush:
		return ((model->numframes == 2) && (model->extradata != NULL));
	default:
		return false;
	}
//	return false;
}

//=============================================================================


/*
================
Mod_Free
================
*/
void Mod_Free (model_t *mod)
{
	// Knightmare- only brush models use the hunk system now
//	Hunk_Free (mod->extradata);
	switch (mod->type)
	{
	case mod_brush:
		Hunk_Free (mod->extradata);
		break;
	case mod_alias:
	case mod_sprite:
	default:
		if (mod->usingModChunk)
			ModChunk_Free (mod->extradata);
		else
			Hunk_Free (mod->extradata);
		break;
	}

#ifdef PROJECTION_SHADOWS	// projection shadows from BeefQuake R6
	if (mod->edge_tri)
		free (mod->edge_tri);
#endif	// end projection shadows from BeefQuake R6

	memset (mod, 0, sizeof(*mod));
}

/*
================
Mod_FreeAll
================
*/
void Mod_FreeAll (void)
{
	int		i;

	for (i = 0; i < mod_numknown; i++)
	{
		if (mod_known[i].extradatasize)
			Mod_Free (&mod_known[i]);
	}

	Mod_FreeFailedTexList ();		// free failed texture list
	Mod_FreeFailedGlowmapList ();	// free failed glowmap list
	Mod_FreeWalSizeList ();			// free wal size list
}
