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

// cl_hud.c -- parsing for HUD layout string and client inventory screen

#include "client.h"
#include "../ui/ui_local.h"

#define	ICON_WIDTH	24
#define	ICON_HEIGHT	24
#define	ICON_SPACE	8

char		*sb_nums[2][11] = 
{
	{"num_0", "num_1", "num_2", "num_3", "num_4", "num_5",
	"num_6", "num_7", "num_8", "num_9", "num_minus"},
	{"anum_0", "anum_1", "anum_2", "anum_3", "anum_4", "anum_5",
	"anum_6", "anum_7", "anum_8", "anum_9", "anum_minus"}
};

hudTable_t	hud_table;

vec4_t		stCoord_field2_topLeft = {0.0, 0.0, 0.25, 0.25};
vec4_t		stCoord_field2_midLeft = {0.0, 0.25, 0.25, 0.5};
vec4_t		stCoord_field2_botLeft = {0.0, 0.5, 0.25, 0.75};
vec4_t		stCoord_field2_topCenter = {0.25, 0.0, 0.5, 0.25};
vec4_t		stCoord_field2_midCenter = {0.25, 0.25, 0.5, 0.5};
vec4_t		stCoord_field2_botCenter = {0.25, 0.5, 0.5, 0.75};
vec4_t		stCoord_field2_topRight = {0.5, 0.0, 0.75, 0.25};
vec4_t		stCoord_field2_midRight = {0.5, 0.25, 0.75, 0.5};
vec4_t		stCoord_field2_botRight = {0.5, 0.5, 0.75, 0.75};

//===============================================================================

/*
================
Hud_InitTable

Initializes HUD table
================
*/
void Hud_InitTable (void)
{
	memset (&hud_table, 0, sizeof(hud_table));
}

//===============================================================================

/*
================
Hud_DrawString
================
*/
void Hud_DrawString (int x, int y, const char *string, int alpha, qboolean isStatusBar)
{
	CL_DrawStringGeneric (x, y, string, FONT_SCREEN, alpha, HUD_FONT_SIZE, (isStatusBar) ? SCALETYPE_HUD : SCALETYPE_MENU, false);
}


/*
================
Hud_DrawStringAlt
================
*/
void Hud_DrawStringAlt (int x, int y, const char *string, int alpha, qboolean isStatusBar)
{
	int		i, len;
	char	highString[1024];

//	Com_sprintf (highString, sizeof(highString), S_COLOR_ALT"%s", string);
	Com_sprintf (highString, sizeof(highString), "%s", string);
	len = (int)strlen(highString);
	for (i=0; i<len; i++) {
		highString[i] ^= 128;
	}
	CL_DrawStringGeneric (x, y, highString, FONT_SCREEN, alpha, HUD_FONT_SIZE, (isStatusBar) ? SCALETYPE_HUD : SCALETYPE_MENU, false);
//	CL_DrawStringGeneric (x, y, string,		FONT_SCREEN, alpha, HUD_FONT_SIZE, (isStatusBar) ? SCALETYPE_HUD : SCALETYPE_MENU, true);
}


/*
================
Hud_DrawStringFromCharsPic
================
*/
void Hud_DrawStringFromCharsPic (float x, float y, float w, float h, vec2_t offset, float width, scralign_t align, char *string, color_t color, char *pic, int flags)
{
	vec2_t	scaledOffset;

	Vector2Copy (offset, scaledOffset);
	SCR_ScaleCoords (&x, &y, &w, &h, align);
	SCR_ScaleCoords (NULL, NULL, &scaledOffset[0], &scaledOffset[1], align);
	SCR_ScaleCoords (NULL, NULL, &width, NULL, align);

	CL_DrawStringFromCharsPic (x, y, w, h, scaledOffset, width, string, color, pic, flags);
}


