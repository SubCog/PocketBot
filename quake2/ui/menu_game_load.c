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

// menu_game_load.c -- the single load menu

#include "../client/client.h"
#include "ui_local.h"

/*
=============================================================================

LOADGAME MENU

=============================================================================
*/

static menuFramework_s	s_loadgame_menu;
static menuImage_s		s_loadgame_banner;
static menuListBox_s	s_loadgame_gamelist;
static menuListBox_s	s_loadgame_autosavelist;
static menuAction_s		s_loadgame_swaplist_action;
static menuAction_s		s_loadgame_load_action;
static menuImage_s		s_loadgame_saveshot;
static menuAction_s		s_loadgame_back_action;

#define		LIST_SAVEGAMES	0
#define		LIST_AUTOSAVES	1

static int				s_loadgame_current_list = LIST_SAVEGAMES;
//extern	char *scr_load_saveshot;
//char ui_loadshotname[MAX_QPATH];

//=========================================================

void M_LoadGame_UpdateSaveshot (void)
{
	ui_savetype_t	saveType;
	int				index;

	if (s_loadgame_current_list == LIST_SAVEGAMES) {
		saveType = ui_st_manual;
		index = s_loadgame_gamelist.curValue;
	}
	else {	// if (s_loadgame_current_list == LIST_AUTOSAVES)
		saveType = ui_st_autosave;
		index = s_loadgame_autosavelist.curValue;
	}

	s_loadgame_saveshot.imageName = UI_UpdateSaveshot (saveType, index);

	// update saveshot aspect in case video mode was changed while menu is open
	s_loadgame_saveshot.aspectRatio = UI_UpdateSaveshotAspect (saveType, index);
	UI_UpdateMenuItemCoords (&s_loadgame_saveshot);
}

void M_LoadGame_ShowHideLists (void)
{
	if (s_loadgame_current_list == LIST_SAVEGAMES) {
		s_loadgame_gamelist.generic.isHidden			= false;
		s_loadgame_autosavelist.generic.isHidden		= true;
		s_loadgame_swaplist_action.generic.name			= "Show Autosaves...";
		s_loadgame_swaplist_action.generic.statusbar	= "shows the autosave list";
	}
	else {	// if (s_loadgame_current_list == LIST_AUTOSAVES)
		s_loadgame_gamelist.generic.isHidden			= true;
		s_loadgame_autosavelist.generic.isHidden		= false;
		s_loadgame_swaplist_action.generic.name			= "Show Savegames...";
		s_loadgame_swaplist_action.generic.statusbar	= "shows the savegame list";
	}
}

//=========================================================

void M_LoadGame_SetListFunc (void *self)
{
	s_loadgame_current_list = LIST_SAVEGAMES;
	M_LoadGame_ShowHideLists ();
}

void M_LoadGameListCallback (void *self)
{
	M_LoadGame_UpdateSaveshot ();
}

void M_LoadGameSwapListCallback (void *self)
{
	if (s_loadgame_current_list == LIST_SAVEGAMES)
		s_loadgame_current_list = LIST_AUTOSAVES;
	else	// if (s_loadgame_current_list == LIST_AUTOSAVES)
		s_loadgame_current_list = LIST_SAVEGAMES;

	M_LoadGame_ShowHideLists ();
	M_LoadGame_UpdateSaveshot ();
}

void M_LoadGameCallback (void *self)
{
	if ( !s_loadgame_gamelist.generic.isHidden )
	{
		// check index
		if ( (s_loadgame_gamelist.curValue < 0) || (s_loadgame_gamelist.curValue >= UI_MAX_SAVEGAMES) )
			return;

		UI_LoadGame (ui_st_manual, s_loadgame_gamelist.curValue);
	}
	else
	{
		// check index
		if ( (s_loadgame_autosavelist.curValue < 0) || (s_loadgame_autosavelist.curValue >= UI_MAX_AUTOSAVES) )
			return;

		UI_LoadGame (ui_st_autosave, s_loadgame_autosavelist.curValue);
	}
}

//=======================================================================

