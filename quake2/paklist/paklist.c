/*
===========================================================================
Copyright (C) 2025 Knightmare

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

// paklist.c- my quick & dirty utility for generating pak remap lists

#include "..\game\q_shared.h"
#include "..\qcommon\qfiles.h"

/*
=================
Error
=================
*/
void Error (char *error, ...)
{
	va_list argptr;

	va_start( argptr, error );
	vprintf( error, argptr );
	va_end( argptr );

	exit( 1 );
}


/*
=================
Com_Printf
=================
*/
void Com_Printf (char *msg, ...)
{
	va_list		argptr;
	char		text[1024];

	va_start (argptr, msg);
	Q_vsnprintf (text, sizeof(text), msg, argptr);
	va_end (argptr);

	printf ("%s", text);
}


/*
=================
ListPakFile
=================
*/
qboolean ListPakFile (const char *packPath, const char *listPath, const char *excludeExt)
{
	int				i, numPakEntries;
	FILE			*pakFile = NULL;
	FILE			*listFile = NULL;
	FILE			*exListFile = NULL;
	char			exListPath[MAX_OSPATH];
	dpackheader_t	pakHeader;
	dpackfile_t		*info = NULL;	// dynamically allocated to avoid stack overflow
	char			ext[128], *p = NULL;

	if ( !packPath || !listPath )
		return false;

	pakFile = fopen(packPath, "rb");
	fread (&pakHeader, sizeof(pakHeader), 1, pakFile);

	if (LittleLong(pakHeader.ident) != IDPAKHEADER) {
		fclose (pakFile);
		printf ("ListPakFile: %s is not a pak file\n", packPath);
		return false;
	}

	// byte swap fields
	pakHeader.dirofs = LittleLong(pakHeader.dirofs);
	pakHeader.dirlen = LittleLong(pakHeader.dirlen);

	numPakEntries = pakHeader.dirlen / sizeof(dpackfile_t);

	if (numPakEntries == 0) {
		fclose (pakFile);
		printf ("ListPakFile: %s has %i files\n", packPath, numPakEntries);
		return false;
	}

	// Open the list file for writing
	listFile = fopen (listPath, "rb");
	if (listFile) {
	//	printf ("File %s already exists, deleting.\n", listPath);
		fclose (listFile);
		remove (listPath);
	}
	listFile = fopen(listPath, "wb");

	// Open the excluded extension list file for writing
	if ( excludeExt && (excludeExt[0] != 0) )
	{
		COM_StripExtension (listPath, exListPath, sizeof(exListPath));
		Q_strncatz (exListPath, sizeof(exListPath), "_excluded.lst");
		exListFile = fopen (exListPath, "rb");
		if (exListFile) {
		//	printf ("File %s already exists, deleting.\n", exListPath);
			fclose (exListFile);
			remove (exListPath);
		}
		exListFile = fopen(exListPath, "wb");
	}

	// Alloc and read the file table
	info = malloc(pakHeader.dirlen);
	fseek (pakFile, pakHeader.dirofs, SEEK_SET);
	fread (info, 1, pakHeader.dirlen, pakFile);

	fprintf (listFile, "pakRemapList\n{\n");
	if ( exListFile ) {
		fprintf (exListFile, "pakRemapList\n{\n");
	}

	// Parse the directory
	for (i = 0; i < numPakEntries; i++)
	{
		// Skip desired pak entry extension
		if ( excludeExt && (excludeExt[0] != 0) )
		{
			p = COM_FileExtension (info[i].name);
			Q_strncpyz (ext, sizeof(ext), p);
			if ( !Q_strcasecmp (ext, (char *)excludeExt) ) {
				if ( exListFile ) {
					fprintf (exListFile, "\t{ \"%s\" \"''\" }\n", info[i].name);
				}
				continue;
			}
		}
		fprintf (listFile, "\t{ \"%s\" \"''\" }\n", info[i].name);
	}

	fprintf (listFile, "}\n", info[i].name);
	if ( exListFile ) {
		fprintf (exListFile, "}\n", info[i].name);
	}

	free (info);
	info = NULL;

	fclose (pakFile);
	fclose (listFile);
	if (exListFile) {
		fclose (exListFile);
	}
	pakFile = listFile = exListFile = NULL;

	return true;
}


/*
=================
Main
=================
*/
int main (int argc, char **argv)
{
	int			i;
	char		source[MAX_OSPATH];
	char		pakPath[MAX_OSPATH], listPath[MAX_OSPATH];
	qboolean	pak_read = false;

	if (argc == 1)
		Error ("usage: paklist pakfile [pakfiles]");

	Swap_Init ();

	printf ("---------------------\n");
	for (i = 1; i < argc; i++)
	{
		Q_strncpyz (source, sizeof(source), argv[i]);
		COM_DefaultExtension (source, sizeof(source), ".pak");
		Q_strncpyz (pakPath, sizeof(pakPath), source);
		COM_StripExtension (pakPath, listPath, sizeof(listPath));
		COM_DefaultExtension (listPath, sizeof(listPath), ".lst");

		printf ("Generating list of contents for %s in file %s...", source, listPath);

		pak_read = ListPakFile (source, listPath, "mat");	// was NULL

		if (pak_read)
			printf (" succeeded.\n");
		else
			printf (" failed!\n");
	}
	printf ("---------------------\n");
}
