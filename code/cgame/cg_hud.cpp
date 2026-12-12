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
			items += "<span class=\"hud-star\">\uf005</span>";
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

/*
===================
Kill feed, top right

Every death, as in Counter-Strike 2: killer, weapon, victim, in the team's
colour, your own kills and death outlined. SG 1.1 listed only kills by
another player (CG_DrawDeathMessages); falls, drownings and the like only
went to the console, and here they get a symbol.
===================
*/

#define KILLFEED_MAX		6
#define KILLFEED_TIME		6000	// ms an entry stays
#define KILLFEED_TIME_MINE	9000	// ... when it's about you
#define KILLFEED_FADE		500

struct hudKill_t {
	int time;
	int attacker, target;	// client numbers; attacker -1 when nobody killed
	int mod;
	bool teamkill;
	std::string attackerName, targetName;
	int attackerTeam, targetTeam;
};

static std::deque<hudKill_t> hudKills;

static std::string CG_HudPlayerName( int client ) {
	if ( client < 0 || client >= MAX_CLIENTS ) {
		return "";
	}
	const char *info = CG_ConfigString( CS_PLAYERS + client );
	return info ? Color::StripColors( Info_ValueForKey( info, "n" ) ) : "";
}

void CG_HudAddKill( int attacker, int target, int mod, bool teamkill ) {
	hudKill_t kill;

	if ( attacker < 0 || attacker >= MAX_CLIENTS || attacker == target ) {
		attacker = -1;
	}
	kill.time = cg.time;
	kill.attacker = attacker;
	kill.target = target;
	kill.mod = mod;
	kill.teamkill = teamkill;
	kill.attackerName = CG_HudPlayerName( attacker );
	kill.targetName = CG_HudPlayerName( target );
	kill.attackerTeam = attacker >= 0 ? cgs.clientinfo[ attacker ].team : TEAM_FREE;
	kill.targetTeam = cgs.clientinfo[ target ].team;

	hudKills.push_front( kill );
	if ( hudKills.size() > KILLFEED_MAX ) {
		hudKills.pop_back();
	}
}

static const char *CG_HudTeamClass( int team ) {
	if ( cgs.gametype < GT_TEAM ) {
		return "";
	}
	return team == TEAM_RED ? " lawmen" : team == TEAM_BLUE ? " outlaws" : "";
}

// The weapon's picture, or a symbol (FontAwesome 4, as UTF-8: this RmlUi
// doesn't decode &#x...; references) for other deaths
static std::string CG_HudKillIcon( int mod ) {
	if ( mod > MOD_UNKNOWN && mod <= MOD_MOLOTOV ) {
		gitem_t *item = BG_FindItemForWeapon( (weapon_t) mod );
		return Str::Format( "<img class=\"kf-weapon%s\" src=\"/%s\"/>",
			item && item->xyrelation == 1 ? " square" : "", CG_WeaponSelectIcon( mod ) );
	}

	const char *glyph;
	switch ( mod ) {
	case MOD_FALLING:	glyph = "\uf063"; break;	// arrow down
	case MOD_WATER:		glyph = "\uf043"; break;	// drop
	case MOD_SLIME:
	case MOD_LAVA:		glyph = "\uf06d"; break;	// fire
	case MOD_TELEFRAG:	glyph = "\uf0e7"; break;	// bolt
	default:			glyph = "\uf00d"; break;	// cross
	}
	return Str::Format( "<span class=\"kf-glyph\">%s</span>", glyph );
}