/*
================
Hud_DrawTable
================
*/
void Hud_DrawTable (int x, int y, int tableWidth, int tableHeight, int alpha, qboolean isStatusBar)
{
	int		i, j, c, r, accX, xOffset;
	int		pixX, pixY, pixChar, pixWidth;
	color_t	tableColor = {255, 255, 255, 255};
	float	(*scaleForScreen)(float in);
	float	(*getScreenScale)(void);

	// Get our scaling functions
	if (isStatusBar) {
		scaleForScreen = SCR_ScaledHud;
		getScreenScale = SCR_GetHudScale;
	}
	else {
		scaleForScreen = SCR_ScaledScreen;
		getScreenScale = SCR_GetScreenScale;
	}

	pixChar = scaleForScreen(8);
	pixWidth = scaleForScreen(tableWidth * 8);
	pixX = x - (pixWidth / 2);
	pixY = y + scaleForScreen(8);

	// Draw left border
	SCR_DrawPicUnscaled (pixX - pixChar, pixY - pixChar, pixChar, pixChar, vec2_origin, stCoord_field2_topLeft, vec2_origin, ALIGN_CENTER, tableColor, false, UI_FIELD2_PIC, NULL);
	for (j = 0; j < tableHeight; j++) {
		SCR_DrawPicUnscaled (pixX - pixChar, pixY + j * pixChar, pixChar, pixChar, vec2_origin, stCoord_field2_midLeft, vec2_origin, ALIGN_CENTER, tableColor, false, UI_FIELD2_PIC, NULL);
	}
	SCR_DrawPicUnscaled (pixX - pixChar, pixY + tableHeight * pixChar, pixChar, pixChar, vec2_origin, stCoord_field2_botLeft, vec2_origin, ALIGN_CENTER, tableColor, false, UI_FIELD2_PIC, NULL);
	// Draw top, center, and bottom
	for (i = 0; i < tableWidth; i++) {
		SCR_DrawPicUnscaled (pixX + i * pixChar, pixY - pixChar, pixChar, pixChar, vec2_origin, stCoord_field2_topCenter, vec2_origin, ALIGN_CENTER, tableColor, false, UI_FIELD2_PIC, NULL);
		for (j = 0; j < tableHeight; j++) {
			SCR_DrawPicUnscaled (pixX + i * pixChar, pixY + j * pixChar, pixChar, pixChar, vec2_origin, stCoord_field2_midCenter, vec2_origin, ALIGN_CENTER, tableColor, false, UI_FIELD2_PIC, NULL);
		}
		SCR_DrawPicUnscaled (pixX + i * pixChar, pixY + tableHeight * pixChar, pixChar, pixChar, vec2_origin, stCoord_field2_botCenter, vec2_origin, ALIGN_CENTER, tableColor, false, UI_FIELD2_PIC, NULL);
	}
	// Draw right border
	SCR_DrawPicUnscaled (pixX + tableWidth * pixChar, pixY - pixChar, pixChar, pixChar, vec2_origin, stCoord_field2_topRight, vec2_origin, ALIGN_CENTER, tableColor, false, UI_FIELD2_PIC, NULL);
	for (j = 0; j < tableHeight; j++) {
		SCR_DrawPicUnscaled (pixX + tableWidth * pixChar, pixY + j * pixChar, pixChar, pixChar, vec2_origin, stCoord_field2_midRight, vec2_origin, ALIGN_CENTER, tableColor, false, UI_FIELD2_PIC, NULL);
	}
	SCR_DrawPicUnscaled (pixX + tableWidth * pixChar, pixY + tableHeight * pixChar, pixChar, pixChar, vec2_origin, stCoord_field2_botRight, vec2_origin, ALIGN_CENTER, tableColor, false, UI_FIELD2_PIC, NULL);

	// Draw columns and rows
	accX = pixX;
	for (c = 0; c < hud_table.numColumns; c++)
	{
		for (r = 0; r < hud_table.numRows; r++)
		{
			xOffset = 0;
			// center align
			if (r == 0)
				xOffset = ((hud_table.columnWidths[c] / 2) - (stringLen(hud_table.tableRows[r].tableCells[c].text) / 2)) * pixChar;
			// right align
			else if (c != 0)
				xOffset = (hud_table.columnWidths[c] - stringLen(hud_table.tableRows[r].tableCells[c].text)) * pixChar;

			CL_DrawStringGeneric (accX + xOffset, pixY + r * pixChar, hud_table.tableRows[r].tableCells[c].text,
				FONT_SCREEN, alpha, HUD_FONT_SIZE, (isStatusBar) ? SCALETYPE_HUD : SCALETYPE_MENU, (r == 0));
		}
		accX += (hud_table.columnWidths[c] + 1) * pixChar;
	}
}

/*
===============================================================

LAYOUT HUD CODE

===============================================================
*/

/*
================
CL_SizeLayoutString

Allow embedded \n in the string
================
*/
void CL_SizeLayoutString (char *string, int *w, int *h, qboolean isStatusBar)
{
	int		lines, width, current;
	float	(*scaleForScreen)(float in);

	// Get our scaling function
	if (isStatusBar)
		scaleForScreen = SCR_ScaledHud;
	else
		scaleForScreen = SCR_ScaledScreen;

	lines = 1;
	width = 0;

	current = 0;
	while (*string)
	{
		if (*string == '\n')
		{
			lines++;
			current = 0;
		}
		else
		{
			current++;
			if (current > width)
				width = current;
		}
		string++;
	}

	*w = width * scaleForScreen(8);
	*h = lines * scaleForScreen(8);
}

/*
================
CL_DrawLayoutString
================
*/
void CL_DrawLayoutString (char *string, int x, int y, int centerwidth, int xor, qboolean isStatusBar)
{
	int		margin;
	int		width, visibleWidth;
	int		i, len;
	char	line[1024];
	float	(*scaleForScreen)(float in);

	// Get our scaling function
	if (isStatusBar)
		scaleForScreen = SCR_ScaledHud;
	else
		scaleForScreen = SCR_ScaledScreen;

	margin = x;

//	len = strlen(string);

	while (*string)
	{
		// scan out one line of text from the string
		width = 0;
		while (*string && *string != '\n') {
			line[width++] = *string++;
		}

		line[width] = 0;
		visibleWidth = stringLen(line);

		if (centerwidth)
			x = margin + (centerwidth - visibleWidth*scaleForScreen(8))/2;
		else
			x = margin;


		if (xor != 0)
		{	// Knightmare- text color hack
		//	Com_sprintf (line, sizeof(line), S_COLOR_ALT"%s", line);
			len = (int)strlen(line);
			for (i=0; i<len; i++) {
				line[i] ^= xor;
			}
		}
		Hud_DrawString (x, y, line, 255, isStatusBar);

		if (*string)
		{
			string++;	// skip the \n
			x = margin;
			y += scaleForScreen(8);
		}
	}
}


