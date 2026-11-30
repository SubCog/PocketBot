/*
===========================================================================
Copyright (C) 2006 Knightmare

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

// r_model_script.c -- model script loading

#include "r_local.h"

/*
=================
Mod_ParseBlendMode
md3 skin protoshaders
=================
*/
GLenum Mod_ParseBlendMode (char *name)
{
	if ( !name )
		return -1;

	if ( !Q_strcasecmp(name, "gl_zero") )
		return GL_ZERO;
	if ( !Q_strcasecmp(name, "gl_one") )
		return GL_ONE;
	if ( !Q_strcasecmp(name, "gl_src_color") )
		return GL_SRC_COLOR;
	if ( !Q_strcasecmp(name, "gl_one_minus_src_color") )
		return GL_ONE_MINUS_SRC_COLOR;
	if ( !Q_strcasecmp(name, "gl_src_alpha") )
		return GL_SRC_ALPHA;
	if ( !Q_strcasecmp(name, "gl_one_minus_src_alpha") )
		return GL_ONE_MINUS_SRC_ALPHA;
	if ( !Q_strcasecmp(name, "gl_dst_alpha") )
		return GL_DST_ALPHA;
	if ( !Q_strcasecmp(name, "gl_one_minus_dst_alpha") )
		return GL_ONE_MINUS_DST_ALPHA;
	if ( !Q_strcasecmp(name, "gl_dst_color") )
		return GL_DST_COLOR;
	if ( !Q_strcasecmp(name, "gl_one_minus_dst_color") )
		return GL_ONE_MINUS_DST_COLOR;
	if ( !Q_strcasecmp(name, "gl_src_alpha_saturate") )
		return GL_SRC_ALPHA_SATURATE;
	if ( !Q_strcasecmp(name, "gl_constant_color") )
		return GL_CONSTANT_COLOR;
	if ( !Q_strcasecmp(name, "gl_one_minus_constant_color") )
		return GL_ONE_MINUS_CONSTANT_COLOR;
	if ( !Q_strcasecmp(name, "gl_constant_alpha") )
		return GL_CONSTANT_ALPHA;
	if ( !Q_strcasecmp(name, "gl_one_minus_constant_alpha") )
		return GL_ONE_MINUS_CONSTANT_ALPHA;
	else
		return -1;
}

/*
=================
Mod_GetNextParm
md3 skin protoshaders
=================
*/
qboolean Mod_GetNextParm (char **data, char **output)
{
	if ( !*data )
		return false;

	*output = COM_ParseExt (data, false);
	if ( !*data ) {
		VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: EOF without closing brace\n");
		return false;
	}
	if (!*output[0])
		return false;
	if (*output[0] == '}') {
	//	VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: closing brace without data\n");
		return false;
	}
	return true;
}

/*
=================
Mod_ParseWaveFunc
md3 skin protoshaders
=================
*/
qboolean Mod_ParseWaveFunc (char **data, waveForm_t *out)
{
	char *tok = NULL;

	if ( !*data || !out )
		return false;

	if ( !Mod_GetNextParm(data, &tok) )
		return false;

	if ( !Q_strcasecmp(tok, "sin") )
		*out = WAVEFORM_SIN;
	else if ( !Q_strcasecmp(tok, "triangle") )
		*out = WAVEFORM_TRIANGLE;
	else if ( !Q_strcasecmp(tok, "square") )
		*out = WAVEFORM_SQUARE;
	else if ( !Q_strcasecmp(tok, "sawtooth") )
		*out = WAVEFORM_SAWTOOTH;
	else if ( !Q_strcasecmp(tok, "inversesawtooth") )
		*out = WAVEFORM_INVERSESAWTOOTH;
	else if ( !Q_strcasecmp(tok, "noise") )
		*out = WAVEFORM_NOISE;
	else {
		*out = -1;
	//	VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: unknown waveform '%s'\n", tok);
		return false;
	}
	return true;
}

/*
=================
Mod_ParseFloat
md3 skin protoshaders
=================
*/
qboolean Mod_ParseFloat (char **data, float *outnum, qboolean normalized)
{
	char	*token = NULL;

	if ( !*data || !outnum )
		return false;

	if ( !Mod_GetNextParm(data, &token) )
		return false;
	
	if (normalized)
		*outnum = max(min(atof(token), 1.0f), 0.0f);
	else
		*outnum = atof(token);
	return true;
}