void Menu_LoadGame_Init (void)
{
	int		x, y;

	UI_UpdateSavegameData ();	// update savestrings and levelshots

	// menu.x = 80, menu.y = 162
	x = SCREEN_WIDTH*0.5 - 270;		// was - 240
	y = SCREEN_HEIGHT*0.5 - 78;		// was - 68

	s_loadgame_menu.x			= 0;
	s_loadgame_menu.y			= 0;
	s_loadgame_menu.nitems		= 0;
	s_loadgame_menu.isPopup		= false;
	s_loadgame_menu.background	= NULL;
	s_loadgame_menu.drawFunc	= UI_DefaultMenuDraw;
	s_loadgame_menu.keyFunc		= UI_DefaultMenuKey;
	s_loadgame_menu.canOpenFunc	= NULL;
	s_loadgame_menu.onOpenFunc	= M_LoadGame_SetListFunc;

	s_loadgame_banner.generic.type		= MTYPE_IMAGE;
	s_loadgame_banner.generic.x			= 0;
	s_loadgame_banner.generic.y			= 9*MENU_LINE_SIZE;
	s_loadgame_banner.width				= 275;
	s_loadgame_banner.height			= 32;
	s_loadgame_banner.imageName			= "/pics/m_banner_load_game.pcx";
	s_loadgame_banner.alpha				= 255;
	s_loadgame_banner.border			= 0;
	s_loadgame_banner.hCentered			= true;
	s_loadgame_banner.vCentered			= false;
	s_loadgame_banner.useAspectRatio	= false;
	s_loadgame_banner.generic.isHidden	= false;

	s_loadgame_gamelist.generic.type		= MTYPE_LISTBOX;
	s_loadgame_gamelist.generic.name		= "";
	s_loadgame_gamelist.generic.header		= "";
	s_loadgame_gamelist.generic.flags		= QMF_NOLOOP;
	s_loadgame_gamelist.generic.x			= x - 4*MENU_FONT_SIZE;
	s_loadgame_gamelist.generic.y			= y;
	s_loadgame_gamelist.itemNames			= ui_loadgame_names;
	s_loadgame_gamelist.itemWidth			= 33;	// was 34
	s_loadgame_gamelist.itemHeight			= 2;	// was 1
	s_loadgame_gamelist.items_y				= 11;	// was 21
	s_loadgame_gamelist.itemSpacing			= 0;
	s_loadgame_gamelist.itemTextSize		= 8;
	s_loadgame_gamelist.border				= 2;
	s_loadgame_gamelist.borderColor[0]		= 60;
	s_loadgame_gamelist.borderColor[1]		= 60;
	s_loadgame_gamelist.borderColor[2]		= 60;
	s_loadgame_gamelist.borderColor[3]		= 255;
	s_loadgame_gamelist.backColor[0]		= 0;
	s_loadgame_gamelist.backColor[1]		= 0;
	s_loadgame_gamelist.backColor[2]		= 0;
	s_loadgame_gamelist.backColor[3]		= 192;
	s_loadgame_gamelist.altBackColor[0]		= 10;
	s_loadgame_gamelist.altBackColor[1]		= 10;
	s_loadgame_gamelist.altBackColor[2]		= 10;
	s_loadgame_gamelist.altBackColor[3]		= 192;
	s_loadgame_gamelist.generic.callback	= M_LoadGameListCallback;
	s_loadgame_gamelist.generic.dblClkCallback = M_LoadGameCallback;
	s_loadgame_gamelist.generic.statusbar	= "select a game and click Load";
	s_loadgame_gamelist.curValue			= 0;

	s_loadgame_autosavelist.generic.type		= MTYPE_LISTBOX;
	s_loadgame_autosavelist.generic.name		= "";
	s_loadgame_autosavelist.generic.header		= "";
	s_loadgame_autosavelist.generic.flags		= QMF_NOLOOP;
	s_loadgame_autosavelist.generic.x			= x - 4*MENU_FONT_SIZE;
	s_loadgame_autosavelist.generic.y			= y;
	s_loadgame_autosavelist.itemNames			= ui_autosave_names;
	s_loadgame_autosavelist.itemWidth			= 33;	// was 34
	s_loadgame_autosavelist.itemHeight			= 2;	// was 1
	s_loadgame_autosavelist.items_y				= 11;	// was 21
	s_loadgame_autosavelist.itemSpacing			= 0;
	s_loadgame_autosavelist.itemTextSize		= 8;
	s_loadgame_autosavelist.border				= 2;
	s_loadgame_autosavelist.borderColor[0]		= 60;
	s_loadgame_autosavelist.borderColor[1]		= 60;
	s_loadgame_autosavelist.borderColor[2]		= 60;
	s_loadgame_autosavelist.borderColor[3]		= 255;
	s_loadgame_autosavelist.backColor[0]		= 0;
	s_loadgame_autosavelist.backColor[1]		= 0;
	s_loadgame_autosavelist.backColor[2]		= 0;
	s_loadgame_autosavelist.backColor[3]		= 192;
	s_loadgame_autosavelist.altBackColor[0]		= 10;
	s_loadgame_autosavelist.altBackColor[1]		= 10;
	s_loadgame_autosavelist.altBackColor[2]		= 10;
	s_loadgame_autosavelist.altBackColor[3]		= 192;
	s_loadgame_autosavelist.generic.callback	= M_LoadGameListCallback;
	s_loadgame_autosavelist.generic.dblClkCallback = M_LoadGameCallback;
	s_loadgame_autosavelist.generic.statusbar	= "select a game and click Load";
	s_loadgame_autosavelist.curValue			= 0;

//	x = SCREEN_WIDTH/2+46, y = SCREEN_HEIGHT/2-68, w = 240, h = 180
	s_loadgame_saveshot.generic.type		= MTYPE_IMAGE;
	s_loadgame_saveshot.generic.x			= x + 278; // was x + 286
	s_loadgame_saveshot.generic.y			= y;
//	s_loadgame_saveshot.generic.scrAlign	= ALIGN_STRETCH;
	s_loadgame_saveshot.width				= 240;
	s_loadgame_saveshot.height				= 180;
	s_loadgame_saveshot.aspectRatio			= UI_UpdateSaveshotAspect (ui_st_manual, s_loadgame_gamelist.curValue);
	s_loadgame_saveshot.imageName			= UI_UpdateSaveshot (ui_st_manual, s_loadgame_gamelist.curValue);
	s_loadgame_saveshot.alpha				= 255;
	s_loadgame_saveshot.border				= 2;
	s_loadgame_saveshot.borderColor[0]		= 60;
	s_loadgame_saveshot.borderColor[1]		= 60;
	s_loadgame_saveshot.borderColor[2]		= 60;
	s_loadgame_saveshot.borderColor[3]		= 255;
	s_loadgame_saveshot.hCentered			= false;
	s_loadgame_saveshot.vCentered			= false;
	s_loadgame_saveshot.useAspectRatio		= true;
	s_loadgame_saveshot.generic.isHidden	= false;

	s_loadgame_swaplist_action.generic.type			= MTYPE_ACTION;
	s_loadgame_swaplist_action.generic.name			= "Show Autosaves...";
	s_loadgame_swaplist_action.generic.textSize		= 10;
	s_loadgame_swaplist_action.generic.flags		= QMF_LEFT_JUSTIFY;
	s_loadgame_swaplist_action.generic.x			= x + 310;
	s_loadgame_swaplist_action.generic.y			= y + 20.5*MENU_LINE_SIZE;
	s_loadgame_swaplist_action.generic.callback		= M_LoadGameSwapListCallback;
	s_loadgame_swaplist_action.generic.statusbar	= "shows the autosave list";

	s_loadgame_load_action.generic.type				= MTYPE_ACTION;
	s_loadgame_load_action.generic.name				= "Load";
	s_loadgame_load_action.generic.textSize			= 10;
	s_loadgame_load_action.generic.flags			= QMF_LEFT_JUSTIFY;
	s_loadgame_load_action.generic.x				= x;
	s_loadgame_load_action.generic.y				= y += 23*MENU_LINE_SIZE;
	s_loadgame_load_action.generic.callback			= M_LoadGameCallback;
	s_loadgame_load_action.generic.statusbar		= "click to load selected game";

	s_loadgame_back_action.generic.type				= MTYPE_ACTION;
	s_loadgame_back_action.generic.name				= "Back";
	s_loadgame_back_action.generic.textSize			= 10;
	s_loadgame_back_action.generic.flags			= QMF_LEFT_JUSTIFY;
	s_loadgame_back_action.generic.x				= x;
	s_loadgame_back_action.generic.y				= y += 4*MENU_LINE_SIZE;
	s_loadgame_back_action.generic.callback			= UI_BackMenu;

	UI_AddMenuItem (&s_loadgame_menu, &s_loadgame_banner);
	UI_AddMenuItem (&s_loadgame_menu, &s_loadgame_gamelist);
	UI_AddMenuItem (&s_loadgame_menu, &s_loadgame_autosavelist);
	UI_AddMenuItem (&s_loadgame_menu, &s_loadgame_saveshot);
	UI_AddMenuItem (&s_loadgame_menu, &s_loadgame_swaplist_action);
	UI_AddMenuItem (&s_loadgame_menu, &s_loadgame_load_action);
	UI_AddMenuItem (&s_loadgame_menu, &s_loadgame_back_action);
}


void Menu_LoadGame_f (void)
{
	Menu_LoadGame_Init ();
	UI_PushMenu (&s_loadgame_menu);
}
