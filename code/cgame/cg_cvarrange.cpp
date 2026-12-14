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
// cg_cvarrange.cpp -- what the server imposes on the client: the ranges of
// CS_CVARRANGES for the player's settings (see game/g_cvarrange.cpp), and
// the movement settings of CS_SERVERSETTINGS

#include "cg_local.h"

typedef struct {
	char		name[MAX_CVAR_RANGE_NAME];
	float		min;
	float		max;
	qboolean	stuck;		// could not be changed: reported once, then left alone
} cvarRange_t;

// time between two checks: reading a cvar is a call into the engine
#define CVAR_RANGE_CHECK_MSEC	250

// the cvar a vid_restart was last issued for without seeing its value
// change. It outlives the restart, which reloads the cgame.
#define RESTART_MARKER_CVAR		"cg_cvarRangeRestarted"

static cvarRange_t	cvarRanges[MAX_CVAR_RANGES];
static int			numCvarRanges;
static int			nextCheckTime;
static vmCvar_t		cg_cvarRangeRestarted;

// renderer cvars that are read on every frame. Any other r_ cvar is taken
// to need a vid_restart, which costs a reload but is never wrong.
static const char *liveRendererCvars[] = {
	"r_gamma",
	"r_exposure",
	"r_toneMapping",
	"r_FXAA",
	"r_bloom"
};

static qboolean CG_CvarNeedsRestart( const char *name ) {
	int		i;

	if ( Q_strnicmp( name, "r_", 2 ) ) {
		return qfalse;
	}
	for ( i = 0; i < (int)ARRAY_LEN( liveRendererCvars ); i++ ) {
		if ( !Q_stricmp( name, liveRendererCvars[i] ) ) {
			return qfalse;
		}
	}
	return qtrue;
}

/*
============
CG_CheckCvarRanges

Called every frame: a setting can be changed at any time from the
console, a menu or a config. Puts every listed cvar that is out of range
on its nearest bound. A renderer cvar that is read when the renderer
starts or the map loads only takes effect after a vid_restart, so one is
issued when such a cvar had to be changed. The values are in range after
it, so it is not issued twice.

Some of those cvars keep their old value until the restart. For them the
restart is issued once, and RESTART_MARKER_CVAR remembers it: if the
value is still out of range afterwards, the cvar cannot be changed from
here and is left alone.

A demo carries the list of the server it was recorded on, which is no
reason to change the viewer's settings.
============
*/
void CG_CheckCvarRanges( void ) {
	cvarRange_t	*range;
	char		buf[MAX_CVAR_VALUE_STRING];
	char		marker[MAX_CVAR_VALUE_STRING];
	const char	*bound;
	float		value;
	qboolean	restart, markerInRange;
	int			i, now;

	if ( !numCvarRanges || cg.demoPlayback ) {
		return;
	}

	now = trap_Milliseconds();
	if ( now < nextCheckTime ) {
		return;
	}
	nextCheckTime = now + CVAR_RANGE_CHECK_MSEC;

	trap_Cvar_VariableStringBuffer( RESTART_MARKER_CVAR, marker, sizeof( marker ) );
	markerInRange = qtrue;

	restart = qfalse;

	for ( i = 0, range = cvarRanges; i < numCvarRanges; i++, range++ ) {
		trap_Cvar_VariableStringBuffer( range->name, buf, sizeof( buf ) );
		if ( !buf[0] ) {
			// not a cvar of this client
			continue;
		}

		value = atof( buf );
		if ( value >= range->min && value <= range->max ) {
			range->stuck = qfalse;
			continue;
		}
		if ( range->stuck ) {
			if ( !Q_stricmp( marker, range->name ) ) {
				markerInRange = qfalse;
			}
			continue;
		}

		bound = BG_CvarRangeNumber( value < range->min ? range->min : range->max );
		trap_Cvar_Set( range->name, bound );

		// see if it took
		trap_Cvar_VariableStringBuffer( range->name, buf, sizeof( buf ) );
		value = atof( buf );
		if ( value < range->min || value > range->max ) {
			if ( CG_CvarNeedsRestart( range->name ) && Q_stricmp( marker, range->name ) ) {
				// probably waiting for the renderer to restart
				trap_Cvar_Set( RESTART_MARKER_CVAR, range->name );
				Q_strncpyz( marker, range->name, sizeof( marker ) );
				markerInRange = qfalse;
				restart = qtrue;
				continue;
			}
			if ( !Q_stricmp( marker, range->name ) ) {
				markerInRange = qfalse;
			}
			range->stuck = qtrue;
			CG_Printf( S_COLOR_YELLOW "This server allows %s from %s to %s, and it could not be changed.\n",
				range->name, BG_CvarRangeNumber( range->min ), BG_CvarRangeNumber( range->max ) );
			continue;
		}

		CG_Printf( "This server allows %s from %s to %s: it is now %s.\n", range->name,
			BG_CvarRangeNumber( range->min ), BG_CvarRangeNumber( range->max ), bound );

		if ( CG_CvarNeedsRestart( range->name ) ) {
			restart = qtrue;
		}
	}

	// the cvar of the marker is fine again, or no longer listed
	if ( marker[0] && markerInRange ) {
		trap_Cvar_Set( RESTART_MARKER_CVAR, "" );
	}

	if ( restart ) {
		trap_SendConsoleCommand( "vid_restart\n" );
	}
}

