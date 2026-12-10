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
//
// cg_hud.cpp -- the modern in-game HUD (cg_hudStyle 1)
//
// Health, boiler plate, money and items bottom left, ammo bottom right and
// the score and round time top centre, drawn by RmlUi (ui/hud_status.rml,
// styles in ui/sg_ingame.rcss). Each part is built here as RML from the
// same player state the 1.1 HUD (ui/hud.menu, cg_newdraw.cpp) reads; the
// elements in cg_rocket_draw.cpp only swap it in when it changes.
// cg_hudStyle 0 keeps the 1.1 wooden HUD.

#include "cg_local.h"
#include "cg_key_name.h"
#include "rocket/rocket.h"

#define HUD_TRAIL_HOLD		400		// ms the damage trail stays before it shrinks
#define HUD_TRAIL_SPEED		0.09f	// health points per ms it then shrinks by
#define HUD_MONEY_TIME		2500	// ms a money change (+$50) stays on screen
#define HUD_KEY_REFRESH		1000	// ms between looks at the store key's binding
#define HUD_MAX_PIPS		20		// more rounds than this show as a bar

// A share between 0 and 1, for bar widths
#define HUD_FRACTION( x )	( std::min( 1.f, std::max( 0.f, (float) ( x ) ) ) )

// The parts of the modern HUD are visible
bool CG_ModernHudShown( void ) {
	return cg_hudStyle.integer == HUDSTYLE_MODERN && cg.snap && !cg.levelShot
		&& cg_draw2D.integer && cg_drawStatus.integer
		&& cg.snap->ps.pm_type != PM_INTERMISSION
		&& !CG_Rocket_MenuWantsInput();
}

static bool CG_HudPlaying( void ) {
	return cg.snap->ps.persistant[ PERS_TEAM ] < TEAM_SPECTATOR;
}

// The item icon's PNG copy (RmlUi doesn't draw the 1.1 shaders)
static std::string CG_HudItemIcon( const char *pickupName ) {
	gitem_t *item = BG_FindItem( pickupName );
	const char *name = item && item->icon ? item->icon : "";

	if ( const char *slash = strrchr( name, '/' ) ) {
		name = slash + 1;
	}
	return Str::Format( "/ui/assets/sg/store/%s.png", name );
}

/*
===================
Health, boiler plate, money and items
===================
*/

// The damage trail: the health just lost, shown lighter in the bar for a
// moment before it shrinks to the new value, as in Apex Legends.
static float CG_HudHealthTrail( int health ) {
	static int client = -1;
	static float trail;
	static int lastHealth, holdUntil, lastTime;
	int clientNum = cg.snap->ps.clientNum;

	if ( clientNum != client || health > lastHealth || cg.time < lastTime ) {
		client = clientNum;
		trail = health;
	} else if ( health < lastHealth ) {
		trail = std::max( trail, (float) lastHealth );
		holdUntil = cg.time + HUD_TRAIL_HOLD;
	} else if ( cg.time > holdUntil ) {
		trail = std::max( (float) health, trail - ( cg.time - lastTime ) * HUD_TRAIL_SPEED );
	}

	lastHealth = health;
	lastTime = cg.time;
	return trail;
}

// The last money change and when it happened, for the +$50 / -$12 tag
static int CG_HudMoneyChange( int money, int *changeTime ) {
	static int client = -1;
	static int lastMoney, delta, time;
	int clientNum = cg.snap->ps.clientNum;

	if ( clientNum != client || cg.time < time ) {
		client = clientNum;
		delta = time = 0;
	} else if ( money != lastMoney ) {
		// Changes close together add up, as several bills picked up at once
		delta = ( cg.time - time < HUD_MONEY_TIME ? delta : 0 ) + money - lastMoney;
		time = cg.time;
	}

	lastMoney = money;
	*changeTime = time;
	return delta;
}

