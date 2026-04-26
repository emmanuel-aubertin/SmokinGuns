#ifndef QSHAREDCOMPAT_H_
#define QSHAREDCOMPAT_H_

#define QDECL

#define Com_Memset memset
#define Com_Memcpy memcpy

//typedef enum { qfalse, qtrue } qboolean;
// use less type safety for C compatibility
enum { qfalse, qtrue };
using qboolean = int;

typedef enum {
	ERR_FATAL,					// exit the entire game with a popup window
	ERR_DROP,					// print to console and disconnect from game
	ERR_SERVERDISCONNECT,		// don't kill server
	ERR_DISCONNECT,				// client disconnected from the server
	ERR_NEED_CD					// pop up the need-cd dialog
} errorParm_t;

// paramters for command buffer stuffing
typedef enum {
	EXEC_NOW,			// don't return until completed, a VM should NEVER use this,
						// because some commands might cause the VM to be unloaded...
	EXEC_INSERT,		// insert at current position, but don't run yet
	EXEC_APPEND			// add to end of the command buffer (normal case)
} cbufExec_t;

#define KEYCATCH_CGAME (KEYCATCH_UI_KEY | KEYCATCH_UI_MOUSE) // DAEMON_TODO

#define CVAR_NORESTART 0 // DAEMON_TODO

extern	vec4_t		colorBlack;
extern	vec4_t		colorRed;
extern	vec4_t		colorGreen;
extern	vec4_t		colorBlue;
extern	vec4_t		colorYellow;
extern	vec4_t		colorMagenta;
extern	vec4_t		colorCyan;
extern	vec4_t		colorWhite;
extern	vec4_t		colorLtGrey;
extern	vec4_t		colorMdGrey;
extern	vec4_t		colorDkGrey;

#define Q_COLOR_ESCAPE	'^'
#define Q_IsColorString(p)	( p && *(p) == Q_COLOR_ESCAPE && *((p)+1) && *((p)+1) != Q_COLOR_ESCAPE )

#define COLOR_BIT_MASK	0x1f
#define NUM_COLORS		( COLOR_BIT_MASK + 1 )

#define COLOR_BLACK		'0'
#define COLOR_RED		'1'
#define COLOR_GREEN		'2'
#define COLOR_YELLOW	'3'
#define COLOR_BLUE		'4'
#define COLOR_CYAN		'5'
#define COLOR_MAGENTA	'6'
#define COLOR_WHITE		'7'
#define ColorIndex(c)	( ( (c) - '0' ) & COLOR_BIT_MASK )

#define S_COLOR_BLACK	"^0"
#define S_COLOR_RED		"^1"
#define S_COLOR_GREEN	"^2"
#define S_COLOR_YELLOW	"^3"
#define S_COLOR_BLUE	"^4"
#define S_COLOR_CYAN	"^5"
#define S_COLOR_MAGENTA	"^6"
#define S_COLOR_WHITE	"^7"

extern vec4_t	g_color_table[NUM_COLORS];

#define	MAKERGB( v, r, g, b ) v[0]=r;v[1]=g;v[2]=b
#define	MAKERGBA( v, r, g, b, a ) v[0]=r;v[1]=g;v[2]=b;v[3]=a

#define TINYCHAR_WIDTH		(SMALLCHAR_WIDTH)
#define TINYCHAR_HEIGHT		(SMALLCHAR_HEIGHT/2)

#define SMALLCHAR_WIDTH		8
#define SMALLCHAR_HEIGHT	16

#define BIGCHAR_WIDTH		16
#define BIGCHAR_HEIGHT		16

#define	GIANTCHAR_WIDTH		32
#define	GIANTCHAR_HEIGHT	48

void	PRINTF_LIKE(2) Com_Error( int level, const char *error, ... );
void	PRINTF_LIKE(1) Com_Printf( const char *msg, ... );

typedef struct {
	int	handle;
	int			modificationCount;
	float		value;
	int			integer;
	char		string[MAX_CVAR_VALUE_STRING];
} vmCvar_t;

#define SMOKINGUNS_MOD
#define AKIMBO
#define STANDALONE
  #define PRODUCT_URL				"http://www.smokin-guns.org"
#define PRODUCT_RELEASE	__DATE__
#define BASEGAME "smokinguns"

#define	MAX_POWERUPS			13
#define	MAX_WEAPONS				21
#define	MAX_PS_EVENTS			2
#define MAX_TEAMNAME		32
#define MAX_MAPPARTS		32		// used in duel

#define MAX_LATENT_CMDS 64

#define MAX_SERVERSTATUSREQUESTS	16

// for the entityState_t field
// all other fields are present in Daemon's entity state and have at least as many bits as in SG
// this will also rename it in playerState_t which is not desired but it should still build
#define powerups misc
static_assert(MAX_POWERUPS <= MAX_MISC, "");