bool CG_HudKillFeedRml( std::string &rml ) {
	int me = cg.snap->ps.clientNum;

	rml.clear();
	while ( !hudKills.empty() && ( hudKills.back().time > cg.time
		|| cg.time - hudKills.back().time > KILLFEED_TIME_MINE ) ) {
		hudKills.pop_back();
	}

	for ( const hudKill_t &kill : hudKills ) {
		bool mine = kill.attacker == me || kill.target == me;
		int left = ( mine ? KILLFEED_TIME_MINE : KILLFEED_TIME ) - ( cg.time - kill.time );

		if ( left <= 0 ) {
			continue;
		}
		// Fade out in steps, so the RML changes only a few times
		float alpha = left < KILLFEED_FADE ? ceilf( left * 5.f / KILLFEED_FADE ) / 5.f : 1.f;

		rml += Str::Format( "<div class=\"kf-row%s%s%s\" style=\"opacity: %.1f;\">",
			kill.attacker == me ? " mykill" : "", kill.target == me ? " mydeath" : "",
			kill.teamkill ? " teamkill" : "", alpha );
		if ( kill.attacker >= 0 ) {
			rml += Str::Format( "<span class=\"kf-name%s\">%s</span>", CG_HudTeamClass( kill.attackerTeam ),
				CG_EscapeHTMLText( kill.attackerName ) );
		}
		rml += CG_HudKillIcon( kill.mod );
		rml += Str::Format( "<span class=\"kf-name%s\">%s</span></div>", CG_HudTeamClass( kill.targetTeam ),
			CG_EscapeHTMLText( kill.targetName ) );
	}
	return true;
}

/*
===================
Hits: yours under the crosshair with a hit marker, the ones you take
above your health, in place of 1.1's console lines ("You hit Bob's head",
"Your leg is hit")
===================
*/

#define HITS_MAX			3
#define HIT_TIME			2200	// ms a hit line stays
#define HIT_FADE			400
#define HITMARKER_TIME		220

struct hudHit_t {
	int time;
	bool taken;
	std::string name, parts, range;
};

static std::deque<hudHit_t> hudHits;
static int hitMarkerTime, hitMarkerHead, hitMarkerKill;

void CG_HudAddHit( bool taken, const char *name, const std::vector<std::string> &parts ) {
	hudHit_t hit;

	hit.time = cg.time;
	hit.taken = taken;
	hit.name = Color::StripColors( name ? name : "" );
	for ( size_t i = 0; i < parts.size(); i++ ) {
		hit.parts += ( i ? ( i + 1 == parts.size() ? " & " : ", " ) : "" ) + parts[ i ];
	}

	if ( !taken ) {
		hitMarkerTime = cg.time;
		hitMarkerHead = std::find( parts.begin(), parts.end(), "head" ) != parts.end();
		hitMarkerKill = 0;
	}

	// Several pellets of one shot arrive together: one line per shot
	for ( hudHit_t &old : hudHits ) {
		if ( old.time == cg.time && old.taken == taken && old.name == hit.name ) {
			old.parts += ", " + hit.parts;
			return;
		}
	}
	hudHits.push_front( hit );
	if ( hudHits.size() > HITS_MAX * 2 ) {
		hudHits.pop_back();
	}
}

// 1.1's "At this range, your weapon's damage was reduced to x%"
void CG_HudAddRange( float ratio ) {
	for ( hudHit_t &hit : hudHits ) {
		if ( !hit.taken && cg.time - hit.time < 200 ) {
			hit.range = Str::Format( "-%.0f%%", ratio );
			return;
		}
	}
	hudHit_t hit;
	hit.time = cg.time;
	hit.taken = false;
	hit.range = Str::Format( "-%.0f%%", ratio );
	hudHits.push_front( hit );
}

static void CG_HudHitLines( std::string &rml, bool taken ) {
	int shown = 0;

	for ( const hudHit_t &hit : hudHits ) {
		int left = HIT_TIME - ( cg.time - hit.time );

		if ( hit.taken != taken || left <= 0 || hit.time > cg.time || shown == HITS_MAX ) {
			continue;
		}
		shown++;
		float alpha = left < HIT_FADE ? ceilf( left * 4.f / HIT_FADE ) / 4.f : 1.f;
		std::string range = hit.range.empty() ? "" : Str::Format(
			"<span class=\"hit-range\">%s %s</span>", _( "range" ), hit.range );

		if ( taken ) {
			rml += Str::Format( "<div class=\"hit-line taken\" style=\"opacity: %.2f;\">"
				"<span class=\"hit-part\">%s</span><span class=\"hit-by\">%s</span></div>", alpha,
				CG_EscapeHTMLText( hit.parts ), CG_EscapeHTMLText( hit.name ) );
		} else if ( !hit.parts.empty() ) {
			rml += Str::Format( "<div class=\"hit-line dealt\" style=\"opacity: %.2f;\">"
				"<span class=\"hit-name\">%s</span><span class=\"hit-part\">%s</span>%s</div>", alpha,
				CG_EscapeHTMLText( hit.name ), CG_EscapeHTMLText( hit.parts ), range );
		} else {
			rml += Str::Format( "<div class=\"hit-line dealt\" style=\"opacity: %.2f;\">%s</div>", alpha, range );
		}
	}
}

