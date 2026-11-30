/*
===========================================================================
Copyright (C) 2024 Knightmare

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

// common_script.c -- misc scripting functions used in client and server
#include "qcommon.h"

/*
=======================================================================

	PAK FILE REMAPPING

=======================================================================
*/

packItemRemap_t	*fs_pakItemRemaps;
int				fs_numPakItemRemaps;
char			fs_pakRemapScriptName[MAX_OSPATH];

/*
=================
Com_LoadPakRemapScript
 
Parses import pak remap script named <dirName>_pakremap.def
=================
*/
void Com_LoadPakRemapScript (const char *gameDir, const char *importDir, fsImportType_t importType)
{
	char		fileName[MAX_OSPATH];
	FILE		*scriptFile = NULL;
	size_t		fileSize, bufSize, len;
	byte		*pakRemapFileBuf;
	char		*s, *token, *remapStart, *orgName, *remapName;
	int			i, numItemRemaps = 0;
	qboolean	foundPakRemap = false;

	// free any loaded remap script first
	if (fs_pakItemRemaps) {
		Z_Free (fs_pakItemRemaps);
		fs_pakItemRemaps = NULL;
		fs_numPakItemRemaps = 0;
	}

	// load the remap script
//	Com_sprintf (fileName, sizeof(fileName), "%s/%s/%s_pakremap.def", fs_basedir->string, gameDir, importDir);
	if (importType == FS_IMPORT_Q1)
		Com_sprintf (fileName, sizeof(fileName), "%s/%s/%s_q1_import.pkr", fs_basedir->string, gameDir, importDir);
	else if (importType == FS_IMPORT_Q2RR)
		Com_sprintf (fileName, sizeof(fileName), "%s/%s/%s_q2rr_import.pkr", fs_basedir->string, gameDir, importDir);
	else
		Com_sprintf (fileName, sizeof(fileName), "%s/%s/%s_import.pkr", fs_basedir->string, gameDir, importDir);
	Q_strncpyz (fs_pakRemapScriptName, sizeof(fs_pakRemapScriptName), fileName);
	scriptFile = fopen(fileName, "rb");
	if ( !scriptFile ) {
		Com_DPrintf ("Com_LoadPakRemapScript: couldn't load %s\n", fileName);
		return;
	}

	// get size of remap script
	fseek (scriptFile, 0L, SEEK_END);
	fileSize = ftell(scriptFile);
	fseek (scriptFile, 0L, SEEK_SET);

	// allocate file size + 1 for null terminator
	bufSize = fileSize + 1;
	pakRemapFileBuf = Z_Malloc (bufSize);

	// read the script
	len = fread (pakRemapFileBuf, 1, fileSize, scriptFile);
	fclose (scriptFile);
	scriptFile = NULL;
	if (len != fileSize) {
		Com_Printf ("Com_LoadPakRemapScript: couldn't read %i bytes from %s\n", fileSize, fileName);
		Z_Free (pakRemapFileBuf);
		return;
	}

	// parse it
	s = pakRemapFileBuf;
	while (s < (pakRemapFileBuf + len))
	{
		token = COM_ParseExt (&s, true);
		if (!token[0])
			break;

		if ( !Q_strcasecmp(token, "pakRemapList") )
		{
			// only one pakRemapList per file!
			if (foundPakRemap) {
				Com_Printf ("Com_LoadPakRemapScript: found extra 'pakRemapList' in file %s\n", fileName);
				Z_Free (pakRemapFileBuf);
				return;
			}
			foundPakRemap = true;

			token = COM_ParseExt (&s, true);
			if (token[0] != '{') {
				Com_Printf ("Com_LoadPakRemapScript: found %s when expecting '{' in file %s\n", token, fileName);
				Z_Free (pakRemapFileBuf);
				return;
			}

			// save start point in remap list
			remapStart = s;

			// count number of remap pairs
			while (s < (pakRemapFileBuf + len))
			{
				token = COM_ParseExt (&s, true);
				if ( !token[0] || !s ) {
					Com_Printf ("Com_LoadPakRemapScript: EOF without closing brace in file %s\n", fileName);
					break;
				}
				// closing brace before pair opening brace means we're done
				if (token[0] == '}') {
					break;
				}
				else if (token[0] != '{') {
					Com_Printf ("Com_LoadPakRemapScript: found %s when expecting '{' in file %s\n", token, fileName);
					Z_Free (pakRemapFileBuf);
					return;
				}
				// get orgName
				orgName = COM_ParseExt (&s, true);
				if ( !orgName[0] || !s ) {
					Com_Printf ("FS_LoadPakRemapScript: EOF without closing brace in file %s\n", fileName);
					break;
				}
				// get remapName
				remapName = COM_ParseExt (&s, true);
				if ( /*!remapName[0] ||*/ !s ) {
					Com_Printf ("Com_LoadPakRemapScript: EOF without closing brace in file %s\n", fileName);
					break;
				}
				// get remap pair end brace
				token = COM_ParseExt (&s, true);
				if ( !token[0] || !s ) {
					Com_Printf ("Com_LoadPakRemapScript: EOF without closing brace in file %s\n", fileName);
					break;
				}
				if (token[0] != '}') {
					Com_Printf ("Com_LoadPakRemapScript: found %s when expecting '}' in file %s\n", token, fileName);
					break;
				}
				// at this point, we've successfully parsed a single item remap
				numItemRemaps++;
			}

			// bail out if we couldn't load any remaps
			if (numItemRemaps == 0) {
				Com_Printf ("Com_LoadPakRemapScript: couldn't parse any item remaps in file %s\n", fileName);
				Z_Free (pakRemapFileBuf);
				return;
			}

			// alloc remap list
			fs_pakItemRemaps = Z_Malloc (sizeof(packItemRemap_t) * numItemRemaps);

			// now go through all the remap pairs and put them in the list
			s = remapStart;
			i = 0;
			while ( (s < (pakRemapFileBuf + len)) && (i < numItemRemaps) )
			{
				token = COM_ParseExt (&s, true);
				if ( !token[0] || !s ) {
					Com_Printf ("Com_LoadPakRemapScript: EOF without closing brace in file %s\n", fileName);
					break;
				}
				// closing brace before pair opening brace means we're done
				if (token[0] == '}') {
					break;
				}
				else if (token[0] != '{') {
					Com_Printf ("Com_LoadPakRemapScript: found %s when expecting '{' in file %s\n", token, fileName);
					Z_Free (pakRemapFileBuf);
					return;
				}

				// get orgName
				orgName = COM_ParseExt (&s, true);
				if ( !orgName[0] || !s ) {
					Com_Printf ("Com_LoadPakRemapScript: EOF without closing brace in file %s\n", fileName);
					break;
				}
				Q_strncpyz (fs_pakItemRemaps[i].orgName, sizeof(fs_pakItemRemaps[i].orgName), orgName);

				// get remapName
				remapName = COM_ParseExt (&s, true);
				if ( /*!remapName[0] ||*/ !s ) {
					Com_Printf ("Com_LoadPakRemapScript: EOF without closing brace in file %s\n", fileName);
					break;
				}
				// if remap name is an empty string (or ''), use orgName for unchanged filename
				if ( (remapName[0] == '\0') || !Q_stricmp(remapName, "''") )
					Q_strncpyz (fs_pakItemRemaps[i].remapName, sizeof(fs_pakItemRemaps[i].remapName), fs_pakItemRemaps[i].orgName);
				else
					Q_strncpyz (fs_pakItemRemaps[i].remapName, sizeof(fs_pakItemRemaps[i].remapName), remapName);

				// get remap pair end brace
				token = COM_ParseExt (&s, true);
				if ( !token[0] || !s ) {
					Com_Printf ("Com_LoadPakRemapScript: EOF without closing brace in file %s\n", fileName);
					break;
				}
				if (token[0] != '}') {
					Com_Printf ("Com_LoadPakRemapScript: found %s when expecting '}' in file %s\n", token, fileName);
					break;
				}

				// increment array position
				i++;
			}
		}

		// ignore any crap after the pakRemapList
		else if ( !foundPakRemap ) {
			Com_Printf ("Com_LoadPakRemapScript: unknown command '%s' while looking for 'pakRemapList' in file %s\n", token, fileName);
			Z_Free (pakRemapFileBuf);
			return;
		}
	}

	// free the buffer
	Z_Free (pakRemapFileBuf);

	Com_Printf ("Loaded %i pak remaps from file %s\n", numItemRemaps, fileName);
	fs_numPakItemRemaps = numItemRemaps;
}


