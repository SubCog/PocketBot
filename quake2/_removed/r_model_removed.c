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

// r_model_md2.c -- old, removed model loading for md2 and sp2 format models

#include "r_local.h"

size_t Mod_GetAllocSizeMD2Old (model_t *mod, void *buffer);
void Mod_LoadAliasMD2ModelOld (model_t *mod, void *buffer);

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
#ifdef MD2_AS_MD3
	//	predictedSize = Mod_GetAllocSizeMD2 (mod, buf);
	//	loadmodel->extradata = Hunk_Begin (0x800000); // was 0x500000
		loadmodel->extradata = ModChunk_Begin (Mod_GetAllocSizeMD2 (mod, buf));
		Mod_LoadAliasMD2Model (mod, buf);
#else	// MD2_AS_MD3
	//	predictedSize = Mod_GetAllocSizeMD2Old (mod, buf);
	//	loadmodel->extradata = Hunk_Begin (0x200000);
		loadmodel->extradata = ModChunk_Begin (Mod_GetAllocSizeMD2Old (mod, buf));
		Mod_LoadAliasMD2ModelOld (mod, buf);
#endif // MD2_AS_MD3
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

#ifndef MD2_AS_MD3

#ifdef PROJECTION_SHADOWS // projection shadows from BeefQuake R6
/*
=================
Mod_FindMD2TriangleWithEdge
=================
*/
signed int Mod_FindMD2TriangleWithEdge (short p1, short p2, dmd2triangle_t *ignore, dmd2_t *hdr)
{
	dmd2triangle_t *tris = (dmd2triangle_t *)((unsigned char*)hdr + hdr->ofs_tris);
	int i, match, count;

	count = 0;
	match = -1;

	for (i = 0; i < hdr->num_tris; i++, tris++)
	{
		if ( (tris->index_xyz[0] == p2 && tris->index_xyz[1] == p1)
			|| (tris->index_xyz[1] == p2 && tris->index_xyz[2] == p1)
			|| (tris->index_xyz[2] == p2 && tris->index_xyz[0] == p1) ) {
			if (tris != ignore)
				match = i;
			count++;
		}
		else if ( (tris->index_xyz[0] == p1 && tris->index_xyz[1] == p2)
			|| (tris->index_xyz[1] == p1 && tris->index_xyz[2] == p2)
			|| (tris->index_xyz[2] == p1 && tris->index_xyz[0] == p2) )
			count++;
	}

	if (count > 2)
		match = -1;
	return match;
}


/*
=================
Mod_BuildMD2TriangleNeighbors
=================
*/
void Mod_BuildMD2TriangleNeighbors (model_t *mod)
{
	dmd2_t		*hdr = (dmd2_t *)mod->extradata;
	dmd2triangle_t *tris = (dmd2triangle_t *)((unsigned char*)hdr + hdr->ofs_tris);
	int			i, *n;

	for (i = 0, n = mod->edge_tri; i < hdr->num_tris; i++, n+=3, tris++)
	{
		n[0] = Mod_FindMD2TriangleWithEdge(tris->index_xyz[0], tris->index_xyz[1], tris, hdr);
		n[1] = Mod_FindMD2TriangleWithEdge(tris->index_xyz[1], tris->index_xyz[2], tris, hdr);
		n[2] = Mod_FindMD2TriangleWithEdge(tris->index_xyz[2], tris->index_xyz[0], tris, hdr);
	}
}
#endif // end projection shadows from BeefQuake R6


/*
=================
Mod_GetAllocSizeMD2Old

Calc exact alloc size for MD2 in memory
=================
*/
size_t Mod_GetAllocSizeMD2Old (model_t *mod, void *buffer)
{
	dmd2_t				*pinmodel;
	size_t				allocSize;
	
	pinmodel = (dmd2_t *)buffer;
	allocSize = (LittleLong(pinmodel->ofs_end) + 31) & ~31;
	return allocSize;
}


