/*
===========================================================================

Unvanquished GPL Source Code
Copyright (C) 2012 Unvanquished Developers

This file is part of the Unvanquished GPL Source Code (Unvanquished Source Code).
Adapted for Smokin' Guns in 2026: SG menu list, no Unvanquished HUD groups,
key catcher shared with SG's 1.1 UI layer.

Unvanquished Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Unvanquished Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Unvanquished Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Unvanquished Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following the
terms and conditions of the GNU General Public License which accompanied the Unvanquished
Source Code.  If not, please request a copy in writing from id Software at the address
below.

If you have questions concerning this license or the applicable additional terms, you
may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville,
Maryland 20850 USA.

===========================================================================
*/

#include "common/Common.h"
#include "common/FileSystem.h"
#include "cg_local.h"

rocketInfo_t rocketInfo = {};

Cvar::Cvar<std::string> rocket_menuFile("rocket_menuFile", "VFS path of config file for menus", Cvar::CHEAT, "ui/rocket.txt");
Cvar::Cvar<std::string> rocket_hudFile("rocket_hudFile", "VFS path of config file for HUD", Cvar::CHEAT, "ui/rockethud.txt");

Cvar::Cvar<int> cg_consoleLatency("cg_consoleLatency", "how long chat messages appear (milliseconds)", Cvar::NONE, 3000);
Cvar::Cvar<std::string> cg_sayCommand("cg_sayCommand", "instead of talking, chat field does this command?", Cvar::NONE, "");

static connstate_t oldConnState;

// Engine catchers the RmlUi menus want (KEYCATCH_UI_KEY / KEYCATCH_UI_MOUSE).
// SG's 1.1 UI layer (chat field, HUD menus) sets the same engine bits through
// UpdateEngineCatchers, so the two are merged there.
static int rocketCatchers;

int CG_Rocket_EngineCatchers()
{
	return rocketCatchers;
}

void CG_SetKeyCatcher( int catcher )
{
	rocketCatchers = catcher & ( KEYCATCH_UI_KEY | KEYCATCH_UI_MOUSE );
	rocketInfo.keyCatcher = catcher;
	Rocket_SetActiveContext( catcher );
	UpdateEngineCatchers();
}

// SG decides when the scoreboard shows (CG_DrawScoreboard): held +scores,
// death and intermission.
void CG_Rocket_ShowScoreboard( bool show )
{
	if ( show != rocketInfo.scoreboardShowing )
	{
		rocketInfo.scoreboardShowing = show;
		Rocket_ShowScoreboard( "scoreboard", show );
	}
}

bool CG_Rocket_MenuWantsInput()
{
	return ( rocketCatchers & KEYCATCH_UI_KEY ) != 0;
}

// Escape with no menu open: the Smokin' Guns pause menu in game, the main
// menu otherwise. Inside a menu, the menu handles Escape itself.
void CG_Rocket_ToggleInGameMenu()
{
	if ( rocketInfo.cstate.connState < connstate_t::CA_ACTIVE )
	{
		Rocket_DocumentAction( rocketInfo.menu[ ROCKETMENU_MAIN ].id, "open" );
		return;
	}

	Rocket_DocumentAction( rocketInfo.menu[ ROCKETMENU_INGAME_MENU ].id, "open" );
}