/*
=================
Com_FreePakRemapScript
 
Frees import pak remap script named <dirName>_pakremap.def
=================
*/
void Com_FreePakRemapScript (void)
{
	int			i;

	// check for unused rename entries
	for (i = 0; i < fs_numPakItemRemaps; i++)
	{
		if (fs_pakItemRemaps[i].timesUsed == 0)
			Com_Printf ("Pak remap orgName %s in %s was not found in any paks\n", fs_pakItemRemaps[i].orgName, fs_pakRemapScriptName);
	}

	if (fs_pakItemRemaps)
		Z_Free (fs_pakItemRemaps);
	fs_pakItemRemaps = NULL;
	fs_numPakItemRemaps = 0;
	fs_pakRemapScriptName[0] = 0;
}


/*
=================
Com_InitPakFileRemaps
 
Inits pakItemRemaps pointer
=================
*/
void Com_InitPakFileRemaps (void)
{
	fs_pakItemRemaps = NULL;
}


/*
=================
Com_GetPakFileRemapName
 
Gets a remapped name for a given pakitem
name from the loaded remap script
=================
*/
qboolean Com_GetPakFileRemapName (const char *pakItemName, char *remapName, size_t remapNameSize)
{
	int			i;
	qboolean	nameRemapped = false;

	if ( !fs_pakItemRemaps || !fs_numPakItemRemaps )
		return false;

	for (i = 0; i < fs_numPakItemRemaps; i++)
	{
		if ( !Q_stricmp(fs_pakItemRemaps[i].orgName, (char *)pakItemName) ) {
			Q_strncpyz (remapName, remapNameSize, fs_pakItemRemaps[i].remapName);
			fs_pakItemRemaps[i].timesUsed++;
			nameRemapped = true;
			break;
		}
	}

	return nameRemapped;
}

