/*
===========================================================================

Unvanquished GPL Source Code
Copyright (C) 2012 Unvanquished Developers

This file is part of the Unvanquished GPL Source Code (Unvanquished Source Code).
Adapted for Smokin' Guns in 2026: SG scoreboard tables; no Unvanquished
build, evolve, armoury, beacon, bot tactic or vsay lists.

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
#include "cg_local.h"
#include <sstream>

static bool AddToServerList( const char *name, const char *label, std::string version, std::string abiVersion, int clients, int bots,
	int ping, int maxClients, char *mapName, char *addr, int netSrc )
{
	server_t *node;

	if ( rocketInfo.data.serverCount[ netSrc ] == ROCKET_MAX_SERVERS )
	{
		return false;
	}

	if ( !*name || !*mapName )
	{
		return false;
	}

	node = &rocketInfo.data.servers[ netSrc ][ rocketInfo.data.serverCount[ netSrc ] ];

	node->name = BG_strdup( name );
	node->clients = clients;
	node->bots = bots;
	node->ping = ping;
	node->maxClients = maxClients;
	node->addr = BG_strdup( addr );
	node->label = BG_strdup( label );
	node->version = version;
	node->mapName = BG_strdup( mapName );
	node->abiVersion = abiVersion;
	rocketInfo.data.serverCount[ netSrc ]++;
	return true;
}

static void CG_Rocket_SetServerListServer( const char *table, int index )
{
	int netSrc = CG_StringToNetSource( table );

	if ( !Q_stricmp( table, "severInfo" ) || !Q_stricmp( table, "serverPlayers" ) )
	{
		return;
	}

	rocketInfo.data.serverIndex[ netSrc ] = index;
	rocketInfo.currentNetSrc = netSrc;
	CG_Rocket_BuildServerInfo();
}
#define MAX_SERVERSTATUS_LINES 4096
void CG_Rocket_BuildServerInfo()
{
	static char serverInfoText[ MAX_SERVERSTATUS_LINES ];
	char buf[ MAX_INFO_STRING ];
	const char *p;
	server_t *server;
	int netSrc = rocketInfo.currentNetSrc;

	int serverIndex = rocketInfo.data.serverIndex[ netSrc ];

	if ( serverIndex >= rocketInfo.data.serverCount[ netSrc ] || serverIndex < 0 )
	{
		return;
	}

	if ( rocketInfo.realtime < rocketInfo.serverStatusLastRefresh + 500 )
	{
		return;
	}

	buf[0] = 0;

	rocketInfo.serverStatusLastRefresh = rocketInfo.realtime;

	if ( !rocketInfo.data.buildingServerInfo )
	{
		rocketInfo.data.buildingServerInfo = true;
	}

	server = &rocketInfo.data.servers[ netSrc ][ serverIndex ];


	if ( trap_LAN_ServerStatus( server->addr, serverInfoText, sizeof( serverInfoText ) ) )
	{
		int i = 0, score, ping;
		const char *start, *end;
		static char key[BIG_INFO_VALUE], value[ BIG_INFO_VALUE ];
		char name[ MAX_STRING_CHARS ];

		Rocket_DSClearTable( "server_browser", "serverInfo" );
		Rocket_DSClearTable( "server_browser", "serverPlayers" );

		p = serverInfoText;

		while ( *p )
		{
			Info_NextPair( &p, key, value );

			if ( key[ 0 ] )
			{
				Info_SetValueForKey( buf, "cvar", key, false );
				Info_SetValueForKey( buf, "value", value, false );
				Rocket_DSAddRow( "server_browser", "serverInfo", buf );
				*buf = '\0';
			}

			else
			{
				break;
			}
		}

		// Parse first set of players
		sscanf( value, "%d %d", &score, &ping );
		start = strchr( value, '"' );

		if ( !start )
		{
			trap_LAN_ResetServerStatus();
			rocketInfo.data.buildingServerInfo = false;
			return;
		}

		end = strchr( start + 1, '"' );

		if ( !end )
		{
			trap_LAN_ResetServerStatus();
			rocketInfo.data.buildingServerInfo = false;
			return;
		}

		Q_strncpyz( name, start + 1, end - start );
		start = end = NULL;
		Info_SetValueForKey( buf, "num", va( "%d", i++ ), false );
		Info_SetValueForKeyRocket( buf, "name", name, false );
		Info_SetValueForKey( buf, "score", va( "%d", score ), false );
		Info_SetValueForKey( buf, "ping", va( "%d", ping ), false );
		Rocket_DSAddRow( "server_browser", "serverPlayers", buf );

		while ( *p )
		{
			Info_NextPair( &p, key, value );

			if ( key[ 0 ] )
			{
				sscanf( key, "%d %d", &score, &ping );
				start = strchr( key, '"' );

				if ( !start )
				{
					break;
				}

				end = strchr( start + 1, '"' );

				if ( !end )
				{
					break;
				}

				Q_strncpyz( name, start + 1, end - start );
				start = end = NULL;
				Info_SetValueForKey( buf, "num", va( "%d", i++ ), false );
				Info_SetValueForKeyRocket( buf, "name", name, false );
				Info_SetValueForKey( buf, "score", va( "%d", score ), false );
				Info_SetValueForKey( buf, "ping", va( "%d", ping ), false );
				Rocket_DSAddRow( "server_browser", "serverPlayers", buf );
			}

			if ( value[ 0 ] )
			{
				sscanf( value, "%d %d", &score, &ping );
				start = strchr( value, '"' );

				if ( !start )
				{
					break;
				}

				end = strchr( start + 1, '"' );

				if ( !end )
				{
					break;
				}

				Q_strncpyz( name, start + 1, end - start );
				start = end = NULL;
				Info_SetValueForKey( buf, "num", va( "%d", i++ ), false );
				Info_SetValueForKeyRocket( buf, "name", name, false );
				Info_SetValueForKey( buf, "score", va( "%d", score ), false );
				Info_SetValueForKey( buf, "ping", va( "%d", ping ), false );
				Rocket_DSAddRow( "server_browser", "serverPlayers", buf );
			}
		}

		trap_LAN_ResetServerStatus();
		rocketInfo.data.buildingServerInfo = false;
	}

}

static void CG_Rocket_BuildServerList( const char *args )
{
	rocketInfo.currentNetSrc = CG_StringToNetSource( args );
	Rocket_DSClearTable("server_browser", args );
	CG_Rocket_CleanUpServerList( args );
	CG_Rocket_BuildServerList();
}

void CG_Rocket_BuildServerList()
{
	int i;

	rocketInfo.data.retrievingServers = true;

	int netSrc = rocketInfo.currentNetSrc;
	const char *srcName = CG_NetSourceToString( netSrc );

	// Hack to avoid calling UpdateVisiblePings in the same frame that /globalservers
	// is sent, which would ping the old server list
	if ( rocketInfo.realtime == rocketInfo.serversLastRefresh )
	{
		return;
	}

	int numServers = trap_LAN_GetServerCount( netSrc );

	// Still waiting for a response...
	// HACK: assume not done if there are 0 servers, although it could be true
	if ( numServers <= 0 )
	{
		return;
	}

	trap_LAN_MarkServerVisible( netSrc, -1, true );

	// Only refresh once every 200 ms
	if ( rocketInfo.realtime < 200 + rocketInfo.serversLastRefresh )
	{
		trap_LAN_UpdateVisiblePings( netSrc ); // keep the ping queue moving
		return;
	}

	rocketInfo.serversLastRefresh = rocketInfo.realtime;

	rocketInfo.data.haveServerInfo[ netSrc ].resize( numServers );

	if ( !trap_LAN_UpdateVisiblePings( netSrc ) )
	{
		// all pings have completed
		rocketInfo.data.retrievingServers = false;
	}

	int oldServerCount = rocketInfo.data.serverCount[ netSrc ];

	for ( i = 0; i < numServers; ++i )
	{
		if ( rocketInfo.data.haveServerInfo[ netSrc ][ i ] )
		{
			continue;
		}

		int ping, bots, clients, maxClients;

		if ( !trap_LAN_ServerIsVisible( netSrc, i ) )
		{
			continue;
		}

		ping = trap_LAN_GetServerPing( netSrc, i );

		if ( ping > 0 )
		{
			char mapname[ 256 ];
			trustedServerInfo_t trustedInfo;
			std::string info;
			trap_LAN_GetServerInfo( netSrc, i, trustedInfo, info );

			bots = atoi( Info_ValueForKey( info.c_str(), "bots"));
			clients = atoi( Info_ValueForKey( info.c_str(), "clients" ) );
			maxClients = atoi( Info_ValueForKey( info.c_str(), "sv_maxclients" ) );
			Q_strncpyz( mapname, Info_ValueForKey( info.c_str(), "mapname" ), sizeof( mapname ) );

			const std::string version = Info_ValueForKey( info.c_str(), "daemonver" );
			const std::string abiVersion = Info_ValueForKey( info.c_str(), "abi" );
			rocketInfo.data.haveServerInfo[ netSrc ][ i ] =
				AddToServerList( Info_ValueForKey( info.c_str(), "hostname" ), trustedInfo.featuredLabel,
					version, abiVersion, clients, bots, ping, maxClients, mapname, trustedInfo.addr, netSrc );
		}
	}

	for ( i = oldServerCount; i < rocketInfo.data.serverCount[ netSrc ]; ++i )
	{
		if ( rocketInfo.data.servers[ netSrc ][ i ].ping <= 0 )
		{
			continue;
		}

		char data[ MAX_INFO_STRING ];
		data[ 0 ] = '\0';

		Info_SetValueForKey( data, "name", rocketInfo.data.servers[ netSrc ][ i ].name, false );
		Info_SetValueForKey( data, "players", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].clients ), false );
		Info_SetValueForKey( data, "bots", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].bots ), false );
		Info_SetValueForKey( data, "ping", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].ping ), false );
		Info_SetValueForKey( data, "maxClients", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].maxClients ), false );
		Info_SetValueForKey( data, "addr", rocketInfo.data.servers[ netSrc ][ i ].addr, false );
		Info_SetValueForKey( data, "label", rocketInfo.data.servers[ netSrc ][ i ].label, false );

		std::string version;
		if ( !Q_stricmp( rocketInfo.data.servers[netSrc][i].abiVersion.c_str(), IPC::SYSCALL_ABI_VERSION) ) {
			version = rocketInfo.data.servers[netSrc][i].version;
		} else {
			version = Str::Format( "^1!%s!", rocketInfo.data.servers[netSrc][i].version );
		}

		Info_SetValueForKey( data, "version", version.c_str(), false);
		Info_SetValueForKey( data, "map", rocketInfo.data.servers[ netSrc ][ i ].mapName, false );

		Rocket_DSAddRow( "server_browser", srcName, data );
	}
}

static int ServerListCmpByPing( const void *one, const void *two )
{
	server_t* a = ( server_t* ) one;
	server_t* b = ( server_t* ) two;

	if ( a->ping > b->ping ) return 1;

	if ( b->ping > a->ping ) return -1;

	if ( a->ping == b->ping )  return 0;

	return 0; // silence compiler
}

static int ServerListCmpByName( const void* one, const void* two )
{
	char cleanName1[ MAX_INFO_VALUE ];
	char cleanName2[ MAX_INFO_VALUE ];
	server_t* a = ( server_t* ) one;
	server_t* b = ( server_t* ) two;

	Color::StripColors( a->name, cleanName1, sizeof( cleanName1 ) );
	Color::StripColors( b->name, cleanName2, sizeof( cleanName2 ) );

	return Q_stricmp( cleanName1, cleanName2 );
}

static int ServerListCmpByMap( const void* one, const void* two )
{
	server_t* a = ( server_t* ) one;
	server_t* b = ( server_t* ) two;

	return Q_stricmp( a->mapName, b->mapName );
}

static int ServerListCmpByPlayers( const void* one, const void* two )
{
	server_t* a = ( server_t* ) one;
	server_t* b = ( server_t* ) two;

	if ( a->clients > b->clients ) return 1;

	if ( b->clients > a->clients ) return -1;

	if ( a->clients == b->clients )  return 0;

	return 0; // silence compiler
}

static void CG_Rocket_SortServerList( const char *name, const char *sortBy )
{
	char data[ MAX_INFO_STRING ] = { 0 };
	int netSrc = CG_StringToNetSource( name );
	int  i;

	if ( !Q_stricmp( sortBy, "ping" ) )
	{
		qsort( rocketInfo.data.servers[ netSrc ], rocketInfo.data.serverCount[ netSrc ], sizeof( server_t ), &ServerListCmpByPing );
	}
	else if ( !Q_stricmp( sortBy, "name" ) )
	{
		qsort( rocketInfo.data.servers[ netSrc ], rocketInfo.data.serverCount[ netSrc ], sizeof( server_t ), &ServerListCmpByName );
	}
	else if ( !Q_stricmp( sortBy, "players" ) )
	{
		qsort( rocketInfo.data.servers[ netSrc ], rocketInfo.data.serverCount[ netSrc ], sizeof( server_t ), &ServerListCmpByPlayers );
	}
	else if ( !Q_stricmp( sortBy, "map" ) )
	{
		qsort( rocketInfo.data.servers[ netSrc ], rocketInfo.data.serverCount[ netSrc ], sizeof( server_t ), &ServerListCmpByMap );
	}

	Rocket_DSClearTable( "server_browser", name );

	for ( i = 0; i < rocketInfo.data.serverCount[ netSrc ]; ++i )
	{
		if ( rocketInfo.data.servers[ netSrc ][ i ].ping <= 0 )
		{
			continue;
		}

		Info_SetValueForKey( data, "name", rocketInfo.data.servers[ netSrc ][ i ].name, false );
		Info_SetValueForKey( data, "players", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].clients ), false );
		Info_SetValueForKey( data, "bots", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].bots ), false );
		Info_SetValueForKey( data, "ping", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].ping ), false );
		Info_SetValueForKey( data, "maxClients", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].maxClients ), false );
		Info_SetValueForKey( data, "addr", rocketInfo.data.servers[ netSrc ][ i ].addr, false );
		Info_SetValueForKey( data, "label", rocketInfo.data.servers[ netSrc ][ i ].label, false );
		Info_SetValueForKey( data, "version", rocketInfo.data.servers[netSrc][i].version.c_str(), false );
		Info_SetValueForKey( data, "map", rocketInfo.data.servers[ netSrc ][ i ].mapName, false );

		Rocket_DSAddRow( "server_browser", name, data );
	}
}

void CG_Rocket_CleanUpServerList( const char *table )
{
	int i;
	int j;
	int netSrc = CG_StringToNetSource( table );

	for ( i = AS_LOCAL; i < AS_NUM_TYPES; ++i )
	{
		if ( !table || !*table || i == netSrc )
		{
			for ( j = 0; j < rocketInfo.data.serverCount[ i ]; ++j )
			{
				BG_Free( rocketInfo.data.servers[ i ][ j ].name );
				BG_Free( rocketInfo.data.servers[ i ][ j ].label );
				BG_Free( rocketInfo.data.servers[ i ][ j ].addr );
				BG_Free( rocketInfo.data.servers[ i ][ j ].mapName );
			}
			rocketInfo.data.serverCount[ i ] = 0;
			rocketInfo.data.haveServerInfo[ i ].clear();
		}
	}
}

static void CG_Rocket_FilterServerList( const char *table, const char *filter )
{
	const char *str = ( table && *table ) ? table : CG_NetSourceToString( rocketInfo.currentNetSrc );
	int netSrc = CG_StringToNetSource( str );
	int i;

	Rocket_DSClearTable( "server_browser", str );

	for ( i = 0; i < rocketInfo.data.serverCount[ netSrc ]; ++i )
	{
		char name[ MAX_INFO_VALUE ];
		Color::StripColors( rocketInfo.data.servers[ netSrc ][ i ].name, name, sizeof( name ) );

		if ( Q_stristr( name, filter ) )
		{
			char data[ MAX_INFO_STRING ] = { 0 };

			Info_SetValueForKey( data, "name", rocketInfo.data.servers[ netSrc ][ i ].name, false );
			Info_SetValueForKey( data, "players", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].clients ), false );
			Info_SetValueForKey( data, "bots", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].bots ), false );
			Info_SetValueForKey( data, "ping", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].ping ), false );
			Info_SetValueForKey( data, "maxClients", va( "%d", rocketInfo.data.servers[ netSrc ][ i ].maxClients ), false );
			Info_SetValueForKey( data, "addr", rocketInfo.data.servers[ netSrc ][ i ].addr, false );
			Info_SetValueForKey( data, "label", rocketInfo.data.servers[ netSrc ][ i ].label, false );
			Info_SetValueForKey( data, "version", rocketInfo.data.servers[netSrc][i].version.c_str(), false );

			Rocket_DSAddRow( "server_browser", str, data );
		}
	}
}

static std::string cg_currentSelectedServer;

class ConnectToCurrentSelectedServerCmd : public Cmd::StaticCmd {
	public:
	ConnectToCurrentSelectedServerCmd() : StaticCmd( "connectToCurrentSelectedServer",
		Cmd::CLIENT, "For internal use" ) {}

	void Run( const Cmd::Args& ) const override {
		Rocket_DocumentAction( "server_mismatch", "close" );
		trap_SendConsoleCommand(
			Str::Format( "connect %s", cg_currentSelectedServer ).c_str()
		);
	}
};
static ConnectToCurrentSelectedServerCmd ConnectToCurrentSelectedServerCmdRegistration;

static void CG_Rocket_ExecServerList( const char *table )
{
	int netSrc = CG_StringToNetSource( table );

	int i = rocketInfo.data.serverIndex[netSrc];

	if ( Q_stricmp( rocketInfo.data.servers[netSrc][i].abiVersion.c_str(), IPC::SYSCALL_ABI_VERSION ) ) {
		cg_currentSelectedServer = rocketInfo.data.servers[netSrc][rocketInfo.data.serverIndex[netSrc]].addr;
		Rocket_DocumentAction( "server_mismatch", "show" );
	} else {
		trap_SendConsoleCommand( va( "connect %s", rocketInfo.data.servers[netSrc][rocketInfo.data.serverIndex[netSrc]].addr ) );
	}
}

static void CG_Rocket_SetResolutionListResolution( const char*, int index )
{
	if ( static_cast<size_t>( index ) < rocketInfo.data.resolutions.size() )
	{
		resolution_t res = rocketInfo.data.resolutions[ index ];

		if ( res.width == 0 )
		{
			Cvar::SetValue( "r_mode", "-2" );
		} else {
			Cvar::SetValue( "r_customwidth", std::to_string( std::abs( res.width ) ) );
			Cvar::SetValue( "r_customheight", std::to_string( std::abs( res.height ) ) );
			Cvar::SetValue( "r_mode", "-1" );
		}

		rocketInfo.data.resolutionIndex = index;
	}
}

static void SelectCurrentResolution()
{
	int mode;
	if ( !Str::ParseInt( mode, Cvar::GetValue( "r_mode" ) ) )
	{
		return;
	}

	int width = cgs.glconfig.vidWidth;
	int height = cgs.glconfig.vidHeight;

	if ( mode == -2 && width == cgs.glconfig.displayWidth && height == cgs.glconfig.displayHeight )
	{
		width = height = 0; // see resolution_t comment
	}

	for ( const resolution_t &res : rocketInfo.data.resolutions )
	{
		if ( res.width == width && res.height == height )
		{
			rocketInfo.data.resolutionIndex = int(&res - &rocketInfo.data.resolutions[ 0 ]);
			return;
		}
	}

	rocketInfo.data.resolutionIndex = 0;
	rocketInfo.data.resolutions.insert( rocketInfo.data.resolutions.begin(), {-width, -height} );
}

static void CG_Rocket_BuildResolutionList( const char* )
{
	rocketInfo.data.resolutions.clear();
	rocketInfo.data.resolutionIndex = -1;

	// Add "Same as screen" option
	rocketInfo.data.resolutions.push_back( {0, 0} );

	std::istringstream modes( Cvar::GetValue( "r_availableModes" ) );
	std::string mode;
	while ( modes >> mode )
	{
		resolution_t resolution;
		if ( 2 == sscanf( mode.c_str(), "%dx%d", &resolution.width, &resolution.height ) )
		{
			rocketInfo.data.resolutions.push_back( resolution );
		}
	}

	// Sort resolutions by size by default (larger first).
	std::sort( rocketInfo.data.resolutions.begin() + 1, rocketInfo.data.resolutions.end(),
	           [](const resolution_t& a, const resolution_t& b) { return a.width * a.height > b.width * b.height; });

	SelectCurrentResolution();

	Rocket_DSClearTable( "resolutions", "default" );
	for ( const resolution_t &res : rocketInfo.data.resolutions )
	{
		char buf[ MAX_INFO_STRING ];
		buf[ 0 ] = '\0';
		Info_SetValueForKey( buf, "width", va( "%d", res.width ), false );
		Info_SetValueForKey( buf, "height", va( "%d", res.height ), false );
		Rocket_DSAddRow( "resolutions", "default", buf );
	}
}

static int CG_Rocket_GetResolutionListIndex( const char* )
{
	return rocketInfo.data.resolutionIndex;
}

static void CG_Rocket_CleanUpResolutionList( const char* )
{
	rocketInfo.data.resolutions.clear();
}

static void AddToAlOutputs( char *name )
{
	if ( rocketInfo.data.alOutputsCount == ROCKET_MAX_OUTPUTS )
	{
		return;
	}

	rocketInfo.data.alOutputs[ rocketInfo.data.alOutputsCount++ ] = name;
}

static void CG_Rocket_SetAlOutputsOutput( const char*, int index )
{
	const char *device = "";
	if (index >= 0 && index < rocketInfo.data.alOutputsCount )
	{
		device = rocketInfo.data.alOutputs[ index ];
	}

	rocketInfo.data.alOutputIndex = index;
	trap_Cvar_Set( "audio.al.device", device );
	trap_Cvar_AddFlags( "audio.al.device", CVAR_ARCHIVE );
}

static void CG_Rocket_BuildAlOutputs( const char* )
{
	char buf[ MAX_STRING_CHARS ], currentDevice[ MAX_STRING_CHARS ];
	char *p, *head;
	int outputs = 0;

	trap_Cvar_VariableStringBuffer( "audio.al.device", currentDevice, sizeof( currentDevice ) );
	trap_Cvar_VariableStringBuffer( "audio.al.availableDevices", buf, sizeof( buf ) );
	head = buf;
	rocketInfo.data.alOutputIndex = -1;

	while ( ( p = strchr( head, '\n' ) ) )
	{
		*p = '\0';

		// Set current device
		if ( !Q_stricmp( currentDevice, head ) )
		{
			rocketInfo.data.alOutputIndex = rocketInfo.data.alOutputsCount;
		}

		AddToAlOutputs( BG_strdup( head ) );
		head = p + 1;
	}

	buf[ 0 ] = '\0';

	for ( outputs = 0; outputs < rocketInfo.data.alOutputsCount; ++outputs )
	{
		Info_SetValueForKey( buf, "name", rocketInfo.data.alOutputs[ outputs ], false );

		Rocket_DSAddRow( "alOutputs", "default", buf );
	}
}

static int CG_Rocket_GetAlOutputIndex( const char* )
{
	return rocketInfo.data.alOutputIndex;
}

static void CG_Rocket_CleanUpAlOutputs( const char* )
{
	int i;

	for ( i = 0; i < rocketInfo.data.alOutputsCount; ++i )
	{
		BG_Free( rocketInfo.data.alOutputs[ i ] );
	}

	rocketInfo.data.alOutputsCount = 0;
}

static void CG_Rocket_SetDemoListDemo( const char*, int index )
{
	rocketInfo.data.demoIndex = index;
}

static void CG_Rocket_ExecDemoList( const char* )
{
	trap_SendConsoleCommand( va( "demo %s", rocketInfo.data.demoList[ rocketInfo.data.demoIndex ] ) );
}

static void CG_Rocket_BuildDemoList( const char* )
{
	char  demolist[ 4096 ];
	char demoExt[ 32 ];
	char  *demoname;
	int   i;

	Com_sprintf( demoExt, sizeof( demoExt ), "dm_%d", ( int ) trap_Cvar_VariableIntegerValue( "protocol" ) );

	rocketInfo.data.demoCount = trap_FS_GetFileList( "demos", demoExt, demolist, 4096 );

	Com_sprintf( demoExt, sizeof( demoExt ), ".dm_%d", ( int ) trap_Cvar_VariableIntegerValue( "protocol" ) );

	if ( rocketInfo.data.demoCount )
	{
		if ( rocketInfo.data.demoCount > ROCKET_MAX_DEMOS )
		{
			rocketInfo.data.demoCount = ROCKET_MAX_DEMOS;
		}

		demoname = demolist;
		auto demoExtLen = strlen( demoExt );

		for ( i = 0; i < rocketInfo.data.demoCount; i++ )
		{
			auto len = strlen( demoname );

			if ( !Q_stricmp( demoname + len - demoExtLen, demoExt ) )
			{
				demoname[ len - demoExtLen ] = '\0';
			}

			rocketInfo.data.demoList[ i ] = BG_strdup( demoname );
			demoname += len + 1;
		}
	}

	demolist[ 0 ] = '\0';

	for ( i = 0; i < rocketInfo.data.demoCount; ++i )
	{
		Info_SetValueForKey( demolist, "name", rocketInfo.data.demoList[ i ], false );

		Rocket_DSAddRow( "demoList", "default", demolist );
	}
}

static void CG_Rocket_CleanUpDemoList( const char* )
{
	int i;

	for ( i = 0; i < rocketInfo.data.demoCount; ++i )
	{
		BG_Free( rocketInfo.data.demoList[ i ] );
	}

	rocketInfo.data.demoCount = 0;
}

// Smokin' Guns scoreboard tables: lawmen (red), outlaws (blue), players
// (free-for-all modes) and spectators. Dead players waiting for the next
// round (TEAM_*_SPECTATOR) stay in their team, marked "dead".
void CG_Rocket_BuildPlayerList( const char* )
{
	char buf[ MAX_INFO_STRING ];

	// Do not build list if not currently playing
	if ( rocketInfo.cstate.connState < connstate_t::CA_ACTIVE )
	{
		return;
	}

	// Two team lists or one list on the scoreboard (ingame_scoreboard.rml)
	trap_Cvar_Set( "ui_teamgame", cgs.gametype >= GT_TEAM ? "1" : "0" );

	Rocket_DSClearTable( "playerList", "lawmen" );
	Rocket_DSClearTable( "playerList", "outlaws" );
	Rocket_DSClearTable( "playerList", "players" );
	Rocket_DSClearTable( "playerList", "spectators" );

	// cg.scores comes sorted by score from the server
	for ( int i = 0; i < cg.numScores; ++i )
	{
		const score_t *score = &cg.scores[ i ];
		const clientInfo_t *ci = &cgs.clientinfo[ score->client ];

		if ( !ci->infoValid )
		{
			continue;
		}

		buf[ 0 ] = '\0';
		Info_SetValueForKey( buf, "num", va( "%d", score->client ), false );
		Info_SetValueForKey( buf, "score", va( "%d", score->score ), false );
		Info_SetValueForKey( buf, "ping", va( "%d", score->ping ), false );
		Info_SetValueForKey( buf, "time", va( "%d", score->time ), false );

		// kills / assists / deaths and damage; "-" from servers that don't send them
		const auto &st = cg.sgStats[ score->client ];
		Info_SetValueForKey( buf, "kad", st.valid ? va( "%d / %d / %d", st.kills, st.assists, st.deaths ) : "-", false );
		Info_SetValueForKey( buf, "damage", st.valid ? va( "%d", st.damage ) : "-", false );
		// teammates' money only; blank for enemies
		Info_SetValueForKey( buf, "money", st.valid && st.money >= 0 ? va( "$%d", st.money ) : "", false );

		const char *table;
		switch ( score->team )
		{
			case TEAM_RED_SPECTATOR:
				Info_SetValueForKey( buf, "dead", "1", false );
				DAEMON_FALLTHROUGH;
			case TEAM_RED:
				table = "lawmen";
				break;

			case TEAM_BLUE_SPECTATOR:
				Info_SetValueForKey( buf, "dead", "1", false );
				DAEMON_FALLTHROUGH;
			case TEAM_BLUE:
				table = "outlaws";
				break;

			case TEAM_FREE:
				table = score->realspec ? "spectators" : "players";
				break;

			default:
				table = "spectators";
				break;
		}

		Rocket_DSAddRow( "playerList", table, buf );
	}
}

void CG_LoadMapList()
{
	rocketInfo.data.mapList.clear();
	// Also list the maps in legacy .pk3 files (the 1.1 data) when
	// fs_legacypaks is on.
	for ( const std::string& mapName : FS::GetAvailableMaps( true ) )
	{
		rocketInfo.data.mapList.push_back( { mapName } );
	}

	std::sort(
		rocketInfo.data.mapList.begin(), rocketInfo.data.mapList.end(),
		[]( const mapInfo_t& a, const mapInfo_t& b ) { return Q_stricmp( a.mapLoadName.c_str(), b.mapLoadName.c_str() ) < 0; }
	);
}

static void CG_Rocket_BuildMapList( const char* )
{
	Rocket_DSClearTable( "mapList", "default" );
	CG_LoadMapList();

	for ( size_t i = 0; i < rocketInfo.data.mapList.size(); ++i )
	{
		char buf[ MAX_INFO_STRING ] = { 0 };
		Info_SetValueForKey( buf, "num", std::to_string( i ).c_str(), false );
		Info_SetValueForKey( buf, "mapName", rocketInfo.data.mapList[ i ].mapLoadName.c_str(), false );
		Info_SetValueForKey( buf, "mapLoadName", rocketInfo.data.mapList[ i ].mapLoadName.c_str(), false );

		Rocket_DSAddRow( "mapList", "default", buf );
	}

	rocketInfo.data.mapIndex = -1;
}

static void CG_Rocket_CleanUpMapList( const char* )
{
}

static void CG_Rocket_SetMapListIndex( const char*, int index )
{
	rocketInfo.data.mapIndex = index;
}

static void nullSortFunc( const char*, const char* )
{
}

static void nullExecFunc( const char* )
{
}

static void nullFilterFunc( const char*, const char* )
{
}

static int nullGetFunc( const char* )
{
	return -1;
}

static void nullSetFunc( const char*, int )
{
}

struct dataSourceCmd_t
{
	const char *name;
	void ( *build )( const char *args );
	void ( *sort )( const char *name, const char *sortBy );
	void ( *cleanup )( const char *table );
	void ( *set )( const char *table, int index );
	void ( *filter )( const char *table, const char *filter );
	void ( *exec )( const char *table );
	int  ( *get )( const char *table );
};

static void nullCleanFunc( char const* )
{
}

static const dataSourceCmd_t dataSourceCmdList[] =
{
	{ "alOutputs", &CG_Rocket_BuildAlOutputs, &nullSortFunc, &CG_Rocket_CleanUpAlOutputs, &CG_Rocket_SetAlOutputsOutput, &nullFilterFunc, &nullExecFunc, &CG_Rocket_GetAlOutputIndex },
	{ "demoList", &CG_Rocket_BuildDemoList, &nullSortFunc, &CG_Rocket_CleanUpDemoList, &CG_Rocket_SetDemoListDemo, &nullFilterFunc, &CG_Rocket_ExecDemoList, &nullGetFunc },
	{ "mapList", &CG_Rocket_BuildMapList, &nullSortFunc, &CG_Rocket_CleanUpMapList, &CG_Rocket_SetMapListIndex, &nullFilterFunc, &nullExecFunc, &nullGetFunc },
	{ "playerList", &CG_Rocket_BuildPlayerList, &nullSortFunc, &nullCleanFunc, &nullSetFunc, &nullFilterFunc, &nullExecFunc, &nullGetFunc },
	{ "resolutions", &CG_Rocket_BuildResolutionList, &nullSortFunc, &CG_Rocket_CleanUpResolutionList, &CG_Rocket_SetResolutionListResolution, &nullFilterFunc, &nullExecFunc, &CG_Rocket_GetResolutionListIndex},
	{ "server_browser", &CG_Rocket_BuildServerList, &CG_Rocket_SortServerList, &CG_Rocket_CleanUpServerList, &CG_Rocket_SetServerListServer, &CG_Rocket_FilterServerList, &CG_Rocket_ExecServerList, &nullGetFunc },
};

static const size_t dataSourceCmdListCount = ARRAY_LEN( dataSourceCmdList );

static int dataSourceCmdCmp( const void *a, const void *b )
{
	return Q_stricmp( ( const char * ) a, ( ( dataSourceCmd_t * ) b )->name );
}

void CG_Rocket_BuildDataSource( const char *dataSrc, const char *table )
{
	dataSourceCmd_t *cmd;

	// No data
	if ( !dataSrc )
	{
		return;

	}

	cmd = ( dataSourceCmd_t * ) bsearch( dataSrc, dataSourceCmdList, dataSourceCmdListCount, sizeof( dataSourceCmd_t ), dataSourceCmdCmp );

	if ( cmd )
	{
		cmd->cleanup( table );
		cmd->build( table );
	}
}

void CG_Rocket_SortDataSource( const char *dataSource, const char *name, const char *sortBy )
{
	dataSourceCmd_t *cmd;

	cmd = ( dataSourceCmd_t * ) bsearch( dataSource, dataSourceCmdList, dataSourceCmdListCount, sizeof( dataSourceCmd_t ), dataSourceCmdCmp );

	if ( cmd )
	{
		cmd->sort( name, sortBy );
	}
}

void CG_Rocket_SetDataSourceIndex( const char *dataSource, const char *table, int index )
{
	dataSourceCmd_t *cmd;

	cmd = ( dataSourceCmd_t * ) bsearch( dataSource, dataSourceCmdList, dataSourceCmdListCount, sizeof( dataSourceCmd_t ), dataSourceCmdCmp );

	if ( cmd )
	{
		cmd->set( table, index );
	}
}

void CG_Rocket_FilterDataSource( const char *dataSource, const char *table, const char *filter )
{
	dataSourceCmd_t *cmd;

	cmd = ( dataSourceCmd_t * ) bsearch( dataSource, dataSourceCmdList, dataSourceCmdListCount, sizeof( dataSourceCmd_t ), dataSourceCmdCmp );

	if ( cmd )
	{
		cmd->filter( table, filter );
	}
}

void CG_Rocket_ExecDataSource( const char *dataSource, const char *table )
{
	dataSourceCmd_t *cmd;

	cmd = ( dataSourceCmd_t * ) bsearch( dataSource, dataSourceCmdList, dataSourceCmdListCount, sizeof( dataSourceCmd_t ), dataSourceCmdCmp );

	if ( cmd )
	{
		cmd->exec( table );
	}
}

int CG_Rocket_GetDataSourceIndex( const char *dataSource, const char *table )
{
	dataSourceCmd_t *cmd;

	cmd = ( dataSourceCmd_t * ) bsearch( dataSource, dataSourceCmdList, dataSourceCmdListCount, sizeof( dataSourceCmd_t ), dataSourceCmdCmp );

	if ( cmd )
	{
		return cmd->get( table );
	}

	return -1;
}

void CG_Rocket_RegisterDataSources()
{
	for ( unsigned i = 0; i < dataSourceCmdListCount; ++i )
	{
		// Check that the commands are in increasing order so that it can be used by bsearch
		if ( i != 0 && Q_stricmp( dataSourceCmdList[ i - 1 ].name, dataSourceCmdList[ i ].name ) > 0 )
		{
			Log::Warn( "CGame dataSourceCmdList is in the wrong order for %s and %s", dataSourceCmdList[i - 1].name, dataSourceCmdList[ i ].name );
		}

		Rocket_RegisterDataSource( dataSourceCmdList[ i ].name );
	}
}

void CG_Rocket_CleanUpDataSources()
{
	for ( unsigned i = 0; i < dataSourceCmdListCount; ++i )
	{
		dataSourceCmdList[ i ].cleanup( nullptr );
	}
}