/*
===================
Damage numbers, Apex style: the damage each of your hits did floats up from
the point it landed, white on the body, amber on the head, steel blue when
the boiler plate took part of it, red on the killing hit.
cg_damageNumbers 1 shows each hit, 2 adds up hits on one target.
===================
*/

#define DMGNUM_TIME			900		// ms a number stays
#define DMGNUM_STACK_TIME	1300	// stacked: ms after the last hit
#define DMGNUM_FADE			300
#define DMGNUM_POP			120		// ms a fresh number is drawn bigger
#define DMGNUM_RISE			34.f	// dp a number climbs over its life
#define DMGNUM_MAX			12

struct hudDamage_t {
	int time, start;	// last hit, first hit
	int target;
	vec3_t origin;
	int damage, flags;
	int slot;			// sideways offset so close hits don't overlap
};

static std::deque<hudDamage_t> hudDamage;

void CG_HudAddDamage( int target, const vec3_t origin, int damage, int flags ) {
	hitMarkerTime = cg.time;
	hitMarkerHead = ( flags & DMGNUM_HEAD ) != 0;
	hitMarkerKill = ( flags & DMGNUM_KILL ) != 0;

	if ( cg_damageNumbers.integer == 2 ) {
		for ( hudDamage_t &d : hudDamage ) {
			if ( d.target == target && cg.time - d.time < DMGNUM_STACK_TIME - DMGNUM_FADE ) {
				d.damage += damage;
				d.flags |= flags;
				d.time = cg.time;
				VectorCopy( origin, d.origin );
				return;
			}
		}
	}

	static int slot;
	hudDamage_t d;
	d.time = d.start = cg.time;
	d.target = target;
	VectorCopy( origin, d.origin );
	d.damage = damage;
	d.flags = flags;
	d.slot = slot++ % 3;
	hudDamage.push_front( d );
	if ( hudDamage.size() > DMGNUM_MAX ) {
		hudDamage.pop_back();
	}
}

// Where a world point lands on screen, as fractions of the screen
static bool CG_HudProject( const vec3_t point, float *x, float *y ) {
	vec3_t delta;
	VectorSubtract( point, cg.refdef.vieworg, delta );

	float depth = DotProduct( delta, cg.refdef.viewaxis[ 0 ] );
	if ( depth < 8.f || !cg.refdef.width || !cg.refdef.height ) {
		return false;
	}
	float sx = -DotProduct( delta, cg.refdef.viewaxis[ 1 ] ) / depth / tanf( DEG2RAD( cg.refdef.fov_x * 0.5f ) );
	float sy = -DotProduct( delta, cg.refdef.viewaxis[ 2 ] ) / depth / tanf( DEG2RAD( cg.refdef.fov_y * 0.5f ) );
	if ( fabsf( sx ) > 1.1f || fabsf( sy ) > 1.1f ) {
		return false;
	}
	*x = ( cg.refdef.x + ( 0.5f + 0.5f * sx ) * cg.refdef.width ) / cgs.glconfig.vidWidth;
	*y = ( cg.refdef.y + ( 0.5f + 0.5f * sy ) * cg.refdef.height ) / cgs.glconfig.vidHeight;
	return true;
}

