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

// localization.c

#include "qcommon.h"

typedef struct {
	byte			argIndex;
	unsigned char	start;
	unsigned char	end;
} localizeArg_t;

typedef struct localize_string_s {
	char						key[MAX_LOCALIZATION_KEY];
	char						format[MAX_LOCALIZATION_FORMAT];
	size_t						numArgs;
	localizeArg_t				args[MAX_LOCALIZATION_ARGS];

	struct localize_string_s	*next;
	struct localize_string_s	*hashNext;
} localizeString_t;

static localizeString_t	*localizeHead;
static localizeString_t	*localizeHash[LOCALIZATION_HASH_SIZE];
static char	com_localizeParseError[256];

/*
=================
Com_LocalizeCmpFunc
=================
*/
int Com_LocalizeCmpFunc (const localizeArg_t *a, const localizeArg_t *b)
{
	return a->start - b->start;
}


/*
=================
Com_LocalizeParse
=================
*/
qboolean Com_LocalizeParse (localizeString_t *locStr)
{
	int				argIdx = 0;
	size_t			argPos = 0;
	size_t			formatLen = 0;
	size_t			argStart = 0;
	size_t			argEnd = 0;
	localizeArg_t *arg = NULL;
	char			*endPtr = NULL;

	if ( !locStr )	// check pointer
		return false;

	formatLen = strlen (locStr->format);

	while (1)
	{
		if ( (argPos >= formatLen) || !locStr->format[argPos] )
			break;

		if (locStr->format[argPos] == '{')
		{
			argStart = argPos;
			argPos++;

			// Second '{' is an escape sequence
			if ( locStr->format[argPos] && locStr->format[argPos] == '{')
				continue;

			if (locStr->numArgs == MAX_LOCALIZATION_ARGS) {
				Com_sprintf (com_localizeParseError, sizeof(com_localizeParseError), "too many arguments for %s\n", locStr->key);
				return false;
			}

			arg = &locStr->args[locStr->numArgs++];

			arg->start = (unsigned char)argStart;

			// Is this a numerical value?
			arg->argIndex = strtol(&locStr->format[argPos], &endPtr, 10);

			if (endPtr == &locStr->format[argPos])	// Sequential
			{
				if (argIdx == -1) {
					Com_sprintf (com_localizeParseError, sizeof(com_localizeParseError), "encountered sequential arg in %s, but it has positional args\n", locStr->key);
					return false;
				}
				arg->argIndex = argIdx++;
			}
			else	// Positional
			{
				if (argIdx > 0) {
					Com_sprintf (com_localizeParseError, sizeof(com_localizeParseError), "encountered positional arg in %s, but it has sequential args\n", locStr->key);
					return false;
				}
				// Mark this so we can't find sequentials
				argIdx = -1;
			}

			// Find end of this arg
			argPos = (endPtr - locStr->format) - 1;

			while (1)
			{
				if ( (argPos >= formatLen) || !locStr->format[argPos] ) {
					Com_sprintf (com_localizeParseError, sizeof(com_localizeParseError), "end of file before argument found for %s\n", locStr->key);
					return false;
				}

				argPos++;

				if (locStr->format[argPos] != '}')
					continue;

				argEnd = argPos;

				argPos++;

				// Second '}' is an escape sequence
				if ( locStr->format && (locStr->format[argPos] == '}') )
					continue;

				// Found it
				arg->end = (unsigned char)argEnd + 1;
				break;
			}
		}
		argPos++;
	}

	if (locStr->numArgs) {
		qsort (locStr->args, locStr->numArgs, sizeof(localizeArg_t), Com_LocalizeCmpFunc);
	}

	return true;
}


/*
=================
Com_LocalizeHasArguments

Determines whether the string at base
has arguments.
Format uses "{{" as an escape sequence.
So assume any '{' that isn't followed by
another '{' is an argument.
=================
*/
qboolean Com_LocalizeHasArguments (const char *base)
{
	const char	*tok = NULL;

	for (tok = base; *tok; tok++)
	{
		if (*tok == '{')
		{
			tok++;

			if ( !*tok )
				return false;
			else if (*tok != '{')
				return true;
		}
	}
	return false;
}


