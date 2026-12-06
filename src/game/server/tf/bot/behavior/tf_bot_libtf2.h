//========= libtf2: what a host made a bot for ================================//
//
// A host's game is not Team Fortress: its bots are companions that stay with a
// player, guards at a door, patrols on a route, townspeople that stroll about
// and fight no one. Each bot has orders from the host (libtf2/bots.h): a role,
// a stance toward its enemies, and a goal for the moment. The role's behavior
// (tf_bot_libtf2_role.cpp) and the few places TF2's own behaviors ask (whom to
// follow, whether to give chase) read them here.
//
//=============================================================================//
#ifndef TF_BOT_LIBTF2_H
#define TF_BOT_LIBTF2_H

#ifdef LIBTF2

#include "nav_mesh.h"
#include "bot/tf_bot.h"

// Values as libtf2/bots.h's LibTF2BotGoal, LibTF2BotRole and LibTF2BotStance.
enum
{
	TFBOT_LIBTF2_GOAL_NONE = 0,
	TFBOT_LIBTF2_GOAL_FETCH = 1,   // get to a place; fight only what's in the way
	TFBOT_LIBTF2_GOAL_ATTACK = 2,  // get there and fight what's there (target first)
	TFBOT_LIBTF2_GOAL_HOLD = 3,    // stay at a place and fight what comes near it
};
enum
{
	TFBOT_LIBTF2_ROLE_PLAYER = 0,    // TF2's own bot; in a host's world it hunts the enemy, or stays with a human of its team
	TFBOT_LIBTF2_ROLE_COMPANION = 1, // stays with its leader and fights what threatens them
	TFBOT_LIBTF2_ROLE_GUARD = 2,     // keeps to its place and fights what comes near it
	TFBOT_LIBTF2_ROLE_PATROL = 3,    // walks its route round and round, fighting what it meets
	TFBOT_LIBTF2_ROLE_CIVILIAN = 4,  // stands or strolls about its place and fights no one
	TFBOT_LIBTF2_ROLE_HUNTER = 5,    // goes after its prey wherever they are
};
enum
{
	TFBOT_LIBTF2_STANCE_DEFAULT = 0,    // as its role has it
	TFBOT_LIBTF2_STANCE_AGGRESSIVE = 1, // goes after every enemy it knows of
	TFBOT_LIBTF2_STANCE_DEFENSIVE = 2,  // fights what comes near (it, its leader, its place) and doesn't chase
	TFBOT_LIBTF2_STANCE_PASSIVE = 3,    // never attacks
};
// How much a bot knows of its enemies (LibTF2BotAlert).
enum
{
	TFBOT_LIBTF2_ALERT_UNAWARE = 0,    // nothing is the matter
	TFBOT_LIBTF2_ALERT_SUSPICIOUS = 1, // it heard something and looks into it
	TFBOT_LIBTF2_ALERT_ALERT = 2,      // it sees an enemy, or did a moment ago
	TFBOT_LIBTF2_ALERT_SEARCHING = 3,  // it lost its enemy and looks for them
};
// LibTF2BotFlags.
enum
{
	TFBOT_LIBTF2_NO_CATCH_UP = 1 << 0,
	TFBOT_LIBTF2_ALWAYS_CRIT = 1 << 1,
	TFBOT_LIBTF2_BOSS = 1 << 2,
	TFBOT_LIBTF2_MELEE_WHEN_CALM = 1 << 3,
	TFBOT_LIBTF2_TRACKER = 1 << 4,
	TFBOT_LIBTF2_RESTING = 1 << 5,
};
// LibTF2BotRespawn.
enum
{
	TFBOT_LIBTF2_RESPAWN_DEFAULT = 0, // TF2's own bots and companions come back, the rest stay dead
	TFBOT_LIBTF2_RESPAWN_ALWAYS = 1,
	TFBOT_LIBTF2_RESPAWN_NEVER = 2,
};
#define TFBOT_LIBTF2_ROUTE_MAX 32

