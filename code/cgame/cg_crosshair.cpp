/*
===========================================================================
Copyright (C) 2026 Smokin' Guns contributors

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

// cg_crosshair.cpp -- configurable line crosshair (static, dynamic, true spread)
//
// Purely visual: the spread shown is computed from the same values the server
// uses in FireWeapon() / ShotgunPattern(), but nothing here changes where
// bullets go.

#include "cg_local.h"
#include <algorithm>
#include <cmath>

static float Clamp255( int v ) {
	return std::min( 255, std::max( 0, v ) ) / 255.0f;
}

// Sizes are in pixels at 1080 lines and scale with the vertical resolution.
float CG_CrosshairPixelScale( void ) {
	return cgs.glconfig.vidHeight / 1080.0f;
}

void CG_CrosshairColor( vec4_t color ) {
	static const vec3_t presets[] = {
		{ 1.0f, 0.2f, 0.2f },	// 0 red
		{ 0.2f, 1.0f, 0.2f },	// 1 green
		{ 1.0f, 1.0f, 0.2f },	// 2 yellow
		{ 0.2f, 0.4f, 1.0f },	// 3 blue
		{ 0.2f, 1.0f, 1.0f },	// 4 cyan
	};
	int c = cg_crosshairColor.integer;

	if ( c >= 0 && c < (int)ARRAY_LEN( presets ) ) {
		VectorCopy( presets[c], color );
	} else {
		color[0] = Clamp255( cg_crosshairColorR.integer );
		color[1] = Clamp255( cg_crosshairColorG.integer );
		color[2] = Clamp255( cg_crosshairColorB.integer );
	}
	color[3] = Clamp255( cg_crosshairAlpha.integer );
}

/*
=================
CG_WeaponSpreadTan

Tangent of the largest angle a shot can stray from the aim, for the current
weapon and movement, mirroring the server. Returns 0 for weapons that don't
fire bullets or pellets.
=================
*/
static float CG_WeaponSpreadTan( qboolean withMovement ) {
	const playerState_t *ps = &cg.predictedPlayerState;
	int weapon = ps->weapon;
	float spread;
	gitem_t *item;

	if ( weapon <= WP_KNIFE || weapon >= WP_DYNAMITE ) {
		return 0.0f;
	}

	spread = bg_weaponlist[weapon].spread;
	item = BG_FindItemForWeapon( (weapon_t)weapon );

	// Shotguns: ShotgunPattern() uses the base spread, no movement or
	// game-type factors. The new pattern is circular and 1.45x wider.
	if ( item && item->weapon_sort == WS_SHOTGUN ) {
		return spread * ( cgs.newShotgunPattern ? 1.45f : 1.0f ) / 8192.0f;
	}

	if ( withMovement ) {
		usercmd_t cmd;

		trap_GetUserCmd( trap_GetCurrentCmdNumber(), &cmd );

		if ( cmd.forwardmove || cmd.rightmove ) {
			spread *= 1.4f;
		}
		if ( ps->weaponstate == WEAPON_JUMPING ) {
			spread *= 5.0f;
		} else if ( cmd.upmove < 0 ) {
			spread *= 0.65f;
		}
	}

	if ( cgs.gametype == GT_DUEL ) {
		if ( weapon != WP_PEACEMAKER ) {
			spread *= 0.8f;
		}
	} else {
		spread *= 0.8f * 0.55f;
	}

	// duel: aim settles during the draw at the start of the round
	if ( cgs.gametype == GT_DUEL && cg.introend
		&& cg.introend - DU_INTRO_DRAW - DU_INTRO_CAM <= cg.time
		&& cg.introend + DU_CROSSHAIR_FADE >= cg.time ) {
		float factor = 1.0f;

		if ( cg.introend + DU_CROSSHAIR_START <= cg.time ) {
			factor = 1.0f - ( cg.time - cg.introend - DU_CROSSHAIR_START ) / DU_CROSSHAIR_FADE;
		}
		spread += factor * 2000;
	}

	// Sharps with the scope fitted but not looking through it
	if ( weapon == WP_SHARPS && ps->powerups[PW_SCOPE] == 2 && ps->stats[STAT_WP_MODE] != 1 ) {
		spread *= 2;
	}

	return spread / 8192.0f;
}

// Convert a spread tangent to on-screen pixels at the current field of view.
static float CG_SpreadToPixels( float spreadTan ) {
	float halfFov = tan( DEG2RAD( cg.refdef.fov_x * 0.5f ) );

	if ( halfFov <= 0.0f ) {
		return 0.0f;
	}
	return spreadTan / halfFov * cg.refdef.width * 0.5f;
}

