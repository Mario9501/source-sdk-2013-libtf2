//========= libtf2: a bot about its host's business ===========================//
//
// See tf_bot_libtf2_role.h.
//
//=============================================================================//
#include "cbase.h"

#ifdef LIBTF2

#include "tf_player.h"
#include "tf_gamerules.h"
#include "bot/tf_bot.h"
#include "bot/behavior/tf_bot_attack.h"
#include "bot/behavior/tf_bot_libtf2_hunt.h"
#include "bot/behavior/tf_bot_libtf2_role.h"
#include "nav_mesh.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


//---------------------------------------------------------------------------------------------
CTFBotLibtf2Role::CTFBotLibtf2Role( float duration, bool untilReleased )
{
	m_name = "Hunt";
	m_untilReleased = untilReleased;
	m_pathGoal = vec3_origin;
	m_waiting = false;
	m_arrived = false;
	m_goalSerial = 0;
	m_wasAttacking = false;
	m_searching = false;
	m_prowling = false;
	m_searchPos = m_searchSpot = m_prowlSpot = vec3_origin;
	m_strolling = false;
	m_stroll = vec3_origin;
	m_fleeSpot = vec3_origin;
	if ( duration > 0.0f )
	{
		m_giveUpTimer.Start( duration );
	}
}


//---------------------------------------------------------------------------------------------
ActionResult< CTFBot >	CTFBotLibtf2Role::OnStart( CTFBot *me, Action< CTFBot > *priorAction )
{
	m_path.SetMinLookAheadDistance( me->GetDesiredPathLookAheadRange() );
	m_path.Invalidate();
	if ( m_giveUpTimer.HasStarted() )
	{
		m_giveUpTimer.Reset();
	}
	return Continue();
}


//---------------------------------------------------------------------------------------------
// The pace its legs go by: its own when nothing is the matter, all it has otherwise.
void CTFBotLibtf2Role::SetPace( CTFBot *me, bool calm )
{
	Libtf2BotOrders *orders = Libtf2Orders( me );
	if ( !orders )
		return;
	float pace = orders->pace;
	if ( pace <= 0.0f )
		pace = orders->role == TFBOT_LIBTF2_ROLE_PATROL || orders->role == TFBOT_LIBTF2_ROLE_CIVILIAN ? 0.5f : 1.0f;
	orders->paceNow = calm ? clamp( pace, 0.1f, 1.0f ) : 1.0f;
}


//---------------------------------------------------------------------------------------------
bool CTFBotLibtf2Role::IsAt( CTFBot *me, const Vector &spot, float reach, float slack )
{
	const float range2D = ( spot - me->GetAbsOrigin() ).Length2D();
	const float rise = spot.z - me->GetAbsOrigin().z;
	// (the slack is for a place it has reached: one it is sent to next, two steps off, it walks to)
	const bool here = m_waiting && ( spot - m_waitSpot ).IsLengthLessThan( 24.0f );
	if ( fabsf( rise ) < 80.0f && range2D < ( here ? slack : reach ) )
	{
		if ( !here )
			m_waitSpot = spot;
		return true;
	}
	return false;
}


//---------------------------------------------------------------------------------------------
// Standing at its place: a look this way and that now and then.
void CTFBotLibtf2Role::LookAbout( CTFBot *me, bool keenly )
{
	if ( m_lookTimer.HasStarted() && !m_lookTimer.IsElapsed() )
		return;
	m_lookTimer.Start( keenly ? RandomFloat( 1.0f, 2.0f ) : RandomFloat( 3.0f, 7.0f ) );
	const float yaw = RandomFloat( -180.0f, 180.0f );
	Vector ahead( cosf( DEG2RAD( yaw ) ), sinf( DEG2RAD( yaw ) ), 0.0f );
	me->GetBodyInterface()->AimHeadTowards( me->EyePosition() + 500.0f * ahead, keenly ? IBody::IMPORTANT : IBody::BORING, 1.0f, NULL, "Looking about" );
}