struct Libtf2BotOrders
{
	int userid;            // the bot they are for (entity indices are reused); 0: none
	int role, stance;
	int leader;            // the userid of the player to stay with; 0: the nearest human of its team
	int prey;              // the userid of the player a hunter is after; 0: the nearest enemy player
	Vector home;           // a guard's post, the middle of a civilian's strolls
	float radius;          // how far from home a guard fights and a civilian strolls; 0: by role
	float followDistance;  // behind its leader; 0: libtf2_bot_follow_distance
	float pace;            // the part of its class's speed it goes at when nothing is the matter; 0: by role
	unsigned int flags;    // LibTF2BotFlags
	Vector route[ TFBOT_LIBTF2_ROUTE_MAX ];
	int routeCount, routeAt;
	int goal;              // TFBOT_LIBTF2_GOAL_*: for the moment, before its role
	int goalSerial;        // counts the goals it was given
	Vector goalPos;
	EHANDLE goalTarget;
	float paceNow;         // what its legs go by this tick (CTFBotLocomotion::GetRunSpeed); 0 or 1: all it has

	// Its senses, and what kind of enemy it is.
	float sightRange;      // how far it sees; 0: TF2's (6000)
	float sightAngle;      // its field of view in degrees; 0: TF2's (90)
	float hearing;         // how far it hears, as a part of TF2's ranges; 0: 1
	float searchTime;      // how long it looks for an enemy it lost; 0: 10 s; < 0: it doesn't
	int weapons;           // LibTF2BotWeapons
	int respawn;           // TFBOT_LIBTF2_RESPAWN_*
	int health;            // 0: its class's
	float scale;           // 0: 1
	Vector face;           // what it is turned to while it stands at its place
	bool hasFace;
	bool spawned;          // it has been alive

	// What it knows (libtf2_bots_think keeps it).
	int alert;             // TFBOT_LIBTF2_ALERT_*
	EHANDLE alertEntity;
	Vector noisePos;       // something it heard and hasn't looked into
	float noiseTime;       // when; 0: nothing
	float searchUntil;     // looking for an enemy it lost until then
};
extern Libtf2BotOrders g_libtf2BotOrders[ MAX_PLAYERS + 1 ];

// A team's objective set by the host (libtf2_bots_set_objective): where its
// bots go when they have no goal of their own.
extern bool g_libtf2BotObjectiveActive[ TF_TEAM_COUNT ];
extern Vector g_libtf2BotObjective[ TF_TEAM_COUNT ];
extern ConVar libtf2_bot_follow_distance;
// How hidden each player is from bots (1 - libtf2_player_set_visibility): they are
// seen from the rest of a bot's sight range only. 0: as TF2.
extern float g_libtf2Concealment[ MAX_PLAYERS + 1 ];

// The host hears of it (LIBTF2_EVENT_BOT): "arrived", "waypoint", "stuck".
void Libtf2BotReport( CTFBot *me, const char *what, int extra );

// The bot's orders, or NULL if the host gave it none.
inline Libtf2BotOrders *Libtf2Orders( CBasePlayer *me )
{
	int i = me->entindex();
	if ( i < 1 || i > MAX_PLAYERS )
		return NULL;
	Libtf2BotOrders *orders = &g_libtf2BotOrders[ i ];
	return orders->userid && orders->userid == me->GetUserID() ? orders : NULL;
}

inline int Libtf2Role( CBasePlayer *me )
{
	const Libtf2BotOrders *orders = Libtf2Orders( me );
	return orders ? orders->role : TFBOT_LIBTF2_ROLE_PLAYER;
}

