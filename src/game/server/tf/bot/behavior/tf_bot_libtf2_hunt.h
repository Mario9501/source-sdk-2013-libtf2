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

// The human player on the bot's team to stay with (the nearest), or NULL:
// bots on a human's team are their teammates.
inline CTFPlayer *Libtf2Leader( CTFBot *me )
{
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
