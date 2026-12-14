/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.
Copyright (C) 2000-2003 Iron Claw Interactive
Copyright (C) 2005-2013 Smokin' Guns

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
// cg_main.c -- initialization and primary entry point for cgame
#include "cg_local.h"
#include "engine/client/cg_msgdef.h"

#include "../ui/ui_shared.h"
// display context for new ui stuff
displayContextDef_t cgDC;

static Cvar::Cvar<bool> cg_weaponSwitchNumKeys("cg_weaponSwitchNumKeys", "use number keys to switch weapons (without binds)", Cvar::NONE, true);

int forceModelModificationCount = -1;

void CG_Init( int serverMessageNum, int clientNum, const GameStateCSs &gamestate, const WindowConfig &glconf );
void CG_Shutdown( void );

void _UI_Init( const WindowConfig & );
void _UI_Shutdown( void );
void _UI_KeyEvent( int key, qboolean down );
void _UI_MouseEvent( int absx, int absy );
void _UI_Refresh( int realtime, cgClientState_t cstate );

static itemDef_t messageEditItem;
static editFieldDef_t messageEditDef{};
std::string messageEditCmd;
static void MessageKeyEvent( int key ) {
	if ( key == K_ENTER || key == K_KP_ENTER ) {
		std::string chat = Cvar::GetValue(messageEditItem.cvar);
		if (!chat.empty()) {
			trap_SendConsoleCommand((messageEditCmd + " " + Cmd::Escape(chat)).c_str());
		}
		CG_Key_SetCatcher(CG_Key_GetCatcher() & ~KEYCATCH_MESSAGE);
	} else if ( key == K_ESCAPE ) {
		CG_Key_SetCatcher(CG_Key_GetCatcher() & ~KEYCATCH_MESSAGE);
	} else {
		Item_TextField_HandleKey(&messageEditItem, key);
	}
}

class MessageModeCmd : public Cmd::StaticCmd {
	bool team_;
public:
	MessageModeCmd(std::string name, bool team) :
		StaticCmd(std::move(name), "compose chat message"), team_(team) {}

	void Run(const Cmd::Args& args) const override {
		int oldCatch = CG_Key_GetCatcher();
		CG_Key_SetCatcher(oldCatch ^ KEYCATCH_MESSAGE);
		if (oldCatch & KEYCATCH_MESSAGE) {
			return;
		}
		messageEditItem = {};
		messageEditItem.typeData = &messageEditDef;
		messageEditItem.cvar = "ui_messageedit";
		messageEditDef = {};
		messageEditDef.maxChars = 999;

		if (team_) {
			messageEditCmd = "say_team";
		} else {
			messageEditCmd = "say";
		}

		Cvar::SetValue(messageEditItem.cvar, "");
	}
};
static MessageModeCmd messagemodeRegistration("messagemode", false);
static MessageModeCmd messagemode2Registration("messagemode2", true);

static MessageModeCmd messagemodePRegistration("message_public", false);
static MessageModeCmd messagemodeTRegistration("message_team", true);

// Smokin' Guns: the chat line being typed, for the modern chat box (cg_hud.cpp)
bool CG_ChatInput( std::string &text, int &cursor, bool &team ) {
	if ( !( CG_Key_GetCatcher() & KEYCATCH_MESSAGE ) || !messageEditItem.cvar ) {
		return false;
	}
	text = Cvar::GetValue( messageEditItem.cvar );
	cursor = messageEditItem.cursorPos;
	team = messageEditCmd == "say_team";
	return true;
}

static void RouteKeyEvent( int key, bool down ) {
	if ( CG_Key_GetCatcher() & KEYCATCH_UI ) {
		_UI_KeyEvent( key, down );
	} else if ( CG_Key_GetCatcher() & KEYCATCH_MESSAGE ) {
		if (down) MessageKeyEvent(key);
	} else if ( CG_Key_GetCatcher() & KEYCATCH_CGAME ) {
		CG_KeyEvent( key, down );
	}
}

#define NUM_CON_TIMES 4
static Cvar::Cvar<float> con_notifytime("con_notifytime", "how long in seconds to show console messages in-game", Cvar::NONE, 3);
static Cvar::Cvar<int> cl_conXOffset("cl_conXOffset", "", Cvar::NONE, 0);
static Cvar::Cvar<float> cg_conTextScale("cg_conTextScale", "in-game console text size", Cvar::NONE, 0.0f);
static struct {
	int time = 0;
	std::string text;
} conlog[NUM_CON_TIMES];
static unsigned current;
// DAEMON_TODO3 line wrap, unicode, ugly chat cursor...
void Con_DrawNotify (void)
{
	int		x, v;
	short	*text;
	int		time;
	int		skip;

	v = 0;
	int realtime = Sys::Milliseconds();
	for (unsigned i= current-NUM_CON_TIMES+1 ; i<=current ; i++)
	{
		// the modern HUD lists them (CG_HudNotifyLines)
		if ( CG_HudMessagesShown() )
			break;
		const auto& log = conlog[i % NUM_CON_TIMES];
		if (i < 0)
			continue;
		time = log.time;
		if (time == 0)
			continue;
		time = realtime - time;
		if (time > con_notifytime.Get()*1000)
			continue;

#ifdef DAEMON_TODO3
		if (cl.snap.ps.pm_type != PM_INTERMISSION && CG_Key_GetCatcher( ) & (KEYCATCH_UI | KEYCATCH_CGAME) ) {
			continue;
		}
#endif

		trap_R_SetColor( NULL );

		float scale = cg_conTextScale.Get();
		if ( scale <= 0.0f ) {
			int size = std::min(cgs.glconfig.vidHeight, cgs.glconfig.vidWidth);
			scale = std::max(1.0f, size / 700.f);
		}
		
		CG_DrawStringExt( 5 + cl_conXOffset.Get(), v * scale / cgs.screenYScale, log.text.c_str(), g_color_table[7],
			false, false, SMALLCHAR_WIDTH * scale / cgs.screenXScale, SMALLCHAR_HEIGHT * scale / cgs.screenYScale, 999);

		v += SMALLCHAR_HEIGHT;
	}

	trap_R_SetColor( NULL );

	// draw the chat line (the modern HUD's chat box draws its own)
	if ( ( CG_Key_GetCatcher( ) & KEYCATCH_MESSAGE ) && !CG_HudChatShown() )
	{
		std::string chat = Cvar::GetValue( messageEditItem.cvar );
		bool blinkOn = ( Sys::Milliseconds() / BLINK_DIVISOR ) & 1;
		if ( trap_Key_GetOverstrikeMode() ) {
			if ( blinkOn ) {
				chat.erase( messageEditItem.cursorPos, 1 );
				chat.insert( messageEditItem.cursorPos, "_" );
			}
		} else {
			chat.insert( messageEditItem.cursorPos, blinkOn ? "|" : " " );
		}

		chat.insert( 0, messageEditCmd + ": " );

		CG_DrawStringExt( 5 + cl_conXOffset.Get(), v / cgs.screenYScale + BIGCHAR_HEIGHT, chat.c_str(), g_color_table[7], false, true, BIGCHAR_WIDTH, BIGCHAR_HEIGHT, 999, false);
	}
}

/*
================
vmMain

This is the only way control passes into the module.
This must be the very first function compiled into the .q3vm file
================
*/
void VM::VMHandleSyscall(uint32_t id, Util::Reader reader) {
	int major = id >> 16;
	int minor = id & 0xffff;
	if (major == VM::QVM) {
		switch (minor) {
			case CG_STATIC_INIT:
				IPC::HandleMsg<CGameStaticInitMsg>(VM::rootChannel, std::move(reader), [] (int milliseconds) {
					VM::InitializeProxies(milliseconds);
					FS::Initialize();
					cmdBuffer.Init();
				});
				break;

			case CG_INIT:
				IPC::HandleMsg<CGameInitMsg>(VM::rootChannel, std::move(reader), [] (int serverMessageNum, int clientNum, const WindowConfig& windowConfig, const GameStateCSs& gamestate) {
					CG_Init(serverMessageNum, clientNum, gamestate, windowConfig);
					cmdBuffer.TryFlush();
				});
				break;

			case CG_SHUTDOWN:
				IPC::HandleMsg<CGameShutdownMsg>(VM::rootChannel, std::move(reader), [] {
					CG_Shutdown();
					_UI_Shutdown();
					// RmlUi must be shut down before the module is unloaded
					CG_Rocket_CleanUpDataSources();
					Rocket_Shutdown();
				});
				break;

			case CG_DRAW_ACTIVE_FRAME:
				IPC::HandleMsg<CGameDrawActiveFrameMsg>(VM::rootChannel, std::move(reader), [] (int serverTime, bool demoPlayback) {
					CG_DrawActiveFrame(serverTime, STEREO_CENTER, demoPlayback);
					Con_DrawNotify();
					cmdBuffer.TryFlush();
				});
				break;
#ifdef DAEMON_TODO3
		case CG_CROSSHAIR_PLAYER:
			return CG_CrosshairPlayer();
		case CG_LAST_ATTACKER:
			return CG_LastAttacker();
#endif
			case CG_KEY_DOWN_EVENT:
				IPC::HandleMsg<CGameKeyDownEventMsg>(VM::rootChannel, std::move(reader), [] (Keyboard::Key key, bool /*repeat*/, bool& consumed) {
					if ( CG_Rocket_MenuWantsInput() ) {
						// An RmlUi menu is open (cg_rocket.cpp)
						consumed = Rocket_ProcessKeyInput( key, true );
					} else if ( key == Keyboard::Key(K_ESCAPE) && !CG_Key_GetCatcher() ) {
						CG_Rocket_ToggleInGameMenu();
						consumed = true;
					} else if ( cg_weaponSwitchNumKeys.Get() && key.AsCharacter() >= '1' && key.AsCharacter() <= '4' ) {
						std::string cmd = "weapon ";
						cmd.push_back(key.AsCharacter());
						trap_SendConsoleCommand(cmd.c_str());
						consumed = true;
					} else {
						RouteKeyEvent(key.AsLegacyInt(), true);
						consumed = false;
					}
					cmdBuffer.TryFlush();
				});
				break;

			case CG_KEY_UP_EVENT:
				IPC::HandleMsg<CGameKeyUpEventMsg>(VM::rootChannel, std::move(reader), [] (Keyboard::Key key) {
					if ( CG_Rocket_MenuWantsInput() ) {
						Rocket_ProcessKeyInput( key, false );
					}
					RouteKeyEvent(key.AsLegacyInt(), false);
					cmdBuffer.TryFlush();
				});
				break;

			case CG_MOUSE_EVENT:
				IPC::HandleMsg<CGameMouseEventMsg>(VM::rootChannel, std::move(reader), [] (int dx, int dy) {
				});
				break;

#ifdef DAEMON_TODO2
		case CG_EVENT_HANDLING:
			CG_EventHandling(arg0);
			return 0;
#endif

			case CG_ROCKET_VM_INIT:
				IPC::HandleMsg<CGameRocketInitMsg>(VM::rootChannel, std::move(reader), [] (const WindowConfig& windowConfig) {
					_UI_Init(windowConfig);
					CG_Rocket_Init(windowConfig);
					cmdBuffer.TryFlush();
				});
				break;

			case CG_ROCKET_FRAME:
				IPC::HandleMsg<CGameRocketFrameMsg>(VM::rootChannel, std::move(reader), [] (cgClientState_t cs) {
					_UI_Refresh(trap_Milliseconds(), cs);
					CG_Rocket_Frame(cs);
					cmdBuffer.TryFlush();
				});
				break;
			case CG_MOUSE_POS_EVENT:
				IPC::HandleMsg<CGameMousePosEventMsg>(VM::rootChannel, std::move(reader), [] (int x, int y) {
					rocketInfo.cursor_pos.x = x;
					rocketInfo.cursor_pos.y = y;
					if ( rocketInfo.keyCatcher & KEYCATCH_UI_MOUSE ) {
						Rocket_MouseMove( x, y );
						cmdBuffer.TryFlush();
						return;
					}

					if ( trap_Key_GetCatcher() & KEYCATCH_CONSOLE ) return;

					if ( CG_Key_GetCatcher() & KEYCATCH_UI ) {
						_UI_MouseEvent(x / cgs.screenXScale, y / cgs.screenYScale);
					} else if (!(CG_Key_GetCatcher() & KEYCATCH_MESSAGE)) {
						CG_MouseEvent(x / cgs.screenXScale, y / cgs.screenYScale);
					}
					cmdBuffer.TryFlush();
				});
				break;

			case CG_CHARACTER_INPUT_EVENT:
				IPC::HandleMsg<CGameCharacterInputMsg>(VM::rootChannel, std::move(reader), [] (int c) {
					if ( CG_Rocket_MenuWantsInput() ) {
						Rocket_ProcessTextInput( c );
						cmdBuffer.TryFlush();
					} else if (c < 127) {
						RouteKeyEvent(c | K_CHAR_FLAG, true);
					}
				});
				break;

			case CG_CONSOLE_LINE:
				IPC::HandleMsg<CGameConsoleLineMsg>(VM::rootChannel, std::move(reader), [](std::string str) {
					CG_HudAddNotify( str );
					auto& log = conlog[++current % NUM_CON_TIMES];
					log.text = std::move(str);
					log.time = Sys::Milliseconds();
				});
				break;

			case CG_FOCUS_EVENT:
				IPC::HandleMsg<CGameFocusEventMsg>(VM::rootChannel, std::move(reader), [] (bool focus) {
					CG_FocusEvent( focus );
				});
				break;

		default:
			CG_Error( "vmMain: unknown command %i", minor );
			break;
		}
	} else if (major < VM::LAST_COMMON_SYSCALL) {
		VM::HandleCommonSyscall(major, minor, std::move(reader), VM::rootChannel);
	} else {
		Sys::Drop("unhandled VM major syscall number %i", major);
	}
}