void CG_Rocket_Init( const WindowConfig& windowConfig )
{
	const char *token, *text_p;
	char text[ 20000 ];

	oldConnState = connstate_t::CA_UNINITIALIZED;
	cgs.glconfig = windowConfig;
	rocketInfo.keyCatcher = trap_Key_GetCatcher();

	// Init Rocket
	Rocket_Init();

	// Initialize data sources...
	CG_Rocket_RegisterDataSources();
	CG_Rocket_RegisterDataFormatters();

	// Register elements
	CG_Rocket_RegisterElements();

	// Preload all the menu files...
	std::string content = FS::PakPath::ReadFile( rocket_menuFile.Get() );

	text_p = content.c_str();

	// Parse files to load...
	while ( 1 )
	{
		token = COM_Parse2( &text_p );

		// Closing bracket. EOF
		if ( !*token || *token == '}' )
		{
			break;
		}

		// Ignore opening bracket
		if ( *token == '{' )
		{
			continue;
		}

		// Set the cursor
		// TODO: Use the RmlUi cursor mechanism to allow per-cursor stuff...
		if ( !Q_stricmp( token, "cursor" ) )
		{
			token = COM_Parse2( &text_p );


			continue;
		}

		if ( !Q_stricmp( token, "main" ) )
		{
			int i;

			token = COM_Parse2( &text_p );

			if ( *token != '{' )
			{
				Sys::Drop( "Error parsing %s. Expecting \"{\" but found \"%c\".", rocket_menuFile.Get(), *token );
			}

			for ( i = 0; i < ROCKETMENU_NUM_TYPES; ++i )
			{
				token = COM_Parse2( &text_p );

				if ( !*token )
				{
					Sys::Drop( "Error parsing %s. Unexpected end of file. Expecting path to RML menu.", rocket_menuFile.Get() );
				}

				rocketInfo.menu[ i ].path = BG_strdup( token );
				Rocket_LoadDocument( token );

				token = COM_Parse2( &text_p );

				if ( !*token )
				{
					Sys::Drop( "Error parsing %s. Unexpected end of file. Expecting RML document id.", rocket_menuFile.Get() );
				}

				rocketInfo.menu[ i ].id = BG_strdup( token );

				token = COM_ParseExt2( &text_p, false );

				if ( !*token )
				{
					rocketInfo.menu[ i ].passthrough = false;
				}
				else if ( Str::IsIEqual( token, "passthrough" ) )
				{
					rocketInfo.menu[ i ].passthrough = true;
				}
				else
				{
					Sys::Drop( "Error parsing %s. Unexpected token '%s', expected 'passthrough' or end of line",
						rocket_menuFile.Get(), token );
				}
			}

			token = COM_Parse2( &text_p );

			if ( *token != '}' )
			{
				Sys::Drop( "Error parsing %s. Expecting \"}\" but found \"%c\".", rocket_menuFile.Get(), *token );
			}

			while ( *token && *token != '}' )
			{
				token = COM_Parse2( &text_p );

				if ( !*token )
				{
					Sys::Drop( "Error parsing %s. Unexpected end of file. Expecting RML document.", rocket_menuFile.Get() );
				}

				Rocket_LoadDocument( token );
			}

			continue;
		}

		if ( !Q_stricmp( token, "misc" ) )
		{
			token = COM_Parse2( &text_p );

			if ( *token != '{' )
			{
				Sys::Drop( "Error parsing %s. Expecting \"{\" but found \"%c\".", rocket_menuFile.Get(), *token );
			}

			while ( 1 )
			{
				token = COM_Parse2( &text_p );

				if ( *token == '}' )
				{
					break;
				}

				if ( !*token )
				{
					Sys::Drop( "Error parsing %s. Unexpected end of file. Expecting closing '}'.", rocket_menuFile.Get() );
				}

				// Skip non-RML files
				if ( Q_stricmp( token + strlen( token ) - 4, ".rml" ) )
				{
					Log::Warn( "Non-RML file listed in %s: \"%s\" . Skipping.", rocket_menuFile.Get(), token );
					continue;
				}

				Rocket_LoadDocument( token );

			}

			continue;
		}

		if ( !Q_stricmp( token, "fonts" ) )
		{
			token = COM_Parse2( &text_p );

			if ( *token != '{' )
			{
				Sys::Drop( "Error parsing %s. Expecting \"{\" but found \"%c\".", rocket_menuFile.Get(), *token );
			}

			while ( 1 )
			{
				token = COM_Parse2( &text_p );

				if ( *token == '}' )
				{
					break;
				}

				if ( !*token )
				{
					Sys::Drop( "Error parsing %s. Unexpected end of file. Expecting closing '}'.", rocket_menuFile.Get() );
				}

				Rocket_LoadFont( token );
			}

			continue;
		}
	}

	// After the fonts in the menu file
	CG_Rocket_LoadHuds();

	Rocket_DocumentAction(rocketInfo.menu[ROCKETMENU_MAIN].id, "open");

	text[0] = '\0';
	trap_Cvar_VariableStringBuffer("com_errorMessage", text, sizeof(text));

	const char* bannedPrefix = "You have been banned by";

	if (strstr(text, bannedPrefix)) {
		char bannedBy[128] = "";
		char banDuration[128] = "";
		char banReason[256] = "";
		const char* p;

		p = strstr(text, bannedPrefix);
		if (p) {
			p += strlen(bannedPrefix);
			sscanf(p, "%127[^\n]", bannedBy);
		}

		p = strstr(text, "Duration:");
		if (p) {
			p += strlen("Duration:");
			sscanf(p, "%127[^\n]", banDuration);
		}

		p = strstr(text, "Reason:");
		if (p) {
			p += strlen("Reason:");
			sscanf(p, "%255[^\n]", banReason);
		}

		trap_Cvar_Set("ui_BannedBy", bannedBy);
		trap_Cvar_Set("ui_BanDuration", banDuration);
		trap_Cvar_Set("ui_BanReason", banReason);
		trap_Cvar_Set("ui_bannedMessage", text);

		Rocket_DocumentAction(rocketInfo.menu[ROCKETMENU_BANNED].id, "open");
	} else {
		if (strlen(text) > 0) {
			trap_Cvar_Set("ui_errorMessage", text);
			Rocket_DocumentAction(rocketInfo.menu[ROCKETMENU_ERROR].id, "open");
		}
	}

	CG_SetKeyCatcher( rocketInfo.keyCatcher | KEYCATCH_UI_KEY | KEYCATCH_UI_MOUSE );

}

