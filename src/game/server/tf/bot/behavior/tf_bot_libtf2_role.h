//========= libtf2: a bot about its host's business ===========================//
//
// What a bot does in a host's world when it isn't fighting: goes for the goal
// the host gave it, stays with its leader, keeps its post, walks its route,
// strolls about as a civilian, or (TF2's own bot with none of these) hunts
// the enemy. See tf_bot_libtf2.h.
//
//=============================================================================//
#ifndef TF_BOT_LIBTF2_ROLE_H
#define TF_BOT_LIBTF2_ROLE_H

#ifdef LIBTF2

#include "bot/tf_bot.h"
#include "bot/behavior/tf_bot_libtf2.h"
#include "Path/NextBotPathFollow.h"

class CTFBotLibtf2Role : public Action< CTFBot >
{
public:
	// duration: how long at most (< 0: for good). untilReleased: only while the
	// host's orders take the bot from its class's own work (Libtf2RoleTakesOver).
	CTFBotLibtf2Role( float duration = -1.0f, bool untilReleased = false );

	virtual ActionResult< CTFBot >	OnStart( CTFBot *me, Action< CTFBot > *priorAction );
	virtual ActionResult< CTFBot >	Update( CTFBot *me, float interval );
	virtual ActionResult< CTFBot >	OnSuspend( CTFBot *me, Action< CTFBot > *interruptingAction );
	virtual ActionResult< CTFBot >	OnResume( CTFBot *me, Action< CTFBot > *interruptingAction );
	virtual void					OnEnd( CTFBot *me, Action< CTFBot > *nextAction );

	virtual EventDesiredResult< CTFBot > OnStuck( CTFBot *me );
	virtual EventDesiredResult< CTFBot > OnMoveToFailure( CTFBot *me, const Path *path, MoveToFailureType reason );
	virtual EventDesiredResult< CTFBot > OnInjured( CTFBot *me, const CTakeDamageInfo &info );

	virtual QueryResultType	ShouldAttack( const INextBot *me, const CKnownEntity *them ) const;
	virtual QueryResultType	ShouldRetreat( const INextBot *me ) const;
	virtual QueryResultType ShouldHurry( const INextBot *me ) const;

	// What it is about, for the host's display: "Goal", "Follow", "Guard", "Patrol", "Stroll", "Stand", "Flee",
	// "Hunt", "Prowl", "Search", "Investigate", "Idle".
	virtual const char *GetName( void ) const	{ return m_name; }

private:
	// Goes to a place by the nav mesh; the last stretch (exact) straight for it, jumping up to it.
	void MoveTo( CTFBot *me, const Vector &seek, bool exact );
	// At a place it keeps (within reach of it, more once it has stopped there)?
	bool IsAt( CTFBot *me, const Vector &spot, float reach, float slack );
	void LookAbout( CTFBot *me, bool keenly = false );
	void AtPlace( CTFBot *me, bool mayLookAbout );
	void SetPace( CTFBot *me, bool calm );
	// Somewhere on the nav mesh about a place.
	bool PickSpot( CTFBot *me, const Vector &center, float radius, Vector *spot );

	const char *m_name;
	bool m_untilReleased;
	CountdownTimer m_giveUpTimer;

	PathFollower m_path;
	CountdownTimer m_repathTimer;
	Vector m_pathGoal;            // where m_path leads
	CountdownTimer m_jumpTimer;

	bool m_waiting;               // stopped at its place
	Vector m_waitSpot;            // the place it stopped at: given another, it goes there however near it is
	bool m_arrived;               // told the host it got to its goal
	int m_goalSerial;             // the goal that was for
	CountdownTimer m_lookTimer;

	bool m_wasAttacking;          // suspended for a fight
	Vector m_searchPos;           // where it lost its enemy, or heard something
	Vector m_searchSpot;          // where about there it is looking now
	bool m_searching;
	CountdownTimer m_searchStepTimer;
	Vector m_prowlSpot;           // where a hunter is prowling to
	bool m_prowling;
	CountdownTimer m_prowlTimer;
	CountdownTimer m_stuckReportTimer;

	Vector m_stroll;              // where a civilian is strolling to
	bool m_strolling;
	CountdownTimer m_idleTimer;   // standing about between strolls, or at a route's point
	Vector m_fleeSpot;
	CountdownTimer m_fleeTimer;
};

#endif // LIBTF2

#endif // TF_BOT_LIBTF2_ROLE_H