/*
==============
CL_DrawLayoutField

Draws HUD number displays
==============
*/
void CL_DrawLayoutField (int x, int y, int color, int width, int value, qboolean flash, qboolean isStatusBar)
{
	char			num[16], *ptr;
	int				l, frame;
	float			digitWidth, digitOffset, fieldScale;
	float			flash_x, flashWidth;
	vec4_t			picColor;
	drawStruct_t	ds = { 0 };
	float			(*scaleForScreen)(float in);
	float			(*getScreenScale)(void);

	if (width < 1)
		return;

	// Get our scaling functions
	if (isStatusBar) {
		scaleForScreen = SCR_ScaledHud;
		getScreenScale = SCR_GetHudScale;
	}
	else {
		scaleForScreen = SCR_ScaledScreen;
		getScreenScale = SCR_GetScreenScale;
	}

	fieldScale = getScreenScale();
	width = min (width, 5);
	Com_sprintf (num, sizeof(num), "%i", value);
	l = (int)strlen(num);
	if (l > width)
	{	// allow squeezing in extra digits
		if (scr_hudsqueezedigits->integer) {
			l = min(l, width+2);
			fieldScale =  (1.0 - ((1.0 - (float)width/(float)l) * 0.5)) * getScreenScale();
		}
		else
			l = width;
	}
	digitWidth = fieldScale * (float)HUD_CHAR_WIDTH;
	digitOffset = width*scaleForScreen(HUD_CHAR_WIDTH) - l * digitWidth;
//	x += 2 + scaleForScreen(HUD_CHAR_WIDTH)*max(width - l, 0);
	x += 2 + digitOffset;
//	flashWidth = (l*digitWidth >  width*scaleForScreen(HUD_CHAR_WIDTH)) ? l*digitWidth : width*scaleForScreen(HUD_CHAR_WIDTH);
//	flash_x = (l>width) ? x : x-digitOffset;
	flashWidth = l * digitWidth;
	flash_x = x;
	Vector4Set (picColor, 1.0f, 1.0f, 1.0f, scr_hudalpha->value);

	ds.y = y;	ds.h = scaleForScreen(ICON_HEIGHT);
	Vector2Copy (vec2_origin, ds.offset);
	Vector4Copy (picColor, ds.color);

	if (flash){
		ds.pic = "field_3";
		ds.x = flash_x;	ds.w = flashWidth;	
		R_DrawPic (&ds);
	}

	ptr = num;
	while (*ptr && l)
	{
		if (*ptr == '-')
			frame = STAT_MINUS;
		else
			frame = *ptr -'0';

		ds.pic = sb_nums[color][frame];
		ds.x = x;	ds.w = digitWidth;	
		R_DrawPic (&ds);
		x += digitWidth;
		ptr++;
		l--;
	}
}