// SG keeps its own in-game HUD. Only the scoreboard is an RmlUi HUD unit,
// shown by Rocket_ShowScoreboard.
void CG_Rocket_LoadHuds()
{
	const char *token, *text_p;
	std::string text = FS::PakPath::ReadFile( rocket_hudFile.Get() );
	text_p = text.c_str();

	Rocket_InitializeHuds( 1 );

	while ( 1 )
	{
		token = COM_Parse2( &text_p );

		if ( !*token )
		{
			break;
		}

		int toklen = strlen( token );

		// Skip "units", braces and non-RML files
		if ( toklen < 4 || Q_stricmp( token + toklen - 4, ".rml" ) )
		{
			continue;
		}

		Rocket_LoadUnit( token );
	}
}

int CG_StringToNetSource( const char *src )
{
	if ( !Q_stricmp( src, "local" ) )
	{
		return AS_LOCAL;
	}
	return AS_GLOBAL;
}

const char *CG_NetSourceToString( int netSrc )
{
	switch ( netSrc )
	{
		case AS_LOCAL:
			return "local";

		default:
			return "internet";
	}
}


void CG_Rocket_Frame( cgClientState_t state )
{
	rocketInfo.cstate = state;
	rocketInfo.realtime = trap_Milliseconds();
	rocketInfo.keyCatcher = trap_Key_GetCatcher();

	if ( oldConnState != rocketInfo.cstate.connState )
	{
		switch ( rocketInfo.cstate.connState )
		{
			case connstate_t::CA_CONNECTING:
			case connstate_t::CA_CHALLENGING:
			case connstate_t::CA_CONNECTED:
				Rocket_DocumentAction( rocketInfo.menu[ ROCKETMENU_CONNECTING ].id, "show" );
				break;
			case connstate_t::CA_DOWNLOADING:
				Rocket_DocumentAction( rocketInfo.menu[ ROCKETMENU_DOWNLOADING ].id, "show" );
				break;
			case connstate_t::CA_LOADING:
				Rocket_DocumentAction( rocketInfo.menu[ ROCKETMENU_LOADING ].id, "show" );
				break;
			case connstate_t::CA_PRIMED:
			case connstate_t::CA_ACTIVE:
				Rocket_DocumentAction( "", "blurall" );
				break;
			case connstate_t::CA_DISCONNECTED:
				// Back to the main menu after leaving a game or a failed connection
				if ( oldConnState >= connstate_t::CA_CONNECTING )
				{
					Rocket_DocumentAction( "", "blurall" );
					Rocket_DocumentAction( rocketInfo.menu[ ROCKETMENU_MAIN ].id, "open" );
				}
				break;

			default:
				break;
		}

		oldConnState = rocketInfo.cstate.connState;
	}

	// Continue to attempt to update serverlisting
	if ( rocketInfo.data.retrievingServers )
	{
		CG_Rocket_BuildServerList();
	}

	// Continue to attempt to update serverinfo
	if ( rocketInfo.data.buildingServerInfo )
	{
		CG_Rocket_BuildServerInfo();
	}

	// Keep the scores fresh while the scoreboard shows (new scores rebuild
	// the player list: CG_ParseScores)
	if ( rocketInfo.scoreboardShowing && cg.scoresRequestTime + 2000 < cg.time )
	{
		cg.scoresRequestTime = cg.time;
		trap_SendClientCommand( "score" );
	}

	// The weapon selector document follows the HUD's request of this frame
	{
		static bool weaponSelectShowing = false;
		bool show = rocketInfo.cstate.connState == connstate_t::CA_ACTIVE && CG_WeaponSelectShown();

		if ( show != weaponSelectShowing )
		{
			weaponSelectShowing = show;
			Rocket_ShowScoreboard( "weaponselect", show );
		}
	}

	// The modern HUD document (cg_hudStyle 1)
	{
		static bool hudShowing = false;
		bool show = rocketInfo.cstate.connState == connstate_t::CA_ACTIVE && CG_ModernHudShown();

		if ( show != hudShowing )
		{
			hudShowing = show;
			Rocket_ShowScoreboard( "sghud", show );
		}
	}

	// The modern HUD's chat box: its own document, so it stays at the end of
	// a map, where the rest of the HUD hides
	{
		static bool chatShowing = false;
		bool show = rocketInfo.cstate.connState == connstate_t::CA_ACTIVE && CG_HudChatShown();

		if ( show != chatShowing )
		{
			chatShowing = show;
			Rocket_ShowScoreboard( "sgchat", show );
		}
	}

	CG_Rocket_ProcessEvents();
	Rocket_Update();
	Rocket_Render();
	if ( rocketInfo.renderCursor && rocketInfo.cursor )
	{
		trap_R_ClearColor();
		if ( rocketInfo.cursorFreezeTime == rocketInfo.realtime )
		{
			trap_R_DrawStretchPic( rocketInfo.cursorFreezeX, rocketInfo.cursorFreezeY,
			                       rocketInfo.cursor_pos.w, rocketInfo.cursor_pos.h,
			                       0, 0, 1, 1, rocketInfo.cursor );
		}
		else
		{
			trap_R_DrawStretchPic( rocketInfo.cursor_pos.x, rocketInfo.cursor_pos.y,
			                       rocketInfo.cursor_pos.w, rocketInfo.cursor_pos.h,
			                       0, 0, 1, 1, rocketInfo.cursor );
		}
	}
}