/*
=================
Mod_LoadAliasMD2ModelOld
=================
*/
void Mod_LoadAliasMD2ModelOld (model_t *mod, void *buffer)
{
	int					i, j;
	dmd2_t				*pinmodel, *pheader;
	dmd2coord_t			*pinst, *poutst;
	dmd2triangle_t		*pintri, *pouttri;
	dmd2frame_t			*pinframe, *poutframe;
	int					*pincmd, *poutcmd;
	int					version;

	pinmodel = (dmd2_t *)buffer;

	version = LittleLong (pinmodel->version);
	if (version != MD2_ALIAS_VERSION)
		VID_Error (ERR_DROP, "%s has wrong version number (%i should be %i)", mod->name, version, MD2_ALIAS_VERSION);

//	pheader = Hunk_Alloc (LittleLong(pinmodel->ofs_end));
	pheader = ModChunk_Alloc (LittleLong(pinmodel->ofs_end));
	
	// byte swap the header fields and sanity check
	for (i = 0; i < sizeof(dmd2_t)/4; i++)
		((int *)pheader)[i] = LittleLong (((int *)buffer)[i]);

	if (pheader->skinheight > MAX_LBM_HEIGHT)
		VID_Error (ERR_DROP, "model %s has a skin taller than %d", mod->name,
				   MAX_LBM_HEIGHT);

	if (pheader->num_xyz <= 0)
		VID_Error (ERR_DROP, "model %s has no vertices", mod->name);

	if (pheader->num_xyz > MD2_MAX_VERTS)
		VID_Error (ERR_DROP, "model %s has too many vertices", mod->name);

	if (pheader->num_st <= 0)
		VID_Error (ERR_DROP, "model %s has no st vertices", mod->name);

	if (pheader->num_tris <= 0)
		VID_Error (ERR_DROP, "model %s has no triangles", mod->name);

	if (pheader->num_frames <= 0)
		VID_Error (ERR_DROP, "model %s has no frames", mod->name);

	//
	// load base s and t vertices (not used in gl version)
	//
	pinst = (dmd2coord_t *) ((byte *)pinmodel + pheader->ofs_st);
	poutst = (dmd2coord_t *) ((byte *)pheader + pheader->ofs_st);

	for (i = 0; i < pheader->num_st; i++)
	{
		poutst[i].s = LittleShort (pinst[i].s);
		poutst[i].t = LittleShort (pinst[i].t);
	}

	//
	// load triangle lists
	//
	pintri = (dmd2triangle_t *) ((byte *)pinmodel + pheader->ofs_tris);
	pouttri = (dmd2triangle_t *) ((byte *)pheader + pheader->ofs_tris);

	for (i = 0; i < pheader->num_tris; i++)
	{
		for (j = 0; j < 3; j++)
		{
			pouttri[i].index_xyz[j] = LittleShort (pintri[i].index_xyz[j]);
			pouttri[i].index_st[j] = LittleShort (pintri[i].index_st[j]);
		}
	}

	//
	// load the frames
	//
	for (i = 0; i < pheader->num_frames; i++)
	{
		pinframe = (dmd2frame_t *) ((byte *)pinmodel 
			+ pheader->ofs_frames + i * pheader->framesize);
		poutframe = (dmd2frame_t *) ((byte *)pheader 
			+ pheader->ofs_frames + i * pheader->framesize);

		memcpy (poutframe->name, pinframe->name, sizeof(poutframe->name));
		for (j = 0; j < 3; j++)
		{
			poutframe->scale[j] = LittleFloat (pinframe->scale[j]);
			poutframe->translate[j] = LittleFloat (pinframe->translate[j]);
		}
		// verts are all 8 bit, so no swapping needed
		memcpy (poutframe->verts, pinframe->verts, 
			pheader->num_xyz*sizeof(dmd2vertex_t));
	}

	//
	// load the glcmds
	//
	pincmd = (int *) ((byte *)pinmodel + pheader->ofs_glcmds);
	poutcmd = (int *) ((byte *)pheader + pheader->ofs_glcmds);
	for (i = 0; i < pheader->num_glcmds; i++)
		poutcmd[i] = LittleLong (pincmd[i]);

	// register all skins
	memcpy ((char *)pheader + pheader->ofs_skins, (char *)pinmodel + pheader->ofs_skins,
		pheader->num_skins * MD2_MAX_SKINNAME);
	for (i = 0; i < pheader->num_skins; i++)
	{
		mod->skins[0][i] = R_FindImage ((char *)pheader + pheader->ofs_skins + i * MD2_MAX_SKINNAME, it_skin);
	}

	mod->mins[0] = -32;
	mod->mins[1] = -32;
	mod->mins[2] = -32;
	mod->maxs[0] = 32;
	mod->maxs[1] = 32;
	mod->maxs[2] = 32;

#ifdef PROJECTION_SHADOWS // projection shadows from BeefQuake R6
	mod->edge_tri = malloc(sizeof(int) * pheader->num_tris * 3);
	Mod_BuildMD2TriangleNeighbors (mod);
#endif // end projection shadows from BeefQuake R6

	mod->hasAlpha = false;
//	Mod_LoadMD2ModelScript (mod, pheader); // md2 skin scripting

	mod->usingModChunk = true;
	mod->type = mod_md2;
}
#endif // MD2_AS_MD3