typedef struct playerState_s {
	vec3_t		origin;
	int			persistant[MAX_PERSISTANT];	// stats that aren't cleared on death. only 10 are used
	int			viewheight;
	int			clientNum;		// ranges from 0 to MAX_CLIENTS-1
	int			delta_angles[3];	// add to command angles to get view direction
										// changed by spawns, rotating objects, and teleporters
	vec3_t		viewangles;		// for fixed views
	int			commandTime;	// cmd->serverTime of last executed command

	//end of fields that must be the sames

	int			pm_type;
	int			bobCycle;		// for view bobbing and footstep generation
	int			pm_flags;		// ducked, jump_held, etc
	int			pm_time;

	
	vec3_t		velocity;
	int			weaponTime;
	int			gravity;
	int			speed;

	int			groundEntityNum;// ENTITYNUM_NONE = in air

	int			legsTimer;		// don't change low priority animations until this runs out
	int			legsAnim;		// mask off ANIM_TOGGLEBIT

	int			torsoTimer;		// don't change low priority animations until this runs out
	int			torsoAnim;		// mask off ANIM_TOGGLEBIT

	int			movementDir;	// a number 0 to 7 that represents the relative angle
								// of movement to the view angle (axial and diagonals)
								// when at rest, the value will remain unchanged
								// used to twist the legs during strafing

	vec3_t		grapplePoint;	// location of grapple to pull towards if PMF_GRAPPLE_PULL

	int			eFlags;			// copied to entityState_t->eFlags

	int			eventSequence;	// pmove generated events
	int			events[MAX_PS_EVENTS];
	int			eventParms[MAX_PS_EVENTS];

	int			externalEvent;	// events set on player from another source
	int			externalEventParm;
	int			externalEventTime;

	int			weapon;			// copied to entityState_t->weapon
	int			weaponstate;


	// damage feedback
	int			damageEvent;	// when it changes, latch the other parms
	int			damageYaw;
	int			damagePitch;
	int			damageCount;

	int			stats[STATS_GROUP_NUM_STATS];
	int			powerups[STATS_GROUP_NUM_STATS];	// level.time that the powerup runs out
	int			ammo[MAX_WEAPONS];

#ifdef SMOKINGUNS_MOD	// Only used by SG mod
	// stats for 2nd weapon
	int			weapon2;
	int			weapon2state;// important to be here because of PERS_SCORE
	int			weapon2Time;

	int			weaponAnim;
	int			weapon2Anim;
#endif
	int			generic1; // not communicated over net
	int			loopSound;
#ifndef SMOKINGUNS_MOD	// Not used by SG mod
	int			jumppad_ent;	// jumppad entity hit this frame
#endif

	// not communicated over the net at all
	int			ping;			// server to game info for scoreboard
#ifdef SMOKINGUNS_MOD	// Only used by SG mod
	byte oldbuttons[ USERCMD_BUTTONS / 8 ]; // not communicated over net
#endif
	int			pmove_framecount;
#ifndef SMOKINGUNS_MOD	// Not used by SG mod
	int			jumppad_frame;
#endif
	int			entityEventSequence; // not communicated over net
} playerState_t;

#define TR_GRAVITY_LOW ((trType_t)6)
#define TR_GRAVITY_LOW2 ((trType_t)7)

enum buttonNumber_e
{
	BTN_ATTACK = 0,
	BTN_TALK = BUTTON_TALK,			// displays talk balloon and disables actions
	BTN_USE_HOLDABLE = 2,
	BTN_GESTURE = 3,
	BTN_WALKING = BUTTON_WALKING,	// walking can't just be infered from MOVE_RUN
										// because a key pressed late in the frame will
										// only generate a small move value for that frame
										// walking will use different animations and
										// won't generate footsteps

	BTN_RELOAD = 5,
	BTN_ALT_ATTACK = 6,
	BTN_ACTIVATE = 7,
	BTN_BUYMENU = 8,			// +button8/-button8, open/close the buy menu
	BTN_CHOOSE_CANCEL = 13,		// +button13, cancel weapon choose mode
	BTN_CHOOSE_MODE = 14,	// +button14, to notify the server that the client
									// is in weapon choose mode, meaning that the
										// next +attack press will be to select weapon,
										// not to fire the gun
};

#define GLYPH_START 0
#define GLYPH_END 255
#define GLYPH_CHARSTART 32
#define GLYPH_CHAREND 127
#define GLYPHS_PER_FONT GLYPH_END - GLYPH_START + 1
typedef struct {
  int height;       // number of scan lines
  int top;          // top of glyph in buffer
  int bottom;       // bottom of glyph in buffer
  int pitch;        // width for copying
  int xSkip;        // x adjustment
  int imageWidth;   // width of actual image
  int imageHeight;  // height of actual image
  float s;          // x offset in image where glyph starts
  float t;          // y offset in image where glyph starts
  float s2;
  float t2;
  qhandle_t glyph;  // handle to the shader with the glyph
  char shaderName[32];
} glyphInfo_t;