// The key bound to the store, looked up once a second
static const std::string &CG_HudBuyKey( void ) {
	static std::string key;
	static int nextLook;

	if ( cg.time >= nextLook || cg.time < nextLook - HUD_KEY_REFRESH ) {
		std::vector<Keyboard::Key> keys = trap_Key_GetKeysForBinds( CG_CurrentBindTeam(), { "wq_buy" } )[ 0 ];

		key = keys.empty() ? "" : CG_KeyDisplayName( keys[ 0 ] );
		std::transform( key.begin(), key.end(), key.begin(), ::toupper );
		nextLook = cg.time + HUD_KEY_REFRESH;
	}
	return key;
}

static std::string CG_HudBar( const char *kind, float value, float trail, float max ) {
	float fill = max > 0 ? HUD_FRACTION( value / max ) * 100.f : 0.f;
	float back = max > 0 ? HUD_FRACTION( trail / max ) * 100.f : 0.f;
	std::string rml = Str::Format( "<div class=\"hud-bar %s\">", kind );

	if ( back > fill ) {
		rml += Str::Format( "<div class=\"hud-bar-trail\" style=\"width: %.1f%%;\"/>", back );
	}
	rml += Str::Format( "<div class=\"hud-bar-fill\" style=\"width: %.1f%%;\"/></div>", fill );
	return rml;
}

bool CG_HudVitalsRml( std::string &rml ) {
	rml.clear();
	if ( !CG_HudPlaying() ) {
		return true;
	}

	const playerState_t *ps = &cg.snap->ps;
	int health = std::max( 0, ps->stats[ STAT_HEALTH ] );
	int maxHealth = ps->stats[ STAT_MAX_HEALTH ] > 0 ? ps->stats[ STAT_MAX_HEALTH ] : 100;
	float trail = CG_HudHealthTrail( health );
	const char *level = health <= maxHealth / 4 ? " critical" : health <= maxHealth / 2 ? " low" : "";

	rml += Str::Format( "<div class=\"hud-health%s\"><div class=\"hud-hp\">%d</div>%s</div>",
		level, health, CG_HudBar( "health", health, trail, maxHealth ) );

	// Boiler plate, out of the 60 points one gives
	if ( ps->stats[ STAT_ARMOR ] > 0 ) {
		rml += Str::Format( "<div class=\"hud-plate\"><div class=\"hud-label\">%s %d</div>%s</div>",
			_( "Plate" ), ps->stats[ STAT_ARMOR ],
			CG_HudBar( "plate", ps->stats[ STAT_ARMOR ], 0, BOILER_PLATE ) );
	}

	// Money, gold while you can buy, with the store key, as 1.1 does
	int money = ps->stats[ STAT_MONEY ];
	bool canBuy = ( ps->stats[ STAT_FLAGS ] & SF_CANBUY ) && cgs.gametype != GT_DUEL;
	int changeTime;
	int delta = CG_HudMoneyChange( money, &changeTime );

	rml += Str::Format( "<div class=\"hud-money-row\"><span class=\"hud-money%s\">$%d</span>",
		canBuy ? " can-buy" : "", money );
	if ( delta && cg.time - changeTime < HUD_MONEY_TIME ) {
		rml += Str::Format( "<span class=\"hud-delta %s\">%s$%d</span>",
			delta > 0 ? "gain" : "spend", delta > 0 ? "+" : "-", abs( delta ) );
	}

	// Items: boiler plate, ammunition belt, the gold in Bank Robbery;
	// duel wins as stars
	std::string items;
	if ( cgs.gametype == GT_DUEL ) {
		for ( int i = 0; i < ps->stats[ STAT_WINS ] && i < 10; i++ ) {
			items += "<span class=\"hud-star\">&#xf005;</span>";
		}
	} else {
		if ( ps->stats[ STAT_ARMOR ] ) {
			items += Str::Format( "<img class=\"hud-item\" src=\"%s\"/>", CG_HudItemIcon( "Boiler Plate" ) );
		}
		if ( ps->powerups[ PW_BELT ] ) {
			items += Str::Format( "<img class=\"hud-item\" src=\"%s\"/>", CG_HudItemIcon( "Ammunition Belt" ) );
		}
		if ( ps->powerups[ PW_GOLD ] && cgs.gametype == GT_BR ) {
			items += Str::Format( "<img class=\"hud-item gold\" src=\"%s\"/>", CG_HudItemIcon( "Moneybag" ) );
		}
	}
	if ( canBuy && !CG_HudBuyKey().empty() ) {
		items += Str::Format( "<span class=\"hud-buy\"><span class=\"hud-key\">%s</span> %s</span>",
			CG_EscapeHTMLText( CG_HudBuyKey() ), _( "Buy" ) );
	}
	rml += Str::Format( "<div class=\"hud-items\">%s</div></div>", items );

	rml = "<div class=\"hud-panel\">" + rml + "</div>";
	return true;
}

