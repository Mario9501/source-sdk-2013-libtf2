//========= libtf2: bots hunting players in a host's world ====================//
//
// A host's world (a level from another game) has no spawn rooms, control
// points, bot hints or nav analysis (sniper spots, hiding spots). These
// helpers give the class behaviors that rely on them something to go on:
// the enemy player to hunt, where they are on the nav mesh, and places to
// fight them from.
//
//=============================================================================//
#ifndef TF_BOT_LIBTF2_HUNT_H
#define TF_BOT_LIBTF2_HUNT_H

#ifdef LIBTF2

#include "nav_mesh.h"
#include "nav_pathfind.h"
#include "nav_mesh/tf_nav_area.h"
#include "bot/tf_bot.h"

// A team's objective set by the host (libtf2_bots_set_objective): where its
// bots go when they have one (fetching something, holding a place).
extern bool g_libtf2BotObjectiveActive[TF_TEAM_COUNT];
extern Vector g_libtf2BotObjective[TF_TEAM_COUNT];

inline bool Libtf2TeamObjective( CTFBot *me, Vector *out )
{
	int team = me->GetTeamNumber();
	if ( team < 0 || team >= TF_TEAM_COUNT || !g_libtf2BotObjectiveActive[team] )
		return false;
	*out = g_libtf2BotObjective[team];
	return true;
}

// One bot's goal set by the host (libtf2_bot_set_goal), overriding its team's
// objective. Values as libtf2.h's LibTF2BotGoal (LIBTF2_BOT_GOAL_*).
enum
{
	TFBOT_LIBTF2_GOAL_NONE = 0,
	TFBOT_LIBTF2_GOAL_FETCH = 1,   // get to a place; fight only what's in the way
	TFBOT_LIBTF2_GOAL_ATTACK = 2,  // get there and fight what's there (target first)
	TFBOT_LIBTF2_GOAL_HOLD = 3,    // stay at a place and fight what comes near it
};
struct Libtf2BotGoal
{
	int kind;
	int userid;       // the bot it was set for (entity indices are reused)
	Vector pos;
	EHANDLE target;
};
extern Libtf2BotGoal g_libtf2BotGoals[MAX_PLAYERS + 1];
// The player a bot stays with when the host chose one (libtf2_bot_set_leader): their userid, or 0.
extern int g_libtf2BotLeader[MAX_PLAYERS + 1];
extern ConVar libtf2_bot_follow_distance;

// The bot's goal: its own, else its team's objective (a fetch). Returns the
// kind; pos and target (may be NULL) are where and what.
inline int Libtf2Goal( CTFBot *me, Vector *pos, CBaseEntity **target )
{
	if ( target )
		*target = NULL;
	int i = me->entindex();
	if ( i >= 1 && i <= MAX_PLAYERS )
	{
		const Libtf2BotGoal &g = g_libtf2BotGoals[i];
		if ( g.kind != TFBOT_LIBTF2_GOAL_NONE && g.userid == me->GetUserID() )
		{
			CBaseEntity *what = g.target.Get();
			*pos = what ? what->GetAbsOrigin() : g.pos; // a goal with a target goes where it goes
			if ( target )
				*target = what;
			return g.kind;
		}
	}
	return Libtf2TeamObjective( me, pos ) ? TFBOT_LIBTF2_GOAL_FETCH : TFBOT_LIBTF2_GOAL_NONE;
}

// True at most once every interval seconds per bot (for re-planning that's
// too costly to do every tick).
inline bool Libtf2Every( CTFBot *me, float interval )
{
	static float s_next[ MAX_PLAYERS + 1 ];
	int i = me->entindex();
	if ( i < 1 || i > MAX_PLAYERS )
		return false;
	if ( gpGlobals->curtime < s_next[i] && s_next[i] - gpGlobals->curtime <= interval )
		return false;
	s_next[i] = gpGlobals->curtime + interval;
	return true;
}