const char *CG_Rocket_GetTag()
{
	static char tag[ 100 ];

	Rocket_GetElementTag( tag, sizeof( tag ) );

	return tag;
}

const char *CG_Rocket_GetAttribute( const char *attribute )
{
	static char buffer[ MAX_STRING_CHARS ];

	Rocket_GetAttribute( "", "", attribute, buffer, sizeof( buffer ) );

	return buffer;
}

bool CG_Rocket_IsCommandAllowed( rocketElementType_t type )
{
	switch ( type )
	{
		case ELEMENT_ALL:
			return true;

		case ELEMENT_LOADING:
			return ( rocketInfo.cstate.connState < connstate_t::CA_ACTIVE )
				&& ( rocketInfo.cstate.connState > connstate_t::CA_CONNECTED );

		case ELEMENT_GAME:
			return rocketInfo.cstate.connState == connstate_t::CA_ACTIVE && cg.snap != nullptr;

		case ELEMENT_PLAYING:
			// In game, on a team (not spectating) and alive
			return rocketInfo.cstate.connState == connstate_t::CA_ACTIVE && cg.snap != nullptr
				&& cg.snap->ps.persistant[ PERS_TEAM ] < TEAM_SPECTATOR
				&& cg.snap->ps.stats[ STAT_HEALTH ] > 0;
	}

	return false;
}

bool CG_Rocket_LoadCursor( Str::StringRef cursorPath )
{
	rocketInfo.cursor = trap_R_RegisterShader( cursorPath.c_str(), (RegisterShaderFlags_t) ( RSF_2D | RSF_FITSCREEN ) );
	if ( rocketInfo.cursor == 0 )
	{
		return false;
	}
	// Scale cursor with resolution while maintaining the original aspect ratio.
	int x, y;
	trap_R_GetTextureSize( rocketInfo.cursor, &x, &y );
	float ratio = static_cast<float>( x ) / static_cast<float>( y );
	// Smokin' Guns: 2.2% of the screen height (Unvanquished: 2.5%)
	rocketInfo.cursor_pos.h = cgs.glconfig.vidHeight * 0.022f;
	rocketInfo.cursor_pos.w = rocketInfo.cursor_pos.h * ratio;
	return true;
}

void CG_Rocket_EnableCursor( bool enable )
{
	rocketInfo.renderCursor = enable;
}