/*
===================
Ammo
===================
*/

// One weapon's rounds as pips, spent ones hollow; a bar past HUD_MAX_PIPS
static std::string CG_HudPips( int loaded, int capacity ) {
	if ( capacity <= 1 ) {
		return "";
	}
	if ( capacity > HUD_MAX_PIPS ) {
		return Str::Format( "<div class=\"hud-roundbar\"><div class=\"hud-bar-fill\" style=\"width: %.1f%%;\"/></div>",
			HUD_FRACTION( (float) loaded / capacity ) * 100.f );
	}

	std::string rml = "<div class=\"hud-pips\">";
	for ( int i = 0; i < capacity; i++ ) {
		rml += i < loaded ? "<div class=\"hud-pip\"/>" : "<div class=\"hud-pip spent\"/>";
	}
	return rml + "</div>";
}

static const char *CG_HudAmmoLevel( int loaded, int capacity ) {
	if ( loaded <= 0 ) {
		return " empty";
	}
	return capacity > 1 && loaded * 4 <= capacity ? " low" : "";
}

bool CG_HudAmmoRml( std::string &rml ) {
	rml.clear();
	if ( !CG_HudPlaying() || cg.snap->ps.stats[ STAT_HEALTH ] <= 0 ) {
		return true;
	}

	const playerState_t *ps = &cg.snap->ps;
	int weapon = ps->weapon;

	if ( weapon <= WP_NONE || weapon >= WP_NUM_WEAPONS ) {
		return true;
	}

	CG_RegisterWeapon( weapon );
	gitem_t *item = cg_weapons[ weapon ].item;
	const char *name = item ? item->pickup_name : "";
	std::string icon = Str::Format( "/%s", CG_WeaponSelectIcon( weapon ) );
	int clip = bg_weaponlist[ weapon ].clip;
	int capacity = bg_weaponlist[ weapon ].clipAmmo;
	std::string count, pips, tag;

	if ( ps->weapon2 ) {
		// Two pistols: ps->weapon left, ps->weapon2 right, as 1.1's two
		// ammo boxes; two of the same type keep the left one's rounds in
		// ammo[WP_AKIMBO]
		int leftAmmo = ( ps->stats[ STAT_FLAGS ] & SF_SEC_PISTOL ) ? WP_AKIMBO : weapon;
		int left = ps->ammo[ leftAmmo ], right = ps->ammo[ ps->weapon2 ];
		int capacity2 = bg_weaponlist[ ps->weapon2 ].clipAmmo;

		name = _( "Double Pistols" );
		count = Str::Format( "<span class=\"hud-loaded%s\">%d</span><span class=\"hud-sep\">|</span>"
			"<span class=\"hud-loaded%s\">%d</span><span class=\"hud-reserve\"> / %d</span>",
			CG_HudAmmoLevel( left, capacity ), left, CG_HudAmmoLevel( right, capacity2 ), right,
			ps->ammo[ clip ] );
		pips = CG_HudPips( left, capacity ) + "<span class=\"hud-pipgap\"/>" + CG_HudPips( right, capacity2 );
		if ( ( !left || !right ) && ps->ammo[ clip ] > 0 ) {
			tag = _( "Reload" );
		}
	} else if ( clip ) {
		int loaded = ps->ammo[ weapon ];
		int reserve = ps->ammo[ clip ];

		count = Str::Format( "<span class=\"hud-loaded%s\">%d</span><span class=\"hud-reserve\"> / %d</span>",
			CG_HudAmmoLevel( loaded, capacity ), loaded, reserve );
		pips = CG_HudPips( loaded, capacity );
		if ( !loaded ) {
			tag = reserve > 0 ? _( "Reload" ) : _( "No ammo" );
		}
	} else if ( weapon == WP_KNIFE || weapon == WP_DYNAMITE || weapon == WP_MOLOTOV ) {
		// Thrown: how many you carry
		if ( ps->ammo[ weapon ] > 1 || weapon != WP_KNIFE ) {
			count = Str::Format( "<span class=\"hud-loaded\">%d</span>", std::max( 0, ps->ammo[ weapon ] ) );
		}
	}

	bool square = item && item->xyrelation == 1;
	rml = Str::Format( "<div class=\"hud-panel\"><div class=\"hud-weapon\">%s%s</div>"
		"<div class=\"hud-count\"><img class=\"hud-gun%s\" src=\"%s\"/>%s</div>"
		"<div class=\"hud-piprow\">%s</div></div>",
		tag.empty() ? "" : Str::Format( "<span class=\"hud-tag\">%s</span>", tag ), name ? name : "",
		square ? " square" : "", icon, count, pips );
	return true;
}