static void CG_HudDamageNumbers( std::string &rml ) {
	int life = cg_damageNumbers.integer == 2 ? DMGNUM_STACK_TIME : DMGNUM_TIME;

	for ( const hudDamage_t &d : hudDamage ) {
		int age = cg.time - d.time, left = life - age;
		float x, y;

		if ( left <= 0 || age < 0 || !CG_HudProject( d.origin, &x, &y ) ) {
			continue;
		}

		const char *kind = ( d.flags & DMGNUM_KILL ) ? " kill" : ( d.flags & DMGNUM_HEAD ) ? " head" :
			( d.flags & DMGNUM_PLATE ) ? " plate" : "";
		float alpha = left < DMGNUM_FADE ? left / (float) DMGNUM_FADE : 1.f;
		float rise = DMGNUM_RISE * ( cg.time - d.start ) / (float) life;
		if ( rise > DMGNUM_RISE ) {
			rise = DMGNUM_RISE;
		}

		rml += Str::Format( "<div class=\"dmgnum%s%s\" style=\"left: %.1f%%; top: %.1f%%; "
			"margin-left: %ddp; margin-top: %.0fdp; opacity: %.2f;\">%d</div>",
			kind, age < DMGNUM_POP ? " pop" : "", x * 100.f, y * 100.f,
			-80 + ( d.slot - 1 ) * 18, -30.f - rise, ceilf( alpha * 8.f ) / 8.f, d.damage );
	}
}

bool CG_HudHitsRml( std::string &rml ) {
	rml.clear();
	if ( cg.time < hitMarkerTime ) {
		hitMarkerTime = 0;
		hudHits.clear();
		hudDamage.clear();
	}

	std::string dealt, taken;
	CG_HudHitLines( dealt, false );
	CG_HudHitLines( taken, true );

	if ( hitMarkerTime && cg.time - hitMarkerTime < HITMARKER_TIME && CG_HudPlaying() ) {
		rml += Str::Format( "<div class=\"hitmarker%s\"><div class=\"hm a\"/><div class=\"hm b\"/>"
			"<div class=\"hm c\"/><div class=\"hm d\"/></div>",
			hitMarkerKill ? " kill" : hitMarkerHead ? " head" : "" );
	}
	if ( CG_HudPlaying() ) {
		CG_HudDamageNumbers( rml );
	}
	rml += "<div class=\"hits-dealt\">" + dealt + "</div>";
	rml += "<div class=\"hits-taken\">" + taken + "</div>";
	return true;
}

/*
===================
Chat: a box at the left, above the hits you take, as in Counter-Strike 2.
Messages fade after a while; all of them come back while you type
(messagemode, messagemode2), with the line being typed under them. With
the classic HUD, chat stays as 1.1's console lines.
===================
*/

#define CHAT_HISTORY		40
#define CHAT_SHOWN			6		// lines shown while not typing
#define CHAT_SHOWN_OPEN		12		// ... while typing
#define CHAT_TIME			12000	// ms a message stays
#define CHAT_FADE			800
#define CHAT_CARET_BLINK	500		// ms

struct hudChat_t {
	int time;
	int mode;			// SAY_ALL, SAY_TEAM, SAY_TELL; -1 for a server message
	int team;
	const char *tag;	// "Dead", "Spec" or nullptr
	std::string name, location, text;
};

static std::deque<hudChat_t> hudChat;

// The chat box is visible: like the rest of the modern HUD, but also at the
// end of a map and while spectating
bool CG_HudChatShown( void ) {
	return cg_hudStyle.integer == HUDSTYLE_MODERN && cg.snap && !cg.levelShot
		&& cg_draw2D.integer && !CG_Rocket_MenuWantsInput();
}

