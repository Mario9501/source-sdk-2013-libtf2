//========= Copyright Valve Corporation, All rights reserved. ============//
// tf_bot_seek_and_destroy.h
// Roam the environment, attacking victims
// Michael Booth, January 2010

#include "cbase.h"
#include "tf_player.h"
#include "tf_gamerules.h"
#include "team_control_point_master.h"
#include "bot/tf_bot.h"
#include "bot/behavior/tf_bot_attack.h"
#include "bot/behavior/tf_bot_seek_and_destroy.h"
#include "bot/behavior/sniper/tf_bot_sniper_attack.h"
#include "bot/behavior/tf_bot_libtf2_hunt.h"
#include "nav_mesh.h"

extern ConVar tf_bot_path_lookahead_range;
extern ConVar tf_bot_offense_must_push_time;
extern ConVar tf_bot_defense_must_defend_time;

ConVar tf_bot_debug_seek_and_destroy( "tf_bot_debug_seek_and_destroy", "0", FCVAR_CHEAT );


//---------------------------------------------------------------------------------------------
CTFBotSeekAndDestroy::CTFBotSeekAndDestroy( float duration )
{
#ifdef LIBTF2
	m_libtf2PathGoal = vec3_origin;
	m_libtf2Waiting = false;
	m_libtf2GoalOnly = false;
#endif
	if ( duration > 0.0f )
	{
		m_giveUpTimer.Start( duration );
	}
}


//---------------------------------------------------------------------------------------------
ActionResult< CTFBot >	CTFBotSeekAndDestroy::OnStart( CTFBot *me, Action< CTFBot > *priorAction )
{
	m_path.SetMinLookAheadDistance( me->GetDesiredPathLookAheadRange() );

	RecomputeSeekPath( me );

	CTeamControlPoint *point = me->GetMyControlPoint();
	m_isPointLocked = ( point && point->IsLocked() );

	// restart the timer if we have one
	if ( m_giveUpTimer.HasStarted() )
	{
		m_giveUpTimer.Reset();
	}

	return Continue();
}


//---------------------------------------------------------------------------------------------
ActionResult< CTFBot >	CTFBotSeekAndDestroy::Update( CTFBot *me, float interval )
{
	if ( m_giveUpTimer.HasStarted() && m_giveUpTimer.IsElapsed() )
	{
		return Done( "Behavior duration elapsed" );
	}

#ifdef LIBTF2
	if ( !me->GetMyControlPoint() && !TFGameRules()->IsInTraining() )
	{
		return Libtf2Update( me, interval );
	}
#endif

	if ( TFGameRules()->IsInTraining() )
	{
		// if the trainee has started capturing the point, assist them
		if ( me->IsAnyPointBeingCaptured() )
		{
			return Done( "Assist trainee in capturing the point" );
		}
	}
	else
	{
		if ( me->IsCapturingPoint() )
		{
			return Done( "Keep capturing point I happened to stumble upon" );
		}

		if ( m_isPointLocked )
		{
			CTeamControlPoint *point = me->GetMyControlPoint();

			if ( point && !point->IsLocked() )
			{
				return Done( "The point just unlocked" );
			}
		}
		
#ifdef LIBTF2
		// Without an objective (a host's world) there is nothing to push for.
		if ( me->GetMyControlPoint() && !TFGameRules()->RoundHasBeenWon() && me->GetTimeLeftToCapture() < tf_bot_offense_must_push_time.GetFloat() )
#else
		if ( !TFGameRules()->RoundHasBeenWon() && me->GetTimeLeftToCapture() < tf_bot_offense_must_push_time.GetFloat() )
#endif
		{
			return Done( "Time to push for the objective" );
		}
	}

	const CKnownEntity *threat = me->GetVisionInterface()->GetPrimaryKnownThreat();
	if ( threat )
	{
		if ( TFGameRules()->RoundHasBeenWon() )
		{
			// hunt down the losers
			return SuspendFor( new CTFBotAttack, "Chasing down the losers" );
		}

		const float engageRange = 1000.0f;
		if ( me->IsRangeLessThan( threat->GetLastKnownPosition(), engageRange ) )
		{
			return SuspendFor( new CTFBotAttack, "Going after an enemy" );
		}
	}

	// move towards our seek goal
	m_path.Update( me );

#ifdef LIBTF2
	// The goal may be a moving player: follow them.
	if ( m_repathTimer.IsElapsed() )
#else
	if ( !m_path.IsValid() && m_repathTimer.IsElapsed() )
#endif
	{
		m_repathTimer.Start( 1.0f );

		RecomputeSeekPath( me );
	}

	return Continue();
}