// The human player on the bot's team to stay with (the nearest), or NULL:
// bots on a human's team are their teammates.
inline CTFPlayer *Libtf2Leader( CTFBot *me )
{
	// The one the host chose, while they live.
	int index = me->entindex();
	if ( index >= 1 && index <= MAX_PLAYERS && g_libtf2BotLeader[index] > 0 )
	{
		CTFPlayer *chosen = ToTFPlayer( UTIL_PlayerByUserId( g_libtf2BotLeader[index] ) );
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
	// This bot's place in line: among the living bots following this leader.
	int slot = 0;
	CUtlVector< CTFPlayer * > friends;
	CollectPlayers( &friends, me->GetTeamNumber(), COLLECT_ONLY_LIVING_PLAYERS );
	for ( int i = 0; i < friends.Count(); ++i )
	{
		if ( friends[i]->IsBot() && friends[i]->entindex() < me->entindex() )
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
	float range = libtf2_bot_follow_distance.GetFloat() + 50.0f * ( slot / 2 );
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

// The nearest living enemy player, or NULL.
inline CTFPlayer *Libtf2NearestPrey( CTFBot *me )
{
	CUtlVector< CTFPlayer * > enemies;
	CollectPlayers( &enemies, GetEnemyTeam( me->GetTeamNumber() ), COLLECT_ONLY_LIVING_PLAYERS );
	CTFPlayer *prey = NULL;
	float preyRangeSq = FLT_MAX;
	for ( int i = 0; i < enemies.Count(); ++i )
	{
		float rangeSq = ( enemies[i]->GetAbsOrigin() - me->GetAbsOrigin() ).LengthSqr();
		if ( rangeSq < preyRangeSq )
		{
			preyRangeSq = rangeSq;
			prey = enemies[i];
		}
	}
	return prey;
}

// The nav area the prey is in: the area they last stood in while they are
// still over it, else (swimming, on a ledge, high in the air) the nearest.
inline CTFNavArea *Libtf2PreyArea( CTFPlayer *prey )
{
	CNavArea *area = prey->GetLastKnownArea();
	if ( !area || !area->IsOverlapping( prey->GetAbsOrigin(), 100.0f ) )
	{
		CNavArea *nearest = TheNavMesh->GetNearestNavArea( prey->GetAbsOrigin(), false, 5000.0f, false, false );
		if ( nearest )
		{
			area = nearest;
		}
	}
	return static_cast< CTFNavArea * >( area );
}

// A place to fight the prey from: a nav area minRange..maxRange from them
// that sees them (needSight) or is hidden from them (!needSight). Prefers
// high ground and places near the bot. NULL if none.
inline CTFNavArea *Libtf2VantageArea( CTFBot *me, CTFPlayer *prey, float minRange, float maxRange, bool needSight )
{
	CTFNavArea *preyArea = Libtf2PreyArea( prey );
	if ( !preyArea )
	{
		return NULL;
	}
	CUtlVector< CNavArea * > nearby;
	CollectSurroundingAreas( &nearby, preyArea, 2.0f * maxRange, 1000.0f, 1000.0f );

	// Candidates in range, then sight tests on a random sample of them
	// (traces are the expensive part).
	CUtlVector< CNavArea * > inRange;
	const Vector preyFeet = prey->GetAbsOrigin();
	for ( int i = 0; i < nearby.Count(); ++i )
	{
		CNavArea *area = nearby[i];
		float range = ( area->GetCenter() - preyFeet ).Length2D();
		if ( range < minRange || range > maxRange )
			continue;
		if ( !me->GetLocomotionInterface()->IsAreaTraversable( area ) )
			continue;
		inRange.AddToTail( area );
	}

	const Vector preyEye = prey->EyePosition();
	CTFNavArea *best = NULL;
	float bestScore = -FLT_MAX;
	const int maxTests = 80;
	for ( int n = 0; n < maxTests && inRange.Count() > 0; ++n )
	{
		int which = RandomInt( 0, inRange.Count() - 1 );
		CNavArea *area = inRange[ which ];
		inRange.FastRemove( which );

		Vector eye = area->GetCenter() + Vector( 0, 0, HumanEyeHeight );
		trace_t tr;
		CTraceFilterNoNPCsOrPlayer filter( NULL, COLLISION_GROUP_NONE );
		UTIL_TraceLine( eye, preyEye, MASK_BLOCKLOS, &filter, &tr );
		bool sees = tr.fraction >= 1.0f;
		if ( sees != needSight )
			continue;

		float height = area->GetCenter().z - preyFeet.z;
		float fromMe = ( area->GetCenter() - me->GetAbsOrigin() ).Length();
		float score = ( needSight ? clamp( height, -200.0f, 600.0f ) : 0.0f ) - 0.3f * fromMe;
		if ( score > bestScore )
		{
			bestScore = score;
			best = static_cast< CTFNavArea * >( area );
		}
	}
	return best;
}

#endif // LIBTF2

#endif // TF_BOT_LIBTF2_HUNT_H
