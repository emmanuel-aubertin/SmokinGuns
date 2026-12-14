/*
===========================================================================
Copyright (C) 2005-2010 Smokin' Guns

This file is part of Smokin' Guns.

Smokin' Guns is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Smokin' Guns is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Smokin' Guns; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
// g_cvarrange.c -- the ranges this server allows for client settings
//
// The server publishes a list of "cvar min max" entries in CS_CVARRANGES.
// The cgame keeps each listed cvar inside its range (cg_cvarrange.c). That
// part relies on the client running the server's cgame. A setting that is also in the userinfo is checked here as well,
// and a client that keeps it out of range is dropped.

#include "g_local.h"

// the list goes out as one configstring, in one server command
#define MAX_CVAR_RANGE_STRING	900
// seconds of play a client has to bring a userinfo setting back in range
#define CVAR_RANGE_GRACE_SECONDS	10

typedef struct {
	char	name[MAX_CVAR_RANGE_NAME];
	float	min;
	float	max;
} cvarRange_t;

static cvarRange_t	cvarRanges[MAX_CVAR_RANGES];
static int			numCvarRanges;

typedef struct {
	const char	*name;
	float		min;
	float		max;
} defaultCvarRange_t;

// used unless g_cvarRanges is 0. An entry of the file named by
// g_cvarRangeFile replaces the entry of the same name, or removes it
static const defaultCvarRange_t defaultCvarRanges[] = {
	// field of view, at 4:3 (wider screens see more to the sides)
	{ "cg_fov",						90,		110 },
	// these brighten the world or flatten its shadows. Dæmon protects the
	// blunter ones (fullbright, ambient light, light map display) as cheats
	{ "r_gamma",					0.5f,	2 },
	{ "r_exposure",					0.5f,	2 },
	{ "r_overbrightDefaultExponent",	0,		2 },
	// light maps, not vertex light
	{ "r_lightMode",				3,		3 },
	// the server runs at 60 frames a second: ask for all its snapshots
	{ "snaps",						60,		125 },
	// a client that sends few packets warps on the other players' screens
	{ "cl_maxpackets",				60,		125 },
};

static int G_FindCvarRange( const char *name ) {
	int		i;

	for ( i = 0; i < numCvarRanges; i++ ) {
		if ( !Q_stricmp( cvarRanges[i].name, name ) ) {
			return i;
		}
	}
	return -1;
}

static void G_RemoveCvarRange( const char *name ) {
	int		i;

	i = G_FindCvarRange( name );
	if ( i < 0 ) {
		return;
	}
	numCvarRanges--;
	for ( ; i < numCvarRanges; i++ ) {
		cvarRanges[i] = cvarRanges[i + 1];
	}
}

static void G_SetCvarRange( const char *name, float min, float max ) {
	int		i;

	if ( min > max ) {
		G_Printf( S_COLOR_YELLOW "cvar range: %s has its minimum above its maximum, ignored\n", name );
		return;
	}

	i = G_FindCvarRange( name );
	if ( i < 0 ) {
		if ( numCvarRanges == MAX_CVAR_RANGES ) {
			G_Printf( S_COLOR_YELLOW "cvar range: more than %i entries, %s ignored\n", MAX_CVAR_RANGES, name );
			return;
		}
		i = numCvarRanges++;
		Q_strncpyz( cvarRanges[i].name, name, sizeof( cvarRanges[i].name ) );
	}
	cvarRanges[i].min = min;
	cvarRanges[i].max = max;
}

/*
============
G_LoadCvarRangeFile

One entry per line: <cvar> <min> <max>, or <cvar> off to remove a default
entry. // starts a comment.
============
*/
static void G_LoadCvarRangeFile( const char *filename ) {
	static char		buf[8192];
	char			name[MAX_TOKEN_CHARS];
	const char		*p, *token;
	fileHandle_t	f;
	int				len;
	float			min;

	// in <homepath>/game/
	len = trap_FS_FOpenFile( filename, &f, fsMode_t::FS_READ );
	if ( len < 0 || !f ) {
		// no file is the normal case
		return;
	}
	if ( len == 0 || len >= (int)sizeof( buf ) ) {
		trap_FS_FCloseFile( f );
		if ( len > 0 ) {
			G_Printf( S_COLOR_YELLOW "cvar range: %s is too large, ignored\n", filename );
		}
		return;
	}
	trap_FS_Read( buf, len, f );
	buf[len] = '\0';
	trap_FS_FCloseFile( f );

	p = buf;
	while ( 1 ) {
		token = COM_ParseExt( &p, qtrue );
		if ( !token[0] ) {
			break;
		}
		Q_strncpyz( name, token, sizeof( name ) );

		// a parse that finds the end of the line has already moved on to
		// the next one, so only skip the rest when there was a token
		token = COM_ParseExt( &p, qfalse );
		if ( !token[0] ) {
			G_Printf( S_COLOR_YELLOW "cvar range: %s has no range in %s\n", name, filename );
			continue;
		}
		if ( !BG_CvarRangeNameIsValid( name ) ) {
			G_Printf( S_COLOR_YELLOW "cvar range: bad cvar name \"%s\" in %s\n", name, filename );
			SkipRestOfLine( &p );
			continue;
		}
		if ( !Q_stricmp( token, "off" ) ) {
			G_RemoveCvarRange( name );
			SkipRestOfLine( &p );
			continue;
		}
		min = atof( token );

		token = COM_ParseExt( &p, qfalse );
		if ( !token[0] ) {
			G_Printf( S_COLOR_YELLOW "cvar range: %s has no maximum in %s\n", name, filename );
			continue;
		}
		G_SetCvarRange( name, min, atof( token ) );
		SkipRestOfLine( &p );
	}
}