cg_t				cg;
cgs_t				cgs;
centity_t			cg_entities[MAX_GENTITIES];
weaponInfo_t		cg_weapons[MAX_WEAPONS];
itemInfo_t			cg_items[MAX_ITEMS];
int					cg_burnTimes[MAX_CLIENTS];
// Smokin' Guns specific
cplane_t	cg_frustum[4];

// duel intermission points
vec3_t		cg_intermission_origin[MAX_MAPPARTS];
vec3_t		cg_intermission_angles[MAX_MAPPARTS];

vmCvar_t	cg_railTrailTime;
vmCvar_t	cg_centertime;
vmCvar_t	cg_runpitch;
vmCvar_t	cg_runroll;
vmCvar_t	cg_bobup;
vmCvar_t	cg_bobpitch;
vmCvar_t	cg_bobroll;
vmCvar_t	cg_swingSpeed;
vmCvar_t	cg_shadows;
vmCvar_t	cg_gibs;
vmCvar_t	cg_drawTimer;
vmCvar_t	cg_drawFPS;
vmCvar_t	cg_drawPing;
vmCvar_t	cg_drawSnapshot;
vmCvar_t	cg_draw3dIcons;
vmCvar_t	cg_drawIcons;
vmCvar_t	cg_drawAmmoWarning;
vmCvar_t	cg_drawCrosshair;
vmCvar_t	cg_drawCrosshairNames;
vmCvar_t	cg_drawRewards;
vmCvar_t	cg_crosshairSize;
vmCvar_t	cg_crosshairX;
vmCvar_t	cg_crosshairY;
vmCvar_t	cg_crosshairHealth;
vmCvar_t	cg_crosshairStyle;
vmCvar_t	cg_weaponSelectStyle;
vmCvar_t	cg_weaponSlots;
vmCvar_t	cg_weaponQuickSwitch;
vmCvar_t	cg_hudStyle;
vmCvar_t	cg_damageNumbers;
vmCvar_t	cg_crosshairLength;
vmCvar_t	cg_crosshairThickness;
vmCvar_t	cg_crosshairGap;
vmCvar_t	cg_crosshairDot;
vmCvar_t	cg_crosshairDotSize;
vmCvar_t	cg_crosshairT;
vmCvar_t	cg_crosshairOutline;
vmCvar_t	cg_crosshairOutlineThickness;
vmCvar_t	cg_crosshairColor;
vmCvar_t	cg_crosshairColorR;
vmCvar_t	cg_crosshairColorG;
vmCvar_t	cg_crosshairColorB;
vmCvar_t	cg_crosshairAlpha;
vmCvar_t	cg_draw2D;
vmCvar_t	cg_drawStatus;
vmCvar_t	cg_animSpeed;
vmCvar_t	cg_debugAnim;
vmCvar_t	cg_debugPosition;
vmCvar_t	cg_debugEvents;
vmCvar_t	cg_errorDecay;
vmCvar_t	cg_nopredict;
vmCvar_t	cg_noPlayerAnims;
vmCvar_t	cg_showmiss;
vmCvar_t	cg_footsteps;
vmCvar_t	cg_addMarks;
vmCvar_t	cg_brassTime;
vmCvar_t	cg_viewsize;
vmCvar_t	cg_drawGun;
vmCvar_t	cg_gun_frame;
vmCvar_t	cg_gun_x;
vmCvar_t	cg_gun_y;
vmCvar_t	cg_gun_z;
vmCvar_t	cg_tracerChance;
vmCvar_t	cg_tracerWidth;
vmCvar_t	cg_tracerLength;
vmCvar_t	cg_ignore;
vmCvar_t	cg_simpleItems;
vmCvar_t	cg_fov;
vmCvar_t	cg_thirdPerson;
vmCvar_t	cg_thirdPersonRange;
vmCvar_t	cg_thirdPersonAngle;
vmCvar_t	cg_lagometer;
vmCvar_t	cg_drawAttacker;
vmCvar_t	cg_synchronousClients;
vmCvar_t	cg_chatTime;
vmCvar_t	cg_chatHeight;
vmCvar_t	cg_chatWidth;
vmCvar_t	cg_chatMode;
vmCvar_t	cg_chatPosition;
vmCvar_t	cg_chatBigText;
vmCvar_t	cg_stats;
vmCvar_t	cg_buildScript;
vmCvar_t	cg_forceModel;
vmCvar_t	cg_paused;
vmCvar_t	cg_menu;
vmCvar_t	cg_blood;
vmCvar_t	cg_predictItems;
vmCvar_t	cg_deferPlayers;
vmCvar_t	cg_drawTeamOverlay;
vmCvar_t	cg_teamOverlayUserinfo;
vmCvar_t	cg_drawFriend;
vmCvar_t	pmove_fixed;
//vmCvar_t	cg_pmove_fixed;
vmCvar_t	pmove_msec;
vmCvar_t	cg_pmove_msec;
vmCvar_t	cg_cameraMode;
vmCvar_t	cg_cameraOrbit;
vmCvar_t	cg_cameraOrbitDelay;
vmCvar_t	cg_timescaleFadeEnd;
vmCvar_t	cg_timescaleFadeSpeed;
vmCvar_t	cg_timescale;
vmCvar_t	cg_noTaunt;

vmCvar_t	cg_redTeamName;
vmCvar_t	cg_blueTeamName;
vmCvar_t	cg_currentSelectedPlayer;
vmCvar_t	cg_currentSelectedPlayerName;
vmCvar_t	cg_enableDust;
vmCvar_t	cg_enableBreath;
vmCvar_t	cg_recordSPDemo;
vmCvar_t	cg_recordSPDemoName;

//unlagged - client options
vmCvar_t	cg_delag;
vmCvar_t	cg_debugDelag;
vmCvar_t	cg_drawBBox;
vmCvar_t	cg_cmdTimeNudge;
vmCvar_t	sv_fps;
vmCvar_t	cg_projectileNudge;
vmCvar_t	cg_optimizePrediction;
vmCvar_t	cl_timeNudge;
vmCvar_t	cg_latentSnaps;
vmCvar_t	cg_latentCmds;
vmCvar_t	cg_plOut;
//unlagged - client options

/*
======================================
SG Cvars // by Spoon, Hika, TheDoctor
======================================
*/

vmCvar_t		cg_buydebug;
vmCvar_t		cg_serverfraglimit;
vmCvar_t		cg_serverduellimit;

vmCvar_t		cg_impactparticles;
vmCvar_t		cg_gunsmoke;
vmCvar_t		cg_addguns;
vmCvar_t		cg_killmsg;
vmCvar_t		cg_hitmsg;
vmCvar_t		cg_hitfarmsg;
vmCvar_t		cg_ownhitmsg;
vmCvar_t		cg_playownflysound;
vmCvar_t		cg_showescape;
vmCvar_t		cg_debug;
vmCvar_t		cg_glowflares;
vmCvar_t		cg_boostfps;
vmCvar_t		cg_drawdebug;
vmCvar_t		cg_drawspeed;

//talk sound
vmCvar_t		cg_talksound;

//important button bindings
vmCvar_t		cg_button_attack[2];
vmCvar_t		cg_button_altattack[2];
/*vmCvar_t		cg_button_forward[2];
vmCvar_t		cg_button_back[2];
vmCvar_t		cg_button_moveleft[2];
vmCvar_t		cg_button_moveright[2];
vmCvar_t		cg_button_turnleft[2];
vmCvar_t		cg_button_turnright[2];*/

// key list, which button is down?
//qboolean	cg_keylist[K_LAST_KEY];

vec3_t			ai_nodes[MAX_AINODES];
vec3_t			ai_angles[MAX_AINODES];
int				ai_nodepointer;

qboolean		cg_cheats;

vmCvar_t		hit_model;

vmCvar_t		cg_warmupmessage;

vmCvar_t		cg_farclip;
vmCvar_t		cg_farclipValue;
vmCvar_t		cg_farclipZoomValue;

vmCvar_t		cg_mapLOD;

// experimental
vmCvar_t		cg_newShotgunPattern;
vmCvar_t		cg_maxMoney;
//vmCvar_t		cg_availablePlaylist;
vmCvar_t		cg_roundNoMoveTime;

/*int				frame_lower;
int				oldframe_lower;
float			backlerp_lower;

int				frame_upper;
int				oldframe_upper;
float			backlerp_upper;*/
int				sa_engine_inuse;

typedef struct {
	vmCvar_t	*vmCvar;
	const char		*cvarName;
	const char		*defaultString;
	int		cvarFlags;
} cvarTable_t;

#undef CVAR_ARCHIVE
#define CVAR_ARCHIVE 0