/*
============
CG_ParseCvarRanges

Called on load and when the server changes its list. The first check
waits for the first frame, which knows whether this is a demo.
============
*/
void CG_ParseCvarRanges( void ) {
	char		name[MAX_TOKEN_CHARS];
	const char	*s;
	const char	*p, *token;
	float		min, max;

	trap_Cvar_Register( &cg_cvarRangeRestarted, RESTART_MARKER_CVAR, "", 0 );

	numCvarRanges = 0;

	s = CG_ConfigString( CS_CVARRANGES );
	p = s;

	while ( 1 ) {
		token = COM_Parse( &p );
		if ( !token[0] ) {
			break;
		}
		Q_strncpyz( name, token, sizeof( name ) );

		token = COM_Parse( &p );
		if ( !token[0] ) {
			break;
		}
		min = atof( token );

		token = COM_Parse( &p );
		if ( !token[0] ) {
			break;
		}
		max = atof( token );

		if ( !BG_CvarRangeNameIsValid( name ) || min > max || numCvarRanges == MAX_CVAR_RANGES ) {
			continue;
		}

		Q_strncpyz( cvarRanges[numCvarRanges].name, name, sizeof( cvarRanges[0].name ) );
		cvarRanges[numCvarRanges].min = min;
		cvarRanges[numCvarRanges].max = max;
		cvarRanges[numCvarRanges].stuck = qfalse;
		numCvarRanges++;
	}


	// check on the next frame
	nextCheckTime = 0;
}

/*
============
CG_CvarRangeLimits

The range the server gives a cvar, for code that wants to show it.
Returns qfalse when the server does not limit it.
============
*/
qboolean CG_CvarRangeLimits( const char *name, float *min, float *max ) {
	int		i;

	for ( i = 0; i < numCvarRanges; i++ ) {
		if ( !Q_stricmp( cvarRanges[i].name, name ) ) {
			*min = cvarRanges[i].min;
			*max = cvarRanges[i].max;
			return qtrue;
		}
	}
	return qfalse;
}

/*
============
CG_ParseServerSettings

CS_SERVERSETTINGS: how the server moves players and how long its frames
are. A server that does not send it is taken to be an older build:
movement tied to the client's frame rate, and Dæmon's 40 frames a second.
============
*/
void CG_ParseServerSettings( void ) {
	const char	*info;
	const char	*s;

	info = CG_ConfigString( CS_SERVERSETTINGS );

	cgs.pmoveFixed = atoi( Info_ValueForKey( info, "pmove_fixed" ) ) ? qtrue : qfalse;

	s = Info_ValueForKey( info, "pmove_msec" );
	cgs.pmoveMsec = s[0] ? atoi( s ) : 8;
	if ( cgs.pmoveMsec < 8 ) {
		cgs.pmoveMsec = 8;
	} else if ( cgs.pmoveMsec > 33 ) {
		cgs.pmoveMsec = 33;
	}

	s = Info_ValueForKey( info, "frame_msec" );
	cgs.serverFrameMsec = s[0] ? atoi( s ) : 25;
	if ( cgs.serverFrameMsec < 1 ) {
		cgs.serverFrameMsec = 1;
	} else if ( cgs.serverFrameMsec > 200 ) {
		cgs.serverFrameMsec = 200;
	}
}