// The stance in effect: the one given, else the role's.
inline int Libtf2Stance( CBasePlayer *me )
{
	const Libtf2BotOrders *orders = Libtf2Orders( me );
	if ( !orders )
		return TFBOT_LIBTF2_STANCE_DEFENSIVE;
	if ( orders->stance != TFBOT_LIBTF2_STANCE_DEFAULT )
		return orders->stance;
	if ( orders->role == TFBOT_LIBTF2_ROLE_HUNTER )
		return TFBOT_LIBTF2_STANCE_AGGRESSIVE;
	return orders->role == TFBOT_LIBTF2_ROLE_CIVILIAN ? TFBOT_LIBTF2_STANCE_PASSIVE : TFBOT_LIBTF2_STANCE_DEFENSIVE;
}

inline bool Libtf2TeamObjective( CTFBot *me, Vector *out )
{
	int team = me->GetTeamNumber();
	if ( team < 0 || team >= TF_TEAM_COUNT || !g_libtf2BotObjectiveActive[team] )
		return false;
	*out = g_libtf2BotObjective[team];
	return true;
}

// The bot's goal: its own, else its team's objective (a fetch). Returns the
// kind; pos and target (may be NULL) are where and what.
inline int Libtf2Goal( CTFBot *me, Vector *pos, CBaseEntity **target )
{
	if ( target )
		*target = NULL;
	const Libtf2BotOrders *orders = Libtf2Orders( me );
	if ( orders && orders->goal != TFBOT_LIBTF2_GOAL_NONE )
	{
		CBaseEntity *what = orders->goalTarget.Get();
		*pos = what ? what->GetAbsOrigin() : orders->goalPos; // a goal with a target goes where it goes
		if ( target )
			*target = what;
		return orders->goal;
	}
	// The team's objective is for those with nothing else to do.
	if ( orders && orders->role >= TFBOT_LIBTF2_ROLE_GUARD )
		return TFBOT_LIBTF2_GOAL_NONE;
	return Libtf2TeamObjective( me, pos ) ? TFBOT_LIBTF2_GOAL_FETCH : TFBOT_LIBTF2_GOAL_NONE;
}

// The player the bot stays with, or NULL: the one the host chose while they
// live, else the nearest human of its team (bots on a human's team are their
// teammates). Guards, patrols, civilians and hunters stay with no one.
inline CTFPlayer *Libtf2Leader( CTFBot *me )
{
	const Libtf2BotOrders *orders = Libtf2Orders( me );
	if ( orders && orders->role >= TFBOT_LIBTF2_ROLE_GUARD )
		return NULL;
	if ( orders && orders->leader > 0 )
	{
		CTFPlayer *chosen = ToTFPlayer( UTIL_PlayerByUserId( orders->leader ) );
		if ( chosen && chosen != me && chosen->IsAlive() && chosen->GetTeamNumber() == me->GetTeamNumber() )
			return chosen;
	}
	CUtlVector< CTFPlayer * > friends;
	CollectPlayers( &friends, me->GetTeamNumber(), COLLECT_ONLY_LIVING_PLAYERS );
	CTFPlayer *leader = NULL;
	float best = FLT_MAX;
	for ( int i = 0; i < friends.Count(); ++i )
	{
		if ( friends[i] == me || friends[i]->IsBot() )
			continue;
		float rangeSq = ( friends[i]->GetAbsOrigin() - me->GetAbsOrigin() ).LengthSqr();
		if ( rangeSq < best )
		{
			best = rangeSq;
			leader = friends[i];
		}
	}
	return leader;
}