// A chat line from the server (G_Say): "[DEAD]" or "[SPEC]", then
//   Name^7 EC ": "                     to everyone,
//   EC "(Name^7" EC ")" EC ": "        to the team, ") (location)" when known,
//   EC "[Name^7" EC "]" EC ": "        a private message,
// then a colour code and the message. sender and mode come after the text
// from servers that send them (-1 otherwise). Returns false with the classic
// HUD, which keeps 1.1's chat.
bool CG_HudAddChat( const char *line, int sender, int mode ) {
	const char EC = '\x19';
	std::string s = line;
	hudChat_t chat;

	if ( cg_hudStyle.integer != HUDSTYLE_MODERN ) {
		return false;
	}

	chat.time = cg.time;
	chat.mode = mode;
	chat.team = TEAM_FREE;
	chat.tag = nullptr;
	if ( !s.compare( 0, 6, "[DEAD]" ) ) {
		chat.tag = "Dead";
		s.erase( 0, 6 );
	} else if ( !s.compare( 0, 6, "[SPEC]" ) ) {
		chat.tag = "Spec";
		s.erase( 0, 6 );
	}

	size_t end = s.rfind( std::string( 1, EC ) + ": " );
	if ( end == std::string::npos ) {
		// Not a player's message ("say" from the server console...)
		chat.mode = -1;
		chat.text = Color::StripColors( s );
	} else {
		std::string who = s.substr( 0, end ), name = who;
		std::string message = s.substr( end + 3 );

		if ( message.size() >= 2 && Q_IsColorString( message.c_str() ) ) {
			message.erase( 0, 2 );
		}
		if ( who.size() > 2 && who[ 0 ] == EC ) {
			size_t close = who.find( EC, 1 );

			name = who.substr( 2, close == std::string::npos ? std::string::npos : close - 2 );
			if ( chat.mode < 0 ) {
				chat.mode = who[ 1 ] == '[' ? SAY_TELL : SAY_TEAM;
			}
			if ( close != std::string::npos ) {
				std::string rest = who.substr( close + 1 );
				if ( rest.size() > 4 && !rest.compare( 0, 3, ") (" ) && rest.back() == ')' ) {
					chat.location = Color::StripColors( rest.substr( 3, rest.size() - 4 ) );
				}
			}
		} else if ( chat.mode < 0 ) {
			chat.mode = SAY_ALL;
		}
		chat.name = Color::StripColors( name );
		chat.text = Color::StripColors( message );

		if ( sender >= 0 && sender < MAX_CLIENTS && cgs.clientinfo[ sender ].infoValid ) {
			int team = cgs.clientinfo[ sender ].team;
			chat.team = team == TEAM_RED_SPECTATOR ? TEAM_RED
				: team == TEAM_BLUE_SPECTATOR ? TEAM_BLUE : team;
		}
	}

	hudChat.push_back( chat );
	if ( hudChat.size() > CHAT_HISTORY ) {
		hudChat.pop_front();
	}
	return true;
}

static std::string CG_HudChatLine( const hudChat_t &chat, float alpha ) {
	std::string rml = Str::Format( "<div class=\"chat-line%s\" style=\"opacity: %.1f;\">",
		chat.mode == SAY_TEAM ? " team" : chat.mode == SAY_TELL ? " tell" : chat.mode < 0 ? " server" : "",
		alpha );

	if ( chat.mode < 0 ) {
		return rml + "<span class=\"chat-text\">" + CG_EscapeHTMLText( chat.text ) + "</span></div>";
	}
	if ( chat.mode == SAY_TEAM ) {
		rml += "<span class=\"chat-tag team\">Team</span>";
	} else if ( chat.mode == SAY_TELL ) {
		rml += "<span class=\"chat-tag tell\">Private</span>";
	}
	if ( chat.tag ) {
		rml += Str::Format( "<span class=\"chat-tag dead\">%s</span>", chat.tag );
	}
	rml += Str::Format( "<span class=\"chat-name%s\">%s</span>", CG_HudTeamClass( chat.team ),
		CG_EscapeHTMLText( chat.name ) );
	if ( !chat.location.empty() ) {
		rml += "<span class=\"chat-loc\"> @ " + CG_EscapeHTMLText( chat.location ) + "</span>";
	}
	return rml + "<span class=\"chat-text\">: " + CG_EscapeHTMLText( chat.text ) + "</span></div>";
}