//---------------------------------------------------------------------------------------------
// At its place with nothing the matter: turned to what it is at there (a stove, a
// desk), down and still if it rests there (asleep, sitting), else a look about.
void CTFBotLibtf2Role::AtPlace( CTFBot *me, bool mayLookAbout )
{
	const Libtf2BotOrders *orders = Libtf2Orders( me );
	if ( !orders )
		return;
	const bool resting = ( orders->flags & TFBOT_LIBTF2_RESTING ) && orders->alert == TFBOT_LIBTF2_ALERT_UNAWARE;
	if ( resting )
	{
		me->PressCrouchButton( 0.3f );
	}
	if ( orders->hasFace )
	{
		me->GetBodyInterface()->AimHeadTowards( orders->face, IBody::IMPORTANT, 0.5f, NULL, "Turned to what I am at" );
	}
	else if ( mayLookAbout && !resting )
	{
		LookAbout( me );
	}
}


//---------------------------------------------------------------------------------------------
void CTFBotLibtf2Role::MoveTo( CTFBot *me, const Vector &seek, bool exact )
{
	const float range2D = ( seek - me->GetAbsOrigin() ).Length2D();
	const float rise = seek.z - me->GetAbsOrigin().z;

	// Repath as the place moves (the leader walks, the target runs).
	const bool moved = ( seek - m_pathGoal ).IsLengthGreaterThan( 96.0f ) && m_repathTimer.GetElapsedTime() > 0.25f;
	if ( !m_path.IsValid() || m_repathTimer.IsElapsed() || moved )
	{
		m_repathTimer.Start( 1.0f );
		CTFBotPathCost cost( me, FASTEST_ROUTE );
		m_path.Compute( me, seek, cost );
		m_pathGoal = seek;
	}

	// The last stretch, or no path at all (the place off the nav mesh: on a
	// ledge, in the air): straight for it, jumping up to it.
	ILocomotion *mover = me->GetLocomotionInterface();
	// (Only once the path is on its last leg: what stands between, a table or the wall
	// of the house the place is in, is gone round first.)
	bool straight = ( exact && range2D < 160.0f && m_path.GetCurrentGoal() == m_path.LastSegment() ) || !m_path.IsValid();
	// (On a host's mesh, only where the whole body can go: a wall a hand thick with the
	// place just behind it is no last stretch, and a place with no way to it is not walked at.)
	if ( straight && TheNavMesh->Libtf2IsHostMesh() )
	{
		const Vector feet = mover->GetFeet();
		if ( !mover->IsPotentiallyTraversable( feet, Vector( seek.x, seek.y, MAX( seek.z, feet.z ) ), ILocomotion::IMMEDIATELY ) )
		{
			straight = false;
			if ( !m_path.IsValid() )
				return;
		}
	}
	if ( straight )
	{
		mover->Approach( seek );
		if ( rise > 45.0f && range2D < 140.0f && mover->IsOnGround() && !mover->IsClimbingOrJumping() &&
			 ( !m_jumpTimer.HasStarted() || m_jumpTimer.IsElapsed() ) )
		{
			m_jumpTimer.Start( 1.0f );
			mover->Jump();
		}
	}
	else
	{
		m_path.Update( me );
	}
}


//---------------------------------------------------------------------------------------------
// Somewhere on the nav mesh about a place (a civilian's next stroll, where to
// look for a lost enemy, where a hunter prowls to).
bool CTFBotLibtf2Role::PickSpot( CTFBot *me, const Vector &center, float radius, Vector *out )
{
	for ( int tries = 0; tries < 4; ++tries )
	{
		const float yaw = RandomFloat( -180.0f, 180.0f ), range = radius * RandomFloat( 0.3f, 1.0f );
		Vector spot = center + Vector( cosf( DEG2RAD( yaw ) ) * range, sinf( DEG2RAD( yaw ) ) * range, 0.0f );
		CNavArea *area = TheNavMesh->GetNearestNavArea( spot + Vector( 0, 0, HalfHumanHeight ), false, 200.0f, true, false );
		if ( !area || area->IsUnderwater() || !me->GetLocomotionInterface()->IsAreaTraversable( area ) )
			continue;
		Vector p;
		area->GetClosestPointOnArea( spot, &p );
		if ( ( p - center ).IsLengthGreaterThan( radius + 100.0f ) || fabsf( p.z - center.z ) > 200.0f )
			continue;
		*out = p;
		return true;
	}
	return false;
}