// Where the bot keeps by its leader: behind them (behind their movement when
// they're moving), bots spread out on alternate sides further back, on the
// nav mesh and at the leader's level; the leader's own place if there's none.
inline Vector Libtf2FollowSpot( CTFBot *me, CTFPlayer *leader )
{
	// This bot's place in line: among the living bots that follow this leader.
	int slot = 0;
	CUtlVector< CTFPlayer * > friends;
	CollectPlayers( &friends, me->GetTeamNumber(), COLLECT_ONLY_LIVING_PLAYERS );
	for ( int i = 0; i < friends.Count(); ++i )
	{
		CTFBot *other = ToTFBot( friends[i] );
		if ( other && other->entindex() < me->entindex() && Libtf2Leader( other ) == leader )
			++slot;
	}

	Vector feet = leader->GetAbsOrigin();
	// In the air (a host's hero jumps high): from the ground below them.
	CNavArea *under = leader->GetLastKnownArea();
	if ( under && under->IsOverlapping( feet, 50.0f ) && feet.z > under->GetZ( feet ) )
		feet.z = under->GetZ( feet );

	float yaw = leader->EyeAngles().y;
	Vector vel = leader->GetAbsVelocity();
	if ( vel.AsVector2D().IsLengthGreaterThan( 60.0f ) )
		yaw = RAD2DEG( atan2f( vel.y, vel.x ) );
	float side = ( slot % 2 ) ? 1.0f : -1.0f;
	yaw += 180.0f + side * ( 35.0f + 20.0f * ( slot / 2 ) );
	const Libtf2BotOrders *orders = Libtf2Orders( me );
	float behind = orders && orders->followDistance > 0.0f ? orders->followDistance : libtf2_bot_follow_distance.GetFloat();
	float range = behind + 50.0f * ( slot / 2 );
	Vector spot = feet + Vector( cosf( DEG2RAD( yaw ) ) * range, sinf( DEG2RAD( yaw ) ) * range, 0.0f );

	CNavArea *area = TheNavMesh->GetNearestNavArea( spot + Vector( 0, 0, HalfHumanHeight ), false, 250.0f, true, false );
	if ( area )
	{
		Vector p;
		area->GetClosestPointOnArea( spot, &p );
		if ( fabsf( p.z - feet.z ) < 100.0f && ( p - spot ).AsVector2D().IsLengthLessThan( 150.0f ) )
			return p;
	}
	return feet;
}

// Whether a bot that died comes back.
inline bool Libtf2Respawns( const Libtf2BotOrders *orders )
{
	if ( orders->respawn == TFBOT_LIBTF2_RESPAWN_ALWAYS )
		return true;
	if ( orders->respawn == TFBOT_LIBTF2_RESPAWN_NEVER )
		return false;
	return orders->role == TFBOT_LIBTF2_ROLE_PLAYER || orders->role == TFBOT_LIBTF2_ROLE_COMPANION;
}

inline float Libtf2SearchTime( const Libtf2BotOrders *orders )
{
	return orders->searchTime == 0.0f ? 10.0f : MAX( orders->searchTime, 0.0f );
}

// How far from its post a guard fights (and a civilian strolls).
inline float Libtf2Radius( const Libtf2BotOrders *orders )
{
	if ( orders->radius > 0.0f )
		return orders->radius;
	return orders->role == TFBOT_LIBTF2_ROLE_GUARD ? 900.0f : 0.0f;
}

// Whether the bot goes after an enemy it knows to be at a place. (It shoots
// what it sees from where it is either way, unless it is passive.)
inline bool Libtf2ShouldEngage( CTFBot *me, const Vector &there )
{
	const int stance = Libtf2Stance( me );
	if ( stance == TFBOT_LIBTF2_STANCE_PASSIVE )
		return false;
	Vector goal;
	const int kind = Libtf2Goal( me, &goal, NULL );
	if ( kind == TFBOT_LIBTF2_GOAL_FETCH )
		return me->IsRangeLessThan( there, 350.0f ); // only what's in the way
	if ( stance == TFBOT_LIBTF2_STANCE_AGGRESSIVE )
		return true;
	if ( !me->IsRangeLessThan( there, 1000.0f ) )
		return false;
	if ( kind == TFBOT_LIBTF2_GOAL_HOLD )
	{
		// What comes near the place it holds; it doesn't chase far from it.
		return ( there - goal ).IsLengthLessThan( 900.0f ) && ( me->GetAbsOrigin() - goal ).IsLengthLessThan( 700.0f );
	}
	if ( kind == TFBOT_LIBTF2_GOAL_ATTACK )
		return true;
	const Libtf2BotOrders *orders = Libtf2Orders( me );
	if ( orders && orders->role == TFBOT_LIBTF2_ROLE_GUARD )
	{
		const float reach = Libtf2Radius( orders );
		return ( there - orders->home ).IsLengthLessThan( reach ) && ( me->GetAbsOrigin() - orders->home ).IsLengthLessThan( reach );
	}
	CTFPlayer *leader = Libtf2Leader( me );
	if ( !leader )
		return true;
	// A teammate takes on what threatens the group, not what's far off.
	return ( there - leader->GetAbsOrigin() ).IsLengthLessThan( 1500.0f ) || me->IsRangeLessThan( there, 400.0f );
}