/*
=================
Com_LocalizeFind

Finds the given localizeString_t from the
hashed list of localized strings.
=================
*/
const localizeString_t *Com_LocalizeFind (const char *base)
{
	unsigned int			hash;
	const localizeString_t	*str = NULL;

	hash = Com_HashString(base, LOCALIZATION_HASH_SIZE) & (LOCALIZATION_HASH_SIZE - 1);

	if ( !localizeHash[hash] )
		return NULL;

	for (str = localizeHash[hash]; str != NULL; str = str->hashNext)
	{
		if ( !strcmp(str->key, base) )
			return str;
	}

	return NULL;
}


/*
=================
Com_Localize

=================
*/
size_t Com_Localize (const char *base, qboolean allowInPlace, const char **arguments, size_t numArguments, char *output, size_t outputSize)
{
	size_t					i;
	static char				localizedArg[MAX_STRING_CHARS];
	const char				*s = NULL;
	static localizeString_t	inPlaceLoc;
	const localizeString_t	*str = NULL;
	const localizeArg_t		*arg = NULL;
	const localizeArg_t		*nextArg = NULL;

	if ( !base || !output )	// check pointers
		return 0;

	s = base;

	if ( !allowInPlace )
	{
		if (*s != '$')
			return Q_strncpyz(output, outputSize, base);
		s++;
		str = Com_LocalizeFind(s);
	}
	else
	{
		if (*s == '$') {
			s++;
			str = Com_LocalizeFind(s);
		}
		else if ( Com_LocalizeHasArguments(s) )
		{
			inPlaceLoc.numArgs = 0;
			Q_strncpyz (inPlaceLoc.format, sizeof(inPlaceLoc.format), s);

			if ( !Com_LocalizeParse(&inPlaceLoc) ) {
				Com_Printf (S_COLOR_YELLOW"Com_Localize: in-place localization of \"%s\" failed: %s\n", base, com_localizeParseError);
				return Q_strncpyz (output, outputSize, s);
			}

			str = &inPlaceLoc;
		}
		else {
		//	Com_Printf (S_COLOR_YELLOW"Com_Localize: no opening '$' and no arguments for \"%s\"\n", base);
			return Q_strncpyz (output, outputSize, s);
		}
	}

	if ( !str ) {
	//	Com_Printf (S_COLOR_YELLOW"Com_Localize: no matching localization for \"%s\"\n", base);
		return Q_strncpyz (output, outputSize, s);
	}

	// Simple return if no arguments
	if ( !str->numArgs || !arguments || (numArguments < 1) ) {
		return Q_strncpyz (output, outputSize, str->format);
	}

	// complex return, check args
	for (i = 0; i < str->numArgs; i++)
	{
		if (str->args[i].argIndex >= numArguments) {
			Com_Printf (S_COLOR_YELLOW"Com_Localize: base \"%s\" localized with too few arguments\n", base);
			return Q_strncpyz (output, outputSize, s);
		}
	}

	for (i = 0; i < str->numArgs; i++)
	{
		if ( !arguments[i] ) {
			Com_Printf (S_COLOR_YELLOW"Com_Localize: \"%s\" has invalid argument at position %i\n", base, i);
			return Q_strncpyz (output, outputSize, s);
		}
	}

	// First put the prefix into the output
	arg = &str->args[0];
	Q_strnncpyz (output, outputSize, str->format, arg->start);

	// Add args to output
	for (i = 0; i < str->numArgs - 1; i++)
	{
		Com_Localize (arguments[arg->argIndex], false, NULL, 0, localizedArg, sizeof(localizedArg));
		Q_strncatz (output, outputSize, localizedArg);

		nextArg = &str->args[i + 1];
		Q_strnncatz (output, outputSize, str->format + arg->end, nextArg->start - arg->end);
		arg = nextArg;
	}

	Com_Localize (arguments[arg->argIndex], false, NULL, 0, localizedArg, sizeof(localizedArg));
	Q_strncatz (output, outputSize, localizedArg);

	return Q_strncatz (output, outputSize, str->format + arg->end);
}


/*
=================
Com_UnloadLocalize
=================
*/
void Com_UnloadLocalize (void)
{
	localizeString_t	*token = NULL;
	localizeString_t	*next = NULL;

	if ( !localizeHead )
		return;

	for (token = localizeHead; token; )
	{
		next = token->next;
		Z_Free (token);
		token = next;
	}
	localizeHead = NULL;
	memset (localizeHash, 0, sizeof(localizeHash));
}