//---------------------------------------------------------------------------------------------
ActionResult< CTFBot >	CTFBotLibtf2Role::Update( CTFBot *me, float interval )
{
	if ( m_giveUpTimer.HasStarted() && m_giveUpTimer.IsElapsed() )
	{
		return Done( "Behavior duration elapsed" );
	}
	if ( m_untilReleased && !Libtf2RoleTakesOver( me ) )
	{
		return Done( "Back to my class's work" );
	}

	Libtf2BotOrders *orders = Libtf2Orders( me );
	Vector goal;
	CBaseEntity *target;
	const int kind = Libtf2Goal( me, &goal, &target );
	const int role = Libtf2Role( me );

	// Attacking something the host named (a boss): know where it is even
	// out of sight, so it's the threat we go after.
	if ( kind == TFBOT_LIBTF2_GOAL_ATTACK && target && target->IsAlive() )
	{
		me->GetVisionInterface()->AddKnownEntity( target );
	}

	// One who fights no one runs from what hurt it.
	if ( m_fleeTimer.HasStarted() && !m_fleeTimer.IsElapsed() )
	{
		m_name = "Flee";
		SetPace( me, false );
		m_waiting = false;
		MoveTo( me, m_fleeSpot, false );
		return Continue();
	}

	const float now = gpGlobals->curtime;
	const bool calm = !orders || orders->alert == TFBOT_LIBTF2_ALERT_UNAWARE;
	const CKnownEntity *threat = me->GetVisionInterface()->GetPrimaryKnownThreat();
	if ( threat && threat->GetEntity() && !threat->IsObsolete() && Libtf2ShouldEngage( me, threat->GetLastKnownPosition() ) )
	{
		m_waiting = false;
		m_wasAttacking = true;
		return SuspendFor( new CTFBotAttack, "Going after an enemy" );
	}

	// A goal of the moment comes before the role.
	if ( kind != TFBOT_LIBTF2_GOAL_NONE )
	{
		m_name = "Goal";
		SetPace( me, false );
		const int serial = orders && orders->goal != TFBOT_LIBTF2_GOAL_NONE ? orders->goalSerial : -kind;
		if ( serial != m_goalSerial )
		{
			m_goalSerial = serial;
			m_arrived = false;
		}
		if ( kind != TFBOT_LIBTF2_GOAL_ATTACK && IsAt( me, goal, 40.0f, kind == TFBOT_LIBTF2_GOAL_HOLD ? 110.0f : 40.0f ) )
		{
			if ( !m_arrived )
			{
				m_arrived = true;
				Libtf2BotReport( me, "arrived", kind );
			}
			if ( kind == TFBOT_LIBTF2_GOAL_HOLD )
			{
				// Holding the place: stand there and keep watch.
				m_waiting = true;
				LookAbout( me );
				return Continue();
			}
		}
		m_waiting = false;
		MoveTo( me, goal, true );
		return Continue();
	}

	// It lost its enemy: a look about where they were last, for a while.
	if ( orders && orders->searchUntil > now && Libtf2ShouldEngage( me, m_searchPos ) )
	{
		m_name = "Search";
		SetPace( me, false );
		m_waiting = false;
		if ( !m_searching || m_searchStepTimer.IsElapsed() || IsAt( me, m_searchSpot, 50.0f, 50.0f ) )
		{
			if ( !PickSpot( me, m_searchPos, 300.0f, &m_searchSpot ) )
				m_searchSpot = m_searchPos;
			m_searching = true;
			m_searchStepTimer.Start( 4.0f );
			m_path.Invalidate();
		}
		MoveTo( me, m_searchSpot, false );
		LookAbout( me, true );
		return Continue();
	}
	if ( orders )
	{
		orders->searchUntil = MIN( orders->searchUntil, now );
	}
	m_searching = false;

	// It heard something: those whose business it is go and look; the rest glance that way.
	if ( orders && orders->noiseTime > 0.0f )
	{
		const Vector noise = orders->noisePos;
		if ( now - orders->noiseTime > 20.0f )
		{
			orders->noiseTime = 0.0f;
		}
		else if ( Libtf2ShouldInvestigate( me, noise ) )
		{
			m_name = "Investigate";
			SetPace( me, false );
			m_waiting = false;
			const bool sees = me->IsRangeLessThan( noise, 150.0f ) && me->GetVisionInterface()->IsAbleToSee( noise + Vector( 0, 0, HalfHumanHeight ), IVision::USE_FOV );
			if ( me->IsRangeLessThan( noise, 90.0f ) || sees )
			{
				// Nothing there: a look about the place before it lets the matter rest.
				orders->noiseTime = 0.0f;
				m_searchPos = noise;
				orders->searchUntil = now + 0.5f * Libtf2SearchTime( orders );
			}
			else
			{
				MoveTo( me, noise, false );
			}
			return Continue();
		}
		else
		{
			me->GetBodyInterface()->AimHeadTowards( noise + Vector( 0, 0, HumanEyeHeight ), IBody::IMPORTANT, 1.0f, NULL, "What was that?" );
			if ( now - orders->noiseTime > 3.0f )
				orders->noiseTime = 0.0f;
		}
	}

	switch ( role )
	{
	case TFBOT_LIBTF2_ROLE_GUARD:
		{
			m_name = "Guard";
			SetPace( me, calm );
			if ( IsAt( me, orders->home, 40.0f, 110.0f ) )
			{
				m_waiting = true;
				AtPlace( me, true );
				return Continue();
			}
			m_waiting = false;
			MoveTo( me, orders->home, true );
			return Continue();
		}

	case TFBOT_LIBTF2_ROLE_PATROL:
		{
			m_name = "Patrol";
			SetPace( me, calm );
			if ( orders->routeCount <= 0 )
			{
				LookAbout( me );
				return Continue();
			}
			orders->routeAt = clamp( orders->routeAt, 0, orders->routeCount - 1 );
			if ( IsAt( me, orders->route[ orders->routeAt ], 50.0f, 50.0f ) )
			{
				// A moment at each point of the route, then on to the next.
				Libtf2BotReport( me, "waypoint", orders->routeAt );
				orders->routeAt = ( orders->routeAt + 1 ) % orders->routeCount;
				m_idleTimer.Start( orders->routeCount > 1 ? RandomFloat( 0.5f, 1.5f ) : 4.0f );
				m_path.Invalidate();
			}
			if ( m_idleTimer.HasStarted() && !m_idleTimer.IsElapsed() )
			{
				LookAbout( me );
				return Continue();
			}
			MoveTo( me, orders->route[ orders->routeAt ], false );
			return Continue();
		}

	case TFBOT_LIBTF2_ROLE_CIVILIAN:
		{
			SetPace( me, true );
			// Someone close by: a look at them.
			CTFPlayer *near = NULL;
			float nearRange = 300.0f;
			CUtlVector< CTFPlayer * > players;
			CollectPlayers( &players, TEAM_ANY, COLLECT_ONLY_LIVING_PLAYERS );
			for ( int i = 0; i < players.Count(); ++i )
			{
				if ( players[i] == me || players[i]->IsBot() )
					continue;
				const float range = ( players[i]->GetAbsOrigin() - me->GetAbsOrigin() ).Length();
				if ( range < nearRange )
				{
					nearRange = range;
					near = players[i];
				}
			}
			// (not one who rests: asleep, they look at no one)
			if ( near && !( ( orders->flags & TFBOT_LIBTF2_RESTING ) && orders->alert == TFBOT_LIBTF2_ALERT_UNAWARE ) )
			{
				me->GetBodyInterface()->AimHeadTowards( near->EyePosition(), IBody::INTERESTING, 0.5f, NULL, "Looking at who is near" );
			}

			if ( Libtf2Radius( orders ) <= 0.0f )
			{
				// One who keeps to a spot.
				m_name = "Stand";
				if ( IsAt( me, orders->home, 40.0f, 110.0f ) )
				{
					m_waiting = true;
					AtPlace( me, !near );
					return Continue();
				}
				m_waiting = false;
				MoveTo( me, orders->home, true );
				return Continue();
			}

			m_name = "Stroll";
			if ( m_strolling && IsAt( me, m_stroll, 50.0f, 50.0f ) )
			{
				m_strolling = false;
				m_idleTimer.Start( RandomFloat( 3.0f, 9.0f ) );
			}
			if ( !m_strolling )
			{
				if ( m_idleTimer.HasStarted() && !m_idleTimer.IsElapsed() )
				{
					if ( !near )
						LookAbout( me );
					return Continue();
				}
				if ( !PickSpot( me, orders->home, Libtf2Radius( orders ), &m_stroll ) )
				{
					m_idleTimer.Start( 2.0f );
					return Continue();
				}
				m_strolling = true;
				m_path.Invalidate();
			}
			MoveTo( me, m_stroll, false );
			return Continue();
		}
	}

	// TF2's own bot, a companion or a hunter: an enemy player near us (those
	// with no one to stay with: wherever they are); else our place by the leader.
	CTFPlayer *leader = Libtf2Leader( me );
	CTFPlayer *prey = Libtf2Stance( me ) == TFBOT_LIBTF2_STANCE_PASSIVE ? NULL : Libtf2NearestPrey( me );
	if ( prey && role == TFBOT_LIBTF2_ROLE_HUNTER && !( orders->flags & TFBOT_LIBTF2_TRACKER ) )
	{
		// A hunter knows only roughly where its prey is: it prowls that way, and
		// what it sees and hears does the rest.
		m_name = "Prowl";
		SetPace( me, true );
		m_waiting = false;
		if ( !m_prowling || m_prowlTimer.IsElapsed() || IsAt( me, m_prowlSpot, 60.0f, 60.0f ) )
		{
			if ( !PickSpot( me, prey->GetAbsOrigin(), 700.0f, &m_prowlSpot ) )
				m_prowlSpot = prey->GetAbsOrigin();
			m_prowling = true;
			m_prowlTimer.Start( 15.0f );
			m_path.Invalidate();
		}
		MoveTo( me, m_prowlSpot, false );
		return Continue();
	}
	m_prowling = false;
	// (a companion goes only after an enemy it knows of: one it has seen or heard)
	if ( prey && ( !leader || me->IsRangeLessThan( prey, 2000.0f ) ) &&
		 ( role != TFBOT_LIBTF2_ROLE_COMPANION || ( me->GetVisionInterface()->GetKnown( prey ) && Libtf2ShouldEngage( me, prey->GetAbsOrigin() ) ) ) )
	{
		m_name = "Hunt";
		SetPace( me, false );
		m_waiting = false;
		MoveTo( me, prey->GetAbsOrigin(), true );
		return Continue();
	}
	if ( !leader )
	{
		m_name = "Idle";
		return Continue();
	}

	m_name = "Follow";
	const Vector spot = Libtf2FollowSpot( me, leader );
	// At our place: wait there (until it's moved well away), looking where
	// the leader looks.
	if ( m_waiting )
		m_waitSpot = spot;	// (its place moves with its leader: the slack is about wherever that is now)
	if ( IsAt( me, spot, 50.0f, 140.0f ) )
	{
		m_waiting = true;
		Vector forward;
		AngleVectors( leader->EyeAngles(), &forward );
		me->GetBodyInterface()->AimHeadTowards( leader->EyePosition() + 500.0f * forward, IBody::BORING, 0.5f, NULL, "Watching where my leader looks" );
		return Continue();
	}
	m_waiting = false;
	// Left behind: all it has, whatever its pace.
	SetPace( me, me->IsRangeLessThan( leader, 500.0f ) );
	MoveTo( me, spot, false );
	return Continue();
}


