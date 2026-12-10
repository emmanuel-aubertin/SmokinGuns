/*
===========================================================================

Smokin' Guns menus on Dæmon's RmlUi layer.

Types and functions of Unvanquished's menu code (src/cgame/cg_local.h in
Unvanquished 0.56.2), reduced to what Smokin' Guns uses.

Copyright (C) 2012 Unvanquished Developers
Copyright (C) 2026 Smokin' Guns contributors

This file is part of Smokin' Guns. It is free software: you can redistribute
it and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation, either version 2 of the License,
or (at your option) any later version.

===========================================================================
*/

#ifndef CG_ROCKET_LOCAL_H
#define CG_ROCKET_LOCAL_H

#include <string>
#include <vector>

#include "common/KeyIdentification.h"
#include "shared/client/cg_api.h"

enum rocketElementType_t
{
	ELEMENT_ALL,
	ELEMENT_GAME,
	ELEMENT_LOADING,
	ELEMENT_PLAYING, // alive and on a team
};

enum class rocketVarType_t {
	ROCKET_STRING,
	ROCKET_FLOAT,
	ROCKET_INT,
	ROCKET_COLOR
};

// The order of the "main" block in ui/rocket.txt.
enum rocketMenuType_t {
	ROCKETMENU_MAIN,
	ROCKETMENU_CONNECTING,
	ROCKETMENU_LOADING,
	ROCKETMENU_DOWNLOADING,
	ROCKETMENU_INGAME_MENU,
	ROCKETMENU_TEAMSELECT,
	ROCKETMENU_STORE,
	ROCKETMENU_ERROR,
	ROCKETMENU_BANNED,
	ROCKETMENU_NUM_TYPES
};

struct rocketMenu_t
{
	const char *path;
	const char *id;
	bool passthrough; // whether binds can be used while the menu is open
};

#define ROCKET_MAX_SERVERS 2048
#define ROCKET_MAX_OUTPUTS 16
#define ROCKET_MAX_DEMOS 256
#define ROCKET_AS_NUM_TYPES 4

struct server_t
{
	char *name;
	char *label;
	std::string version;
	std::string abiVersion;
	int clients;
	int bots;
	int ping;
	int maxClients;
	char *mapName;
	char *addr;
};

// 2 positive numbers is a resolution from the r_availableModes list
// 2 negative numbers - their absolute values are a resolution not in that list
// 0, 0 - the size of the display via r_mode -2
struct resolution_t
{
	int width;
	int height;
};

struct mapInfo_t
{
	std::string mapLoadName;
};

struct rocketDataSource_t
{
	server_t servers[ ROCKET_AS_NUM_TYPES ][ ROCKET_MAX_SERVERS ];
	int serverCount[ ROCKET_AS_NUM_TYPES ];
	std::vector<bool> haveServerInfo[ ROCKET_AS_NUM_TYPES ];
	int serverIndex[ ROCKET_AS_NUM_TYPES ];
	bool buildingServerInfo;
	bool retrievingServers;

	std::vector<resolution_t> resolutions;
	int resolutionIndex;

	char *alOutputs[ ROCKET_MAX_OUTPUTS ];
	int alOutputsCount;
	int alOutputIndex;

	char *demoList[ ROCKET_MAX_DEMOS ];
	int demoCount;
	int demoIndex;

	std::vector<mapInfo_t> mapList;
	int mapIndex;

};

struct rocketRect_t
{
	float x, y, w, h;
};

struct rocketInfo_t
{
	bool scoreboardShowing; // CG_Rocket_ShowScoreboard
	char loadingText[ MAX_STRING_CHARS ]; // CG_LoadingString
	int loadingSteps;

	int currentNetSrc;
	int serversLastRefresh;
	int serverStatusLastRefresh;
	int realtime;
	int keyCatcher;
	char downloadName[ MAX_STRING_CHARS ];
	cgClientState_t cstate;
	rocketMenu_t menu[ ROCKETMENU_NUM_TYPES ];
	rocketDataSource_t data;
	bool renderCursor;
	qhandle_t cursor;
	int keyBindingTime = -1; // enable bindable key events and disable normal key events when keyBindingTime = realtime
	int cursorFreezeTime = -1; // mouse input is ignored and cursor is locked in place when cursorFreezeTime = realtime
	int cursorFreezeX, cursorFreezeY;
	rocketRect_t cursor_pos;
};

// No translations yet: the menus are in English (Unvanquished's cg_ui.h
// maps these to Trans_Gettext)
#ifndef _
#define _( text ) ( text )
#endif
#define N_( text ) text
#define Trans_Gettext( text ) ( text )

// Unvanquished's bg_alloc helpers, used by the copied RmlUi code
inline char *BG_strdup( const char *string )
{
	size_t len = strlen( string ) + 1;
	char *out = static_cast<char *>( malloc( len ) );
	memcpy( out, string, len );
	return out;
}

inline void BG_Free( void *ptr )
{
	free( ptr );
}

struct elementRenderCmd_t
{
	const char *name;
	void ( *update )();
	void ( *render )();
	rocketElementType_t type;
};

extern rocketInfo_t rocketInfo;
extern Cvar::Cvar<int> cg_consoleLatency;
extern Cvar::Cvar<std::string> cg_sayCommand;