/*
================
CL_ExecuteLayoutString 
================
*/
void CL_ExecuteLayoutString (char *s, qboolean isStatusBar)
{
	int				i, x, y;
	int				value, stat, width, strWidth, index, cs_images, max_images;
	char			*token;
	clientinfo_t	*ci;
	float			(*scaleForScreen)(float in);
	float			(*getScreenScale)(void);
	float			scrLeft, scrWidth;
	int				numLocArgs = 0;
	char			locBase[MAX_TOKEN_CHARS] = {0};
	char			locArgs[MAX_LOCALIZATION_ARGS][MAX_SNIPPET_CHARS] = {0};
	const char		*pLocArgs[MAX_LOCALIZATION_ARGS] = {0};
	char			locStr[MAX_STRING_CHARS];
	qboolean		altColor;

	if (cls.state != ca_active || !cl.refresh_prepped)
		return;

	if (!s[0])
		return;

	// Knightmare- hack for connected to server using old protocol
	// Changed config strings require different parsing
	if ( LegacyProtocol() ) {
		cs_images = OLD_CS_IMAGES;
		max_images = OLD_MAX_IMAGES;
	}
	else {
		cs_images = CS_IMAGES;
		max_images = MAX_IMAGES;
	}

	// Get our scaling functions
	if (isStatusBar) {
		scaleForScreen = SCR_ScaledHud;
		getScreenScale = SCR_GetHudScale;
	}
	else {
		scaleForScreen = SCR_ScaledScreen;
		getScreenScale = SCR_GetScreenScale;
	}

	// Init localization arg pointers
	for (i = 0; i < MAX_LOCALIZATION_ARGS; i++) {
		pLocArgs[i] = locArgs[i];
	}

	SCR_InitHudScale ();
	x = 0;
	y = 0;
	width = 3;

	scrLeft = 0;
	scrWidth = SCREEN_WIDTH;
	SCR_ScaleCoords (&scrLeft, NULL, &scrWidth, NULL, ALIGN_STRETCH);

	while (s)
	{
		token = COM_Parse (&s);
		if ( !strcmp(token, "xl") )
		{
			token = COM_Parse (&s);
		//	x = scaleForScreen(atoi(token));
			x = (int)scrLeft + scaleForScreen(atoi(token));
			continue;
		}
		if ( !strcmp(token, "xr") )
		{
			token = COM_Parse (&s);
		//	x = viddef.width + scaleForScreen(atoi(token));
			x = (int)(scrLeft + scrWidth) + scaleForScreen(atoi(token));
			continue;
		}
		if ( !strcmp(token, "xv") )
		{
			token = COM_Parse (&s);
			x = viddef.width/2 - scaleForScreen(160) + scaleForScreen(atoi(token));
			continue;
		}
		if ( !strcmp(token, "yt") )
		{
			token = COM_Parse (&s);
			y = scaleForScreen(atoi(token));
			continue;
		}
		if ( !strcmp(token, "yb") )
		{
			token = COM_Parse (&s);
			y = viddef.height + scaleForScreen(atoi(token));
			continue;
		}
		if ( !strcmp(token, "yv") )
		{
			token = COM_Parse (&s);
			y = viddef.height/2 - scaleForScreen(120) + scaleForScreen(atoi(token));
			continue;
		}

		if ( !strcmp(token, "pic") )
		{	// draw a pic from a stat number
			token = COM_Parse (&s);
		//	value = cl.frame.playerstate.stats[atoi(token)];
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )	// check bounds on stat
				Com_Error (ERR_DROP, "Bad pic stat index");
			value = cl.frame.playerstate.stats[stat];
			if (value >= max_images) // Knightmare- don't bomb out
			//	Com_Error (ERR_DROP, "Pic >= MAX_IMAGES");
			{
				Com_Printf (S_COLOR_YELLOW"WARNING: Pic >= MAX_IMAGES\n");
				value = max_images-1;
			}
			if (cl.configstrings[cs_images+value]) {
				SCR_DrawLegacyPic (x, y, getScreenScale(), cl.configstrings[cs_images+value], scr_hudalpha->value);
			}
			continue;
		}

		if ( !strcmp(token, "client") )
		{	// draw a deathmatch client block
			int		score, ping, time;

			token = COM_Parse (&s);
			x = viddef.width/2 - scaleForScreen(160) + scaleForScreen(atoi(token));
			token = COM_Parse (&s);
			y = viddef.height/2 - scaleForScreen(120) + scaleForScreen(atoi(token));

			token = COM_Parse (&s);
			value = atoi(token);
			if (value >= MAX_CLIENTS)
				Com_Error (ERR_DROP, "client (%d) >= MAX_CLIENTS", value);
			else if (value < 0)
				Com_Error (ERR_DROP, "client (%d) < 0", value);
			ci = &cl.clientinfo[value];

			token = COM_Parse (&s);
			score = atoi(token);

			token = COM_Parse (&s);
			ping = atoi(token);

			token = COM_Parse (&s);
			time = atoi(token);

			Hud_DrawStringAlt (x+scaleForScreen(32), y, va(S_COLOR_ALT"%s", ci->name), 255, isStatusBar);
			Hud_DrawString (x+scaleForScreen(32), y+scaleForScreen(8),  "Score: ", 255, isStatusBar);
			Hud_DrawStringAlt (x+scaleForScreen(32+7*8), y+scaleForScreen(8),  va(S_COLOR_ALT"%i", score), 255, isStatusBar);
			Hud_DrawString (x+scaleForScreen(32), y+scaleForScreen(16), va("Ping:  %i", ping), 255, isStatusBar);
			Hud_DrawString (x+scaleForScreen(32), y+scaleForScreen(24), va("Time:  %i", time), 255, isStatusBar);

			if ( !ci->icon )
				ci = &cl.baseclientinfo;
			SCR_DrawLegacyPic (x, y, getScreenScale(), ci->iconname, scr_hudalpha->value);
			continue;
		}

		if ( !strcmp(token, "ctf") )
		{	// draw a ctf client block
			int		score, ping;
			char	block[80];

			token = COM_Parse (&s);
			x = viddef.width/2 - scaleForScreen(160) + scaleForScreen(atoi(token));
			token = COM_Parse (&s);
			y = viddef.height/2 - scaleForScreen(120) + scaleForScreen(atoi(token));

			token = COM_Parse (&s);
			value = atoi(token);
			if (value >= MAX_CLIENTS)
				Com_Error (ERR_DROP, "client (%d) >= MAX_CLIENTS", value);
			else if (value < 0)
				Com_Error (ERR_DROP, "client (%d) < 0", value);
			ci = &cl.clientinfo[value];

			token = COM_Parse (&s);
			score = atoi(token);

			token = COM_Parse (&s);
			ping = atoi(token);
			if (ping > 999)
				ping = 999;

			Com_sprintf (block, sizeof(block), "%3d %3d %-12.12s", score, ping, ci->name);

			if (value == cl.playernum)
				Hud_DrawStringAlt (x, y, block, 255, isStatusBar);
			else
				Hud_DrawString (x, y, block, 255, isStatusBar);
			continue;
		}
		
		if ( !strcmp(token, "3tctf") ) // Knightmare- 3Team CTF block
		{	// draw a 3Team CTF client block
			int		score, ping;
			char	block[80];

			token = COM_Parse (&s);
			x = viddef.width/2 - scaleForScreen(160) + scaleForScreen(atoi(token));
			token = COM_Parse (&s);
			y = viddef.height/2 - scaleForScreen(120) + scaleForScreen(atoi(token));

			token = COM_Parse (&s);
			value = atoi(token);
			if (value >= MAX_CLIENTS)
				Com_Error (ERR_DROP, "client (%d) >= MAX_CLIENTS", value);
			else if (value < 0)
				Com_Error (ERR_DROP, "client (%d) < 0", value);
			ci = &cl.clientinfo[value];

			token = COM_Parse (&s);
			score = atoi(token);

			token = COM_Parse (&s);
			ping = atoi(token);
			if (ping > 999)
				ping = 999;
			// double spaced before player name for 2 flag icons
			Com_sprintf (block, sizeof(block), "%3d %3d  %-12.12s", score, ping, ci->name);

			if (value == cl.playernum)
				Hud_DrawStringAlt (x, y, block, 255, isStatusBar);
			else
				Hud_DrawString (x, y, block, 255, isStatusBar);
			continue;
		}

		if ( !strcmp(token, "picn") )
		{	// draw a pic from a name
			token = COM_Parse (&s);
			SCR_DrawLegacyPic (x, y, getScreenScale(), token, scr_hudalpha->value);
			continue;
		}

		if ( !strcmp(token, "num") )
		{	// draw a number
			token = COM_Parse (&s);
			width = atoi(token);
			token = COM_Parse (&s);
		//	value = cl.frame.playerstate.stats[atoi(token)];
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )	// check bounds on stat
				Com_Error (ERR_DROP, "Bad num stat index");
			value = cl.frame.playerstate.stats[stat];
			CL_DrawLayoutField (x, y, 0, width, value, false, isStatusBar);
			continue;
		}

		if ( !strcmp(token, "hnum") )
		{	// health number
			int		color;

			width = 3;
			value = cl.frame.playerstate.stats[STAT_HEALTH];
			if (value > 25)
				color = 0;	// green
			else if (value > 0)
				color = (cl.frame.serverframe>>2) & 1;		// flash
			else
				color = 1;

			CL_DrawLayoutField (x, y, color, width, value, (cl.frame.playerstate.stats[STAT_FLASHES] & 1), isStatusBar);
			continue;
		}

		if ( !strcmp(token, "anum") )
		{	// ammo number
			int		color;

			width = 3;
			value = cl.frame.playerstate.stats[STAT_AMMO];
			if (value > 5)
				color = 0;	// green
			else if (value >= 0)
				color = (cl.frame.serverframe>>2) & 1;		// flash
			else
				continue;	// negative number = don't show

			CL_DrawLayoutField (x, y, color, width, value, (cl.frame.playerstate.stats[STAT_FLASHES] & 4), isStatusBar);
			continue;
		}

		if ( !strcmp(token, "rnum") )
		{	// armor number
			int		color;

			width = 3;
			value = cl.frame.playerstate.stats[STAT_ARMOR];
			if (value < 1)
				continue;

			color = 0;	// green

			CL_DrawLayoutField (x, y, color, width, value, (cl.frame.playerstate.stats[STAT_FLASHES] & 2), isStatusBar);
			continue;
		}


		if ( !strcmp(token, "stat_string") )
		{
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad stat_string stat index");
			index = cl.frame.playerstate.stats[stat];
			if ( (index < 0) || (index > MAX_CONFIGSTRINGS) )
				Com_Error (ERR_DROP, "Bad stat_string configstring index");
			Hud_DrawString (x, y, cl.configstrings[index], 255, isStatusBar);
			continue;
		}

		// Knightmare- added right-aligned stat string
		if ( !strcmp(token, "stat_rstring") )
		{
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad stat_rstring stat index");
			index = cl.frame.playerstate.stats[stat];
			if ( (index < 0) || (index >= MAX_CONFIGSTRINGS) )
				Com_Error (ERR_DROP, "Bad stat_rstring configstring index");
			strWidth = scaleForScreen(stringLen(cl.configstrings[index]) * 8);
			Hud_DrawString (x - strWidth, y, cl.configstrings[index], 255, isStatusBar);
			continue;
		}
		// end Knightmare

		if ( !strcmp(token, "cstring") )
		{
			token = COM_Parse (&s);
			CL_DrawLayoutString (token, x, y, scaleForScreen(320), 0, isStatusBar);
			continue;
		}

		if ( !strcmp(token, "string") )
		{
			token = COM_Parse (&s);
			Hud_DrawString (x, y, token, 255, isStatusBar);
			continue;
		}

		if ( !strcmp(token, "cstring2") )
		{
			token = COM_Parse (&s);
			CL_DrawLayoutString (token, x, y, scaleForScreen(320), 0x80, isStatusBar);
			continue;
		}

		if ( !strcmp(token, "string2") )
		{
			token = COM_Parse (&s);
			Hud_DrawStringAlt (x, y, token, 255, isStatusBar);
			continue;
		}

		// Knightmare- added localized string types
		if ( !strcmp(token, "loc_stat_string") || !strcmp(token, "loc_stat_string2") )
		{
			altColor = (token[strlen(token) - 1] == '2');
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad loc_stat_string stat index");
			index = cl.frame.playerstate.stats[stat];
			if ( (index < 0) || (index > MAX_CONFIGSTRINGS) )
				Com_Error (ERR_DROP, "Bad loc_stat_string configstring index");
			numLocArgs = 0;
			Com_Localize (cl.configstrings[index], true, pLocArgs, numLocArgs, locStr, sizeof(locStr));
			if (altColor)
				Hud_DrawStringAlt (x, y, locStr, 255, isStatusBar);
			else
				Hud_DrawString (x, y, locStr, 255, isStatusBar);
			continue;
		}

		if ( !strcmp(token, "loc_stat_cstring") || !strcmp(token, "loc_stat_cstring2") )
		{
			altColor = (token[strlen(token) - 1] == '2');
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad loc_stat_cstring stat index");
			index = cl.frame.playerstate.stats[stat];
			if ( (index < 0) || (index > MAX_CONFIGSTRINGS) )
				Com_Error (ERR_DROP, "Bad loc_stat_cstring configstring index");
			numLocArgs = 0;
			Com_Localize (cl.configstrings[index], true, pLocArgs, numLocArgs, locStr, sizeof(locStr));
			CL_DrawLayoutString (locStr, x, y, scaleForScreen(320), altColor ? 0x80 : 0, isStatusBar);
			continue;
		}

		if ( !strcmp(token, "loc_stat_rstring") || !strcmp(token, "loc_stat_rstring2") )
		{
			altColor = (token[strlen(token) - 1] == '2');
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad loc_stat_rstring stat index");
			index = cl.frame.playerstate.stats[stat];
			if ( (index < 0) || (index > MAX_CONFIGSTRINGS) )
				Com_Error (ERR_DROP, "Bad loc_stat_rstring configstring index");
			numLocArgs = 0;
			Com_Localize (cl.configstrings[index], true, pLocArgs, numLocArgs, locStr, sizeof(locStr));
			strWidth = scaleForScreen(stringLen(locStr) * 8);
			if (altColor)
				Hud_DrawStringAlt (x - strWidth, y, locStr, 255, isStatusBar);
			else
				Hud_DrawString (x - strWidth, y, locStr, 255, isStatusBar);
			continue;
		}

		if ( !strcmp(token, "loc_string") || !strcmp(token, "loc_string2") )
		{
			altColor = (token[strlen(token) - 1] == '2');
			numLocArgs = atoi(COM_Parse (&s));
			if ( (numLocArgs < 0) || (numLocArgs > MAX_LOCALIZATION_ARGS) )
				Com_Error (ERR_DROP, "Bad loc_string args number");
			token = COM_Parse (&s);
			Q_strncpyz (locBase, sizeof(locBase), token);
			for (i = 0; i < numLocArgs; i++) {
				token = COM_Parse (&s);
				Q_strncpyz (locArgs[i], sizeof(locArgs[i]), token);
			}
			Com_Localize (locBase, true, pLocArgs, numLocArgs, locStr, sizeof(locStr));
			if (altColor)
				Hud_DrawStringAlt (x, y, locStr, 255, isStatusBar);
			else
				Hud_DrawString (x, y, locStr, 255, isStatusBar);
			continue;
		}

		if ( !strcmp(token, "loc_cstring") || !strcmp(token, "loc_cstring2") )
		{
			altColor = (token[strlen(token) - 1] == '2');
			numLocArgs = atoi(COM_Parse (&s));
			if ( (numLocArgs < 0) || (numLocArgs > MAX_LOCALIZATION_ARGS) )
				Com_Error (ERR_DROP, "Bad loc_cstring args number");
			token = COM_Parse (&s);
			Q_strncpyz (locBase, sizeof(locBase), token);
			for (i = 0; i < numLocArgs; i++) {
				token = COM_Parse (&s);
				Q_strncpyz (locArgs[i], sizeof(locArgs[i]), token);
			}
			Com_Localize (locBase, true, pLocArgs, numLocArgs, locStr, sizeof(locStr));
			CL_DrawLayoutString (locStr, x, y, scaleForScreen(320), altColor ? 0x80 : 0, isStatusBar);
			continue;
		}

		if ( !strcmp(token, "loc_rstring") || !strcmp(token, "loc_rstring2") )
		{
			altColor = (token[strlen(token) - 1] == '2');
			numLocArgs = atoi(COM_Parse (&s));
			if ( (numLocArgs < 0) || (numLocArgs > MAX_LOCALIZATION_ARGS) )
				Com_Error (ERR_DROP, "Bad loc_rstring args number");
			token = COM_Parse (&s);
			Q_strncpyz (locBase, sizeof(locBase), token);
			for (i = 0; i < numLocArgs; i++) {
				token = COM_Parse (&s);
				Q_strncpyz (locArgs[i], sizeof(locArgs[i]), token);
			}
			Com_Localize (locBase, true, pLocArgs, numLocArgs, locStr, sizeof(locStr));
			strWidth = scaleForScreen(stringLen(locStr) * 8);
			if (altColor)
				Hud_DrawStringAlt (x - strWidth, y, locStr, 255, isStatusBar);
			else
				Hud_DrawString (x - strWidth, y, locStr, 255, isStatusBar);
			continue;
		}

		// Knightmare- added table layouts
		if ( !strcmp(token, "start_table") )
		{
			int		numColumns;

			token = COM_Parse (&s);
			numColumns = atoi(token);
			if ( (numColumns < 1) || (numColumns >= MAX_HUD_TABLE_COLUMNS) )
				Com_Error (ERR_DROP, "Bad start_table numColumns");

			hud_table.numColumns = numColumns;
			hud_table.numRows = 1;
			for (i = 0; i < numColumns; i++)
				hud_table.columnWidths[i] = 0;

			numLocArgs = 0;
			for (i = 0; i < numColumns; i++) {
				token = COM_Parse (&s);
				Com_Localize (token, true, pLocArgs, numLocArgs, locStr, sizeof(locStr));
				Q_strncpyz (hud_table.tableRows[0].tableCells[i].text, sizeof(hud_table.tableRows[0].tableCells[i].text), locStr);
				hud_table.columnWidths[i] = max(stringLen(hud_table.tableRows[0].tableCells[i].text), 0);
			}
		}

		if ( !strcmp(token, "table_row") )
		{
			int				numColumns;
			hudTableRow_t	*tableRow = NULL;

			token = COM_Parse (&s);
			numColumns = atoi(token);
			if ( (numColumns < 0) || (numColumns > hud_table.numColumns) )
				Com_Error (ERR_DROP, "Bad table_row numColumns");
			if (hud_table.numRows >= MAX_HUD_TABLE_ROWS)
				Com_Error (ERR_DROP, "table_row: too many rows");

			tableRow = &hud_table.tableRows[hud_table.numRows];
			for (i = 0; i < numColumns; i++) {
				token = COM_Parse (&s);
				Q_strncpyz (tableRow->tableCells[i].text, sizeof(tableRow->tableCells[i].text), token);
				hud_table.columnWidths[i] = max(hud_table.columnWidths[i], stringLen(tableRow->tableCells[i].text));
			}
			for (i = numColumns; i < hud_table.numColumns; i++) {
				tableRow->tableCells[i].text[0] = '\0';
			}
			hud_table.numRows++;
		}

		if ( !strcmp(token, "draw_table") )
		{
			int		tableWidth = 0, tableHeight = 0;

			for (i = 0; i < hud_table.numColumns; i++) {
				if (i != 0)
					tableWidth++;	// add space between columns
				tableWidth += hud_table.columnWidths[i];
			}
			tableHeight = hud_table.numRows;
			Hud_DrawTable (x, y, tableWidth, tableHeight, 255, isStatusBar);
		}

		// Knightmare- added boss health bars
		if ( !strcmp(token, "health_bars") )
		{
			int		statHealthBarActive, statHealthBar[2];
			int		healthBarValue[MAX_CLIENT_HEALTHBARS];
			short	barsActive, *statSlot = NULL;
			float	barWidth, barHeight, barIndent, barX, barY, barPercent;
			color_t	barColor;

			token = COM_Parse (&s);
			statHealthBarActive = atoi(token);
			if ( (statHealthBarActive < 0) || (statHealthBarActive >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad health_bars stat index");
			for (i = 0; i < 2; i++) {
				token = COM_Parse (&s);
				statHealthBar[i] = atoi(token);
				if ( (statHealthBar[i] < 0) || (statHealthBar[i] >= MAX_STATS) )
					Com_Error (ERR_DROP, "Bad  health_bars stat index");
			}

			// Calc position and draw bars
			barsActive = cl.frame.playerstate.stats[statHealthBarActive];
			barWidth = scaleForScreen(240);
			barHeight = (barsActive & 12) ? scaleForScreen(6) :  scaleForScreen(12);
			barIndent = (barsActive & 12) ? scaleForScreen(1) : scaleForScreen(2);
			barX = viddef.width / 2 - (barWidth * 0.5f);
			barY = y;
			for (i = 0; i < MAX_CLIENT_HEALTHBARS; i++)
			{
				if ( !(barsActive & (1 << i)) )
					continue;

				statSlot = (i < 2) ? &cl.frame.playerstate.stats[statHealthBar[0]] : &cl.frame.playerstate.stats[statHealthBar[1]];
				healthBarValue[i] = ((i % 2) != 0) ? (*statSlot & 0xFF00) >> 8 : *statSlot & 0x00FF;
				barPercent = (float)healthBarValue[i] / 255.0f;
				// Upper 8 bits of control stat sets alt color
				if (barsActive & (1 << (i + 8)))
					Vector4Set (barColor, 0, 0, 255, 255);
				else
					Vector4Set (barColor, 255, 0, 0, 255);

				// Draw bar title
				if ( cl.healthBarNames[i] ) {
					Hud_DrawString (viddef.width / 2 - (stringLen(cl.healthBarNames[i]) * scaleForScreen(8) / 2), barY, cl.healthBarNames[i], 255, isStatusBar);
					barY += scaleForScreen(8);
				}
				// Draw bar
				R_DrawFill (barX, barY, barWidth, barHeight, 255, 255, 255, 90);
				if (barPercent > 0)
					R_DrawFill (barX + barIndent, barY + barIndent, (barWidth - (2 * barIndent)) * barPercent, barHeight - (2 * barIndent),
								barColor[0], barColor[1], barColor[2], barColor[3]);

				// Increment height
				barY += (barHeight + barIndent);
			}
		}
		// end Knightmare

		if ( !strcmp(token, "if") )
		{	// draw a number
			token = COM_Parse (&s);
		//	value = cl.frame.playerstate.stats[atoi(token)];
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad if stat index");
			value = cl.frame.playerstate.stats[stat];
			if (!value)
			{	// skip to endif
				while (s && strcmp(token, "endif") )
				{
					token = COM_Parse (&s);
				}
			}

			continue;
		}

		// ifeq <stat> <value>
		// ifbit <stat> <value>

		// Knightmare- added more commands
		if ( !strcmp(token, "ifeq") )
		{
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad ifeq stat index");
			token = COM_Parse (&s);
			value = atoi(token);
			if (cl.frame.playerstate.stats[stat] != value)
			{	// skip to endif
				while (s && strcmp(token, "endif") )
				{
					token = COM_Parse (&s);
				}			
			}

			continue;
		}

		if ( !strcmp(token, "ifneq") )
		{
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad ifneq stat index");
			token = COM_Parse (&s);
			value = atoi(token);
			if (cl.frame.playerstate.stats[stat] == value)
			{	// skip to endif
				while (s && strcmp(token, "endif") )
				{
					token = COM_Parse (&s);
				}			
			}

			continue;
		}

		if ( !strcmp(token, "ifgt") )
		{
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad ifgt stat index");
			token = COM_Parse (&s);
			value = atoi(token);
			if (cl.frame.playerstate.stats[stat] <= value)
			{	// skip to endif
				while (s && strcmp(token, "endif") )
				{
					token = COM_Parse (&s);
				}			
			}

			continue;
		}

		if ( !strcmp(token, "ifge") )
		{
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad ifge stat index");
			token = COM_Parse (&s);
			value = atoi(token);
			if (cl.frame.playerstate.stats[stat] < value)
			{	// skip to endif
				while (s && strcmp(token, "endif") )
				{
					token = COM_Parse (&s);
				}			
			}

			continue;
		}

		if ( !strcmp(token, "iflt") )
		{
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad iflt stat index");
			token = COM_Parse (&s);
			value = atoi(token);
			if (cl.frame.playerstate.stats[stat] >= value)
			{	// skip to endif
				while (s && strcmp(token, "endif") )
				{
					token = COM_Parse (&s);
				}			
			}

			continue;
		}

		if ( !strcmp(token, "ifle") )
		{
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad ifle stat index");
			token = COM_Parse (&s);
			value = atoi(token);
			if (cl.frame.playerstate.stats[stat] > value)
			{	// skip to endif
				while (s && strcmp(token, "endif") )
				{
					token = COM_Parse (&s);
				}			
			}

			continue;
		}

		if ( !strcmp(token, "ifbit") )
		{
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad ifbit stat index");
			token = COM_Parse (&s);
			value = atoi(token);
			if (value < 1 || value > 16)
				Com_Error (ERR_DROP, "Bad ifbit bit value");
			if ( !(cl.frame.playerstate.stats[stat] & (1<<(value-1))) )
			{	// skip to endif
				while (s && strcmp(token, "endif") )
				{
					token = COM_Parse (&s);
				}			
			}

			continue;
		}

		if ( !strcmp(token, "ifnbit") )
		{
			token = COM_Parse (&s);
			stat = atoi(token);
			if ( (stat < 0) || (stat >= MAX_STATS) )
				Com_Error (ERR_DROP, "Bad ifnbit stat index");
			token = COM_Parse (&s);
			value = atoi(token);
			if (value < 1 || value > 16)
				Com_Error (ERR_DROP, "Bad ifnbit bit value");
			if ( cl.frame.playerstate.stats[stat] & (1<<(value-1)) )
			{	// skip to endif
				while (s && strcmp(token, "endif") )
				{
					token = COM_Parse (&s);
				}			
			}

			continue;
		}

		// Knightmare- Kex addition, uses serverframe
		if ( !strcmp(token, "ifgef") )
		{
			token = COM_Parse (&s);
			value = atoi(token);
			if ( cl.frame.serverframe < value )	
			{	// skip to endif
				while (s && strcmp(token, "endif") )
				{
					token = COM_Parse (&s);
				}
			}

			continue;
		}
		// end Knightmare
	}
}