/*
=======================================================================

	MOD INFO LOADING

=======================================================================
*/

/*
==========================
Com_ParseModInfoFromFile
==========================
*/
qboolean Com_ParseModInfoFromFile (const char *filename, modInfo_t *destModInfo)
{
	FILE			*scriptFile = NULL;
	size_t			fileSize, len;
	char			modInfoBuf[MAX_MODINFO_TEXT];
	char			*s, *token, *dest;
	size_t			destBufSize;
	qboolean		*destBool = NULL;
	qboolean		foundModInfo = false;

	// sanity check pointers
	if ( !filename || !destModInfo )
		return false;

	// clear buffers
	memset (destModInfo, 0, sizeof(modInfo_t));

	// load the modinfo script
	scriptFile = fopen(filename, "rb");
	if ( !scriptFile ) {
		Com_DPrintf ("Com_LoadPakRemapScript: couldn't load %s\n", filename);
		return false;
	}

	// get size of modinfo script
	fseek (scriptFile, 0L, SEEK_END);
	fileSize = ftell(scriptFile);
	fseek (scriptFile, 0L, SEEK_SET);
	
	if (fileSize >= MAX_MODINFO_TEXT) {
		Com_Printf (S_COLOR_RED"Com_ParseModInfoFromFile: file too large: %s is %i, max allowed is %i", filename, fileSize, MAX_MODINFO_TEXT);
		fclose (scriptFile);
		return false;
	}

	// read the script
	len = fread (modInfoBuf, 1, fileSize, scriptFile);
	fclose (scriptFile);
	scriptFile = NULL;

//	Com_Printf ("Com_ParseModInfoFromFile: loaded file %s of size %i\n", filename, len);

	s = modInfoBuf;
	while (s < (modInfoBuf + len))
	{
		token = COM_ParseExt (&s, true);
		if (!token[0])
			break;

		if ( !Q_strcasecmp(token, "modInfo") )
		{
			// only one modInfo per file!
			if (foundModInfo) {
				Com_Printf ("Com_ParseModInfoFromFile: found extra 'modInfo' in file %s\n", filename);
				return false;
			}
			foundModInfo = true;

			token = COM_ParseExt (&s, true);
			if (token[0] != '{') {
				Com_Printf ("Com_ParseModInfoFromFile: found %s when expecting '{' in file %s\n", token, filename);
				return false;
			}

			// go through all the parms
			while (s < (modInfoBuf + len))
			{
				dest = NULL;
				destBufSize = MAX_QPATH;
				destBool = NULL;
				token = COM_ParseExt (&s, true);
				if ( !token[0] || !s ) {
					Com_Printf ("Com_ParseModInfoFromFile: EOF without closing brace in file %s\n", filename);
					break;
				}
				if (token[0] == '}')
					break;

				if ( !Q_strcasecmp(token, "gameDir") ) {
					dest = &destModInfo->gameDir[0];
					destBufSize = sizeof(destModInfo->gameDir);
				}
				else if ( !Q_strcasecmp(token, "title") ) {
					dest = &destModInfo->modDesc[0];
					destBufSize = sizeof(destModInfo->modDesc);
				}
				else if ( !Q_strcasecmp(token, "baseGame") ) {
					dest = &destModInfo->baseGame1[0];
					destBufSize = sizeof(destModInfo->baseGame1);
				}
				else if ( !Q_strcasecmp(token, "baseGame2") ) {
					dest = &destModInfo->baseGame2[0];
					destBufSize = sizeof(destModInfo->baseGame2);
				}
				else if ( !Q_strcasecmp(token, "baseGame3") ) {
					dest = &destModInfo->baseGame3[0];
					destBufSize = sizeof(destModInfo->baseGame3);
				}
				else if ( !Q_strcasecmp(token, "quakeImportPathAuto") ) {
					destBool = &destModInfo->quakeImportPathAuto;
				}
				else if ( !Q_strcasecmp(token, "quakeRRImportPathAuto") ) {
					destBool = &destModInfo->quakeRRImportPathAuto;
				}
				else if ( !Q_strcasecmp(token, "quakeImportPath") ) {
					dest = &destModInfo->quakeImportPath[0];
					destBufSize = sizeof(destModInfo->quakeImportPath);
				}
				else if ( !Q_strcasecmp(token, "quakeMainGame") ) {
					dest = &destModInfo->quakeMainGame[0];
					destBufSize = sizeof(destModInfo->quakeMainGame);
				}
				else if ( !Q_strcasecmp(token, "quakeGame1") ) {
					dest = &destModInfo->quakeGame1[0];
					destBufSize = sizeof(destModInfo->quakeGame1);
				}
				else if ( !Q_strcasecmp(token, "quakeGame2") ) {
					dest = &destModInfo->quakeGame2[0];
					destBufSize = sizeof(destModInfo->quakeGame2);
				}
				else if ( !Q_strcasecmp(token, "quakeGame3") ) {
					dest = &destModInfo->quakeGame3[0];
					destBufSize = sizeof(destModInfo->quakeGame3);
				}
				else if ( !Q_strcasecmp(token, "quakeGame4") ) {
					dest = &destModInfo->quakeGame4[0];
					destBufSize = sizeof(destModInfo->quakeGame4);
				}
				else if ( !Q_strcasecmp(token, "quakeGame5") ) {
					dest = &destModInfo->quakeGame5[0];
					destBufSize = sizeof(destModInfo->quakeGame5);
				}
				else if ( !Q_strcasecmp(token, "quakeGame6") ) {
					dest = &destModInfo->quakeGame6[0];
					destBufSize = sizeof(destModInfo->quakeGame6);
				}
				else if ( !Q_strcasecmp(token, "quakeGame7") ) {
					dest = &destModInfo->quakeGame7[0];
					destBufSize = sizeof(destModInfo->quakeGame7);
				}
				else if ( !Q_strcasecmp(token, "quakeGame8") ) {
					dest = &destModInfo->quakeGame8[0];
					destBufSize = sizeof(destModInfo->quakeGame8);
				}
				else if ( !Q_strcasecmp(token, "quake2RRImportPathAuto") ) {
					destBool = &destModInfo->quake2RRImportPathAuto;
				}
				else if ( !Q_strcasecmp(token, "quake2RRImportPath") ) {
					dest = &destModInfo->quake2RRImportPath[0];
					destBufSize = sizeof(destModInfo->quake2RRImportPath);
				}
				else if ( !Q_strcasecmp(token, "quake2RRMainGame") ) {
					dest = &destModInfo->quake2RRMainGame[0];
					destBufSize = sizeof(destModInfo->quake2RRMainGame);
				}
				else if ( !Q_strcasecmp(token, "quake2RRGame1") ) {
					dest = &destModInfo->quake2RRGame1[0];
					destBufSize = sizeof(destModInfo->quake2RRGame1);
				}
				else if ( !Q_strcasecmp(token, "quake2RRGame2") ) {
					dest = &destModInfo->quake2RRGame2[0];
					destBufSize = sizeof(destModInfo->quake2RRGame2);
				}
				else if ( !Q_strcasecmp(token, "quake2RRGame3") ) {
					dest = &destModInfo->quake2RRGame3[0];
					destBufSize = sizeof(destModInfo->quake2RRGame3);
				}
				else if ( !Q_strcasecmp(token, "quake2RRGame4") ) {
					dest = &destModInfo->quake2RRGame4[0];
					destBufSize = sizeof(destModInfo->quake2RRGame4);
				}
				else if ( !Q_strcasecmp(token, "quake2RRGame5") ) {
					dest = &destModInfo->quake2RRGame5[0];
					destBufSize = sizeof(destModInfo->quake2RRGame5);
				}
				else if ( !Q_strcasecmp(token, "quake2RRGame6") ) {
					dest = &destModInfo->quake2RRGame6[0];
					destBufSize = sizeof(destModInfo->quake2RRGame6);
				}
				else if ( !Q_strcasecmp(token, "quake2RRGame7") ) {
					dest = &destModInfo->quake2RRGame7[0];
					destBufSize = sizeof(destModInfo->quake2RRGame7);
				}
				else if ( !Q_strcasecmp(token, "quake2RRGame8") ) {
					dest = &destModInfo->quake2RRGame8[0];
					destBufSize = sizeof(destModInfo->quake2RRGame8);
				}
				else
					Com_Printf ("Com_ParseModInfoFromFile: unknown parameter '%s' in file %s\n", token, filename);

				if (dest)
				{
					token = COM_ParseExt (&s, true);
					if (!token[0]) {
						Com_Printf ("Com_ParseModInfoFromFile: unexpected EOF in file %s\n", filename);
						return false;
					}
					if (token[0] == '}') {
						Com_Printf ("Com_ParseModInfoFromFile: closing brace without data in file %s\n", filename);
						break;
					}
					if (!s) {
						Com_Printf ("Com_ParseModInfoFromFile: EOF without closing brace in file %s\n", filename);
						break;
					}
					Q_strncpyz (dest, destBufSize, token);
				}
				else if (destBool)
				{
					token = COM_ParseExt (&s, true);
					if ( ( (atoi(token) > 0) || !strcmp(token, "true") || !strcmp(token, "yes") ) 
						&& ( (strcmp(token, "false") != 0) && (strcmp(token, "no") != 0) ) )
						*destBool = true;
					else
						*destBool = false;
				}
			}
		}
		// ignore any crap after the modInfo
		else if ( !foundModInfo ) {
			Com_Printf ("Com_ParseModInfoFromFile: unknown command '%s' while looking for 'modInfo' in file %s\n", token, filename);
			return false;
		}
	}
	if (strlen(destModInfo->gameDir) == 0) {
		Com_Printf (S_COLOR_ORANGE "Com_ParseModInfoFromFile: 'gameDir' not found in file %s\n", filename);
		return false;
	}
	if (strlen(destModInfo->modDesc) == 0) {
		Com_Printf (S_COLOR_ORANGE "Com_ParseModInfoFromFile: 'title' not found in file %s\n", filename);
		return false;
	}
	return true;
}