/*
@@@@@@@@@@@@@@@@@@@@@
R_RegisterModel

@@@@@@@@@@@@@@@@@@@@@
*/
struct model_s *R_RegisterModel (char *name)
{
	model_t		*mod;
	int			i, k, nameLen;
//	dspr2_t		*sprout;	// no longer used
#ifndef MD2_AS_MD3
	dmd2_t			*pHeader;	// no longer used
#endif // MD2_AS_MD3
	mspritemodel_t	*pSprite;
	maliasmodel_t	*pAlias;

	// Knightmare- MD3 autoreplace code
	nameLen = (int)strlen(name);
	if ( (nameLen >= 5) && !strcmp(name+nameLen-4, ".md2") ) // look if we have a .md2 file
	{
		char s[128];
	//	strncpy(s,name);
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
		/*	no longer used
		if (mod->type == mod_sprite)
		{
			sprout = (dspr2_t *)mod->extradata;
			for (i = 0; i < sprout->numframes; i++)
				mod->skins[0][i] = R_FindImage (sprout->frames[i].name, it_sprite);
		} */
		if (mod->type == mod_sprite)
		{
			pSprite = (mspritemodel_t *)mod->extradata;
			for (i = 0; i < pSprite->num_frames; i++)
				mod->skins[0][i] = R_FindImage (pSprite->frames[i].name, it_sprite);
		}
#ifndef MD2_AS_MD3	//	Knightmare- no longer used!
		else if (mod->type == mod_md2)
		{
			pHeader = (dmd2_t *)mod->extradata;
			for (i = 0; i < pHeader->num_skins; i++)
				mod->skins[0][i] = R_FindImage ((char *)pHeader + pHeader->ofs_skins + i*MD2_MAX_SKINNAME, it_skin);
			mod->numframes = pHeader->num_frames;
		}
#endif // MD2_AS_MD3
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
=================
Mod_GetAllocSizeSP2
Calc exact alloc size for sprite  in memory
=================
*/
size_t Mod_GetAllocSizeSP2 (model_t *mod, void *buffer)
{
	size_t		allocSize;
		
	// calc memory allocation size
	allocSize = ((modfilelen) + 31) & ~31;
	
	return allocSize;
}


/*
=================
Mod_LoadSP2Model
=================
*/
void Mod_LoadSP2Model (model_t *mod, void *buffer)
{
	dspr2_t		*sprin, *sprout;
	int			i;

	sprin = (dspr2_t *)buffer;
//	sprout = Hunk_Alloc (modfilelen);
	sprout = ModChunk_Alloc (modfilelen);

	sprout->ident = LittleLong (sprin->ident);
	sprout->version = LittleLong (sprin->version);
	sprout->numframes = LittleLong (sprin->numframes);

	if (sprout->version != SP2_VERSION)
		VID_Error (ERR_DROP, "%s has wrong version number (%i should be %i)", mod->name, sprout->version, SP2_VERSION);

	if (sprout->numframes > MD2_MAX_SKINS)
		VID_Error (ERR_DROP, "%s has too many frames (%i > %i)", mod->name, sprout->numframes, MD2_MAX_SKINS);

	// byte swap everything
	for (i = 0; i < sprout->numframes; i++)
	{
		sprout->frames[i].width = LittleLong (sprin->frames[i].width);
		sprout->frames[i].height = LittleLong (sprin->frames[i].height);
		sprout->frames[i].origin_x = LittleLong (sprin->frames[i].origin_x);
		sprout->frames[i].origin_y = LittleLong (sprin->frames[i].origin_y);
		memcpy (sprout->frames[i].name, sprin->frames[i].name, MD2_MAX_SKINNAME);
		mod->skins[0][i] = R_FindImage (sprout->frames[i].name,
			it_sprite);
	}

	mod->usingModChunk = true;
	mod->type = mod_sprite;
}