// Engine key catchers owned by the RmlUi menus. The 1.1 UI code keeps its own
// catchers (CG_Key_SetCatcher in ui_main.cpp); both end up in the engine's.
bool CG_AnyMenuOpen(); // rocket/rocket.cpp
void CG_FocusEvent( bool has_focus );
int CG_Rocket_EngineCatchers();
void CG_Rocket_ShowScoreboard( bool show );
void CG_Rocket_BuildPlayerList( const char *table );
void UpdateEngineCatchers(); // ui/ui_main.cpp
void CG_SetKeyCatcher( int catcher );

// Whether an RmlUi menu that takes input is open.
bool CG_Rocket_MenuWantsInput();

//
// cg_rocket.cpp
//
void CG_Rocket_Init( const WindowConfig& windowConfig );
void CG_Rocket_LoadHuds();
void CG_Rocket_Frame( cgClientState_t state );
const char *CG_Rocket_GetTag();
const char *CG_Rocket_GetAttribute( const char *attribute );
int CG_StringToNetSource( const char *src );
const char *CG_NetSourceToString( int netSrc );
bool CG_Rocket_IsCommandAllowed( rocketElementType_t type );
bool CG_Rocket_LoadCursor( Str::StringRef cursorPath );
void CG_Rocket_EnableCursor( bool enable );
bool CG_Rocket_KeyEvent( Keyboard::Key key, bool down );
void CG_Rocket_ToggleInGameMenu();

//
// cg_rocket_events.cpp
//
void CG_Rocket_ProcessEvents();

//
// cg_rocket_dataformatter.cpp
//
void CG_Rocket_FormatData( int handle );
void CG_Rocket_RegisterDataFormatters();

//
// cg_rocket_draw.cpp
//
void CG_Rocket_UpdateElement( const char* tag );
void CG_Rocket_RenderElement( const char* tag );
void CG_Rocket_RegisterElements( void );

//
// cg_rocket_datasource.cpp
//
void CG_Rocket_BuildDataSource( const char *dataSrc, const char *table );
void CG_Rocket_SortDataSource( const char *dataSource, const char *name, const char *sortBy );
void CG_Rocket_CleanUpServerList( const char *table );
void CG_Rocket_RegisterDataSources();
void CG_Rocket_CleanUpDataSources();
void CG_Rocket_ExecDataSource( const char *dataSource, const char *table );
void CG_Rocket_SetDataSourceIndex( const char *dataSource, const char *table, int index );
int CG_Rocket_GetDataSourceIndex( const char *dataSource, const char *table );
void CG_Rocket_FilterDataSource( const char *dataSource, const char *table, const char *filter );
void CG_Rocket_BuildServerInfo();
void CG_Rocket_BuildServerList();
void CG_Rocket_BuildPlayerList( const char *table );
void CG_LoadMapList();

//
// cg_rocket_progressbar.cpp
//
float CG_Rocket_ProgressBarValue( Str::StringRef name );

//
// Rocket Functions
//
void Rocket_Init();
void Rocket_Shutdown();
void Rocket_Render();
void Rocket_Update();
void Rocket_LoadDocument( const char *path );
void Rocket_DocumentAction( const char *name, const char *action );
bool Rocket_GetEvent(std::string& cmdText);
void Rocket_DeleteEvent();
void Rocket_RegisterDataSource( const char *name );
void Rocket_DSAddRow( const char *name, const char *table, const char *data );
void Rocket_DSChangeRow( const char *name, const char *table, const int row, const char *data );
void Rocket_DSRemoveRow( const char *name, const char *table, const int row );
void Rocket_DSClearTable( const char *name, const char *table );
void Rocket_SetInnerPlainText( Str::StringRef text );
void Rocket_SetInnerQuake( Str::StringRef text );
void Rocket_SetInnerRMLRaw( const char* RML );
void Rocket_GetEventParameters( char *params, int length );
void Rocket_RegisterDataFormatter( const char *name );
void Rocket_DataFormatterRawData( int handle, char *name, int nameLength, char *data, int dataLength );
void Rocket_DataFormatterFormattedData( int handle, const char *data, bool parseQuake );
void Rocket_GetElementTag( char *tag, int length );
void Rocket_RegisterElement( const char *tag );
void Rocket_SetAttribute( const char *attribute, const char *value );
void Rocket_GetAttribute( const char *name, const char *id, const char *attribute, char *out, int length );
void Rocket_GetProperty( const char *name, void *out, int len, rocketVarType_t type );
void Rocket_GetElementAbsoluteOffset( float *x, float *y );
void Rocket_GetElementDimensions( float *w, float *h );
void Rocket_SetClass( const char *in, bool activate );
void Rocket_SetPropertyById( const char *id, const char *property, const char *value );
void Rocket_SetActiveContext( int catcher );
void Rocket_AddConsoleText(Str::StringRef text);
void Rocket_InitializeHuds( int size );
void Rocket_LoadUnit( const char *path );
void Rocket_AddUnitToHud( int weapon, const char *id );
void Rocket_ShowHud( int weapon );
void Rocket_ClearHud( unsigned weapon );
void Rocket_InitKeys();
bool Rocket_ProcessKeyInput( Keyboard::Key key, bool down );
void Rocket_ProcessTextInput( int c );
void Rocket_MouseMove( int x, int y );
void Rocket_RegisterProperty( const char *name, const char *defaultValue, bool inherited, bool force_layout, const char *parseAs );
void Rocket_ShowScoreboard( const char *name, bool show );
void Rocket_SetDataSelectIndex( int index );
void Rocket_LoadFont( const char *font );
void Rocket_Rocket_f( void );
void Rocket_Lua_f( void );
void Rocket_RocketDebug_f();
void Rocket_UpdateLanguage();

#endif // CG_ROCKET_LOCAL_H