static cvarTable_t		cvarTable[] = {
	{ &cg_ignore, "cg_ignore", "0", 0 },	// used for debugging
	{ &cg_drawGun, "cg_drawGun", "1", CVAR_ARCHIVE },
	// the horizontal angle of a 4:3 view: wider screens see more to the
	// sides (CG_CalcFov). Servers limit it with a cvar range
	{ &cg_fov, "cg_fov", "90", CVAR_ARCHIVE },
	{ &cg_viewsize, "cg_viewsize", "100", CVAR_ARCHIVE },
	//{ &cg_shadows, "cg_shadows", "1", CVAR_ARCHIVE  },
	{ &cg_gibs, "cg_gibs", "1", CVAR_ARCHIVE  },
	{ &cg_draw2D, "cg_draw2D", "1", CVAR_ARCHIVE  },
	{ &cg_drawStatus, "cg_drawStatus", "1", CVAR_ARCHIVE  },
	{ &cg_drawTimer, "cg_drawTimer", "0", CVAR_ARCHIVE  },
	{ &cg_drawFPS, "cg_drawFPS", "0", CVAR_ARCHIVE  },
	// Smokin' Guns: ping and packet loss on the modern HUD: 0 never,
	// 1 always, 2 while the connection is poor
	{ &cg_drawPing, "cg_drawPing", "2", CVAR_ARCHIVE  },
	{ &cg_drawSnapshot, "cg_drawSnapshot", "0", CVAR_ARCHIVE  },
	{ &cg_draw3dIcons, "cg_draw3dIcons", "1", CVAR_ARCHIVE  },
	{ &cg_drawIcons, "cg_drawIcons", "1", CVAR_ARCHIVE  },
	{ &cg_drawAmmoWarning, "cg_drawAmmoWarning", "1", CVAR_ARCHIVE  },
	{ &cg_drawAttacker, "cg_drawAttacker", "1", CVAR_ARCHIVE  },
	{ &cg_drawCrosshair, "cg_drawCrosshair", "2", CVAR_ARCHIVE },
	{ &cg_drawCrosshairNames, "cg_drawCrosshairNames", "1", CVAR_ARCHIVE },
	{ &cg_drawRewards, "cg_drawRewards", "1", CVAR_ARCHIVE },
	{ &cg_crosshairSize, "cg_crosshairSize", "24", CVAR_ARCHIVE },
	{ &cg_crosshairHealth, "cg_crosshairHealth", "1", CVAR_ARCHIVE },
	{ &cg_crosshairX, "cg_crosshairX", "0", CVAR_ARCHIVE },
	{ &cg_crosshairY, "cg_crosshairY", "0", CVAR_ARCHIVE },
	{ &cg_crosshairStyle, "cg_crosshairStyle", "2", CVAR_ARCHIVE },
	{ &cg_weaponSelectStyle, "cg_weaponSelectStyle", "1", CVAR_ARCHIVE },
	{ &cg_weaponSlots, "cg_weaponSlots", "1", CVAR_ARCHIVE },
	{ &cg_weaponQuickSwitch, "cg_weaponQuickSwitch", "1", CVAR_ARCHIVE },
	{ &cg_hudStyle, "cg_hudStyle", "1", CVAR_ARCHIVE },
	{ &cg_damageNumbers, "cg_damageNumbers", "1", CVAR_ARCHIVE },
	{ &cg_crosshairLength, "cg_crosshairLength", "8", CVAR_ARCHIVE },
	{ &cg_crosshairThickness, "cg_crosshairThickness", "2", CVAR_ARCHIVE },
	{ &cg_crosshairGap, "cg_crosshairGap", "4", CVAR_ARCHIVE },
	{ &cg_crosshairDot, "cg_crosshairDot", "0", CVAR_ARCHIVE },
	{ &cg_crosshairDotSize, "cg_crosshairDotSize", "4", CVAR_ARCHIVE },
	{ &cg_crosshairT, "cg_crosshairT", "0", CVAR_ARCHIVE },
	{ &cg_crosshairOutline, "cg_crosshairOutline", "1", CVAR_ARCHIVE },
	{ &cg_crosshairOutlineThickness, "cg_crosshairOutlineThickness", "1", CVAR_ARCHIVE },
	{ &cg_crosshairColor, "cg_crosshairColor", "5", CVAR_ARCHIVE },
	{ &cg_crosshairColorR, "cg_crosshairColorR", "255", CVAR_ARCHIVE },
	{ &cg_crosshairColorG, "cg_crosshairColorG", "255", CVAR_ARCHIVE },
	{ &cg_crosshairColorB, "cg_crosshairColorB", "255", CVAR_ARCHIVE },
	{ &cg_crosshairAlpha, "cg_crosshairAlpha", "255", CVAR_ARCHIVE },
	{ &cg_brassTime, "cg_brassTime", "2500", CVAR_ARCHIVE },
	{ &cg_simpleItems, "cg_simpleItems", "0", CVAR_ARCHIVE },
	{ &cg_addMarks, "cg_marks", "1", CVAR_ARCHIVE },
	{ &cg_lagometer, "cg_lagometer", "1", CVAR_ARCHIVE },
	{ &cg_railTrailTime, "cg_railTrailTime", "400", CVAR_ARCHIVE  },
	{ &cg_gun_x, "cg_gunX", "0", CVAR_CHEAT },
	{ &cg_gun_y, "cg_gunY", "0", CVAR_CHEAT },
	{ &cg_gun_z, "cg_gunZ", "0", CVAR_CHEAT },
	{ &cg_centertime, "cg_centertime", "2", CVAR_CHEAT },
	{ &cg_runpitch, "cg_runpitch", "0.002", CVAR_ARCHIVE},
	{ &cg_runroll, "cg_runroll", "0.005", CVAR_ARCHIVE },
	{ &cg_bobup , "cg_bobup", "0.000", CVAR_CHEAT },
	{ &cg_bobpitch, "cg_bobpitch", "0.000", CVAR_CHEAT },
	{ &cg_bobroll, "cg_bobroll", "0.000", CVAR_CHEAT },
	{ &cg_swingSpeed, "cg_swingSpeed", "0.3", CVAR_CHEAT },
	{ &cg_animSpeed, "cg_animspeed", "1", CVAR_CHEAT },
	{ &cg_debugAnim, "cg_debuganim", "0", CVAR_CHEAT },
	{ &cg_debugPosition, "cg_debugposition", "0", CVAR_CHEAT },
	{ &cg_debugEvents, "cg_debugevents", "0", CVAR_CHEAT },
	{ &cg_errorDecay, "cg_errordecay", "100", 0 },
	{ &cg_nopredict, "cg_nopredict", "0", 0 },
	{ &cg_noPlayerAnims, "cg_noplayeranims", "0", CVAR_CHEAT },
	{ &cg_showmiss, "cg_showmiss", "0", 0 },
	{ &cg_footsteps, "cg_footsteps", "1", CVAR_CHEAT },
	{ &cg_tracerChance, "cg_tracerchance", "0.8", CVAR_CHEAT },
	{ &cg_tracerWidth, "cg_tracerwidth", "7", CVAR_CHEAT },
	{ &cg_tracerLength, "cg_tracerlength", "500", CVAR_CHEAT },
	{ &cg_thirdPersonRange, "cg_thirdPersonRange", "40", CVAR_CHEAT },
	{ &cg_thirdPersonAngle, "cg_thirdPersonAngle", "0", CVAR_CHEAT },
	{ &cg_thirdPerson, "cg_thirdPerson", "0", CVAR_CHEAT },
	{ &cg_chatTime, "cg_chatTime", "3000", CVAR_ARCHIVE  },
	{ &cg_chatHeight, "cg_chatHeight", "0", CVAR_ARCHIVE  },
	{ &cg_chatWidth, "cg_chatWidth", "50", CVAR_ARCHIVE  },
	{ &cg_chatMode, "cg_chatMode", "0", CVAR_ARCHIVE },
	{ &cg_chatPosition, "cg_chatPosition", "0", CVAR_ARCHIVE },
	{ &cg_chatBigText, "cg_chatBigText", "0", CVAR_ARCHIVE },
	{ &cg_forceModel, "cg_forceModel", "0", CVAR_ARCHIVE  },
	{ &cg_predictItems, "cg_predictItems", "1", CVAR_ARCHIVE },
	{ &cg_deferPlayers, "cg_deferPlayers", "0", CVAR_ARCHIVE },
	{ &cg_drawTeamOverlay, "cg_drawTeamOverlay", "0", CVAR_ARCHIVE },
	{ &cg_teamOverlayUserinfo, "teamoverlay", "0", GAMELOGIC_CVAR_ROM | CVAR_USERINFO },
	{ &cg_stats, "cg_stats", "0", 0 },
	{ &cg_drawFriend, "cg_drawFriend", "1", CVAR_ARCHIVE },
	// the following variables are created in other parts of the system,
	// but we also reference them here
	{ &cg_buildScript, "com_buildScript", "0", 0 },	// force loading of all possible data amd error on failures
	{ &cg_paused, "cl_paused", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_menu, "cl_menu", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_blood, "com_blood", "1", CVAR_ARCHIVE },
	{ &cg_synchronousClients, "g_synchronousClients", "0", 0 },
	{ &cg_redTeamName, "g_redteam", DEFAULT_REDTEAM_NAME, CVAR_ARCHIVE | CVAR_SERVERINFO | CVAR_USERINFO },
	{ &cg_blueTeamName, "g_blueteam", DEFAULT_BLUETEAM_NAME, CVAR_ARCHIVE | CVAR_SERVERINFO | CVAR_USERINFO },
	{ &cg_currentSelectedPlayer, "cg_currentSelectedPlayer", "0", CVAR_ARCHIVE},
	{ &cg_currentSelectedPlayerName, "cg_currentSelectedPlayerName", "", CVAR_ARCHIVE},
	{ &cg_enableDust, "g_enableDust", "0", CVAR_SERVERINFO},
	{ &cg_enableBreath, "g_enableBreath", "0", CVAR_SERVERINFO},
	{ &cg_recordSPDemo, "ui_recordSPDemo", "0", CVAR_ARCHIVE},
	{ &cg_recordSPDemoName, "ui_recordSPDemoName", "", CVAR_ARCHIVE},
	//added to SG <-
	{ &cg_farclip, "cg_farclip", "1", CVAR_ARCHIVE},
	{ &cg_farclipValue, "cg_farclipValue", "1", CVAR_ARCHIVE},
	{ &cg_farclipZoomValue, "cg_farclipZoomValue", "3", CVAR_ARCHIVE},

	{ &cg_mapLOD, "cg_mapLOD", "2", CVAR_ARCHIVE},

	{ &cg_newShotgunPattern, "cg_newShotgunPattern", "0", GAMELOGIC_CVAR_ROM},
	{ &cg_maxMoney, "cg_maxMoney", "0", GAMELOGIC_CVAR_ROM},
//	{ &cg_availablePlaylist, "cg_availablePlaylist", "0", GAMELOGIC_CVAR_ROM},
	{ &cg_roundNoMoveTime, "cg_roundNoMoveTime", "3", GAMELOGIC_CVAR_ROM},
	{ &cg_cameraOrbit, "cg_cameraOrbit", "0", CVAR_CHEAT},
	{ &cg_cameraOrbitDelay, "cg_cameraOrbitDelay", "50", CVAR_ARCHIVE},
	{ &cg_timescaleFadeEnd, "cg_timescaleFadeEnd", "1", 0},
	{ &cg_timescaleFadeSpeed, "cg_timescaleFadeSpeed", "0", 0},
	{ &cg_timescale, "timescale", "1", 0},
	{ &cg_cameraMode, "com_cameraMode", "0", CVAR_CHEAT},

	{ &pmove_fixed, "pmove_fixed", "0", 0},
	{ &pmove_msec, "pmove_msec", "8", 0},
	{ &cg_noTaunt, "cg_noTaunt", "0", CVAR_ARCHIVE},
//unlagged - client options
	{ &cg_delag, "cg_delag", "1", CVAR_ARCHIVE | CVAR_USERINFO },
	{ &cg_debugDelag, "cg_debugDelag", "0", CVAR_USERINFO | CVAR_CHEAT },
	{ &cg_drawBBox, "cg_drawBBox", "0", CVAR_CHEAT },
	{ &cg_cmdTimeNudge, "cg_cmdTimeNudge", "0", CVAR_ARCHIVE | CVAR_USERINFO },
	// this will be automagically copied from the server
	{ &sv_fps, "sv_fps", "20", 0 },
	{ &cg_projectileNudge, "cg_projectileNudge", "0", CVAR_ARCHIVE },
	{ &cg_optimizePrediction, "cg_optimizePrediction", "1", CVAR_ARCHIVE },
	{ &cl_timeNudge, "cl_timeNudge", "0", CVAR_ARCHIVE },
	{ &cg_latentSnaps, "cg_latentSnaps", "0", CVAR_USERINFO | CVAR_CHEAT },
	{ &cg_latentCmds, "cg_latentCmds", "0", CVAR_USERINFO | CVAR_CHEAT },
	{ &cg_plOut, "cg_plOut", "0", CVAR_USERINFO | CVAR_CHEAT },
//unlagged - client options
	//SG Cvars
//	{ &cg_sg_lefthanded, "sg_lefthanded", "0", CVAR_ARCHIVE},

	{ &cg_buydebug, "cg_buydebug", "0", CVAR_ARCHIVE },
	// used by the scoreboard, in score.menu
	{ &cg_serverfraglimit, "cg_serverfraglimit", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_serverduellimit, "cg_serverduellimit", "0", GAMELOGIC_CVAR_ROM },

	//to get amount of players in ui
	//{ &cg_teamredcount, "cg_teamredcount", "0", GAMELOGIC_CVAR_ROM },
	//{ &cg_teambluecount, "cg_teambluecount", "0", GAMELOGIC_CVAR_ROM },

//	{ &cg_roundmusic, "cg_roundmusic", "1", CVAR_ARCHIVE },
	{ &cg_impactparticles, "cg_impactparticles", "2", CVAR_ARCHIVE },
	{ &cg_gunsmoke, "cg_gunsmoke", "1", CVAR_ARCHIVE },
	{ &cg_addguns, "cg_addguns", "1", CVAR_ARCHIVE },
	{ &cg_killmsg, "cg_killmsg", "0", CVAR_ARCHIVE },
	{ &cg_playownflysound, "cg_flysound", "0", CVAR_ARCHIVE },
	{ &cg_showescape, "cg_showescape", "1", CVAR_ARCHIVE },
	{ &cg_debug, "cg_debug", "0", CVAR_ARCHIVE },
	{ &cg_glowflares, "cg_glowflares", "1", CVAR_ARCHIVE },
	{ &cg_boostfps, "cg_boostfps", "1", CVAR_ARCHIVE },
	{ &cg_drawdebug, "cg_drawdebug", "0", CVAR_CHEAT },
	{ &cg_drawspeed, "cg_drawspeed", "0", CVAR_ARCHIVE },
	{ &cg_hitmsg, "cg_hitmsg", "1", CVAR_ARCHIVE },
	{ &cg_hitfarmsg, "cg_hitfarmsg", "1", CVAR_ARCHIVE },
	{ &cg_ownhitmsg, "cg_ownhitmsg", "1", CVAR_ARCHIVE },

	//talk sound
	{ &cg_talksound, "cg_talksound", "1", CVAR_ARCHIVE },

	{ &hit_model, "hit_model", "0", CVAR_ARCHIVE|CVAR_CHEAT },
	{ &cg_warmupmessage, "cg_warmupmessage", "1", CVAR_ARCHIVE|CVAR_CHEAT },

	//important key bindings
	{ &cg_button_attack[0], "cl_button_attack1", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_button_attack[1], "cl_button_attack2", "0", GAMELOGIC_CVAR_ROM },

	{ &cg_button_altattack[0], "cl_button_altattack1", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_button_altattack[1], "cl_button_altattack2", "0", GAMELOGIC_CVAR_ROM },

	/*{ &cg_button_forward[0], "cl_button_forward1", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_button_forward[1], "cl_button_forward2", "0", GAMELOGIC_CVAR_ROM },

	{ &cg_button_back[0], "cl_button_back1", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_button_back[1], "cl_button_back2", "0", GAMELOGIC_CVAR_ROM },

	{ &cg_button_moveleft[0], "cl_button_moveleft1", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_button_moveleft[1], "cl_button_moveleft2", "0", GAMELOGIC_CVAR_ROM },

	{ &cg_button_moveright[0], "cl_button_moveright1", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_button_moveright[1], "cl_button_moveright2", "0", GAMELOGIC_CVAR_ROM },

	{ &cg_button_turnleft[0], "cl_button_turnleft1", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_button_turnleft[1], "cl_button_turnleft2", "0", GAMELOGIC_CVAR_ROM },

	{ &cg_button_turnright[0], "cl_button_turnright1", "0", GAMELOGIC_CVAR_ROM },
	{ &cg_button_turnright[1], "cl_button_turnright2", "0", GAMELOGIC_CVAR_ROM },*/

//	{ &cg_pmove_fixed, "cg_pmove_fixed", "0", CVAR_USERINFO | CVAR_ARCHIVE }
};

static int  cvarTableSize = ARRAY_LEN( cvarTable );