/*
=================
Mod_ParseModelScript
skin protoshaders
=================
*/
void Mod_ParseModelScript (maliasskin_t *skin, char **data, char *dataStart, int dataSize, char *meshname, int skinnum, char *scriptname)
{
	char	*token = NULL, *token2 = NULL;
	char	glowname[MD3_MAX_PATH];
	int		i;
	renderparms_t *skinParms = &skin->renderparms;

	// get the opening curly brace
	token = COM_ParseExt (data, true);
	if ( !*data ) {
		VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: unexpected EOF in %s.%i in %s\n", meshname, skinnum, scriptname);
		return;
	}
	if (token[0] != '{') {
		VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: found %s when expecting { in %s.%i in %s\n", token, meshname, skinnum, scriptname);
		return;
	}

	// go through all the parms
	while (*data < (dataStart + dataSize))
	{	
		token = COM_ParseExt (data, true);
		if ( !*data ) {
			VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: EOF in %s.%i in %s without closing brace\n", meshname, skinnum, scriptname);
			break;
		}
		if (token[0] == '}') break; // end of skin

		if ( !Q_strcasecmp(token, "twosided") )
			skinParms->twosided = true;
		else if ( !Q_strcasecmp(token, "alphatest") ) {
			skinParms->alphatest = true;
			skinParms->noshadow = true; // also noshadow
		}
		else if ( !Q_strcasecmp(token, "fullbright") )
			skinParms->fullbright = true;
		else if ( !Q_strcasecmp(token, "nodraw") ) {
			skinParms->nodraw = true;
			skinParms->noshadow = true; // also noshadow
		}
		else if ( !Q_strcasecmp(token, "noshadow") )
			skinParms->noshadow = true;
		else if ( !Q_strcasecmp(token, "nodiffuse") )
			skinParms->nodiffuse = true;
		else if ( !Q_strcasecmp(token, "envmap") )
		{
			if ( !Mod_ParseFloat(data, &skinParms->envmap, true) ) {
				VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameter for 'envmap' in %s.%i in %s\n", meshname, skinnum, scriptname);
				break;
			}
		}
		else if ( !Q_strcasecmp(token, "alpha") || !Q_strcasecmp(token, "trans") )
		{
			if ( !Mod_ParseFloat(data, &skinParms->basealpha, true) ) {
				VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameter for 'alpha' or 'trans' in %s.%i in %s\n", meshname, skinnum, scriptname);
				break;
			}
		}
		else if ( !Q_strcasecmp(token, "tcmod") )
		{
			if (!Mod_GetNextParm(data, &token)) {
				VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameter for 'tcmod' in %s.%i in %s\n", meshname, skinnum, scriptname);
				break;
			}
			if ( !Q_strcasecmp(token, "translate") ) {
				if ( !Mod_ParseFloat(data, &skinParms->tcmod.translate_x, false) ) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameters for 'tcmod translate' in %s.%i in %s\n", meshname, skinnum, scriptname);
					break;
				}
				if ( !Mod_ParseFloat(data, &skinParms->tcmod.translate_y, false) ) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameter for 'tcmod translate' in %s.%i in %s\n", meshname, skinnum, scriptname);
					skinParms->tcmod.translate_x = 0.0f;
					break;
				}
			}
			else if ( !Q_strcasecmp(token, "rotate") ) {
				if ( !Mod_ParseFloat(data, &skinParms->tcmod.rotate, false) ) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameter for 'tcmod rotate' in %s.%i in %s\n", meshname, skinnum, scriptname);
					break;
				}
			}
			else if ( !Q_strcasecmp(token, "scale") ) {
				if ( !Mod_ParseFloat(data, &skinParms->tcmod.scale_x, false) ) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameters for 'tcmod scale' in %s.%i in %s\n", meshname, skinnum, scriptname);
					break;
				}
				if ( !Mod_ParseFloat(data, &skinParms->tcmod.scale_y, false) ) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameter for 'tcmod scale' in %s.%i in %s\n", meshname, skinnum, scriptname);
					skinParms->tcmod.scale_x = 1.0f;
					break;
				}
			}
			else if ( !Q_strcasecmp(token, "stretch") )
			{
				if (!Mod_ParseWaveFunc(data, &skinParms->tcmod.stretch.type)) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing or invalid waveform for 'tcmod stretch' in %s.%i in %s\n", meshname, skinnum, scriptname);
					break;
				}
				for (i = 0; i < 4; i++)
					if ( !Mod_ParseFloat(data, &skinParms->tcmod.stretch.params[i], false) ) {
						VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameters for 'tcmod stretch' in %s.%i in %s\n", meshname, skinnum, scriptname);
						break;
					}
			}
			else if ( !Q_strcasecmp(token, "turb") )
			{	// first parm (base) is unused, so just read twice
				for (i = 0; i < 4; i++)
					if ( !Mod_ParseFloat(data, &skinParms->tcmod.turb.params[i], false) ) {
						VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameters for 'tcmod turb' in %s.%i in %s\n", meshname, skinnum, scriptname);
						break;
					}
				skinParms->tcmod.turb.type = WAVEFORM_SIN;
			}
			else if ( !Q_strcasecmp(token, "scroll") )
			{
				if ( !Mod_ParseFloat(data, &skinParms->tcmod.scroll_x, false) ) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameters for 'tcmod scroll' in %s.%i in %s\n", meshname, skinnum, scriptname);
					break;
				}
				if ( !Mod_ParseFloat(data, &skinParms->tcmod.scroll_y, false) ) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameter for 'tcmod scroll' in %s.%i in %s\n", meshname, skinnum, scriptname);
					skinParms->tcmod.scroll_x = 0.0f;
					break;
				}
			}
			else {
				VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: unknown type '%s' for 'tcmod' in %s.%i in %s\n", token, meshname, skinnum, scriptname);
				break;
			}
		}
		else if ( !Q_strcasecmp(token, "blendfunc") )
		{	// parse blend parm
			if (!Mod_GetNextParm(data, &token)) {
				VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameter(s) for 'blendfunc' in %s.%i in %s\n", meshname, skinnum, scriptname);
				break;
			}
			
			if ( !Q_strcasecmp(token, "add") ) {
				skinParms->blendfunc_src = GL_ONE;
				skinParms->blendfunc_dst = GL_ONE;
			}
			else if ( !Q_strcasecmp(token, "filter") ) {
				skinParms->blendfunc_src = GL_DST_COLOR;
				skinParms->blendfunc_dst = GL_ZERO;
			}
			else if ( !Q_strcasecmp(token, "blend") ) {
				skinParms->blendfunc_src = GL_SRC_ALPHA;
				skinParms->blendfunc_dst = GL_ONE_MINUS_SRC_ALPHA;
			}
			else
			{	// parse 2nd blend parm	
				if (!Mod_GetNextParm(data, &token2)) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing 2nd parameter for 'blendfunc' in %s.%i in %s\n", meshname, skinnum, scriptname);
					break;
				}

				skinParms->blendfunc_src = Mod_ParseBlendMode (token);
				if (skinParms->blendfunc_src == -1) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: invalid src blend func in %s.%i in %s\n", meshname, skinnum, scriptname);
					break;
				}

				skinParms->blendfunc_dst = Mod_ParseBlendMode (token2);
				if (skinParms->blendfunc_dst == -1) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: invalid dst blend func in %s.%i in %s\n", meshname, skinnum, scriptname);
					break;
				}
			}
			skinParms->blend = true;
		}
		else if ( !Q_strcasecmp(token, "glow") )
		{
			if (!Mod_GetNextParm(data, &token)) { // glowname
				VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing image name for 'glow' in %s.%i in %s\n", meshname, skinnum, scriptname);
				break;
			}
			memcpy (glowname, token, MD3_MAX_PATH);
			if (!Mod_GetNextParm(data, &token)) { // type
				VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing 'identity' or 'wave' for 'glow' in %s.%i in %s\n", meshname, skinnum, scriptname);
				break;
			}
			if ( !Q_strcasecmp(token, "wave") ) {
				if (!Mod_ParseWaveFunc(data, &skinParms->glow.type)) {
					VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing or invalid waveform for 'glow <glowskin> wave' in %s.%i in %s\n", meshname, skinnum, scriptname);
					break;
				}
				for (i = 0; i < 4; i++)
					if ( !Mod_ParseFloat(data, &skinParms->glow.params[i], false) ) {
						VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: missing parameters for 'glow <glowskin> wave' in %s.%i in %s\n", meshname, skinnum, scriptname);
						break;
					}
			}
			else if ( !Q_strcasecmp(token, "identity") )
				skinParms->glow.type = -1;
			else {	// only wave or identity
				VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: unknown type '%s' for 'glow' in %s.%i in %s\n", token, meshname, skinnum, scriptname);
				break;
			}
			skin->glowimage = R_FindImage (glowname, it_skin);
			if (skin->glowimage)
				memcpy (skin->glowname, glowname, MD3_MAX_PATH);
		}
		else {	// invalid parameter
			VID_Printf (PRINT_ALL, S_COLOR_YELLOW"Mod_ParseModelScript: unknown parameter '%s' in %s.%i in %s\n", token, meshname, skinnum, scriptname);
			break;
		}
	}
}

