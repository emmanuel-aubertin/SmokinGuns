/*
===========================================================================

Unvanquished GPL Source Code
Copyright (C) 2012 Unvanquished Developers

This file is part of the Unvanquished GPL Source Code (Unvanquished Source Code).
Adapted for Smokin' Guns in 2026: loading and download bars only.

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

// SG loads in one pass (CG_Init) and reports each step through
// CG_LoadingString. The bar moves with each step, slowing down toward the
// end since the number of steps depends on the map and the players.
static float CG_Rocket_GetLoadProgress()
{
	float steps = static_cast<float>( rocketInfo.loadingSteps );
	return 1.0f - expf( -steps / 30.0f );
}

static float CG_Rocket_DownloadProgress()
{
	float count = trap_Cvar_VariableValue("cl_downloadCount");
	float total = trap_Cvar_VariableValue("cl_downloadSize");
	if (total > 0 && count >= 0 && count <= total )
	{
		return count / total;
	}
	return 0.0f;
}


struct progressBarCmd_t
{
	const char *command;
	float( *get )();
	rocketElementType_t type;
};

static const progressBarCmd_t progressBarCmdList[] =
{
	{ "download", &CG_Rocket_DownloadProgress, ELEMENT_ALL },
	{ "overall", &CG_Rocket_GetLoadProgress, ELEMENT_LOADING },
};

static const size_t progressBarCmdListCount = ARRAY_LEN( progressBarCmdList );

static int progressBarCmdCmp( const void *a, const void *b )
{
	return Q_stricmp( ( const char * ) a, ( ( progressBarCmd_t * ) b )->command );
}

float CG_Rocket_ProgressBarValue( Str::StringRef name )
{
	progressBarCmd_t *cmd;

	// Get the progressBar command
	cmd = ( progressBarCmd_t * ) bsearch( name.c_str(), progressBarCmdList, progressBarCmdListCount, sizeof( progressBarCmd_t ), progressBarCmdCmp );

	if ( !cmd )
	{
		Log::Warn("progress bar command %s not found", name);
	}

	if ( cmd && CG_Rocket_IsCommandAllowed( cmd->type ) )
	{
		return cmd->get();
	}

	return 0;
}
