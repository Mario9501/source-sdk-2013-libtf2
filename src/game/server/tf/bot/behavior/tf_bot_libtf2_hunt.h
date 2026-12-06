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
#include "bot/behavior/tf_bot_libtf2.h"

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

// The enemy player to hunt, or NULL: the one the host chose for it while
// they live, else the nearest.
inline CTFPlayer *Libtf2NearestPrey( CTFBot *me )
{
	const Libtf2BotOrders *orders = Libtf2Orders( me );
	if ( orders && orders->prey > 0 )
	{
		CTFPlayer *chosen = ToTFPlayer( UTIL_PlayerByUserId( orders->prey ) );
		if ( chosen && chosen != me && chosen->IsAlive() && chosen->GetTeamNumber() != me->GetTeamNumber() && chosen->GetTeamNumber() >= FIRST_GAME_TEAM )
			return chosen;
	}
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