/*
=================
Mod_SetTCModParmsDefaults
md3 skin protoshaders
=================
*/
void Mod_SetTCModParmsDefaults (tcmodParms_t *tcmod)
{
	if ( !tcmod )
		return;

	tcmod->translate_x = 0.0f;
	tcmod->translate_y = 0.0f;
	tcmod->rotate = 0.0f;
	tcmod->scale_x = 1.0f;
	tcmod->scale_y = 1.0f;
	tcmod->stretch.type = -1;
	tcmod->turb.type = -1;
	tcmod->scroll_x = 0.0f;
	tcmod->scroll_y = 0.0f;
}

/*
=================
Mod_SetRenderParmsDefaults
md3 skin protoshaders
=================
*/
void Mod_SetRenderParmsDefaults (renderparms_t *parms)
{
	if ( !parms )
		return;

	parms->twosided = false;
	parms->alphatest = false;
	parms->fullbright = false;
	parms->nodraw = false;
	parms->noshadow = false;
	parms->nodiffuse = false;
	parms->envmap = 0.0f;
	parms->basealpha = 1.0f;
	parms->blend = false;
	parms->blendfunc_src = -1;
	parms->blendfunc_dst = -1;
	parms->glow.type = -1;
	parms->tcmod.translate_x = 0.0f;
	parms->tcmod.translate_y = 0.0f;
	parms->tcmod.rotate = 0.0f;
	parms->tcmod.scale_x = 1.0f;
	parms->tcmod.scale_y = 1.0f;
	parms->tcmod.stretch.type = -1;
	parms->tcmod.turb.type = -1;
	parms->tcmod.scroll_x = 0.0f;
	parms->tcmod.scroll_y = 0.0f;
}