// The menu preview runs before a map has loaded cgs.media.
static qhandle_t CG_CrosshairWhite( void ) {
	static qhandle_t white;

	if ( cgs.media.whiteShader ) {
		return cgs.media.whiteShader;
	}
	if ( !white ) {
		white = trap_R_RegisterShader( "white", RSF_2D );
	}
	return white;
}

/*
=================
CG_DrawLineCrosshair

Draws the line crosshair centred on (cx, cy), in real screen pixels.
extraGap is added to the configured gap, in screen pixels.
=================
*/
void CG_DrawLineCrosshair( float cx, float cy, float extraGap, const vec4_t color ) {
	float s = CG_CrosshairPixelScale();
	float len = roundf( cg_crosshairLength.value * s );
	float thick = std::max<float>( 1.0f, roundf( cg_crosshairThickness.value * s ) );
	float gap = roundf( cg_crosshairGap.value * s + extraGap );
	float outline = 0.0f;
	float rects[5][4];
	int n = 0, i;
	vec4_t black;
	qhandle_t white = CG_CrosshairWhite();

	if ( cg_crosshairOutline.integer ) {
		outline = std::max<float>( 1.0f, roundf( cg_crosshairOutlineThickness.value * s ) );
	}

	cx = floorf( cx );
	cy = floorf( cy );
	float half = floorf( thick * 0.5f );

	if ( cg_crosshairStyle.integer == CROSSHAIR_DOT ) {
		// a square dot, centred like the lines' centre dot
		float size = std::max<float>( 1.0f, roundf( cg_crosshairDotSize.value * s ) );
		float dhalf = floorf( size * 0.5f );
		rects[n][0] = cx - dhalf;       rects[n][1] = cy - dhalf;       rects[n][2] = size;  rects[n][3] = size;  n++;
	} else {
		if ( len > 0 ) {
			// right, left, bottom, top
			rects[n][0] = cx + gap;         rects[n][1] = cy - half;        rects[n][2] = len;   rects[n][3] = thick; n++;
			rects[n][0] = cx - gap - len;   rects[n][1] = cy - half;        rects[n][2] = len;   rects[n][3] = thick; n++;
			rects[n][0] = cx - half;        rects[n][1] = cy + gap;         rects[n][2] = thick; rects[n][3] = len;   n++;
			if ( !cg_crosshairT.integer ) {
				rects[n][0] = cx - half;    rects[n][1] = cy - gap - len;   rects[n][2] = thick; rects[n][3] = len;   n++;
			}
		}
		if ( cg_crosshairDot.integer ) {
			rects[n][0] = cx - half;        rects[n][1] = cy - half;        rects[n][2] = thick; rects[n][3] = thick; n++;
		}
	}

	if ( outline > 0 ) {
		black[0] = black[1] = black[2] = 0.0f;
		black[3] = color[3];
		trap_R_SetColor( black );
		for ( i = 0; i < n; i++ ) {
			trap_R_DrawStretchPic( rects[i][0] - outline, rects[i][1] - outline,
				rects[i][2] + 2 * outline, rects[i][3] + 2 * outline, 0, 0, 1, 1, white );
		}
	}

	trap_R_SetColor( color );
	for ( i = 0; i < n; i++ ) {
		trap_R_DrawStretchPic( rects[i][0], rects[i][1], rects[i][2], rects[i][3], 0, 0, 1, 1, white );
	}
	trap_R_SetColor( NULL );
}

/*
=================
CG_CrosshairDynamicGap

Extra gap, in screen pixels, for the current style, eased so the lines
glide instead of jumping.
=================
*/
float CG_CrosshairDynamicGap( void ) {
	static float current;
	float target = 0.0f;

	switch ( cg_crosshairStyle.integer ) {
	case CROSSHAIR_DYNAMIC:
		// opens with movement, like CS: still = the configured gap
		target = CG_SpreadToPixels( CG_WeaponSpreadTan( qtrue ) )
			- CG_SpreadToPixels( CG_WeaponSpreadTan( qfalse ) );
		break;
	case CROSSHAIR_SPREAD:
		// the lines sit on the real spread circle
		target = CG_SpreadToPixels( CG_WeaponSpreadTan( qtrue ) );
		break;
	default:
		current = 0.0f;
		return 0.0f;
	}

	// clamp so a huge spread (duel intro, jumping) stays on screen
	target = std::min( target, cg.refdef.height * 0.4f );

	current += ( target - current ) * ( 1.0f - expf( -cg.frametime * 0.015f ) );
	return current;
}