bool CG_HudChatRml( std::string &rml ) {
	std::string typed;
	int cursor;
	bool team;
	bool open = CG_ChatInput( typed, cursor, team );

	rml.clear();
	for ( hudChat_t &chat : hudChat ) {
		if ( chat.time > cg.time ) {
			// From an earlier map: keep it for the history, but not on screen
			chat.time = -CHAT_TIME;
		}
	}

	std::string lines;
	int shown = 0, max = open ? CHAT_SHOWN_OPEN : CHAT_SHOWN;
	for ( auto it = hudChat.rbegin(); it != hudChat.rend() && shown < max; ++it ) {
		int left = CHAT_TIME - ( cg.time - it->time );
		float alpha = 1.f;

		if ( !open ) {
			if ( left <= 0 ) {
				break;
			}
			// Fade out in steps, so the RML changes only a few times
			alpha = left < CHAT_FADE ? ceilf( left * 5.f / CHAT_FADE ) / 5.f : 1.f;
		}
		lines = CG_HudChatLine( *it, alpha ) + lines;
		shown++;
	}

	rml = Str::Format( "<div class=\"chat-box%s\">", open ? " open" : "" ) + lines;
	if ( open ) {
		cursor = std::min( std::max( cursor, 0 ), (int) typed.size() );
		team = team && cgs.gametype >= GT_TEAM;
		rml += Str::Format( "<div class=\"chat-input\"><span class=\"chat-mode%s\">%s</span>"
			"<span class=\"chat-field\">%s<span class=\"chat-caret%s\"/>%s</span></div>",
			team ? " team" : "", team ? "Team" : "All",
			CG_EscapeHTMLText( typed.substr( 0, cursor ) ),
			( trap_Milliseconds() / CHAT_CARET_BLINK ) & 1 ? " off" : "",
			CG_EscapeHTMLText( typed.substr( cursor ) ) );
	}
	rml += "</div>";
	return true;
}

/*
===================
Performance strip, top right

FPS, ping, packet loss, movement speed, game time and the network graph on
one dark strip above the kill feed, each number turning amber, then red,
when it gets poor, as Counter-Strike 2's telemetry and Apex Legends'
performance display. A lost connection shows under the score. 1.1's
settings choose what shows: cg_drawFPS, cg_lagometer (the graph: 1 with
the scores, 2 always), cg_drawspeed, cg_drawTimer; and cg_drawPing, new:
ping and loss always (1) or only while the connection is poor (2).
===================
*/

#define PERF_REFRESH		100		// ms between rebuilds of the strip
#define PERF_STATS			60		// snapshots ping and loss are taken over (3 s at 20 a second)
#define PERF_GRAPH_COLS		48		// snapshots in the network graph
#define PERF_GRAPH_MAX		300		// ms of ping at the graph's top
#define PERF_GRAPH_HEIGHT	20.f	// dp
#define PERF_FPS_WARN		60
#define PERF_FPS_BAD		30
#define PERF_PING_WARN		80
#define PERF_PING_BAD		150
#define PERF_LOSS_BAD		5.f		// % of snapshots lost

// Ping (the average of the snapshots that came) and the share lost, over
// the last PERF_STATS snapshots; false before any came
static bool CG_HudNetStats( int *ping, float *loss ) {
	int total = 0, got = 0, dropped = 0, value, flags;

	for ( int back = 0; back < PERF_STATS && CG_LagometerSnapshot( back, &value, &flags ); back++ ) {
		if ( value < 0 ) {
			dropped++;
		} else {
			total += value;
			got++;
		}
	}
	if ( !got && !dropped ) {
		return false;
	}
	*ping = got ? total / got : 999;
	*loss = 100.f * dropped / ( got + dropped );
	return true;
}

static const char *CG_HudPerfLevel( bool bad, bool warn ) {
	return bad ? " bad" : warn ? " warn" : "";
}