/*
=================
Com_LoadLocalize
=================
*/
void Com_LoadLocalize (const char *fileName)
{
	unsigned int		hash = 0;
	size_t				numLocalized = 0;
	localizeString_t	locStr;
	localizeString_t	**tail = NULL;
	char				lastKey[MAX_LOCALIZATION_KEY] = {0};
	char				*buffer = NULL;
	const char			*parseBuf = NULL;
	const char			*equals = NULL;
	qboolean			hasPlatformSpec = false;

	if ( !fileName || !fileName[0] )
		return;

	Com_UnloadLocalize ();

	FS_LoadFile (fileName, &buffer);

	if ( !buffer )
		return;

//	Com_Printf ("Com_LoadLocalize: loaded localization file %s\n", fileName);

	tail = &localizeHead;
	parseBuf = buffer;

	while (1)
	{
		hasPlatformSpec = false;

		COM_ParseToken ((const char **)&parseBuf, locStr.key, sizeof(locStr.key), PARSE_FLAG_NONE);

		if ( !locStr.key[0] ) {
		//	Com_Printf (S_COLOR_YELLOW"Com_LoadLocalize: %s: reached null key after %i localization strings\n", fileName, numLocalized);
			break;
		}

		equals = COM_Parse ((char **)&parseBuf);
		if ( !*equals ) {
			Com_Printf (S_COLOR_YELLOW"Com_LoadLocalize: %s: no '=' for %s\n", fileName, locStr.key);
			break;
		}
		else if (*equals == '<')	// Check for and skip console specs for now
		{
			hasPlatformSpec = true;
			while ( *equals && (equals[strlen(equals) - 1] != '>') ) {
				equals = COM_Parse ((char **)&parseBuf);
			}

			equals = COM_Parse ((char **)&parseBuf);
		}

		if ( strcmp(equals, "=") ) {	// syntax error
			Com_Printf (S_COLOR_YELLOW"Com_LoadLocalize: %s: syntax error in %s\n", fileName, locStr.key);
			if (lastKey[0] != 0)
				Com_Printf (S_COLOR_YELLOW"Com_LoadLocalize: last sucessfully parsed key was %s\n", lastKey);
			break;
		}

		COM_ParseToken ((const char **)&parseBuf, locStr.format, sizeof(locStr.format), PARSE_FLAG_ESCAPE);

		if (hasPlatformSpec) {	// Skip platform specs
		//	Com_Printf (S_COLOR_YELLOW"Com_LoadLocalize: %s: skipping platform spec in %s\n", fileName, locStr.key);
			continue;
		}

		locStr.numArgs = 0;
		locStr.next = locStr.hashNext = NULL;

		if ( !Com_LocalizeParse(&locStr) )
			goto lineError;

		// Alloc and copy off the localizeString
		*tail = Z_Malloc (sizeof(localizeString_t));
		memcpy (*tail, &locStr, sizeof(locStr));

		// Hash it
		hash = Com_HashString(locStr.key, LOCALIZATION_HASH_SIZE) & (LOCALIZATION_HASH_SIZE - 1);
		if ( !localizeHash[hash] ) {
			localizeHash[hash] = *tail;
		}
		else {
			(*tail)->hashNext = localizeHash[hash];
			localizeHash[hash] = *tail;
		}

		// save off last key for debugging purposes
		Q_strncpyz (lastKey, sizeof(lastKey), locStr.key);

		tail = &((*tail)->next);

		numLocalized++;
		continue;

lineError:
		Com_Printf (S_COLOR_YELLOW"Com_LoadLocalize: %s (%s): %s\n", fileName, locStr.key, com_localizeParseError);
	}

	FS_FreeFile (buffer);
	Com_Printf ("Com_LoadLocalize: loaded %i localization strings from %s\n", numLocalized, fileName);
}


/*
=================
Com_InitLocalization
=================
*/
void Com_InitLocalization (void)
{
	if ( !localization_filename )
		localization_filename = Cvar_Get ("localization_filename", "localization/loc_english.txt", 0); 

	Com_LoadLocalize (localization_filename->string);
}


/*
=================
Com_ShutdownLocalization
=================
*/
void Com_ShutdownLocalization (void)
{
	Com_UnloadLocalize ();
}