//=======================================================

/*
================
CL_DrawStatus

The status bar is a small layout program that
is based on the stats array.
================
*/
void CL_DrawStatus (void)
{
	if ( Hud_ScriptIsLoaded() )
	{
		Hud_DrawHud ();
		return;
	}
	CL_ExecuteLayoutString (cl.configstrings[CS_STATUSBAR], true);
}


/*
================
CL_DrawLayout

================
*/
#define	STAT_LAYOUTS		13

void CL_DrawLayout (void)
{
	qboolean isStatusBar = false;

	if (!cl.frame.playerstate.stats[STAT_LAYOUTS])
		return;

	// Special hack for visor HUD addition in Zaero
	if ( strncmp(cl.layout, "xv 26 yb -75 string \"Tracking ", 30) == 0 )
	{	// This particular layout is an extension to the HUD,
		// so skip it if scr_hidehud is set
		if ( scr_hidehud )
			return;
		isStatusBar = true;
	}

	CL_ExecuteLayoutString (cl.layout, isStatusBar);
}

/*
===============================================================

INVENTORY CODE

===============================================================
*/

/*
================
CL_ParseInventory
================
*/
void CL_ParseInventory (void)
{
	int		i, max_items;

	// Knightmare- hack for connected to server using old protocol
	// Changed config strings require different parsing
	if ( LegacyProtocol() )
		max_items = OLD_MAX_ITEMS;
	else
		max_items = MAX_ITEMS;

	for (i = 0; i < max_items; i++)
		cl.inventory[i] = MSG_ReadShort (&net_message);
}