typedef struct {
  glyphInfo_t glyphs [GLYPHS_PER_FONT];
  float glyphScale;
  char name[MAX_QPATH];
} fontInfo_t;

#define PROP_GAP_WIDTH			3
#define PROP_SPACE_WIDTH		8
#define PROP_HEIGHT				24
#define PROP_SMALL_SIZE_SCALE	0.75

#define BLINK_DIVISOR			200
#define PULSE_DIVISOR			75

#define UI_LEFT			0x00000000	// default
#define UI_CENTER		0x00000001
#define UI_RIGHT		0x00000002
#define UI_FORMATMASK	0x00000007
#define UI_SMALLFONT	0x00000010
#define UI_BIGFONT		0x00000020	// default
#define UI_GIANTFONT	0x00000040
#define UI_DROPSHADOW	0x00000800
#define UI_BLINK		0x00001000
#define UI_INVERSE		0x00002000
#define UI_PULSE		0x00004000

inline void Info_SetValueForKey(char* s, const char* k, const char* v) {
	Info_SetValueForKey(s, k, v, false);
}
inline void MatrixMultiply( const float a[ 3 ][ 3 ], const float b[ 3 ][ 3 ], float c[ 3 ][ 3 ] ) {
	AxisMultiply( a, b, c );
}

inline void COM_StripExtension(const char *in, char *out, int destsize) {
	COM_StripExtension3( in, out, destsize );
}

inline void AnglesNormalize180 (vec3_t angles){
        int i;

        for(i=0;i<3;i++){
                angles[i] = AngleNormalize360( angles[i]);
                if (angles[i] > 180.0){
                        angles[i] -= 360.0;
                }
                if (angles[i] < -180.0){
                        angles[i] += 360.0;
                }
        }
}
inline void VectorRotate( vec3_t in, vec3_t matrix[3], vec3_t out )
{
        out[0] = DotProduct( in, matrix[0] );
        out[1] = DotProduct( in, matrix[1] );
        out[2] = DotProduct( in, matrix[2] );
}
inline void SnapVectorTowards( vec3_t v, vec3_t to ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		if ( to[i] <= v[i] ) {
			v[i] = (int)v[i];
		} else {
			v[i] = (int)v[i] + 1;
		}
	}
}
inline void RotateVectorAroundVector( const vec3_t origin, const vec3_t deg_angles, vec3_t point){
	vec3_t p, p1, p2;
	vec3_t angles;

	VectorCopy(deg_angles, angles);
	VectorSet(angles, DEG2RAD(angles[0]), DEG2RAD(angles[1]), DEG2RAD(angles[2]));

	//zx //x axis rotation
	p[2] = point[2] * cos(angles[0]) - point[0]* sin(angles[0]);
	p[0] = point[2] * sin(angles[0]) + point[0]* cos(angles[0]);
	p[1] = point[1];

	//xy //z axis rotation
	p1[0] = p[0] * cos(angles[1]) - p[1]* sin(angles[1]);
	p1[1] = p[0] * sin(angles[1]) + p[1]* cos(angles[1]);
	p1[2] = p[2];

	//yz //y axis rotation
	p2[1] = p1[1] * cos(angles[2]) - p1[2]* sin(angles[2]);
	p2[2] = p1[1] * sin(angles[2]) + p1[2]* cos(angles[2]);
	p2[0] = p1[0];

	VectorCopy(p2, point);
}

inline char *Q_CleanStr( char *string ) {
	char*	d;
	char*	s;
	int		c;

	s = string;
	d = string;
	while ((c = *s) != 0 ) {
		if ( Q_IsColorString( s ) ) {
			s++;
		}
		else if ( c >= 0x20 && c <= 0x7E ) {
			*d++ = c;
		}
		s++;
	}
	*d = '\0';

	return string;
}

#define MAX_TOKENLENGTH		1024

typedef struct pc_token_s
{
	int type;
	int subtype;
	int intvalue;
	float floatvalue;
	char string[MAX_TOKENLENGTH];
} pc_token_t;

#define CIN_system	1
#define CIN_loop	2
#define	CIN_hold	4
#define CIN_silent	8
#define CIN_shader	16

typedef enum _flag_status {
	FLAG_ATBASE = 0,
	FLAG_TAKEN,			// CTF
	FLAG_TAKEN_RED,		// One Flag CTF
	FLAG_TAKEN_BLUE,	// One Flag CTF
	FLAG_DROPPED
} flagStatus_t;

#define SAY_ALL		0
#define SAY_TEAM	1
#define SAY_TELL	2

#define SVF_BOT (1<<28)
#define SVF_USE_CURRENT_ORIGIN 0 //DAEMON_TODO

#endif //QSHAREDCOMPAT_H_