/*
============
G_CheckClientCvarRanges

Looks at the settings the server can see for itself. Call with the
client's current userinfo.
============
*/
void G_CheckClientCvarRanges( gentity_t *ent, const char *userinfo ) {
	gclient_t	*client;
	const char	*s;
	float		value;
	int			i;

	client = ent->client;

	if ( ent->r.svFlags & SVF_BOT ) {
		client->pers.cvarRangeSeconds = 0;
		return;
	}

	for ( i = 0; i < numCvarRanges; i++ ) {
		s = Info_ValueForKey( userinfo, cvarRanges[i].name );
		if ( !s[0] ) {
			continue;
		}
		value = atof( s );
		if ( value < cvarRanges[i].min || value > cvarRanges[i].max ) {
			// keep counting if an earlier check failed too
			if ( !client->pers.cvarRangeSeconds ) {
				client->pers.cvarRangeSeconds = 1;
			}
			Q_strncpyz( client->pers.cvarRangeName, cvarRanges[i].name,
				sizeof( client->pers.cvarRangeName ) );
			return;
		}
	}

	client->pers.cvarRangeSeconds = 0;
}

/*
============
G_CheckCvarRanges

Called every server frame, after the clients have been run, so a client
is never dropped in the middle of its own think. Once a second, counts
the clients that are in the game with a userinfo setting out of range.
The cgame puts a setting back within a second or two, which sends a new
userinfo and clears cvarRangeSeconds: only a client that ignores the
list is dropped. Time spent loading the map does not count.
============
*/
void G_CheckCvarRanges( void ) {
	static int	lastCheck;
	gclient_t	*client;
	int			i;

	// level.time starts again after a map restart
	if ( level.time >= lastCheck && level.time - lastCheck < 1000 ) {
		return;
	}
	lastCheck = level.time;

	if ( !g_cvarRangeKick.integer ) {
		return;
	}

	for ( i = 0; i < level.maxclients; i++ ) {
		client = &level.clients[i];

		if ( client->pers.connected != CON_CONNECTED || !client->pers.cvarRangeSeconds ) {
			continue;
		}
		if ( client->pers.cvarRangeSeconds++ <= CVAR_RANGE_GRACE_SECONDS ) {
			continue;
		}

		G_LogPrintf( "CvarRange: %i %s: %s dropped\n", i,
			client->pers.cvarRangeName, client->pers.netname );
		client->pers.cvarRangeSeconds = 0;
		trap_DropClient( i, va( "has %s outside the range this server allows",
			client->pers.cvarRangeName ) );
	}
}

/*
============
G_InitCvarRanges

Builds the list and publishes it. Called at game start and by the
"cvarranges reload" server command.
============
*/
void G_InitCvarRanges( void ) {
	char	string[MAX_CVAR_RANGE_STRING];
	char	userinfo[MAX_INFO_STRING];
	const char	*entry;
	int		i;

	numCvarRanges = 0;

	if ( g_cvarRanges.integer ) {
		for ( i = 0; i < (int)ARRAY_LEN( defaultCvarRanges ); i++ ) {
			G_SetCvarRange( defaultCvarRanges[i].name, defaultCvarRanges[i].min, defaultCvarRanges[i].max );
		}
		if ( g_cvarRangeFile.string[0] ) {
			G_LoadCvarRangeFile( g_cvarRangeFile.string );
		}
	}

	string[0] = '\0';
	for ( i = 0; i < numCvarRanges; i++ ) {
		entry = va( "%s%s %s %s", i ? " " : "", cvarRanges[i].name,
			BG_CvarRangeNumber( cvarRanges[i].min ), BG_CvarRangeNumber( cvarRanges[i].max ) );
		if ( strlen( string ) + strlen( entry ) >= sizeof( string ) ) {
			G_Printf( S_COLOR_YELLOW "cvar range: the list is too long, %s and the entries after it are ignored\n",
				cvarRanges[i].name );
			numCvarRanges = i;
			break;
		}
		Q_strcat( string, sizeof( string ), entry );
	}
	trap_SetConfigstring( CS_CVARRANGES, string );

	// the list may have changed under the clients that are already here
	for ( i = 0; i < level.maxclients; i++ ) {
		if ( level.clients[i].pers.connected == CON_DISCONNECTED ) {
			continue;
		}
		trap_GetUserinfo( i, userinfo, sizeof( userinfo ) );
		G_CheckClientCvarRanges( &g_entities[i], userinfo );
	}
}

/*
============
Svcmd_CvarRanges_f

cvarranges          prints the list
cvarranges reload   reads g_cvarRangeFile again and sends the new list
============
*/
void Svcmd_CvarRanges_f( void ) {
	char	arg[MAX_TOKEN_CHARS];
	int		i;

	trap_Argv( 1, arg, sizeof( arg ) );
	if ( !Q_stricmp( arg, "reload" ) ) {
		G_InitCvarRanges();
	} else if ( arg[0] ) {
		G_Printf( "Usage: cvarranges [reload]\n" );
		return;
	}

	if ( !numCvarRanges ) {
		G_Printf( "No client setting is restricted (g_cvarRanges is %i).\n", g_cvarRanges.integer );
		return;
	}
	for ( i = 0; i < numCvarRanges; i++ ) {
		G_Printf( "%-24s %s to %s\n", cvarRanges[i].name,
			BG_CvarRangeNumber( cvarRanges[i].min ), BG_CvarRangeNumber( cvarRanges[i].max ) );
	}
}