/*
================
CL_DrawInventory
================
*/
#define	INVEN_DISPLAY_ITEMS	17

void CL_DrawInventory (void)
{
	int		i, j, x, y;
	int		num, selected_num, item;
	int		selected, top, cs_items, max_items;
	int		index[MAX_ITEMS];
	char	string[1024], binding[1024];
	char	*bind;

	// Knightmare- hack for connected to server using old protocol
	// Changed config strings require different parsing
	if ( LegacyProtocol() ) {
		cs_items = OLD_CS_ITEMS;
		max_items = OLD_MAX_ITEMS;
	}
	else {
		cs_items = CS_ITEMS;
		max_items = MAX_ITEMS;
	}

	selected = cl.frame.playerstate.stats[STAT_SELECTED_ITEM];

	num = 0;
	selected_num = 0;
	for (i=0; i<max_items; i++)
	{
		if (i == selected)
			selected_num = num;
		if (cl.inventory[i])
		{
			index[num] = i;
			num++;
		}
	}

	// determine scroll point
	top = selected_num - INVEN_DISPLAY_ITEMS/2;
	if (num - top < INVEN_DISPLAY_ITEMS)
		top = num - INVEN_DISPLAY_ITEMS;
	if (top < 0)
		top = 0;

//	x = viddef.width/2 - SCR_ScaledHud(128);
//	y = viddef.height/2 - SCR_ScaledHud(116);
	x = SCREEN_WIDTH/2 - 128;
	y = SCREEN_HEIGHT/2 - 116;

//	SCR_DrawScaledPic (x, y, SCR_GetScreenScale(), false, false, "inventory", scr_hudalpha->value);
//	x += SCR_ScaledHud(24);
//	y += SCR_ScaledHud(20);
//	Hud_DrawString (x, y, S_COLOR_BOLD"hotkey ### item", 255);
//	y += SCR_ScaledHud(8);
//	Hud_DrawString (x, y, S_COLOR_BOLD"------ --- ----", 255);
//	x += SCR_ScaledHud(16);
//	y += SCR_ScaledHud(8);
	SCR_DrawPic (x, y, 256, 192, ALIGN_CENTER, false, "inventory", scr_hudalpha->value);
	x += 24;
	y += 20;
	SCR_DrawString (x, y, 8, ALIGN_CENTER, S_COLOR_WHITE"hotkey ### item", FONT_SCREEN, 255);
	y += 8;
	SCR_DrawString (x, y, 8, ALIGN_CENTER, S_COLOR_WHITE"------ --- ----", FONT_SCREEN, 255);
	x += 16;
	y += 8;

	for (i=top; i<num && i < top+INVEN_DISPLAY_ITEMS; i++)
	{
		item = index[i];
		// search for a binding
		Com_sprintf (binding, sizeof(binding), "use %s", cl.configstrings[cs_items+item]);
		bind = "";
		for (j=0; j<256; j++)
			if (keybindings[j] && !Q_stricmp (keybindings[j], binding))
			{
				bind = Key_KeynumToString(j);
				break;
			}

		if (item != selected)
		{
			Com_sprintf (string, sizeof(string), " "S_COLOR_ALT"%3s %3i %7s", bind, cl.inventory[item],
				cl.configstrings[cs_items+item] );
		}
		else	// draw a blinky cursor by the selected item
		{
			Com_sprintf (string, sizeof(string), S_COLOR_WHITE">"S_COLOR_ITALIC"%3s %3i %7s", bind, cl.inventory[item],
				cl.configstrings[cs_items+item] );
		}

	//	Hud_DrawString (x, y, string, 255);
	//	y += SCR_ScaledHud(8);
		SCR_DrawString (x, y, 8, ALIGN_CENTER, string, FONT_SCREEN, 255);
		y += 8;
	}
}