/*
===================
Score and time, top centre
===================
*/

static std::string CG_HudClock( int msec ) {
	int seconds = std::max( 0, msec ) / 1000;
	return Str::Format( "%d:%02d", seconds / 60, seconds % 60 );
}

bool CG_HudScoreRml( std::string &rml ) {
	rml.clear();

	const playerState_t *ps = &cg.snap->ps;
	std::string clock;
	bool hurry = false;

	// The round's time left (Bank Robbery, duel), else the map's time limit
	if ( cg.roundendtime && cg.roundendtime > cg.time ) {
		clock = CG_HudClock( cg.roundendtime - cg.time );
		hurry = cg.roundendtime - cg.time < 10000;
	} else if ( cgs.timelimit > 0 ) {
		int left = cgs.timelimit * 60000 - ( cg.time - cgs.levelStartTime );
		clock = CG_HudClock( left );
		hurry = left < 30000;
	}
	std::string middle = clock.empty() ? "" : Str::Format( "<div class=\"hud-clock%s\">%s</div>",
		hurry ? " hurry" : "", clock );

	if ( cgs.gametype >= GT_TEAM ) {
		int myTeam = ps->persistant[ PERS_TEAM ];
		rml = Str::Format(
			"<div class=\"hud-team lawmen%s\"><span class=\"hud-teamname\">%s</span><span class=\"hud-score\">%s</span></div>"
			"%s"
			"<div class=\"hud-team outlaws%s\"><span class=\"hud-score\">%s</span><span class=\"hud-teamname\">%s</span></div>",
			myTeam == TEAM_RED ? " mine" : "", _( "Lawmen" ),
			cgs.scores1 == SCORE_NOT_PRESENT ? "-" : std::to_string( cgs.scores1 ), middle,
			myTeam == TEAM_BLUE ? " mine" : "",
			cgs.scores2 == SCORE_NOT_PRESENT ? "-" : std::to_string( cgs.scores2 ), _( "Outlaws" ) );
		return true;
	}

	// Free for all and duel: your score and the best other one, as 1.1's
	// two quick scores (hidden while following in a duel, as there)
	if ( ps->persistant[ PERS_TEAM ] >= TEAM_SPECTATOR
		|| ( cgs.gametype == GT_DUEL && ( ps->pm_flags & PMF_FOLLOW ) && ps->pm_type != PM_CHASECAM ) ) {
		rml = middle;
		return true;
	}

	int mine = ps->persistant[ PERS_SCORE ];
	int other = mine != cgs.scores1 ? cgs.scores1 : cgs.scores2;
	std::string otherText = other == SCORE_NOT_PRESENT ? "-" : std::to_string( other );

	rml = Str::Format(
		"<div class=\"hud-team you mine\"><span class=\"hud-teamname\">%s</span><span class=\"hud-score\">%d</span></div>"
		"%s"
		"<div class=\"hud-team best\"><span class=\"hud-score\">%s</span><span class=\"hud-teamname\">%s</span></div>",
		_( "You" ), mine, middle, otherText,
		other != SCORE_NOT_PRESENT && other > mine ? _( "Leader" ) : _( "Next" ) );
	return true;
}