//---------------------------------------------------------------------------------------------
ActionResult< CTFBot > CTFBotLibtf2Role::OnSuspend( CTFBot *me, Action< CTFBot > *interruptingAction )
{
	// Fighting, fetching health: all it has.
	SetPace( me, false );
	return Continue();
}


//---------------------------------------------------------------------------------------------
ActionResult< CTFBot > CTFBotLibtf2Role::OnResume( CTFBot *me, Action< CTFBot > *interruptingAction )
{
	m_path.Invalidate();
	m_waiting = false;
	if ( m_wasAttacking )
	{
		// The fight is over, or the enemy lost: a look about where it ended.
		m_wasAttacking = false;
		Libtf2BotOrders *orders = Libtf2Orders( me );
		if ( orders && Libtf2SearchTime( orders ) > 0.0f && me->IsAlive() )
		{
			m_searchPos = me->GetAbsOrigin();
			m_searching = false;
			orders->searchUntil = gpGlobals->curtime + Libtf2SearchTime( orders );
		}
	}
	return Continue();
}


//---------------------------------------------------------------------------------------------
void CTFBotLibtf2Role::OnEnd( CTFBot *me, Action< CTFBot > *nextAction )
{
	SetPace( me, false );
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotLibtf2Role::OnStuck( CTFBot *me )
{
	m_path.Invalidate();
	m_waiting = false;
	if ( !m_stuckReportTimer.HasStarted() || m_stuckReportTimer.IsElapsed() )
	{
		m_stuckReportTimer.Start( 5.0f );
		Libtf2BotReport( me, "stuck", 0 );
	}
	// A stroll that can't be finished is given up for another.
	m_strolling = false;
	return TryContinue();
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotLibtf2Role::OnMoveToFailure( CTFBot *me, const Path *path, MoveToFailureType reason )
{
	m_path.Invalidate();
	m_waiting = false;
	m_strolling = false;
	return TryContinue();
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotLibtf2Role::OnInjured( CTFBot *me, const CTakeDamageInfo &info )
{
	// One who fights no one runs from what hurt it, a few seconds' worth.
	CBaseEntity *attacker = info.GetAttacker();
	if ( Libtf2Stance( me ) == TFBOT_LIBTF2_STANCE_PASSIVE && attacker && attacker != me && TheNavMesh )
	{
		Vector away = me->GetAbsOrigin() - attacker->GetAbsOrigin();
		away.z = 0.0f;
		if ( away.NormalizeInPlace() < 1.0f )
			away = Vector( 1, 0, 0 );
		const Vector spot = me->GetAbsOrigin() + 600.0f * away;
		CNavArea *area = TheNavMesh->GetNearestNavArea( spot + Vector( 0, 0, HalfHumanHeight ), false, 400.0f, true, false );
		if ( area )
		{
			area->GetClosestPointOnArea( spot, &m_fleeSpot );
			m_fleeTimer.Start( 4.0f );
			m_strolling = false;
			m_path.Invalidate();
		}
	}
	return TryContinue();
}


//---------------------------------------------------------------------------------------------
QueryResultType	CTFBotLibtf2Role::ShouldAttack( const INextBot *meBot, const CKnownEntity *them ) const
{
	CTFBot *me = (CTFBot *)meBot->GetEntity();
	return Libtf2Stance( me ) == TFBOT_LIBTF2_STANCE_PASSIVE ? ANSWER_NO : ANSWER_UNDEFINED;
}


//---------------------------------------------------------------------------------------------
QueryResultType	CTFBotLibtf2Role::ShouldRetreat( const INextBot *meBot ) const
{
	CTFBot *me = (CTFBot *)meBot->GetEntity();

	// A Pyro closes in; a guard and one who holds a place stand their ground.
	Vector goal;
	if ( me->IsPlayerClass( TF_CLASS_PYRO ) || Libtf2Role( me ) == TFBOT_LIBTF2_ROLE_GUARD ||
		 Libtf2Goal( me, &goal, NULL ) == TFBOT_LIBTF2_GOAL_HOLD )
	{
		return ANSWER_NO;
	}

	return ANSWER_UNDEFINED;
}


//---------------------------------------------------------------------------------------------
QueryResultType CTFBotLibtf2Role::ShouldHurry( const INextBot *me ) const
{
	return ANSWER_UNDEFINED;
}

#endif // LIBTF2