/*
=================
Mod_LoadModelScript
md3 skin protoshaders
=================
*/
void Mod_LoadModelScript (model_t *mod, maliasmodel_t *aliasmod)
{
	char		scriptname[MAX_QPATH];
	char		*buf, *parse_data, *token = NULL;	// *token2 = NULL
	int			buf_size, i, j;	// k
	qboolean	skinname_found;
	renderparms_t	*skinParms;

	// set defaults
	for (i = 0; i < aliasmod->num_meshes; i++)
		for (j = 0; j < aliasmod->meshes[i].num_skins; j++) {
			Mod_SetRenderParmsDefaults (&aliasmod->meshes[i].skins[j].renderparms);
			aliasmod->meshes[i].skins[j].glowimage = NULL;
		}

	COM_StripExtension (mod->name, scriptname, sizeof(scriptname));
	Q_strncatz (scriptname, sizeof(scriptname), ".script");
	buf_size = FS_LoadFile (scriptname, &buf);

	if (buf_size < 1)
		return;
/*	else
		VID_Printf (PRINT_ALL, "Mod_LoadModelScript: loaded model script for %s with %i meshes.\n", mod->name, aliasmod->num_meshes); */
	
	for (i = 0; i < aliasmod->num_meshes; i++)
	{
		for (j = 0; j < aliasmod->meshes[i].num_skins; j++)
		{
			skinParms = &aliasmod->meshes[i].skins[j].renderparms;

			// search the script file for that meshname
			skinname_found = false;
			parse_data = buf;  // copy data postion
			while (parse_data < (buf + buf_size))
			{
				token = COM_Parse (&parse_data);
				if (!parse_data) break;
				if (!token) break;
				
				if ( !Q_strncasecmp(token, aliasmod->meshes[i].name, strlen(aliasmod->meshes[i].name))
					&& (atoi(COM_FileExtension(token)) == j)) {
					skinname_found = true;
					break;
				}
			}
			// then if that skinname is found, load the parms for that skin
			if (skinname_found)
				Mod_ParseModelScript (&aliasmod->meshes[i].skins[j], &parse_data, buf, buf_size, aliasmod->meshes[i].name, j, scriptname);
		}
	}
	FS_FreeFile (buf);

	// check if model has any alpha surfaces for sorting
	for (i = 0; i < aliasmod->num_meshes; i++)
		for (j = 0; j < aliasmod->meshes[i].num_skins; j++)
			if ( aliasmod->meshes[i].skins[j].renderparms.blend || (aliasmod->meshes[i].skins[j].renderparms.basealpha < 1.0f) )
				mod->hasAlpha = true;

//	VID_Printf (PRINT_ALL, "Mod_LoadModelScript: loaded model script for %s with %i bytes per skin.\n", mod->name, sizeof(renderparms_t));	
}