#ifdef LIBTF2
//---------------------------------------------------------------------------------------------
ActionResult< CTFBot > CTFBotSeekAndDestroy::Libtf2Update( CTFBot *me, float interval )
{
	Vector goal;
	CBaseEntity *target;
	const int kind = Libtf2Goal( me, &goal, &target );
	CTFPlayer *leader = Libtf2Leader( me );
	if ( m_libtf2GoalOnly && kind == TFBOT_LIBTF2_GOAL_NONE )
	{
		return Done( "Goal done" );
	}

	// Attacking something the host named (a boss): know where it is even
	// out of sight, so it's the threat we go after.
	if ( kind == TFBOT_LIBTF2_GOAL_ATTACK && target && target->IsAlive() )
	{
		me->GetVisionInterface()->AddKnownEntity( target );
	}

	const CKnownEntity *threat = me->GetVisionInterface()->GetPrimaryKnownThreat();
	if ( threat && threat->GetEntity() && !threat->IsObsolete() )
	{
		const Vector &there = threat->GetLastKnownPosition();
		bool engage;
		if ( kind == TFBOT_LIBTF2_GOAL_FETCH )
		{
			engage = me->IsRangeLessThan( there, 350.0f ); // only what's in the way
		}
		else if ( kind == TFBOT_LIBTF2_GOAL_HOLD )
		{
			// What comes near the place it holds; it doesn't chase far from it.
			engage = me->IsRangeLessThan( there, 1000.0f ) && ( there - goal ).IsLengthLessThan( 900.0f ) &&
					 ( me->GetAbsOrigin() - goal ).IsLengthLessThan( 700.0f );
		}
		else if ( kind == TFBOT_LIBTF2_GOAL_ATTACK || !leader )
		{
			engage = me->IsRangeLessThan( there, 1000.0f );
		}
		else
		{
			// A teammate takes on what threatens the group, not what's far off.
			engage = me->IsRangeLessThan( there, 1000.0f ) &&
					 ( ( there - leader->GetAbsOrigin() ).IsLengthLessThan( 1500.0f ) || me->IsRangeLessThan( there, 400.0f ) );
		}
		if ( engage )
		{
			m_libtf2Waiting = false;
			return SuspendFor( new CTFBotAttack, "Going after an enemy" );
		}
	}

	// Where to go: the goal; else an enemy player near us (hunters: wherever
	// they are); else our place by the leader.
	Vector seek;
	bool follow = false;
	if ( kind != TFBOT_LIBTF2_GOAL_NONE )
	{
		seek = goal;
	}
	else
	{
		CTFPlayer *prey = Libtf2NearestPrey( me );
		if ( prey && ( !leader || me->IsRangeLessThan( prey, 2000.0f ) ) )
		{
			seek = prey->GetAbsOrigin();
		}
		else if ( leader )
		{
			seek = Libtf2FollowSpot( me, leader );
			follow = true;
		}
		else
		{
			return Continue();
		}
	}

	const float range2D = ( seek - me->GetAbsOrigin() ).Length2D();
	const float rise = seek.z - me->GetAbsOrigin().z;
	if ( kind == TFBOT_LIBTF2_GOAL_HOLD && fabsf( rise ) < 80.0f && range2D < ( m_libtf2Waiting ? 110.0f : 40.0f ) )
	{
		// Holding the place: stand there and keep watch.
		m_libtf2Waiting = true;
		return Continue();
	}
	if ( follow )
	{
		// At our place: wait there (until it's moved well away), looking where
		// the leader looks.
		if ( fabsf( rise ) < 80.0f && ( range2D < 50.0f || ( m_libtf2Waiting && range2D < 140.0f ) ) )
		{
			m_libtf2Waiting = true;
			Vector forward;
			AngleVectors( leader->EyeAngles(), &forward );
			me->GetBodyInterface()->AimHeadTowards( leader->EyePosition() + 500.0f * forward, IBody::BORING, 0.5f, NULL, "Watching where my leader looks" );
			return Continue();
		}
		m_libtf2Waiting = false;
	}

	// Repath as the place moves (the leader walks, the target runs).
	const bool moved = ( seek - m_libtf2PathGoal ).IsLengthGreaterThan( 96.0f ) && m_repathTimer.GetElapsedTime() > 0.25f;
	if ( !m_path.IsValid() || m_repathTimer.IsElapsed() || moved )
	{
		m_repathTimer.Start( 1.0f );
		CTFBotPathCost cost( me, FASTEST_ROUTE );
		m_path.Compute( me, seek, cost );
		m_libtf2PathGoal = seek;
	}

	// The last stretch, or no path at all (the goal off the nav mesh: on a
	// ledge, in the air): straight for it, jumping up to it.
	ILocomotion *mover = me->GetLocomotionInterface();
	if ( ( !follow && range2D < 160.0f ) || !m_path.IsValid() )
	{
		mover->Approach( seek );
		if ( rise > 45.0f && range2D < 140.0f && mover->IsOnGround() && !mover->IsClimbingOrJumping() &&
			 ( !m_libtf2JumpTimer.HasStarted() || m_libtf2JumpTimer.IsElapsed() ) )
		{
			m_libtf2JumpTimer.Start( 1.0f );
			mover->Jump();
		}
	}
	else
	{
		m_path.Update( me );
	}
	return Continue();
}
#endif