// Whether the bot goes to look into something it heard at a place.
inline bool Libtf2ShouldInvestigate( CTFBot *me, const Vector &there )
{
	const int stance = Libtf2Stance( me );
	if ( stance == TFBOT_LIBTF2_STANCE_PASSIVE )
		return false;
	Vector goal;
	if ( Libtf2Goal( me, &goal, NULL ) != TFBOT_LIBTF2_GOAL_NONE )
		return false; // it has something to do
	if ( stance == TFBOT_LIBTF2_STANCE_AGGRESSIVE )
		return true;
	const Libtf2BotOrders *orders = Libtf2Orders( me );
	if ( orders && orders->role == TFBOT_LIBTF2_ROLE_GUARD )
		return ( there - orders->home ).IsLengthLessThan( 1.25f * Libtf2Radius( orders ) );
	CTFPlayer *leader = Libtf2Leader( me );
	if ( leader )
		return ( there - leader->GetAbsOrigin() ).IsLengthLessThan( 800.0f );
	return me->IsRangeLessThan( there, 1500.0f );
}

// Whether a bot giving chase lets its enemy go: one that fetches something
// fights only what's in its way, a teammate doesn't chase away from its
// leader, a guard not far from its post.
inline bool Libtf2ShouldBreakOff( CTFBot *me, const Vector &there )
{
	const int stance = Libtf2Stance( me );
	if ( stance == TFBOT_LIBTF2_STANCE_PASSIVE )
		return true;
	Vector goal;
	const int kind = Libtf2Goal( me, &goal, NULL );
	if ( kind == TFBOT_LIBTF2_GOAL_FETCH )
		return me->IsRangeGreaterThan( there, 500.0f );
	if ( stance == TFBOT_LIBTF2_STANCE_AGGRESSIVE || kind == TFBOT_LIBTF2_GOAL_ATTACK || me->IsRangeLessThan( there, 400.0f ) )
		return false;
	if ( kind == TFBOT_LIBTF2_GOAL_HOLD )
		return ( me->GetAbsOrigin() - goal ).IsLengthGreaterThan( 1100.0f );
	const Libtf2BotOrders *orders = Libtf2Orders( me );
	if ( orders && orders->role == TFBOT_LIBTF2_ROLE_GUARD )
		return ( me->GetAbsOrigin() - orders->home ).IsLengthGreaterThan( Libtf2Radius( orders ) + 300.0f );
	CTFPlayer *leader = Libtf2Leader( me );
	return leader && me->IsRangeGreaterThan( leader, 1800.0f );
}

// Whether the host's orders take a bot from its class's own work (a Medic's
// healing, an Engineer's building, a Sniper's and a Spy's hunting): a goal
// does, and so does a post, a route or a civilian's life. (A hunter's class
// work is its hunt: a Medic heals the pack, a Sniper and a Spy stalk the prey.)
inline bool Libtf2RoleTakesOver( CTFBot *me )
{
	Vector goal;
	if ( Libtf2Goal( me, &goal, NULL ) != TFBOT_LIBTF2_GOAL_NONE )
		return true;
	const int role = Libtf2Role( me );
	return role == TFBOT_LIBTF2_ROLE_GUARD || role == TFBOT_LIBTF2_ROLE_PATROL || role == TFBOT_LIBTF2_ROLE_CIVILIAN;
}

#endif // LIBTF2

#endif // TF_BOT_LIBTF2_H