/*
=================
CG_RegisterCvars
=================
*/
void CG_RegisterCvars( void ) {
	int			i;
	cvarTable_t	*cv;
	char		var[MAX_TOKEN_CHARS];

	for ( i = 0, cv = cvarTable ; i < cvarTableSize ; i++, cv++ ) {
		trap_Cvar_Register( cv->vmCvar, cv->cvarName,
			cv->defaultString, cv->cvarFlags );
	}

	// DAEMON_TODO3 this shouldn't be an engine cvar, but it is
	cg_shadows.integer = trap_Cvar_VariableIntegerValue("cg_shadows");

	// see if we are also running the server on this machine
	trap_Cvar_VariableStringBuffer( "sv_running", var, sizeof( var ) );
	cgs.localServer = atoi( var );

	// see if the Smokin' Guns standalone engine is used.
	// If it is set "maliciously" from command line ... what the hell ...
	// The client will get a "Bad cgame system trap" message, when used in a VM
	trap_Cvar_VariableStringBuffer( "sa_engine_inuse", var, sizeof( var ) );
	sa_engine_inuse = atoi( var );

	forceModelModificationCount = cg_forceModel.modificationCount;

	trap_Cvar_Register(NULL, "model", DEFAULT_MODEL, CVAR_USERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register(NULL, "headmodel", DEFAULT_MODEL, CVAR_USERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register(NULL, "team_model", DEFAULT_TEAM_MODEL, CVAR_USERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register(NULL, "team_headmodel", DEFAULT_TEAM_HEAD, CVAR_USERINFO | CVAR_ARCHIVE );
}

/*
===================
CG_ForceModelChange
===================
*/
static void CG_ForceModelChange( void ) {
	int		i;

	for (i=0 ; i<MAX_CLIENTS ; i++) {
		const char		*clientInfo;

		clientInfo = CG_ConfigString( CS_PLAYERS+i );
		if ( !clientInfo[0] ) {
			continue;
		}
		CG_NewClientInfo( i );
	}
}

/*
=================
CG_UpdateCvars
=================
*/
void CG_UpdateCvars( void ) {
	int			i;
	cvarTable_t	*cv;

	for ( i = 0, cv = cvarTable ; i < cvarTableSize ; i++, cv++ ) {
//unlagged - client options
		// clamp the value between 0 and 999
		// negative values would suck - people could conceivably shoot other
		// players *long* after they had left the area, on purpose
		if ( cv->vmCvar == &cg_cmdTimeNudge ) {
			CG_Cvar_ClampInt( cv->cvarName, cv->vmCvar, 0, 999 );
		}
		// cl_timenudge less than -50 or greater than 50 doesn't actually
		// do anything more than -50 or 50 (actually the numbers are probably
		// closer to -30 and 30, but 50 is nice and round-ish)
		// might as well not feed the myth, eh?
		else if ( cv->vmCvar == &cl_timeNudge ) {
			CG_Cvar_ClampInt( cv->cvarName, cv->vmCvar, -50, 50 );
		}
		// don't let this go too high - no point
		else if ( cv->vmCvar == &cg_latentSnaps ) {
			CG_Cvar_ClampInt( cv->cvarName, cv->vmCvar, 0, 10 );
		}
		// don't let this get too large
		else if ( cv->vmCvar == &cg_latentCmds ) {
			CG_Cvar_ClampInt( cv->cvarName, cv->vmCvar, 0, MAX_LATENT_CMDS - 1 );
		}
		// no more than 100% packet loss
		else if ( cv->vmCvar == &cg_plOut ) {
			CG_Cvar_ClampInt( cv->cvarName, cv->vmCvar, 0, 100 );
		}
//unlagged - client options
		trap_Cvar_Update( cv->vmCvar );
	}

	// check for modications here

	// If team overlay is on, ask for updates from the server.  If it's off,
	// let the server know so we don't receive it
	if ( drawTeamOverlayModificationCount != cg_drawTeamOverlay.modificationCount ) {
		drawTeamOverlayModificationCount = cg_drawTeamOverlay.modificationCount;

		// FIXME E3 HACK
		trap_Cvar_Set( "teamoverlay", "1" );
	}

	// if force model changed
	if ( forceModelModificationCount != cg_forceModel.modificationCount ) {
		forceModelModificationCount = cg_forceModel.modificationCount;
		CG_ForceModelChange();
	}
}

int CG_CrosshairPlayer( void ) {
	if ( cg.time > ( cg.crosshairClientTime + 1000 ) ) {
		return -1;
	}
	return cg.crosshairClientNum;
}

int CG_LastAttacker( void ) {
	if ( !cg.attackerTime ) {
		return -1;
	}
	return cg.snap->ps.persistant[PERS_ATTACKER];
}

void QDECL CG_Printf( const char *msg, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start (argptr, msg);
	Q_vsnprintf (text, sizeof(text), msg, argptr);
	va_end (argptr);

	trap_Print( text );
}

void QDECL CG_Error( const char *msg, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start (argptr, msg);
	Q_vsnprintf (text, sizeof(text), msg, argptr);
	va_end (argptr);

	trap_Error( text );
}

void QDECL Com_Error( int level, const char *error, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start (argptr, error);
	Q_vsnprintf (text, sizeof(text), error, argptr);
	va_end (argptr);

	trap_Error( text );
}

void QDECL Com_Printf( const char *msg, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start (argptr, msg);
	Q_vsnprintf (text, sizeof(text), msg, argptr);
	va_end (argptr);

	trap_Print( text );
}

/*
================
CG_Argv
================
*/
const char *CG_Argv( int arg ) {
	static char	buffer[MAX_STRING_CHARS];

	trap_Argv( arg, buffer, sizeof( buffer ) );

	return buffer;
}


//========================================================================

/*
=================
CG_RegisterItemSounds

The server says this item is used on this level
=================
*/
static void CG_RegisterItemSounds( int itemNum ) {
	gitem_t			*item;
	char			data[MAX_QPATH];
	const char			*s, *start;
	int				len;

	item = &bg_itemlist[ itemNum ];

	if( item->pickup_sound ) {
		trap_S_RegisterSound( item->pickup_sound, qfalse );
	}

	// parse the space seperated precache string for other media
	s = item->sounds;
	if (!s || !s[0])
		return;

	while (*s) {
		start = s;
		while (*s && *s != ' ') {
			s++;
		}

		len = s-start;
		if (len >= MAX_QPATH || len < 5) {
			CG_Error( "PrecacheItem: %s has bad precache string",
				item->classname);
			return;
		}
		memcpy (data, start, len);
		data[len] = 0;
		if ( *s ) {
			s++;
		}

		if ( !strcmp(data+len-3, "wav" )) {
			trap_S_RegisterSound( data, qfalse );
		}
	}
}


/*
=================
CG_RegisterSounds

called during a precache command
=================
*/
static void CG_RegisterSounds( void ) {
	int		i;
	char	items[MAX_ITEMS+1];
	char	name[MAX_QPATH];
	const char	*soundName;

	CG_LoadingStage(1);

	cgs.media.tracerSound = trap_S_RegisterSound( "sound/weapons/machinegun/buletby1.wav", qfalse );
	cgs.media.selectSound = trap_S_RegisterSound( "sound/weapons/change.wav", qfalse );
	cgs.media.snd_pistol_raise = trap_S_RegisterSound( "sound/weapons/changeto_pistol.wav", qfalse);
	cgs.media.snd_winch66_raise = trap_S_RegisterSound( "sound/weapons/changeto_winch66.wav", qfalse);
	cgs.media.snd_lightn_raise = trap_S_RegisterSound( "sound/weapons/changeto_lightning.wav", qfalse);
	cgs.media.snd_sharps_raise = trap_S_RegisterSound( "sound/weapons/changeto_sharps.wav", qfalse);
	cgs.media.snd_shotgun_raise = trap_S_RegisterSound( "sound/weapons/changeto_shotgun.wav", qfalse);
	cgs.media.snd_winch97_raise = trap_S_RegisterSound( "sound/weapons/changeto_winch97.wav", qfalse);
	CG_LoadingStage(1);

	cgs.media.noAmmoSound = trap_S_RegisterSound( "sound/weapons/noammo.wav", qfalse );

	cgs.media.talkSound = trap_S_RegisterSound( "sound/player/talk.wav", qfalse );
	cgs.media.talkSound1 = trap_S_RegisterSound( "sound/player/talk1.wav", qfalse );
	cgs.media.talkSound2 = trap_S_RegisterSound( "sound/player/talk2.wav", qfalse );
	cgs.media.talkSound3 = trap_S_RegisterSound( "sound/player/talk3.wav", qfalse );
	CG_LoadingStage(1);
	cgs.media.landSound = trap_S_RegisterSound( "sound/player/land1.wav", qfalse);

	cgs.media.watrInSound = trap_S_RegisterSound( "sound/player/watr_in.wav", qfalse);
	cgs.media.watrOutSound = trap_S_RegisterSound( "sound/player/watr_out.wav", qfalse);
	cgs.media.watrUnSound = trap_S_RegisterSound( "sound/player/watr_un.wav", qfalse);

	// death sounds
	cgs.media.snd_death[0] = trap_S_RegisterSound ( "sound/player/death_default.wav", qfalse);
	cgs.media.snd_death[1] = trap_S_RegisterSound ( "sound/player/death_head.wav", qfalse);
	cgs.media.snd_death[2] = cgs.media.snd_death[3] =
		trap_S_RegisterSound ( "sound/player/death_arm.wav", qfalse);
	cgs.media.snd_death[4] = trap_S_RegisterSound ( "sound/player/death_chest.wav", qfalse);
	cgs.media.snd_death[5] = trap_S_RegisterSound ( "sound/player/death_stomach.wav", qfalse);
	cgs.media.snd_death[6] = cgs.media.snd_death[7] =
		trap_S_RegisterSound ( "sound/player/death_leg.wav", qfalse);
	cgs.media.snd_death[8] = cgs.media.snd_death[9] =
		trap_S_RegisterSound ( "sound/player/death_falloff.wav", qfalse);
	cgs.media.snd_death[10] = trap_S_RegisterSound ( "sound/player/death_land.wav", qfalse);

	for (i=0 ; i<4 ; i++) {
		Com_sprintf (name, sizeof(name), "sound/footsteps/step%i.wav", i+1);
		cgs.media.footsteps[FOOTSTEP_NORMAL][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/footsteps/splash%i.wav", i+1);
		cgs.media.footsteps[FOOTSTEP_SPLASH][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/footsteps/clank%i.wav", i+1);
		cgs.media.footsteps[FOOTSTEP_METAL][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/footsteps/snow%i.wav", i+1);
		cgs.media.footsteps[FOOTSTEP_SNOW][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/footsteps/sand%i.wav", i+1);
		cgs.media.footsteps[FOOTSTEP_SAND][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/footsteps/grass%i.wav", i+1);
		cgs.media.footsteps[FOOTSTEP_GRASS][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/footsteps/cloth%i.wav", i+1);
		cgs.media.footsteps[FOOTSTEP_CLOTH][i] = trap_S_RegisterSound (name, qfalse);
	}

	CG_LoadingStage(1);

	// only register the items that the server says we need
	Q_strncpyz(items, CG_ConfigString(CS_ITEMS), sizeof(items));

	for ( i = 1 ; i < bg_numItems ; i++ ) {
//		if ( items[ i ] == '1' || cg_buildScript.integer ) {
			CG_RegisterItemSounds( i );

			if(!(i%5))
				CG_LoadingStage(1);
//		}
	}

	for ( i = 1 ; i < MAX_SOUNDS ; i++ ) {
		soundName = CG_ConfigString( CS_SOUNDS+i );
		if ( !soundName[0] ) {
			break;
		}
		if ( soundName[0] == '*' ) {
			continue;	// custom sound
		}
		if(!(i%5))
			CG_LoadingStage(1);
		cgs.gameSounds[i] = trap_S_RegisterSound( soundName, qfalse );
	}

	// FIXME: only needed with item
	for (i=0 ; i<6 ; i++) {
		Com_sprintf (name, sizeof(name), "sound/weapons/ric%i.wav", i+1);
		cgs.media.sfx_ric[i] = trap_S_RegisterSound (name, qfalse);
	}
	cgs.media.sfx_rockexp = trap_S_RegisterSound ("sound/weapons/exp_1.wav", qfalse);
	//Spoon Sounds
	//round sounds
	/*cgs.media.roundstart = trap_S_RegisterSound( "sound/music/roundstart.wav", qfalse);
	cgs.media.roundwin = trap_S_RegisterSound( "sound/music/roundwin.wav", qfalse );
	cgs.media.roundlost = trap_S_RegisterSound( "sound/music/roundlost.wav", qfalse );*/

	cgs.media.knifehit = trap_S_RegisterSound( "sound/weapons/knife_hitflesh.wav", qfalse );
	cgs.media.knifehit2 = trap_S_RegisterSound ("sound/weapons/knife_hitwall.wav", qfalse);
	cgs.media.dynamiteburn = trap_S_RegisterSound("sound/weapons/dyn_burn.wav", qfalse);

	CG_LoadingStage(1);

	cgs.media.du_medal_snd = trap_S_RegisterSound( "sound/misc/du_medal.wav", qfalse);
	cgs.media.du_won_snd = trap_S_RegisterSound( "sound/misc/du_won.wav", qfalse);

	cgs.media.boilerhit = trap_S_RegisterSound("sound/damage/boiler.wav", qfalse);
	cgs.media.dynamitezundan = trap_S_RegisterSound("sound/weapons/dyn_burn2.wav", qfalse);
	cgs.media.sfxglassgib[0] = trap_S_RegisterSound("sound/gibs/glass1.wav", qfalse);
	cgs.media.sfxglassgib[1] = trap_S_RegisterSound("sound/gibs/glass2.wav", qfalse);
	cgs.media.sfxstonegib = trap_S_RegisterSound("sound/gibs/stone1.wav", qfalse);

	cgs.media.underwater = trap_S_RegisterSound("sound/player/underwater.wav", qfalse);
	cgs.media.taunt[0] = trap_S_RegisterSound("sound/player/taunt.wav", qfalse);
	cgs.media.taunt[1] = trap_S_RegisterSound("sound/player/spin.wav", qfalse);

	cgs.media.peacem_reload2 = trap_S_RegisterSound("sound/weapons/peacem_reload2.wav", qfalse);
	cgs.media.winch97_reload2 = trap_S_RegisterSound("sound/weapons/winch97_reload2.wav", qfalse);
	cgs.media.rifle_reload2 = trap_S_RegisterSound("sound/weapons/rifle_reload2.wav", qfalse);

	cgs.media.scopePutSound = trap_S_RegisterSound("sound/weapons/scope.wav", qfalse);
	cgs.media.gatling_build = trap_S_RegisterSound("sound/weapons/gatling_build.wav", qfalse);
	cgs.media.gatling_dism = trap_S_RegisterSound("sound/weapons/gatling_dism.wav", qfalse);

//	cgs.media.buySound = trap_S_RegisterSound("sound/misc/buy_sound.wav", qfalse);

	CG_LoadingStage(1);

	//cgs.media.reloadRifle  = trap_S_RegisterSound("sound/weapons/shotgun/reload.wav", qfalse);
	cgs.media.reloadShotgun = trap_S_RegisterSound("sound/weapons/shotgun_reload.wav", qfalse);
	//cgs.media.reloadRifle2 = trap_S_RegisterSound("sound/weapons/shotgun/reload2.wav", qfalse);
	cgs.media.sfx_gatling_loop = trap_S_RegisterSound("sound/weapons/gatling_loop.wav", qfalse);

	for (i=0 ; i<3 ; i++) {
		Com_sprintf (name, sizeof(name), "sound/weapons/ric_wood%i.wav", i+1);
		cgs.media.impact[IMPACT_WOOD][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/weapons/ric_metal%i.wav", i+1);
		cgs.media.impact[IMPACT_METAL][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/weapons/ric_water%i.wav", i+1);
		cgs.media.impact[IMPACT_WATER][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/weapons/ric_glass%i.wav", i+1);
		cgs.media.impact[IMPACT_GLASS][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/weapons/ric_stone%i.wav", i+1);
		cgs.media.impact[IMPACT_STONE][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/weapons/ric_sand%i.wav", i+1);
		cgs.media.impact[IMPACT_SAND][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/weapons/ric_grass%i.wav", i+1);
		cgs.media.impact[IMPACT_GRASS][i] = trap_S_RegisterSound (name, qfalse);

		Com_sprintf (name, sizeof(name), "sound/weapons/ric_default%i.wav", i+1);
		cgs.media.impact[IMPACT_DEFAULT][i] = trap_S_RegisterSound (name, qfalse);

		// bang sounds
		Com_sprintf( name, sizeof(name), "sound/misc/bang%i.wav", i+1);
		cgs.media.bang[i] = trap_S_RegisterSound (name, qfalse);
	}

	for(i=0; i < 5; i++){
		Com_sprintf(name, sizeof(name), "music/duel_start%i.wav", i+1);
		// duel sounds
		cgs.media.duelstart[i] = trap_S_RegisterSound(name, qfalse);
	}

}


//===================================================================================


/*
=================
CG_RegisterGraphics

This function may execute for a couple of minutes with a slow disk.
=================
*/
static void CG_RegisterGraphics( void ) {
	int			i, j;
	char		items[MAX_ITEMS+1];
	static const char		*sb_nums[11] = {
		"hud/0",
		"hud/1",
		"hud/2",
		"hud/3",
		"hud/4",
		"hud/5",
		"hud/6",
		"hud/7",
		"hud/8",
		"hud/9",
		"hud/minus",
	};

	static const char		*sb_nums_money[11] = {
		"hud/money0",
		"hud/money1",
		"hud/money2",
		"hud/money3",
		"hud/money4",
		"hud/money5",
		"hud/money6",
		"hud/money7",
		"hud/money8",
		"hud/money9",
		"hud/moneyminus",
	};

	// clear any references to old media
	memset( &cg.refdef, 0, sizeof( cg.refdef ) );
	trap_R_ClearScene();

	CG_LoadingString( cgs.mapname );

	trap_R_LoadWorldMap( cgs.mapname );

	CG_LoadingStage(4);

	// precache status bar pics
	CG_LoadingString( "game media" );

	CG_LoadingStage(1);

	for ( i=0 ; i<11 ; i++) {
		cgs.media.numberShaders[i] = trap_R_RegisterShader( sb_nums[i] );
	}

	for ( i=0 ; i<11 ; i++) {
		cgs.media.numbermoneyShaders[i] = trap_R_RegisterShader( sb_nums_money[i] );
	}

	// Spoon

	CG_LoadingStage(1);

	cgs.media.dead = trap_R_RegisterShaderNoMip( "gfx/score/dead.tga" );
	for( i= 0; i<5; i++){
		char name[64];

		Com_sprintf(name, sizeof(name), "gfx/score/medal%i.tga", i+1);
		cgs.media.won[i] = trap_R_RegisterShaderNoMip( name );
	}

	CG_LoadingStage(1);

	CG_LoadingStage(1);

	cgs.media.hud_ammo_bullet	= trap_R_RegisterShaderNoMip( "hud/ammo_bullet.tga" );
	cgs.media.hud_ammo_sharps	= trap_R_RegisterShaderNoMip( "hud/ammo_sharps.tga" );

	CG_LoadingStage(1);

	cgs.media.hud_ammo_cart		= trap_R_RegisterShaderNoMip( "hud/ammo_cart.tga");
	cgs.media.hud_ammo_shell	= trap_R_RegisterShaderNoMip( "hud/ammo_shell.tga");
	cgs.media.hud_button		= trap_R_RegisterShaderNoMip( "ui/wq3_assets/button.tga");
	cgs.media.hud_button_selected	= trap_R_RegisterShaderNoMip( "ui/wq3_assets/button_selected.tga");

	CG_LoadingStage(1);

	cgs.media.wqfx_sparks		= trap_R_RegisterShader( "wqfx/sparks" );
	cgs.media.wqfx_matchfire	= trap_R_RegisterShader( "wqfx/matchfire" );
	cgs.media.wqfx_smokeexp		= trap_R_RegisterShader( "wqfx/smokeexp");
	cgs.media.menu_end			= trap_R_RegisterShaderNoMip( "ui/wq3_assets/menu_end");

	CG_LoadingStage(1);

	cgs.media.menu_tex			= trap_R_RegisterShaderNoMip( "ui/wq3_assets/menu_tex");
	cgs.media.menu_top			= trap_R_RegisterShaderNoMip( "ui/wq3_assets/menu_top");
	cgs.media.menu_arrow		= trap_R_RegisterShaderNoMip( "ui/wq3_assets/menu_arrow");

	CG_LoadingStage(1);

	cgs.media.hud_wp_box		= trap_R_RegisterShaderNoMip( "hud/wp_box");
	cgs.media.hud_wp_top		= trap_R_RegisterShaderNoMip( "hud/wp_top");
	cgs.media.hud_wp_box_quad	= trap_R_RegisterShaderNoMip( "hud/wp_box_quad");

	CG_LoadingStage(1);

	CG_LoadingStage(1);

	//scope
	cgs.media.scopeShader = trap_R_RegisterShaderNoMip("gfx/2d/scope");
	cgs.media.scopecrossShader = trap_R_RegisterShaderNoMip("gfx/2d/scopecrosshair");

	CG_LoadingStage(1);

	// Spoon End

	cgs.media.botSkillShaders[0] = trap_R_RegisterShaderNoMip( "gfx/score/botskill1.tga" );
	cgs.media.botSkillShaders[1] = trap_R_RegisterShaderNoMip( "gfx/score/botskill2.tga" );
	cgs.media.botSkillShaders[2] = trap_R_RegisterShaderNoMip( "gfx/score/botskill3.tga" );
	cgs.media.botSkillShaders[3] = trap_R_RegisterShaderNoMip( "gfx/score/botskill4.tga" );
	cgs.media.botSkillShaders[4] = trap_R_RegisterShaderNoMip( "gfx/score/botskill5.tga" );

	CG_LoadingStage(1);

	cgs.media.viewBloodShader = trap_R_RegisterShader( "viewBloodBlend" );

	cgs.media.deferShader = trap_R_RegisterShaderNoMip( "gfx/2d/defer.tga" );

	CG_LoadingStage(1);

	cgs.media.smokePuffShader = trap_R_RegisterShader( "smokePuff" );
	cgs.media.shotgunSmokePuffShader = trap_R_RegisterShader( "shotgunSmokePuff" );
	CG_LoadingStage(1);
	cgs.media.bloodTrailShader = trap_R_RegisterShader( "bloodTrail" );
	if (cg_lagometer.integer==2)
		cgs.media.lagometerShader = trap_R_RegisterShader("console" );
	else
		cgs.media.lagometerShader = trap_R_RegisterShader("lagometer" );
	cgs.media.connectionShader = trap_R_RegisterShader( "disconnected" );

	cgs.media.waterBubbleShader = trap_R_RegisterShader( "waterBubble" );

	CG_LoadingStage(1);

	cgs.media.tracerShader = trap_R_RegisterShader( "gfx/misc/tracer" );
	cgs.media.selectShader = trap_R_RegisterShader( "gfx/2d/select" );

	for ( i = 0 ; i < NUM_CROSSHAIRS ; i++ ) {
		cgs.media.crosshairShader[i] = trap_R_RegisterShader( va("hud/crosshair%c", 'a'+i) );
	}
	cgs.media.crosshairFriendShader = trap_R_RegisterShader( "hud/crosshair_friend");

	CG_LoadingStage(1);

	cgs.media.backTileShader = trap_R_RegisterShader( "hud/tile" );

	CG_LoadingStage(1);

	cgs.media.dustPuffShader = trap_R_RegisterShader("hasteSmokePuff" );

	cgs.media.machinegunBrassModel = trap_R_RegisterModel( "models/weapons2/shells/m_shell.md3" );
	cgs.media.balloonShader = trap_R_RegisterShader( "gfx/bubbles/talk.tga" );
	cgs.media.balloonBuyShader = trap_R_RegisterShader( "gfx/bubbles/buy.tga" );

	cgs.media.bulletFlashModel = trap_R_RegisterModel("models/weaphits/bullet.md3");
	CG_LoadingStage(1);

	// special models for missile-weapons
	cgs.media.e_knife = trap_R_RegisterModel("models/weapons2/knife/e_knife_hold.md3");
	cgs.media.e_dynamite = trap_R_RegisterModel("models/weapons2/dyn/e_dynamite_hold.md3");
	cgs.media.e_moneybag = trap_R_RegisterModel("models/items/e_moneybag.md3");

	// scope
	cgs.media.model_scope = trap_R_RegisterModel("models/weapons2/scope/scope.md3");

	// smoke effects
	cgs.media.pistol_smoke = trap_R_RegisterShaderNoMip("wqfx/pistol_smoke.tga");
	cgs.media.ent_smoke = trap_R_RegisterShaderNoMip("wqfx/smoke.tga");

	// additional weapon icons
	cgs.media.sharps_scope = trap_R_RegisterShaderNoMip("hud/weapons/sharps_scope.tga");
	cgs.media.scope_sharps = trap_R_RegisterShaderNoMip("hud/weapons/scope_sharps.tga");

	CG_LoadingStage(1);

	//additional SG models
	for(i=0;i<NUM_GIBS; i++){
		char name[64];

		Com_sprintf(name, sizeof(name), "models/gibs/glassgib%i.md3", i+1);
		cgs.media.glassgib[i] = trap_R_RegisterModel(name);

		if(i<5){
			Com_sprintf(name, sizeof(name), "models/gibs/papergib%i.md3", i+1);
			cgs.media.clothgib[i] = trap_R_RegisterModel(name);
		}
	}

	CG_LoadingStage(1);

	cgs.media.stonegibshader = trap_R_RegisterShader("stone");
	cgs.media.metalgibshader = trap_R_RegisterShader("metal");

	cgs.media.woodgib[0]	= trap_R_RegisterModel("models/gibs/woodgib1.md3");
	cgs.media.woodgib[1]	= trap_R_RegisterModel("models/gibs/woodgib2.md3");
	cgs.media.woodgib[2]	= trap_R_RegisterModel("models/gibs/woodgib3.md3");

	cgs.media.dirtgib[0]	= trap_R_RegisterModel("models/gibs/dirtgib1.md3");
	cgs.media.dirtgib[1]	= trap_R_RegisterModel("models/gibs/dirtgib2.md3");
	cgs.media.dirtgib[2]	= trap_R_RegisterModel("models/gibs/dirtgib3.md3");

	CG_LoadingStage(1);

	// molotov gibs
	cgs.media.molotovgib[0] = trap_R_RegisterModel("models/weapons2/molotov/gib1.md3");
	cgs.media.molotovgib[1] = trap_R_RegisterModel("models/weapons2/molotov/gib2.md3");
	cgs.media.molotovgib[2] = trap_R_RegisterModel("models/weapons2/molotov/gib3.md3");
	cgs.media.molotovgib[3] = trap_R_RegisterModel("models/weapons2/molotov/gib4.md3");

	//player model additions
	cgs.media.holster_l		= trap_R_RegisterModel("models/wq3_players/holster_l.md3");
	cgs.media.holster_r		= trap_R_RegisterModel("models/wq3_players/holster_r.md3");

	cgs.media.wqfx_fire		= trap_R_RegisterShader("wqfx/fire_soft");
	cgs.media.firesound		= trap_S_RegisterSound("sound/world/fire.wav", qfalse);

	//particles
	for(j=0;j<NUM_PREFIXINFO; j++){
		for(i=0;i<3;i++){
			char name[64];

			Com_sprintf(name, sizeof(name), "particles/particle_%s_%i", prefixInfo[j].name, i+1);
			cgs.media.particles[j][i] = trap_R_RegisterShader(name);
		}
	}
	//marks
	for(j=0;j<NUM_PREFIXINFO; j++){
		char name[64];

		if(prefixInfo[j].surfaceFlags == SURF_WATER)
			continue;

		Com_sprintf(name, sizeof(name), "gfx/wq_marks/mark_%s", prefixInfo[j].name);
		cgs.media.breakmarks[j] = trap_R_RegisterShader(name);

		for(i=0;i<2;i++){
			Com_sprintf(name, sizeof(name), "gfx/wq_marks/mark_%s_%i", prefixInfo[j].name, i+1);
			cgs.media.marks[j][i] = trap_R_RegisterShader(name);
		}
	}

	// firedrop
	cgs.media.wqfx_firedrop = trap_R_RegisterShader("wqfx/fire_drop");

	//blood and whiskey particles
	for(i=0;i<6;i++){
		char name[64];

		// blood
		Com_sprintf(name, sizeof(name), "gfx/damage/blood_%i", i+1);
		cgs.media.blood_particles[i] = trap_R_RegisterShader(name);

		// whiskey
		Com_sprintf(name, sizeof(name), "wqfx/whiskey_%i", i+1);
		cgs.media.whiskey_drops[i] = trap_R_RegisterShader(name);
	}
	//blood and whiskey marks
	for(i=0;i<3;i++){
		char name[64];

		Com_sprintf(name, sizeof(name), "gfx/damage/blood_mrk_%i", i+1);
		cgs.media.blood_marks[i] = trap_R_RegisterShader(name);

		Com_sprintf(name, sizeof(name), "wqfx/whiskey_mrk_%i", i+1);
		cgs.media.whiskey_pools[i] = trap_R_RegisterShader(name);
	}

	cgs.media.flare = trap_R_RegisterShader("wqfx/flare");
	//cgs.media.sparktrail = trap_R_RegisterShader("wqfx/spark");

	CG_LoadingStage(1);

	memset( cg_items, 0, sizeof( cg_items ) );
	memset( cg_weapons, 0, sizeof( cg_weapons ) );

	// only register the items that the server says we need
	Q_strncpyz(items, CG_ConfigString(CS_ITEMS), sizeof(items));

	for ( i = 1 ; i < bg_numItems ; i++ ) {
		if ( items[ i ] == '1' || cg_buildScript.integer ) {
			CG_LoadingItem( i );
			CG_RegisterItemVisuals( i );
		}
	}

	// wall marks
	cgs.media.burnMarkShader = trap_R_RegisterShader( "gfx/damage/burn_med_mrk" );
	cgs.media.shadowMarkShader = trap_R_RegisterShader( "markShadow" );
	cgs.media.wakeMarkShader = trap_R_RegisterShader( "wake" );
	CG_LoadingStage(1);

	// register the inline models
	cgs.numInlineModels = trap_CM_NumInlineModels();
	for ( i = 1 ; i < cgs.numInlineModels ; i++ ) {
		char	name[10];
		vec3_t			mins, maxs;
		int				j;

		Com_sprintf( name, sizeof(name), "*%i", i );
		cgs.inlineDrawModel[i] = trap_R_RegisterModel( name );
		trap_R_ModelBounds( cgs.inlineDrawModel[i], mins, maxs );
		for ( j = 0 ; j < 3 ; j++ ) {
			cgs.inlineModelMidpoints[i][j] = mins[j] + 0.5 * ( maxs[j] - mins[j] );
		}
		if(!(i %3))
			CG_LoadingStage(1);
	}

	// register all the server specified models
	for (i=1 ; i<MAX_MODELS ; i++) {
		const char		*modelName;

		modelName = CG_ConfigString( CS_MODELS+i );
		if ( !modelName[0] ) {
			break;
		}
		cgs.gameModels[i] = trap_R_RegisterModel( modelName );

		if(!(i %3))
			CG_LoadingStage(1);
	}

	//2d graphic of item bound
	//cgs.media.itembound = trap_R_RegisterShaderNoMip("gfx/2d/itembound.tga");

	//gatling gun models
	cgs.media.g_tripod = trap_R_RegisterModel( "models/weapons2/gatling/g_tripod.md3");
	cgs.media.g_middle = trap_R_RegisterModel( "models/weapons2/gatling/g_middle.md3");
	cgs.media.g_gatling = trap_R_RegisterModel( "models/weapons2/gatling/g_gatling.md3");
	cgs.media.g_barrel = trap_R_RegisterModel( "models/weapons2/gatling/g_barrel.md3");
	cgs.media.g_crank = trap_R_RegisterModel( "models/weapons2/gatling/g_crank.md3");
	cgs.media.g_hand = trap_R_RegisterModel( "models/weapons2/gatling/g_hand.md3");
	cgs.media.g_mag = trap_R_RegisterModel("models/weapons2/gatling/g_mag.md3");
	cgs.media.g_mag_v = trap_R_RegisterModel("models/weapons2/gatling/g_mag_v.md3");

	// duel
	// medal
	cgs.media.du_medal = trap_R_RegisterModel("models/misc/medal.md3");
	// ai_node
	cgs.media.ai_node = trap_R_RegisterModel("models/misc/ai_node.md3");
	// spectatorfly
	cgs.media.fly = trap_R_RegisterModel("models/misc/fly.md3");
	cgs.media.bpoint = trap_R_RegisterShader("wqfx/blackpoint");
	cgs.media.fly_sound = trap_S_RegisterSound("sound/misc/fly.wav", qfalse);
	// other money-models
	cgs.media.coins = trap_R_RegisterModel("models/items/coins.md3");
	cgs.media.bills = trap_R_RegisterModel("models/items/bills.md3");
	cgs.media.coins_pic = trap_R_RegisterShader("hud/weapons/coins");
	cgs.media.bills_pic = trap_R_RegisterShader("hud/weapons/bills");
	// indicate escape point
	cgs.media.indicate_lf = trap_R_RegisterShader("gfx/misc/indicator_lf");
	cgs.media.indicate_fw = trap_R_RegisterShader("gfx/misc/indicator_fw");
	cgs.media.indicate_rt = trap_R_RegisterShader("gfx/misc/indicator_rt");
	cgs.media.indicate_bk = trap_R_RegisterShader("gfx/misc/indicator_bk");

	cgs.media.quad = trap_R_RegisterModel("models/misc/quad.md3");
	// not quad damage, but a model consisting of a simple square
	// (needed for bullet holes in breakables
}



/*
=======================
CG_BuildSpectatorString

=======================
*/
void CG_BuildSpectatorString(void) {
	int i;
	cg.spectatorList[0] = 0;
	for (i = 0; i < MAX_CLIENTS; i++) {
		int j, client = -1;
		// find scores for player
		for(j = 0; j < cg.numScores; j++){
			if(cg.scores[j].client == i){
				client = j;
				break;
			}
		}
		if (cgs.clientinfo[i].infoValid && cgs.clientinfo[i].team == TEAM_SPECTATOR
			&& (cgs.gametype != GT_DUEL || client == -1 || cg.scores[client].realspec)) {
			// TheDoctor: correctly colored
			if (*cg.spectatorList)
				Q_strcat(cg.spectatorList, sizeof(cg.spectatorList), ",   ");
			Q_strcat(cg.spectatorList, sizeof(cg.spectatorList), va(S_COLOR_WHITE "%s" S_COLOR_YELLOW, cgs.clientinfo[i].name));
		}
	}
	i = strlen(cg.spectatorList);
	if (i != cg.spectatorLen) {
		cg.spectatorLen = i;
		cg.spectatorWidth = -1;
		Vector4Copy( colorWhite, cg.spectatorCurrentColor );
	}
}


/*
===================
CG_RegisterClients
===================
*/
static void CG_RegisterClients( void ) {
	int		i;

	CG_LoadingClient(cg.clientNum);
	CG_NewClientInfo(cg.clientNum);

	for (i=0 ; i<MAX_CLIENTS ; i++) {
		const char		*clientInfo;

		if (cg.clientNum == i) {
			continue;
		}

		clientInfo = CG_ConfigString( CS_PLAYERS+i );
		if ( !clientInfo[0]) {
			continue;
		}
		CG_LoadingClient( i );
		CG_NewClientInfo( i );
	}
	CG_BuildSpectatorString();
}

//===========================================================================

/*
=================
CG_ConfigString
=================
*/
const char *CG_ConfigString( int index ) {
	if ( index < 0 || index >= MAX_CONFIGSTRINGS ) {
		CG_Error( "CG_ConfigString: bad index: %i", index );
	}
	return cgs.gameState[index].c_str();
}

//==================================================================

static void CG_ClearTrackStats(void){
	int i;

	for ( i=0; i<trackInfoNum; i++){
		trackInfo[i].played = qfalse;
	}
}
static qboolean CG_CheckTrackStats(void){
	int i;
	int count = 0;

	for ( i=0; i<trackInfoNum; i++){
		if(trackInfo[i].played)
			count++;
	}
	if(count == trackInfoNum)
		return qtrue;

	return qfalse;
}

/*
======================
CG_PlayMusic

======================
*/

// Fading time is 10 seconds
#define	MUSICFADE_TIME		10000
// Wait at least 100 ms before trying to adjust music fading volume
#define	MUSICFADE_TIMESTEP	100

void CG_PlayMusic( void ) {
	char	parm1[MAX_QPATH], parm2[MAX_QPATH];
	int		trackNum;
	char	buffer[64];
	int		fadetime;

	// if it's duel and startup, don't play anything
	if(cgs.gametype == GT_DUEL && cg.introend >= cg.time){
		trap_Cvar_Set("s_musicfading", "0.0");
		return;
	}

	if ( cg.custommusic ) {  // start custom music
		if ( cg.custommusic_started) {
			return;
		} else {
			// read and parse name of custom wav file
			const char *s = CG_ConfigString( CS_MUSIC );
			Q_strncpyz( parm1, COM_Parse( &s ), sizeof( parm1 ) );
			Q_strncpyz( parm2, COM_Parse( &s ), sizeof( parm2 ) );
			cg.custommusic_started = qtrue;
		}
	} else { // random music system
		static float fading = 0.0f ;
		static int fadingtime = 0 ;

		if ( !cg.musicfile )
			return;

		// Avoid to try to set music fade volume too often
		if (cg.time < fadingtime)
			return;
		else
			fadingtime = cg.time + MUSICFADE_TIMESTEP;

		//fade in
		fadetime = cg.time - cg.playmusic_starttime;
		if(fadetime < MUSICFADE_TIME && fadetime >= 0 && cg.playmusic_starttime){

			fading = (float)fadetime/MUSICFADE_TIME;

			trap_Cvar_Set("s_musicfading", va("%f", fading));
			return;
		}

		//fade out
		fadetime = cg.playmusic_endtime - cg.time;
		if(fadetime < MUSICFADE_TIME && fadetime >= 0 && cg.playmusic_endtime){

			fading = (float)fadetime/MUSICFADE_TIME;

			trap_Cvar_Set("s_musicfading", va("%f", fading));
			return;
		}

		if(cg.playmusic_starttime < cg.playmusic_endtime && fading < 1.0f) {
			trap_Cvar_Set("s_musicfading", "1.0");
			fading = 1.0f;
			// We want to avoid to set s_musicfading at the end of fade-out
			cg.playmusic_starttime = cg.playmusic_endtime + MUSICFADE_TIMESTEP;
		}

		if(cg.playmusic_endtime > cg.time)
			return;

		if (fading > 0.0f) {
			trap_Cvar_Set("s_musicfading", "0.0");
			fading = 0.0f;
		}

		if(CG_CheckTrackStats())
			CG_ClearTrackStats();

		do {
			trackNum = rand()%trackInfoNum;

		} while(trackInfo[trackNum].played || trackNum == cg.oldTrackNum);

		Com_sprintf( parm1, sizeof(parm1), trackInfo[trackNum].path);
		Com_sprintf( parm2, sizeof(parm2), trackInfo[trackNum].path);
		trackInfo[trackNum].played = qtrue;
		cg.playmusic_endtime = cg.time + trackInfo[trackNum].replays*trackInfo[trackNum].length;
		cg.playmusic_starttime = cg.time;
		cg.oldTrackNum = trackNum;
	}

	trap_S_StartBackgroundTrack( parm1, parm2 );
}

void CG_SelectMusic( void ) {
	char *s = (char *)CG_ConfigString( CS_MUSIC );

	if ( s[0] ) {  // enable random music system
		cg.custommusic = qtrue;
	} else {  // enable custom music for this map
		cg.custommusic = qfalse;
		cg.custommusic_started = qfalse;
	}
}

char *CG_GetMenuBuffer(const char *filename) {
	int	len;
	fileHandle_t	f;
	static char buf[MAX_MENUFILE];

	len = myOpenPakFile( filename, f );
	if ( !f ) {
		trap_Print( va( S_COLOR_RED "menu file not found: %s, using default\n", filename ) );
		return NULL;
	}
	if ( len >= MAX_MENUFILE ) {
		trap_Print( va( S_COLOR_RED "menu file too large: %s is %i, max allowed is %i\n", filename, len, MAX_MENUFILE ) );
		trap_FS_FCloseFile( f );
		return NULL;
	}

	trap_FS_Read( buf, len, f );
	buf[len] = 0;
	trap_FS_FCloseFile( f );

	return buf;
}

//
// ==============================
// new hud stuff ( mission pack )
// ==============================
//
qboolean CG_Asset_Parse(int handle) {
	pc_token_t token;
	const char *tempStr;

	if (!trap_PC_ReadToken(handle, &token))
		return qfalse;
	if (Q_stricmp(token.string, "{") != 0) {
		return qfalse;
	}

	while ( 1 ) {
		if (!trap_PC_ReadToken(handle, &token))
			return qfalse;

		if (Q_stricmp(token.string, "}") == 0) {
			return qtrue;
		}

		// font
		if (Q_stricmp(token.string, "font") == 0) {
			int pointSize;
			if (!PC_String_Parse(handle, &tempStr) || !PC_Int_Parse(handle, &pointSize)) {
				return qfalse;
			}
			cgDC.registerFont(tempStr, pointSize, &cgDC.Assets.textFont);
			continue;
		}

		// smallFont
		if (Q_stricmp(token.string, "smallFont") == 0) {
			int pointSize;
			if (!PC_String_Parse(handle, &tempStr) || !PC_Int_Parse(handle, &pointSize)) {
				return qfalse;
			}
			cgDC.registerFont(tempStr, pointSize, &cgDC.Assets.smallFont);
			continue;
		}

		// font
		if (Q_stricmp(token.string, "bigfont") == 0) {
			int pointSize;
			if (!PC_String_Parse(handle, &tempStr) || !PC_Int_Parse(handle, &pointSize)) {
				return qfalse;
			}
			cgDC.registerFont(tempStr, pointSize, &cgDC.Assets.bigFont);
			continue;
		}

		// gradientbar
		if (Q_stricmp(token.string, "gradientbar") == 0) {
			if (!PC_String_Parse(handle, &tempStr)) {
				return qfalse;
			}
			cgDC.Assets.gradientBar = trap_R_RegisterShaderNoMip(tempStr);
			continue;
		}

		// enterMenuSound
		if (Q_stricmp(token.string, "menuEnterSound") == 0) {
			if (!PC_String_Parse(handle, &tempStr)) {
				return qfalse;
			}
			cgDC.Assets.menuEnterSound = trap_S_RegisterSound( tempStr, qfalse );
			continue;
		}

		// exitMenuSound
		if (Q_stricmp(token.string, "menuExitSound") == 0) {
			if (!PC_String_Parse(handle, &tempStr)) {
				return qfalse;
			}
			cgDC.Assets.menuExitSound = trap_S_RegisterSound( tempStr, qfalse );
			continue;
		}

		// itemFocusSound
		if (Q_stricmp(token.string, "itemFocusSound") == 0) {
			if (!PC_String_Parse(handle, &tempStr)) {
				return qfalse;
			}
			cgDC.Assets.itemFocusSound = trap_S_RegisterSound( tempStr, qfalse );
			continue;
		}

		// menuBuzzSound
		if (Q_stricmp(token.string, "menuBuzzSound") == 0) {
			if (!PC_String_Parse(handle, &tempStr)) {
				return qfalse;
			}
			cgDC.Assets.menuBuzzSound = trap_S_RegisterSound( tempStr, qfalse );
			continue;
		}

		if (Q_stricmp(token.string, "cursor") == 0) {
			if (!PC_String_Parse(handle, &cgDC.Assets.cursorStr)) {
				return qfalse;
			}
			cgDC.Assets.cursor = trap_R_RegisterShaderNoMip( cgDC.Assets.cursorStr);
			continue;
		}

		if (Q_stricmp(token.string, "fadeClamp") == 0) {
			if (!PC_Float_Parse(handle, &cgDC.Assets.fadeClamp)) {
				return qfalse;
			}
			continue;
		}

		if (Q_stricmp(token.string, "fadeCycle") == 0) {
			if (!PC_Int_Parse(handle, &cgDC.Assets.fadeCycle)) {
				return qfalse;
			}
			continue;
		}

		if (Q_stricmp(token.string, "fadeAmount") == 0) {
			if (!PC_Float_Parse(handle, &cgDC.Assets.fadeAmount)) {
				return qfalse;
			}
			continue;
		}

		if (Q_stricmp(token.string, "shadowX") == 0) {
			if (!PC_Float_Parse(handle, &cgDC.Assets.shadowX)) {
				return qfalse;
			}
			continue;
		}

		if (Q_stricmp(token.string, "shadowY") == 0) {
			if (!PC_Float_Parse(handle, &cgDC.Assets.shadowY)) {
				return qfalse;
			}
			continue;
		}

		if (Q_stricmp(token.string, "shadowColor") == 0) {
			if (!PC_Color_Parse(handle, &cgDC.Assets.shadowColor)) {
				return qfalse;
			}
			cgDC.Assets.shadowFadeClamp = cgDC.Assets.shadowColor[3];
			continue;
		}
	}
	return qfalse;
}

void CG_ParseMenu(const char *menuFile) {
	pc_token_t token;
	int handle;

	handle = trap_PC_LoadSource(menuFile);
	if (!handle)
		return;

	while ( 1 ) {
		if (!trap_PC_ReadToken( handle, &token )) {
			break;
		}

		//if ( Q_stricmp( token, "{" ) ) {
		//	Com_Printf( "Missing { in menu file\n" );
		//	break;
		//}

		//if ( menuCount == MAX_MENUS ) {
		//	Com_Printf( "Too many menus!\n" );
		//	break;
		//}

		if ( token.string[0] == '}' ) {
			break;
		}

		if (Q_stricmp(token.string, "assetGlobalDef") == 0) {
			if (CG_Asset_Parse(handle)) {
				continue;
			} else {
				break;
			}
		}


		if (Q_stricmp(token.string, "menudef") == 0) {
			// start a new menu
			Menu_New(handle);
		}
	}
	trap_PC_FreeSource(handle);
}

qboolean CG_Load_Menu(const char **p) {
	const char *token;

	token = COM_ParseExt(p, qtrue);

	if (token[0] != '{') {
		return qfalse;
	}

	while ( 1 ) {

		token = COM_ParseExt(p, qtrue);

		if (Q_stricmp(token, "}") == 0) {
			return qtrue;
		}

		if ( !token || token[0] == 0 ) {
			return qfalse;
		}

		CG_ParseMenu(token);
	}
	return qfalse;
}



void CG_LoadMenus(const char *menuFile) {
	const char	*token;
	const char *p;
	int	len, start;
	fileHandle_t	f;
	static char buf[MAX_MENUDEFFILE];

	start = trap_Milliseconds();

	len = myOpenPakFile( "ui/hud.txt", f );
	if (!f) {
		CG_Error( S_COLOR_RED "menu file not found: ui/hud.txt, unable to continue!" );
	}

	if ( len >= MAX_MENUDEFFILE ) {
		trap_FS_FCloseFile( f );
		CG_Error( S_COLOR_RED "menu file too large: %s is %i, max allowed is %i", menuFile, len, MAX_MENUDEFFILE );
		return;
	}

	trap_FS_Read( buf, len, f );
	buf[len] = 0;
	trap_FS_FCloseFile( f );

	COM_Compress(buf);

	Menu_Reset();

	p = buf;

	while ( 1 ) {
		token = COM_ParseExt( &p, qtrue );
		if( !token || token[0] == 0 || token[0] == '}') {
			break;
		}

		//if ( Q_stricmp( token, "{" ) ) {
		//	Com_Printf( "Missing { in menu file\n" );
		//	break;
		//}

		//if ( menuCount == MAX_MENUS ) {
		//	Com_Printf( "Too many menus!\n" );
		//	break;
		//}

		if ( Q_stricmp( token, "}" ) == 0 ) {
			break;
		}

		if (Q_stricmp(token, "loadmenu") == 0) {
			if (CG_Load_Menu(&p)) {
				continue;
			} else {
				break;
			}
		}
	}

	Com_Printf("UI menu load time = %d milli seconds\n", trap_Milliseconds() - start);

}



static qboolean CG_OwnerDrawHandleKey(int ownerDraw, int flags, float *special, int key) {
	return qfalse;
}


static int CG_FeederCount(float feederID) {
	int i, count;
	count = 0;
	if (feederID == FEEDER_REDTEAM_LIST) {
		for (i = 0; i < cg.numScores; i++) {
			if (cg.scores[i].team == TEAM_RED || cg.scores[i].team == TEAM_RED_SPECTATOR) {
				count++;
			}
		}
	} else if (feederID == FEEDER_BLUETEAM_LIST) {
		for (i = 0; i < cg.numScores; i++) {
			if (cg.scores[i].team == TEAM_BLUE || cg.scores[i].team == TEAM_BLUE_SPECTATOR) {
				count++;
			}
		}
	} else if (feederID == FEEDER_SCOREBOARD) {
		for(i = 0; i < cg.numScores; i++){
			if(cg.scores[i].team == TEAM_FREE || (cgs.gametype == GT_DUEL &&
				!cg.scores[i].realspec && cg.scores[i].team == TEAM_SPECTATOR)){
				count++;
			}
		}
	}
	return count;
}


void CG_SetScoreSelection(void *p) {
	menuDef_t *menu = (menuDef_t*)p;
	playerState_t *ps = &cg.snap->ps;
	int i, red, blue;
	red = blue = 0;
	for (i = 0; i < cg.numScores; i++) {
		if (cg.scores[i].team == TEAM_RED) {
			red++;
		} else if (cg.scores[i].team == TEAM_BLUE) {
			blue++;
		}
		if (ps->clientNum == cg.scores[i].client) {
			cg.selectedScore = i;
		}
	}

	if (menu == NULL) {
		// just interested in setting the selected score
		return;
	}

	if ( cgs.gametype >= GT_TEAM ) {
		int feeder = FEEDER_REDTEAM_LIST;
		i = red;
		if (cg.scores[cg.selectedScore].team == TEAM_BLUE) {
			feeder = FEEDER_BLUETEAM_LIST;
			i = blue;
		}
		Menu_SetFeederSelection(menu, feeder, i, NULL);
	} else {
		Menu_SetFeederSelection(menu, FEEDER_SCOREBOARD, cg.selectedScore, NULL);
	}
}

// FIXME: might need to cache this info
static clientInfo_t * CG_InfoFromScoreIndex(int index, int team, int *scoreIndex) {
	int i, count;
	if ( cgs.gametype >= GT_TEAM ) {
		count = 0;
		for (i = 0; i < cg.numScores; i++) {
			if (cg.scores[i].team == team || cg.scores[i].team-3 == team) {
				if (count == index) {
					*scoreIndex = i;
					return &cgs.clientinfo[cg.scores[i].client];
				}
				count++;
			}
		}
	} else {
		count = 0;
		for (i = 0; i < cg.numScores; i++) {
			if (cg.scores[i].team == TEAM_FREE ||
				(cgs.gametype == GT_DUEL && !cg.scores[i].realspec
				&& cg.scores[i].team == TEAM_SPECTATOR)) {

				if (count == index) {
					*scoreIndex = i;
					return &cgs.clientinfo[cg.scores[i].client];
				}
				count++;
			}
		}
	}
	*scoreIndex = index;
	return &cgs.clientinfo[ cg.scores[index].client ];
}

static const char *CG_FeederItemText(float feederID, int index, int column, qhandle_t *handle) {
	int trueteam;
	int scoreIndex = 0;
	clientInfo_t *info = NULL;
	int team = -1;
	score_t *sp = NULL;

	*handle = -1;

	if (feederID == FEEDER_REDTEAM_LIST) {
		team = TEAM_RED;
	} else if (feederID == FEEDER_BLUETEAM_LIST) {
		team = TEAM_BLUE;
	}

	info = CG_InfoFromScoreIndex(index, team, &scoreIndex);
	sp = &cg.scores[scoreIndex];

	trueteam = info->team;

	if (info && info->infoValid) {

		if(column >= 2 && cgs.gametype >= GT_TEAM)
			column += 1;

		switch (column) {
			case 0:
					if ( info->botSkill > 0 && info->botSkill <= 5 ) {
						*handle = cgs.media.botSkillShaders[ info->botSkill - 1 ];
					} else if ( info->handicap < 100 ) {
					return va("%i", info->handicap );
					}
			break;
			case 1:
				if (team == -1 && cgs.gametype != GT_DUEL) {
					return "";
				} else {
					if(trueteam == TEAM_RED_SPECTATOR || trueteam == TEAM_BLUE_SPECTATOR)
						*handle = cgs.media.dead;//CG_StatusHandle(info->teamTask);
					if(cgs.gametype == GT_DUEL && !sp->realspec && trueteam >= TEAM_SPECTATOR)
						*handle = cgs.media.dead;
				}
			break;
			case 2:
				// give the number of stars
				if(info->wins && cgs.gametype == GT_DUEL){
					if(info->wins <= 5)
						*handle = cgs.media.won[info->wins-1];
					return "";
				}
			break;
			case 3:
				if ( cg.snap->ps.stats[ STAT_CLIENTS_READY ] & ( 1 << sp->client ) ) {
					return "Ready";
				}
			break;
			case 4:
				if(cgs.gametype == GT_DUEL)
					return va("(%i) %s", info->losses, info->name);
				return info->name;
			break;
			case 5:
				return va("%i", info->score);
			break;
			case 6:
				return va("%4i", sp->time);
			break;
			case 7:
				if ( sp->ping == -1 ) {
					return "connecting";
				}
				return va(" %4i", sp->ping);
			break;
		}
	}

	return "";
}

static qhandle_t CG_FeederItemImage(float feederID, int index) {
	return 0;
}

static void CG_FeederSelection(float feederID, int index) {
	if ( cgs.gametype >= GT_TEAM ) {
		int i, count;
		int team = (feederID == FEEDER_REDTEAM_LIST) ? TEAM_RED : TEAM_BLUE;
		count = 0;
		for (i = 0; i < cg.numScores; i++) {
			if (cg.scores[i].team == team) {
				if (index == count) {
					cg.selectedScore = i;
				}
				count++;
			}
		}
	} else {
		cg.selectedScore = index;
	}
}

static float CG_Cvar_Get(const char *cvar) {
	char buff[128];
	memset(buff, 0, sizeof(buff));
	trap_Cvar_VariableStringBuffer(cvar, buff, sizeof(buff));
	return atof(buff);
}

void CG_Text_PaintWithCursor(float x, float y, float scale, vec4_t color, const char *text, int cursorPos, char cursor, int limit, int style) {
	CG_Text_Paint(x, y, scale, color, text, 0, limit, style);
}

static int CG_OwnerDrawWidth(int ownerDraw, float scale) {
	switch (ownerDraw) {
	  case CG_GAME_TYPE:
			return CG_Text_Width(CG_GameTypeString(), scale, 0);
	  case CG_GAME_STATUS:
			return CG_Text_Width(CG_GetGameStatusText(), scale, 0);
			break;
	  case CG_KILLER:
			return CG_Text_Width(CG_GetKillerText(), scale, 0);
			break;
	  case CG_RED_NAME:
			return CG_Text_Width(cg_redTeamName.string, scale, 0);
			break;
	  case CG_BLUE_NAME:
			return CG_Text_Width(cg_blueTeamName.string, scale, 0);
			break;


	}
	return 0;
}

static int CG_PlayCinematic(const char *name, float x, float y, float w, float h) {
  return trap_CIN_PlayCinematic(name, x, y, w, h, CIN_loop);
}

static void CG_StopCinematic(int handle) {
#ifdef DAEMON_TODO
  trap_CIN_StopCinematic(handle);
#endif
}

static void CG_DrawCinematic(int handle, float x, float y, float w, float h) {
#ifdef DAEMON_TODO
  trap_CIN_SetExtents(handle, x, y, w, h);
  trap_CIN_DrawCinematic(handle);
 #endif
}

static void CG_RunCinematicFrame(int handle) {
#ifdef DAEMON_TODO
  trap_CIN_RunCinematic(handle);
#endif
}

/*
=================
CG_LoadHudMenu();

=================
*/
void CG_LoadHudMenu( void ) {
	const char *hudSet;

	cgDC.registerShaderNoMip = &trap_R_RegisterShaderNoMip;
	cgDC.setColor = &trap_R_SetColor;
	cgDC.drawHandlePic = &CG_DrawPic;
	cgDC.drawStretchPic = &trap_R_DrawStretchPic;
	cgDC.drawText = &CG_Text_Paint;
	cgDC.textWidth = &CG_Text_Width;
	cgDC.textHeight = &CG_Text_Height;
	cgDC.registerModel = &trap_R_RegisterModel;
	cgDC.modelBounds = &trap_R_ModelBounds;
	cgDC.fillRect = &CG_FillRect;
	cgDC.drawRect = &CG_DrawRect;
	cgDC.drawSides = &CG_DrawSides;
	cgDC.drawTopBottom = &CG_DrawTopBottom;
	cgDC.clearScene = &trap_R_ClearScene;
	//cgDC.addRefEntityToScene = &trap_R_AddRefEntityToScene;
	//cgDC.renderScene = &trap_R_RenderScene;
	cgDC.registerFont = &trap_R_RegisterFont;
	cgDC.ownerDrawItem = &CG_OwnerDraw;
	cgDC.getValue = &CG_GetValue;
	cgDC.ownerDrawVisible = &CG_OwnerDrawVisible;
	cgDC.runScript = &CG_RunMenuScript;
	cgDC.getTeamColor = &CG_GetTeamColor;
	cgDC.setCVar = trap_Cvar_Set;
	cgDC.getCVarString = trap_Cvar_VariableStringBuffer;
	cgDC.getCVarValue = CG_Cvar_Get;
	cgDC.drawTextWithCursor = &CG_Text_PaintWithCursor;
	cgDC.setOverstrikeMode = &trap_Key_SetOverstrikeMode;
	cgDC.getOverstrikeMode = &trap_Key_GetOverstrikeMode;
	cgDC.startLocalSound = &trap_S_StartLocalSound;
	cgDC.ownerDrawHandleKey = &CG_OwnerDrawHandleKey;
	cgDC.feederCount = &CG_FeederCount;
	cgDC.feederItemImage = &CG_FeederItemImage;
	cgDC.feederItemText = &CG_FeederItemText;
	cgDC.feederSelection = &CG_FeederSelection;
	//cgDC.setBinding = &trap_Key_SetBinding;
	//cgDC.getBindingBuf = &trap_Key_GetBindingBuf;
	//cgDC.keynumToStringBuf = &trap_Key_KeynumToStringBuf;
	//cgDC.executeText = &trap_Cmd_ExecuteText;
	cgDC.Error = &Com_Error;
	cgDC.Print = &Com_Printf;
	cgDC.ownerDrawWidth = &CG_OwnerDrawWidth;
	//cgDC.Pause = &CG_Pause;
	cgDC.registerSound = &trap_S_RegisterSound;
	cgDC.startBackgroundTrack = &trap_S_StartBackgroundTrack;
	cgDC.stopBackgroundTrack = &trap_S_StopBackgroundTrack;
	cgDC.playCinematic = &CG_PlayCinematic;
	cgDC.stopCinematic = &CG_StopCinematic;
	cgDC.drawCinematic = &CG_DrawCinematic;
	cgDC.runCinematicFrame = &CG_RunCinematicFrame;

	Init_Display(&cgDC);

	Menu_Reset();

	hudSet = "ui/hud.txt";

	CG_LoadMenus(hudSet);
}

void CG_AssetCache( void ) {
	//if (Assets.textFont == NULL) {
	//  trap_R_RegisterFont("fonts/arial.ttf", 72, &Assets.textFont);
	//}
	//Assets.background = trap_R_RegisterShaderNoMip( ASSET_BACKGROUND );
	//Com_Printf("Menu Size: %i bytes\n", sizeof(Menus));
	cgDC.Assets.gradientBar = trap_R_RegisterShaderNoMip( ASSET_GRADIENTBAR );
	cgDC.Assets.scrollBar = trap_R_RegisterShaderNoMip( ASSET_SCROLLBAR );
	cgDC.Assets.scrollBarArrowDown = trap_R_RegisterShaderNoMip( ASSET_SCROLLBAR_ARROWDOWN );
	cgDC.Assets.scrollBarArrowUp = trap_R_RegisterShaderNoMip( ASSET_SCROLLBAR_ARROWUP );
	cgDC.Assets.scrollBarArrowLeft = trap_R_RegisterShaderNoMip( ASSET_SCROLLBAR_ARROWLEFT );
	cgDC.Assets.scrollBarArrowRight = trap_R_RegisterShaderNoMip( ASSET_SCROLLBAR_ARROWRIGHT );
	cgDC.Assets.scrollBarThumb = trap_R_RegisterShaderNoMip( ASSET_SCROLL_THUMB );
	cgDC.Assets.sliderBar = trap_R_RegisterShaderNoMip( ASSET_SLIDER_BAR );
	cgDC.Assets.sliderThumb = trap_R_RegisterShaderNoMip( ASSET_SLIDER_THUMB );
}
/*
=================
CG_Init

Called after every level change or subsystem restart
Will perform callbacks to make the loading info screen update.
=================
*/
void CG_Init( int serverMessageNum, int clientNum, const GameStateCSs &gamestate, const WindowConfig &glconf ) {
	const char	*s;
	char		name[64], name2[64];

	CG_Printf( "Cgame version: %s, %s, %s\n", Q3_VERSION, PRODUCT_RELEASE, __TIME__ );

	// clear everything
	ResetStruct(cgs);
	ResetStruct(cg);
	memset( cg_entities, 0, sizeof(cg_entities) );
	memset( cg_weapons, 0, sizeof(cg_weapons) );
	memset( cg_items, 0, sizeof(cg_items) );

	cg.clientNum = clientNum;
	cgs.gameState = gamestate;

	cgs.processedSnapshotNum = serverMessageNum;

	// load a few needed things before we do any screen updates
	cgs.media.charsetShader		= trap_R_RegisterShader( "gfx/2d/bigchars", RSF_2D );
	cgs.media.whiteShader		= trap_R_RegisterShader( "white", RSF_2D );
	cgs.media.charsetProp		= trap_R_RegisterShaderNoMip( "menu/art/font1_prop.tga" );
	cgs.media.charsetPropB		= trap_R_RegisterShaderNoMip( "menu/art/font2_prop.tga" );

	//CG_RegisterCvars();

	CG_InitConsoleCommands();

	cg.weaponSelect = WP_REM58;
	cg.lastusedweapon = WP_NONE;

	//menu
	cg.menu = MENU_NONE;
	cg.menustat = 0;
	cg.menuitem = 0;
	trap_Cvar_Set("cl_menu", "0");

	// reset aipointer
	ai_nodepointer = 0;

	cgs.redflag = cgs.blueflag = -1; // For compatibily, default to unset for
	cgs.flagStatus = -1;
	// old servers

	// get the rendering configuration from the client system
	cgs.glconfig = glconf;
	cgs.screenXScale = cgs.glconfig.vidWidth / 640.0;
	cgs.screenYScale = cgs.glconfig.vidHeight / 480.0;

	// check version
	s = CG_ConfigString( CS_GAME_VERSION );
	if ( strcmp( s, GAME_VERSION ) ) {
		CG_Error( "Client/Server game mismatch: %s/%s", GAME_VERSION, s );
	}

	s = CG_ConfigString( CS_LEVEL_START_TIME );
	cgs.levelStartTime = atoi( s );

	CG_ParseServerinfo();

	// Smokin' Guns Dæmon: charge what the server charges
	BG_ApplyItemPrices( CG_ConfigString( CS_ITEM_PRICES ) );

	// load the new map
	CG_LoadingString( "collision map" );

	//load shader-infos
	COM_StripExtension( cgs.mapname, name2, sizeof(name2) );
	CM_LoadMap(FS::Path::BaseName(name2));
	Com_sprintf(name, sizeof(name), "%s.tex", name2);
	CG_ParseTexFile( name );

	//load music.cfg
	if(CG_ParseMusicFile()){
		cg.musicfile = qtrue;
	} else {
		cg.musicfile = qfalse;
	}

	String_Init();

	cg.loading = qtrue;		// force players to load instead of defer

	//set to zero
	CG_LoadingStage(0);
	CG_LoadingString( "sounds" );

	CG_RegisterSounds();

	CG_LoadingString( "graphics" );

	CG_RegisterGraphics();

	CG_LoadingString( "clients" );

	CG_RegisterClients();		// if low on memory, some clients will be deferred

	CG_AssetCache();
	CG_LoadHudMenu();      // load new hud stuff

	cg.loading = qfalse;	// future players will be deferred

	CG_InitLocalEntities();

	CG_InitMarkPolys();

	// remove the last loading update
	cg.infoScreenText[0] = 0;

	// Make sure we have update values (scores)
	CG_SetConfigValues();

	CG_SelectMusic();
	trap_Cvar_Set("s_musicfading", "0.0");

	CG_LoadingString( "" );

	CG_InitTeamChat();

	CG_ShaderStateChanged();

	trap_S_ClearLoopingSounds( qtrue );

	trap_RegisterButtonCommands(
		"attack," // DAEMON_TODO4 also +button0?
		"button1," // internal
		"sprint," // USE_HOLDABLE
		"taunt," // GESTURE
		"button4," // internal
		"button5," // RELOAD
		"attack2," // ALT_ATTACK
		"," // BUTTON_ANY
		"button8," // internal
		"activate," // ACTIVATE
		","
		","
		","
		"button13," // internal
		"button14," // internal
		""
	);

	trap_SendConsoleCommand( "alias reload +button5" );

	trap_notify_onTeamChange( 2 ); // TEAM_HUMANS
}

/*
=================
CG_Shutdown

Called before every level change or subsystem restart
=================
*/
void CG_Shutdown( void ) {
	// some mods may need to do cleanup work here,
	// like closing files or archiving session data
	trap_SendConsoleCommand( "unalias reload" );
}


/*
==================
CG_EventHandling
==================
 type 0 - no event handling
      1 - team menu
      2 - hud editor

*/