//---------------------------------------------------------------------------------------------
ActionResult< CTFBot > CTFBotSeekAndDestroy::OnResume( CTFBot *me, Action< CTFBot > *interruptingAction )
{
	RecomputeSeekPath( me );

	return Continue();
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotSeekAndDestroy::OnStuck( CTFBot *me )
{
	RecomputeSeekPath( me );

	return TryContinue();
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotSeekAndDestroy::OnMoveToSuccess( CTFBot *me, const Path *path )
{
	RecomputeSeekPath( me );

	return TryContinue();
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotSeekAndDestroy::OnMoveToFailure( CTFBot *me, const Path *path, MoveToFailureType reason )
{
	RecomputeSeekPath( me );

	return TryContinue();
}


//---------------------------------------------------------------------------------------------
QueryResultType	CTFBotSeekAndDestroy::ShouldRetreat( const INextBot *meBot ) const
{
	CTFBot *me = (CTFBot *)meBot->GetEntity();

	if ( me->IsPlayerClass( TF_CLASS_PYRO ) )
	{
		return ANSWER_NO;
	}

	return ANSWER_UNDEFINED;
}


//---------------------------------------------------------------------------------------------
QueryResultType CTFBotSeekAndDestroy::ShouldHurry( const INextBot *me ) const
{
	return ANSWER_UNDEFINED;
}


//---------------------------------------------------------------------------------------------
CTFNavArea *CTFBotSeekAndDestroy::ChooseGoalArea( CTFBot *me )
{
	CUtlVector< CTFNavArea * > goalVector;

	TheTFNavMesh()->CollectSpawnRoomThresholdAreas( &goalVector, GetEnemyTeam( me->GetTeamNumber() ) );

	CTeamControlPoint *point = me->GetMyControlPoint();
	if ( point && !point->IsLocked() )
	{
		// add current control point as a seek goal
		const CUtlVector< CTFNavArea * > *controlPointAreas = TheTFNavMesh()->GetControlPointAreas( point->GetPointIndex() );
		if ( controlPointAreas && controlPointAreas->Count() > 0 )
		{
			goalVector.AddToTail( controlPointAreas->Element( RandomInt( 0, controlPointAreas->Count()-1 ) ) );
		}
	}

	if ( tf_bot_debug_seek_and_destroy.GetBool() )
	{
		for( int i=0; i<goalVector.Count(); ++i )
		{
			TheNavMesh->AddToSelectedSet( goalVector[i] );
		}
	}

	// pick a new goal
	if ( goalVector.Count() > 0 )
	{
		return goalVector[ RandomInt( 0, goalVector.Count()-1 ) ];
	}

#ifdef LIBTF2
	// A host's world has no spawn rooms or control points. The team's
	// objective first (a star to fetch ...); then the nearest enemy player
	// (teammates of a human only take on those nearby); else stay with the
	// human teammate.
	Vector objective;
	if ( Libtf2TeamObjective( me, &objective ) )
	{
		CNavArea *area = TheNavMesh->GetNearestNavArea( objective, false, 5000.0f, false, false );
		if ( area )
			return static_cast< CTFNavArea * >( area );
	}
	CTFPlayer *leader = Libtf2Leader( me );
	CTFPlayer *prey = Libtf2NearestPrey( me );
	if ( prey && ( !leader || me->IsRangeLessThan( prey, 2000.0f ) ) )
	{
		return Libtf2PreyArea( prey );
	}
	if ( leader )
	{
		return Libtf2PreyArea( leader );
	}
#endif

	return NULL;
}


//---------------------------------------------------------------------------------------------
void CTFBotSeekAndDestroy::RecomputeSeekPath( CTFBot *me )
{
#ifdef LIBTF2
	if ( !me->GetMyControlPoint() && !TFGameRules()->IsInTraining() )
	{
		// Libtf2Update paths to the exact place on its next update.
		m_path.Invalidate();
		m_libtf2Waiting = false;
		return;
	}
#endif
	m_goalArea = ChooseGoalArea( me );
	if ( m_goalArea )
	{
		CTFBotPathCost cost( me, SAFEST_ROUTE );
		m_path.Compute( me, m_goalArea->GetCenter(), cost );
	}
	else
	{
		m_path.Invalidate();
	}
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotSeekAndDestroy::OnTerritoryContested( CTFBot *me, int territoryID )
{
	return TryDone( RESULT_IMPORTANT, "Defending the point" );
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotSeekAndDestroy::OnTerritoryCaptured( CTFBot *me, int territoryID )
{
	return TryDone( RESULT_IMPORTANT, "Giving up due to point capture" );
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotSeekAndDestroy::OnTerritoryLost( CTFBot *me, int territoryID )
{
	return TryDone( RESULT_IMPORTANT, "Giving up due to point lost" );
}