// The ping of each of the latest snapshots, newest at the right: green,
// amber when slow or held back by the rate setting, red when lost
static std::string CG_HudNetGraph( void ) {
	std::string rml = "<span class=\"perf-graph\">";
	int value, flags;

	for ( int back = 0; back < PERF_GRAPH_COLS && CG_LagometerSnapshot( back, &value, &flags ); back++ ) {
		int left = ( PERF_GRAPH_COLS - 1 - back ) * 2;
		const char *kind;
		float height;

		if ( value < 0 ) {
			kind = "bad";
			height = PERF_GRAPH_HEIGHT;
		} else {
			kind = value >= PERF_PING_BAD ? "bad"
				: value >= PERF_PING_WARN || ( flags & SNAPFLAG_RATE_DELAYED ) ? "warn" : "ok";
			height = std::max( 1.f, PERF_GRAPH_HEIGHT * std::min( value, PERF_GRAPH_MAX ) / PERF_GRAPH_MAX );
		}
		rml += Str::Format( "<span class=\"ng-col %s\" style=\"left: %ddp; height: %.1fdp;\"></span>",
			kind, left, height );
	}
	return rml + "</span>";
}

static std::string CG_HudPerfItem( const std::string &value, const char *unit, const char *level ) {
	return Str::Format( "<span class=\"perf-item%s\"><span class=\"perf-value\">%s</span>"
		"<span class=\"perf-unit\">%s</span></span>", level, value, unit );
}

bool CG_HudPerfRml( std::string &rml ) {
	static float fps;
	static int previous, lastBuild;
	static std::string built;

	// Count every frame, as CG_DrawFPS: real time, not the server's,
	// which drifts to correct for lag changes, timescales and the like
	int now = trap_Milliseconds();
	if ( previous ) {
		Util::UpdateFPSCounter( 0.5f, now - previous, fps );
	}
	previous = now;

	if ( lastBuild && now >= lastBuild && now - lastBuild < PERF_REFRESH ) {
		rml = built;
		return true;
	}
	lastBuild = now;

	int ping = 0;
	float loss = 0;
	bool net = CG_HudNetStats( &ping, &loss );
	bool interrupted = CG_ConnectionInterrupted();
	bool poor = net && ( ping >= PERF_PING_BAD || loss > 0 );
	bool graph = cg_lagometer.integer == 2 || ( cg_lagometer.integer == 1 && cg.showScores );
	std::string items;

	if ( graph ) {
		items += CG_HudNetGraph();
	}
	if ( cg_drawFPS.integer ) {
		items += CG_HudPerfItem( std::to_string( (int) ( fps + 0.5f ) ), "FPS",
			CG_HudPerfLevel( fps < PERF_FPS_BAD, fps < PERF_FPS_WARN ) );
	}
	if ( net && ( graph || cg_drawPing.integer == 1 || ( cg_drawPing.integer == 2 && poor ) ) ) {
		items += CG_HudPerfItem( std::to_string( ping ), "ms",
			CG_HudPerfLevel( ping >= PERF_PING_BAD, ping >= PERF_PING_WARN ) );
		items += CG_HudPerfItem( Str::Format( "%.0f%%", loss ), _( "loss" ),
			CG_HudPerfLevel( loss >= PERF_LOSS_BAD, loss > 0 ) );
	}
	if ( cg_drawspeed.integer ) {
		const float *vel = cg.snap->ps.velocity;
		// ignore vertical component of velocity, as 1.1
		int speed = (int) sqrtf( vel[ 0 ] * vel[ 0 ] + vel[ 1 ] * vel[ 1 ] );
		items += CG_HudPerfItem( std::to_string( speed ), "u/s", "" );
	}
	if ( cg_drawTimer.integer ) {
		items += CG_HudPerfItem( CG_HudClock( cg.time - cgs.levelStartTime ), "", "" );
	}

	rml = items.empty() ? "" : "<div class=\"perf-strip\">" + items + "</div>";
	if ( interrupted ) {
		rml += Str::Format( "<div class=\"perf-alert%s\"><span>%s</span></div>",
			( now >> 9 ) & 1 ? " dim" : "", _( "Connection interrupted" ) );
	}
	built = rml;
	return true;
}
