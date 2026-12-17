// selectionGroupAI.cpp


#include "Tools/FProfiler.h"

#include "CvGameCoreDLL.h"
#include "CvAiLoopTrace.h"
#include "CvUnitInfo.h"
#include "Data/CvInfoValuation.h"   // the ONE keyed-combat read (own-data, never the target registry)
#include "BetterBTSAI.h"
#include "Engine/CvCity.h"
#include "Defines/CvGlobals.h"
#include "Engine/CvMap.h"
#include "CvPlayerAI.h"
#include "Engine/CvPlot.h"
#include "CvSelectionGroupAI.h"
#include "CvTeamAI.h"
#include "Engine/CvUnit.h"
#include "CvImprovementInfo.h"
#include "Spine/CvEventSpine.h" // #430 logging consolidation: route GRP/COM/UNT lines through the event spine (shadow)

// Public Functions...

CvSelectionGroupAI::CvSelectionGroupAI() { AI_reset(); }
CvSelectionGroupAI::~CvSelectionGroupAI() { }


void CvSelectionGroupAI::AI_reset()
{
	m_iMissionAIX = INVALID_PLOT_COORD;
	m_iMissionAIY = INVALID_PLOT_COORD;

	m_bForceSeparate = false;

	m_eMissionAIType = NO_MISSIONAI;

	m_missionAIUnit.reset();

	m_bGroupAttack = false;
	m_iGroupAttackX = -1;
	m_iGroupAttackY = -1;
}

namespace {
	bool matchAll(const CvUnit*)
	{
		return true;
	}
	bool matchNonAI(const CvUnit* unit, const UnitAITypes unitAI)
	{
		return unit->AI_getUnitAIType() != unitAI;
	}
	bool matchAI(const CvUnit* unit, const UnitAITypes unitAI)
	{
		return unit->AI_getUnitAIType() == unitAI;
	}
	bool matchImpassable(const CvUnit* unit, const CvPlayerAI& player)
	{
		return player.AI_unitImpassableCount(unit->getUnitType()) > 0;
	}
	bool matchEmptyTransport(const CvUnit* unit)
	{
		return unit->AI_getUnitAIType() == UNITAI_ASSAULT_SEA && !unit->hasCargo();
	}

	void separateIf(CvSelectionGroup* group, bst::function<bool(const CvUnit*)> predicateFn)
	{
		AI_LOOP_TRACE(-1, -1);
		// Capture identity up front: a full separate empties the group, which can
		// delete it during the last joinGroup(NULL) -- so don't deref it afterwards.
		const PlayerTypes eOwner = group->getOwner();
		const int iGroupId = group->getID();
		int iSeparated = 0;
		foreach_(CvUnit* unit, group->units() | filtered(predicateFn))
		{
			aiLoopTrace.pass();
			unit->joinGroup(NULL);
			FAssertMsg(algo::none_of_equal(group->units(), unit), "Failed to remove unit from group");
			if (unit->plot()->getTeam() == group->getTeam())
			{
				unit->getGroup()->pushMission(MISSION_SKIP);
			}
			iSeparated++;
		}
		// [GRP/split] -- a stack breaks up (units peeled off into their own groups).
		if (iSeparated > 0)
		{
			logGroupAI(2, "[GRP/split] owner=%d group=%d separated=%d",
				(int)eOwner, iGroupId, iSeparated);
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_GROUP, 0 /*GRP_SPLIT*/, 2)
				.addI(0 /*GRPF_owner*/, (int)eOwner).addI(1 /*GRPF_group*/, iGroupId).addI(2 /*GRPF_separated*/, iSeparated));
		}
	}
}

// ---------------------------------------------------------------------------
// #430 logging: [GRP] group & army -> event spine (CvSelectionGroupAI / CvArmy).
// Shadow discipline: emits run ALONGSIDE the existing logGroupAI calls (diff on /events, then cut the old).
// SD_COM and SD_UNIT are registered in CvUnitAI.cpp; only SD_GROUP is registered here.
// The local integer values for UNT_MISSION_ID / COM_ODDS_ID must match the enums defined in CvUnitAI.cpp.
namespace
{
	enum GrpEvent
	{
		GRP_SPLIT = 0,  // [GRP/split]
		GRP_ARMY,       // [GRP/army]
		GRP_LEADER      // [GRP/leader]
	};
	const char* grpLinePrefix(int iEventId)
	{
		switch (iEventId)
		{
		case GRP_SPLIT:  return "[GRP/split]";
		case GRP_ARMY:   return "[GRP/army]";
		case GRP_LEADER: return "[GRP/leader]";
		default:         return NULL;
		}
	}
	enum GrpField
	{
		GRPF_owner = 0, GRPF_group, GRPF_separated,
		GRPF_army, GRPF_mission, GRPF_leaderUnit, GRPF_x, GRPF_y, GRPF_targetX, GRPF_targetY,
		GRPF_leaderGroup
	};
	const char* grpFieldInfo(int iFieldTag, SpineFieldType* peType)
	{
		*peType = SFT_INT;
		switch (iFieldTag)
		{
		case GRPF_owner:      return "owner";
		case GRPF_group:      return "group";
		case GRPF_separated:  return "separated";
		case GRPF_army:       return "army";
		case GRPF_mission:    return "mission";
		case GRPF_leaderUnit: return "leaderUnit";
		case GRPF_x:          return "x";
		case GRPF_y:          return "y";
		case GRPF_targetX:    return "targetX";
		case GRPF_targetY:    return "targetY";
		case GRPF_leaderGroup:return "leaderGroup";
		default:            return NULL;
		}
	}
	struct GrpLogRegistrar { GrpLogRegistrar() { spineRegisterDomain(SD_GROUP, &grpLinePrefix, "GroupAI.log", &grpFieldInfo); } };
	GrpLogRegistrar s_grpLogRegistrar;

	// Local aliases matching CvUnitAI.cpp anonymous-namespace integer values (file-local enums cannot cross TUs).
	// SD_COMBAT / SD_UNIT are registered in CvUnitAI.cpp; these emit to those registered domains using the same ids.
	enum { COM_ODDS_ID = 4 };                  // == COM_ODDS in CvUnitAI.cpp
	enum { COMF_OWNER=0, COMF_UNIT=1, COMF_TARGETX=2, COMF_TARGETY=3, COMF_GOODNESS=7, COMF_LEADWIN=8, COMF_WIN=9 };
	enum { UNT_MISSION_ID = 8 };               // == UNT_MISSION in CvUnitAI.cpp
	enum { UNTF_OWNER=0, UNTF_UNIT=1, UNTF_UNITAI=16, UNTF_MISSIONAI=17, UNTF_TARGETX=18, UNTF_TARGETY=19, UNTF_STACK=5 };
}


void CvSelectionGroupAI::AI_separate()
{
	separateIf(this, matchAll);
}

void CvSelectionGroupAI::AI_separateNonAI(UnitAITypes eUnitAI)
{
	separateIf(this, bind(matchNonAI, _1, eUnitAI));
}

void CvSelectionGroupAI::AI_separateAI(UnitAITypes eUnitAI)
{
	separateIf(this, bind(matchAI, _1, eUnitAI));
}

void CvSelectionGroupAI::AI_separateImpassable()
{
	separateIf(this, bind(matchImpassable, _1, bst::ref(GET_PLAYER(getOwner()))));
}

void CvSelectionGroupAI::AI_separateEmptyTransports()
{
	separateIf(this, matchEmptyTransport);
}

// Returns true if the group has become busy...
bool CvSelectionGroupAI::AI_update()
{
	AI_LOOP_TRACE(getOwner(), getID());
	PROFILE("CvSelectionGroupAI::AI_update");

	FAssert(getOwner() != NO_PLAYER);

	if (!AI_isControlled() || getNumUnits() == 0)
	{
		return false;
	}

	//	Attribute this group's decision time to its head unit's AI type (the [PERF/unitai]
	//	per-turn table -- names which unit-AI modules carry the frame-span cost).
	const UnitAITypes ePerfUnitAI = getHeadUnit()->AI_getUnitAIType();
	const int iPerfBucket = (ePerfUnitAI >= 0 && ePerfUnitAI < NUM_UNITAI_TYPES) ? (int)ePerfUnitAI : 0;
	PERF_ACCUM(gPerfUnitAITypeAccumMs[iPerfBucket]); ++gPerfUnitAITypeAccumN[iPerfBucket];

	//	Churn discriminators: arrival state now, exit-still-ready recorded by ExitReadyProbe
	//	on every return path (a high exitReady share = a decision cascade that fails to
	//	terminate the group's turn, so the slice driver re-visits it -- the spin signature).
	if (isForceUpdate())
	{
		++gPerfUnitAITypeForceN[iPerfBucket];
	}
	else if (getActivityType() == ACTIVITY_AWAKE)
	{
		++gPerfUnitAITypeAwakeN[iPerfBucket];
	}
	struct ExitReadyProbe
	{
		ExitReadyProbe(CvSelectionGroupAI* pGroup, int iBucket) : m_pGroup(pGroup), m_iBucket(iBucket) {}
		~ExitReadyProbe()
		{
			if (gPerfLogLevel >= 1 && m_pGroup->getNumUnits() > 0 && m_pGroup->readyToMove())
			{
				++gPerfUnitAITypeExitReadyN[m_iBucket];

				//	Sample the exit state of spinning groups (capped per turn): activity +
				//	mission queue + busy + moves-left distinguishes "cascade returned without
				//	acting" from "pushed a mission that evaporates next slice", and names the
				//	unit. [PERF/spin] at level 2.
				if (gPerfLogLevel >= 2)
				{
					static int s_iSampleTurn = -1;
					static int s_iSamples = 0;
					const int iTurn = GC.getGame().getGameTurn();
					if (iTurn != s_iSampleTurn)
					{
						s_iSampleTurn = iTurn;
						s_iSamples = 0;
					}
					if (s_iSamples < 25)
					{
						++s_iSamples;
						const CvUnit* pHead = m_pGroup->getHeadUnit();
						logPerf(2, "[PERF/spin] turn=%d owner=%d type=%s unit=%S id=%d at=(%d,%d) act=%d missionQ=%d missionAI=%d busy=%d moves=%d",
							iTurn, (int)m_pGroup->getOwner(),
							GC.getUnitAIInfo((UnitAITypes)m_iBucket).getType(),
							pHead->getName().GetCString(), pHead->getID(),
							pHead->getX(), pHead->getY(),
							(int)m_pGroup->getActivityType(),
							m_pGroup->getLengthMissionQueue(),
							(int)m_pGroup->AI_getMissionAIType(),
							m_pGroup->isBusy() ? 1 : 0,
							pHead->movesLeft());
					}
				}
			}
		}
		CvSelectionGroupAI* m_pGroup;
		int m_iBucket;
	} perfExitProbe(this, iPerfBucket);

	//	NOTE: the old "auto-wake any sleeping AI group here" hack is gone. Waking parked
	//	groups to reconsider their orders is the job of the per-turn re-armer in
	//	CvSelectionGroup::doTurn (staggered for garrison roles, immediate on danger);
	//	duplicating it here woke every fortified unit on every frame slice.

	if (isForceUpdate())
	{
		clearMissionQueue(); // XXX ???
		setActivityType(ACTIVITY_AWAKE);
		setForceUpdate(false);

		// if we are in the middle of attacking with a stack, cancel it
		AI_cancelGroupAttack();
	}

	setGroupToCacheFor(this);

	FAssert(!GET_PLAYER(getOwner()).isAutoMoves() || isHuman());

	int iTempHack = 0; // XXX
	bool bDead = false;
	bool bFailedAlreadyFighting = false;

	while (m_bGroupAttack && !bFailedAlreadyFighting || readyToMove())
	{
		aiLoopTrace.pass();
		iTempHack++;
		if (iTempHack > 45 && iTempHack < 50)
		{
			CvUnit* pHeadUnit = getHeadUnit();
			if (NULL != pHeadUnit)
			{
				int iPass = iTempHack - 45;
				char szOut[1024];
				CvWString szTempString;
				getUnitAIString(szTempString, pHeadUnit->AI_getUnitAIType());
				sprintf
				(
					szOut, "Unit stuck in loop( Warning before short circuit (pass: %d) ): %S(%S)[%d, %d] (%S)\n",
					iPass, pHeadUnit->getName().GetCString(), GET_PLAYER(pHeadUnit->getOwner()).getName(),
					pHeadUnit->getX(), pHeadUnit->getY(), szTempString.GetCString()
				);
				gDLL->messageControlLog(szOut);

				FErrorMsg(szOut);
			}
			else FErrorMsg("error");
		}
		else if (iTempHack >= 50)
		{
			CvUnit* pHeadUnit = getHeadUnit();
			if (NULL != pHeadUnit)
			{
				char szOut[1024];
				CvWString szTempString;
				getUnitAIString(szTempString, pHeadUnit->AI_getUnitAIType());
				sprintf
				(
					szOut, "Unit stuck in loop: %S(%S)[%d, %d] (%S)\n",
					pHeadUnit->getName().GetCString(), GET_PLAYER(pHeadUnit->getOwner()).getName(),
					pHeadUnit->getX(), pHeadUnit->getY(), szTempString.GetCString()
				);
				gDLL->messageControlLog(szOut);

				FErrorMsg(szOut);

				pHeadUnit->finishMoves();
			}
			
			else if (readyToMove())
			{
				FErrorMsg("splitting group");
				splitGroup(1);
				break;
			}
			else
			{
				FErrorMsg("error in CvSelectionGroupAI::AI_update()");
			}

			break;
		}
		// if we want to force the group to attack, force another attack
		if (m_bGroupAttack)
		{
			m_bGroupAttack = false;

			groupAttack(m_iGroupAttackX, m_iGroupAttackY, MOVE_DIRECT_ATTACK, bFailedAlreadyFighting);
		}
		else // pick AI action
		{
			CvUnit* pHeadUnit = getHeadUnit();

			if (!pHeadUnit || pHeadUnit->isDelayedDeath())
			{
				break;
			}
			resetPath();

			if (pHeadUnit->AI_update())
			{
				// AI_update returns true when we should abort the loop and wait until next slice
				break;
			}
		}

		if (doDelayedDeath())
		{
			bDead = true;
			break;
		}

		// if no longer group attacking, and force separate is true, then bail, decide what to do after group is split up
		// (UnitAI of head unit may have changed)
		if (!m_bGroupAttack && AI_isForceSeparate())
		{
			AI_separate();	// pointers could become invalid...
			return false;
		}
	}

	// Human AUTOMATED groups are AI-controlled too (they pass the AI_isControlled() gate at
	// the top of this function), so they need the same end-of-update termination safety as AI
	// groups -- in particular the MISSION_SKIP fallback below. Without it, an automated unit
	// that stays readyToMove() after the update loop (e.g. an automated hunter that heals
	// without consuming its move and is then re-awakened by CvUnitAI::AI_update) is re-offered
	// every outer AI_unitUpdate pass: it re-runs its whole cascade each pass (observed ~196x/
	// turn via [UNT/act] heal-spam) and, in rare states, the turn never terminates. The
	// original !isHuman() guard wrongly excluded automated human groups from this safety.
	if (!bDead && (!isHuman() || isAutomated()) && !AI_isAwaitingContract())
	{
		bool bFollow = false;

		// if we not group attacking, then check for follow action
		if (!m_bGroupAttack)
		{
			foreach_ (CvUnit* unit, units() | filtered(CvUnit::fn::canMove()))
			{
				aiLoopTrace.pass();
				if (!readyToMove(true))
					break;

				resetPath();
				if (unit->AI_follow())
				{
					bFollow = true;
					break;
				}
			}
		}

		if (doDelayedDeath())
		{
			bDead = true;
		}
		else if (!bFollow && readyToMove(true))
		{
			pushMission(MISSION_SKIP);
		}
	}
	return !bDead && (isBusy() || isCargoBusy());
}


// Returns attack odds out of 100 (the higher, the better...)
int CvSelectionGroupAI::AI_attackOdds(const CvPlot* pPlot, bool bPotentialEnemy, bool bForce, bool* bWin, int iThreshold, int* piLeadAttackerWinOdds) const
{
	AI_LOOP_TRACE(getOwner(), getID());
#define	ODDS_CACHE_VALUE_MASK	1023
#define	ODDS_CACHE_WIN_BIT		1024
#define	ODDS_CACHE_LEADODDS_SHIFT	11		// lead-attacker win% (0-100) packed above the win bit
#define	ODDS_CACHE_LEADODDS_MASK	127
	static std::map<const CvPlot*, int>*	g_attackOddsCache = NULL;
	static const CvSelectionGroupAI*		g_attackOddsCacheGroup = NULL;
	int iResult;
	bool bIsWin = false;
	// Lead attacker's binomial win% (the engine/UI number) -- the go/no-go gate, as opposed
	// to iResult which is the stack outcome "goodness" loss-ratio used only for ranking.
	int iLeadAttackerWinOdds = 0;

	PROFILE_FUNC();

	if ( g_attackOddsCacheGroup != this )
	{
		g_attackOddsCacheGroup = this;

		if ( g_attackOddsCache == NULL )
		{
			g_attackOddsCache = new std::map<const CvPlot*,int>();
		}

		g_attackOddsCache->clear();
	}

	if ( bPotentialEnemy && !bForce )
	{
		std::map<const CvPlot*,int>::const_iterator itr = g_attackOddsCache->find(pPlot);

		if ( itr != g_attackOddsCache->end() )
		{
			iResult = (itr->second & ODDS_CACHE_VALUE_MASK);
			if ( bWin != NULL )
			{
				*bWin = ((itr->second & ODDS_CACHE_WIN_BIT) != 0);
			}
			if ( piLeadAttackerWinOdds != NULL )
			{
				*piLeadAttackerWinOdds = ((itr->second >> ODDS_CACHE_LEADODDS_SHIFT) & ODDS_CACHE_LEADODDS_MASK);
			}

			return iResult;
		}
	}

	{
		PROFILE("CvSelectionGroupAI::AI_attackOdds.CacheMiss");

		CvUnit* pAttacker;

		FAssert(getOwner() != NO_PLAYER);

		if (!pPlot->hasDefender(false, NO_PLAYER, getOwner(), getHeadUnit(), !bPotentialEnemy, bPotentialEnemy))
		{
			if ( piLeadAttackerWinOdds != NULL )
			{
				*piLeadAttackerWinOdds = 100; // uncontested move-in
			}
			return 100; // Disagrees with earlier count
		}

		// Initialize predicted health for all units involved
		int iStartAttackerMaxStrength = 0;
		int iNumDefenders = 0;
		bool bAttackingGroupHasAlwaysHostileUnits = false;

#ifdef _DEBUG
		char buffer[300];
#endif
		foreach_(CvUnit* pLoopUnit, units())
		{
			aiLoopTrace.pass();
			pLoopUnit->AI_setPredictedHitPoints(-1);

#ifdef _DEBUG
			sprintf(buffer,"Attacker id %d has start cur HP %d\n", pLoopUnit->getID(), pLoopUnit->getHP());
			OutputDebugString(buffer);
#endif
			if ( pLoopUnit->getHP() > 0 )
			{
				int iStr = pLoopUnit->maxCombatStr(pPlot, pLoopUnit);

				iStartAttackerMaxStrength += iStr; // Really want a more general valuation here that accounts
												//	for all promotions, not just those in action at this plot
#ifdef _DEBUG
				sprintf(buffer,"Attacker id %d has start str %d\n", pLoopUnit->getID(), iStr);
				OutputDebugString(buffer);
#endif
				pLoopUnit->AI_setPredictedHitPoints(pLoopUnit->getHP());

				if ( pLoopUnit->isAlwaysHostile(pPlot) )
				{
					bAttackingGroupHasAlwaysHostileUnits = true;
				}
			}
		}

		//	Similarly for the defenders
		int iStartDefenderMaxStrength = 0;
		foreach_(CvUnit* pLoopUnit, pPlot->units())
		{
			aiLoopTrace.pass();
			if (!(pLoopUnit->isInvisible(getTeam(), false)))
			{
				//	If we have always hostile untis attacking then any unit that isn't the same team is a target
				if ((bAttackingGroupHasAlwaysHostileUnits ? (pLoopUnit->getTeam() != getTeam()) : ::isPotentialEnemy(getTeam(),GET_PLAYER(pLoopUnit->getCombatOwner(getTeam(), pPlot)).getTeam())) &&
					pLoopUnit->getHP() > 0)
				{
					pLoopUnit->AI_setPredictedHitPoints(-1);

					int iStr = pLoopUnit->maxCombatStr(pPlot, pLoopUnit);

					iStartDefenderMaxStrength += iStr;	//	Really want a more general valuation here that accounts
														//	for all promotions, not just those in action at this plot
#ifdef _DEBUG
					sprintf(buffer,"Defender id %d has start str %d\n",pLoopUnit->getID(),iStr);
					OutputDebugString(buffer);
#endif
					pLoopUnit->AI_setPredictedHitPoints(pLoopUnit->getHP());

					//This is a routine to ensure that the attackers are not all invisible to this unit.  If they are, the unit won't have the opportunity to attack back afterwards and could sway the perception of needed strength to overcome a counterattack.
					if (plot()->getNumVisibleEnemyUnits(pLoopUnit) > 0)
					{
						iNumDefenders++;
					}
					if (iNumDefenders == 0)
					{
						iNumDefenders = 1;
					}
				}
			}
		}
		// 2*getNumUnits is not terribly effective if you have one unit.  If you're incapable of being attacked in response especially.  This is addressed above by adjusting the manner in which the defenders are counted.
		// Additionally other units could be on your tile as well that aren't part of your selection group.  This is addressed with iNumPotentialAttackers rather than previously getNumUnits() (number of units in the group).
		int iNumPotentialAttackers = plot()->getNumAttackers(getOwner());
		int iDivisor = std::max(1,2*iNumPotentialAttackers);
		int iInitialOddsThreshold = (iThreshold == -1 ? 0 : (iThreshold*iNumDefenders)/iDivisor);
		//int iLastBattleOdds = 0;
		CvUnit* pLastDefender = NULL;
		CvUnit* pLastAttacker = NULL;
		int	iLastOdds = 0;
		CvUnit* pDefender = NULL;

		do
		{
			aiLoopTrace.pass();
			int iOdds = 0;
			pAttacker = AI_getBestGroupAttacker(pPlot, bPotentialEnemy, iOdds, bForce, &pDefender);

			if ( pDefender != NULL && pAttacker != NULL )
			{
				//	The first contested round is our best attacker vs their best defender;
				//	its win% is the engine number we expose for the go/no-go gate (issue #319).
				if ( pLastAttacker == NULL )
				{
					iLeadAttackerWinOdds = iOdds;
				}

				pLastDefender = pDefender;
				pLastAttacker = pAttacker;
				iLastOdds = iOdds;

				//	If at any stage we don't have a minimal threshold of odds that would
				//	be likely to give us a result over the threshold asked for abort the
				//	calculation and return the apoproximation we have so far
				if ( iOdds < iInitialOddsThreshold )
				{
					pAttacker = NULL;
				}
			}
		} while( pAttacker && pDefender );

		if ( pLastAttacker == NULL )
		{
			//	There was no attacker in the first place!
			iResult = 0;
			if ( bWin != NULL )
			{
				*bWin = false;
			}
		}
		else
		{
			bIsWin = (pAttacker != NULL || iLastOdds > 50);
			if ( bWin != NULL )
			{
				*bWin = bIsWin;
			}

			FAssert( pLastDefender != NULL );

			//	Evaluate outcome
			int iEndAttackerMaxStrength = 0;
			bool bAttackerWonLastRound = (pLastDefender->currCombatStr(NULL,NULL) == 0);

			foreach_(CvUnit* pLoopUnit, units())
			{
				aiLoopTrace.pass();
#ifdef _DEBUG
				sprintf(buffer,"Attacker id %d has end cur HP %d, predicted %d\n",pLoopUnit->getID(),pLoopUnit->getHP(),pLoopUnit->AI_getPredictedHitPoints());
				OutputDebugString(buffer);
#endif
				if ( pLoopUnit->AI_getPredictedHitPoints() > 0 )
				{
					int iStr = pLoopUnit->maxCombatStr(pPlot, pLoopUnit);

					iEndAttackerMaxStrength += iStr;	//	Really want a more general valuation here that accounts
														//	for all promotions, not just those in action at this plot
#ifdef _DEBUG
					sprintf(buffer,"Attacker id %d has end str %d\n",pLoopUnit->getID(),iStr);
					OutputDebugString(buffer);
#endif
				}

				//	Reset predicted HP to make sure it doesn't get accidentally used from another context
				pLoopUnit->AI_setPredictedHitPoints(-1);
			}

			//	Similarly for the defenders
			int iEndDefenderMaxStrength = 0;

			foreach_(CvUnit* pLoopUnit, pPlot->units())
			{
				aiLoopTrace.pass();
				if (!(pLoopUnit->isInvisible(getTeam(), false)))
				{
					if ((bAttackingGroupHasAlwaysHostileUnits ? (pLoopUnit->getTeam() != getTeam()) : ::isPotentialEnemy(getTeam(),GET_PLAYER(pLoopUnit->getCombatOwner(getTeam(), pPlot)).getTeam())) )
					{
						if ( pLoopUnit->AI_getPredictedHitPoints() > 0 )
						{
							int iStr = pLoopUnit->maxCombatStr(pPlot, pLoopUnit);

							iEndDefenderMaxStrength += iStr;	//	Really want a more general valuation here that accounts
																//	for all promotions, not just those in action at this plot
#ifdef _DEBUG
							sprintf(buffer,"Defender id %d has end str %d\n",pLoopUnit->getID(),iStr);
							OutputDebugString(buffer);
#endif
						}

						pLoopUnit->AI_setPredictedHitPoints(-1);
					}
				}
			}

			//	Caller is set up to expect a probability of victory, but now we are evaluating
			//	full stack outcomes that is ill-defined.  We convert the outcomes losses on
			//	each side to a measure of the 'goodness' of the outcome, with 50 being equal
			//	losses on each side
			int iAttackerLosses = iStartAttackerMaxStrength - iEndAttackerMaxStrength;
			int iDefenderLosses = iStartDefenderMaxStrength - iEndDefenderMaxStrength;
			//	Last round result can be considered to go either way based on the final round returned odds
			if ( bAttackerWonLastRound )
			{
				//	Give the defender a proportion of their last unit value back based on final round odds
				//	unless it was an uncontested win
				if ( pLastDefender != NULL && pLastDefender->canDefend() )
				{
					iAttackerLosses += (pLastAttacker->maxCombatStr(pPlot,pLastAttacker)*(100-iLastOdds))/100;
				}
			}
			else
			{
				//	Give the attacker a proportion of their last unit value back based on final round odds
				iDefenderLosses += (pLastDefender->maxCombatStr(pPlot,pLastDefender)*iLastOdds)/100;
			}

			//	Special case for attack against a defenseless unit
			if ( iDefenderLosses == 0 && iAttackerLosses == 0 )
			{
				/*FAssert(bAttackerWonLastRound);*/

				iResult = 100;
			}
			else
			{
				iResult = (iDefenderLosses*100)/(iDefenderLosses + iAttackerLosses);
			}

			FAssert(iResult >= 0);
			FAssert(iResult <= ODDS_CACHE_VALUE_MASK);
		}

		if ( bPotentialEnemy && !bForce )
		{

			(*g_attackOddsCache)[pPlot] = (iResult & ODDS_CACHE_VALUE_MASK) + (bIsWin ? ODDS_CACHE_WIN_BIT : 0)
				+ ((iLeadAttackerWinOdds & ODDS_CACHE_LEADODDS_MASK) << ODDS_CACHE_LEADODDS_SHIFT);
		}
	}

	if ( piLeadAttackerWinOdds != NULL )
	{
		*piLeadAttackerWinOdds = iLeadAttackerWinOdds;
	}

	// [COM/odds] -- attack odds the AI computed for a target plot. goodness=stack loss-ratio
	// (ranking only); leadWin=lead attacker's binomial win% (the go/no-go gate compared against
	// the [COM/threshold] bar post-#319). Logging both surfaces the goodness-vs-win% spread.
	logCombatAI(3, "[COM/odds] owner=%d unit=%d target=(%d,%d) goodness=%d leadWin=%d win=%d",
		(int)getOwner(), getHeadUnit() ? getHeadUnit()->getID() : -1,
		pPlot ? pPlot->getX() : -1, pPlot ? pPlot->getY() : -1, iResult, iLeadAttackerWinOdds, bIsWin ? 1 : 0);
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_COMBAT, COM_ODDS_ID, 3)
		.addI(COMF_OWNER, (int)getOwner()).addI(COMF_UNIT, getHeadUnit() ? getHeadUnit()->getID() : -1)
		.addI(COMF_TARGETX, pPlot ? pPlot->getX() : -1).addI(COMF_TARGETY, pPlot ? pPlot->getY() : -1)
		.addI(COMF_GOODNESS, iResult).addI(COMF_LEADWIN, iLeadAttackerWinOdds).addI(COMF_WIN, bIsWin ? 1 : 0));

	return iResult;
}

static bool isClearlySuperior(CvUnit* pUnit, CvUnit* pOtherUnit, const CvPlot* pPlot)
{
	AI_LOOP_TRACE(-1, -1);
	PROFILE_FUNC();

	if (pUnit->currEffectiveStr(pPlot, pUnit) < pOtherUnit->currEffectiveStr(pPlot, pOtherUnit)
	// First strikes
	|| pUnit->getCombatFirstStrikes() < pOtherUnit->getCombatFirstStrikes())
	{
		return false;
	}
	int	iTotalCombatMods = 0;
	int	iOtherTotalCombatMods = 0;

	//	Unit combat modifiers
	const CvUnitInfo& kUnit = pUnit->getUnitInfo();
	const CvUnitInfo& kOtherUnit = pOtherUnit->getUnitInfo();

	for (int i = GC.getNumUnitCombatInfos() - 1; i > -1; i--)
	{
		aiLoopTrace.pass();
		iTotalCombatMods += InfoValuation::keyedCombat(kUnit.getModifiers(), InfoValuation::COMBAT_TARGET_UNITCOMBAT, i, COMBAT_AMOUNT);
		iOtherTotalCombatMods += InfoValuation::keyedCombat(kOtherUnit.getModifiers(), InfoValuation::COMBAT_TARGET_UNITCOMBAT, i, COMBAT_AMOUNT);
	}

	for (std::map<UnitCombatTypes, UnitCombatKeyedInfo>::const_iterator it = pUnit->getUnitCombatKeyedInfo().begin(), end = pUnit->getUnitCombatKeyedInfo().end(); it != end; ++it)
	{
		aiLoopTrace.pass();
		iTotalCombatMods += it->second.m_iExtraUnitCombatModifier;
	}

	if (!pUnit->isCommander())
	{
		const CvUnit* pCommander = pUnit->getCommander();
		if (pCommander)
		{
			for (std::map<UnitCombatTypes, UnitCombatKeyedInfo>::const_iterator it = pCommander->getUnitCombatKeyedInfo().begin(), end = pCommander->getUnitCombatKeyedInfo().end(); it != end; ++it)
			{
				aiLoopTrace.pass();
				iTotalCombatMods += it->second.m_iExtraUnitCombatModifier;
			}
		}
	}

	if (!pUnit->isCommodore())
	{
		const CvUnit* pCommodore = pUnit->getCommodore();
		if (pCommodore)
		{
			for (std::map<UnitCombatTypes, UnitCombatKeyedInfo>::const_iterator it = pCommodore->getUnitCombatKeyedInfo().begin(), end = pCommodore->getUnitCombatKeyedInfo().end(); it != end; ++it)
			{
				aiLoopTrace.pass();
				iTotalCombatMods += it->second.m_iExtraUnitCombatModifier;
			}
		}
	}

	for (std::map<UnitCombatTypes, UnitCombatKeyedInfo>::const_iterator it = pOtherUnit->getUnitCombatKeyedInfo().begin(), end = pOtherUnit->getUnitCombatKeyedInfo().end(); it != end; ++it)
	{
		aiLoopTrace.pass();
		iOtherTotalCombatMods += it->second.m_iExtraUnitCombatModifier;
	}

	if (!pOtherUnit->isCommander())
	{
		const CvUnit* pOtherCommander = pOtherUnit->getCommander();
		if (pOtherCommander)
		{
			for (std::map<UnitCombatTypes, UnitCombatKeyedInfo>::const_iterator it = pOtherCommander->getUnitCombatKeyedInfo().begin(), end = pOtherCommander->getUnitCombatKeyedInfo().end(); it != end; ++it)
			{
				aiLoopTrace.pass();
				iOtherTotalCombatMods += it->second.m_iExtraUnitCombatModifier;
			}
		}
	}

    if (!pOtherUnit->isCommodore())
    	{
    		const CvUnit* pOtherCommodore = pOtherUnit->getCommodore();
    		if (pOtherCommodore)
    		{
    			for (std::map<UnitCombatTypes, UnitCombatKeyedInfo>::const_iterator it = pOtherCommodore->getUnitCombatKeyedInfo().begin(), end = pOtherCommodore->getUnitCombatKeyedInfo().end(); it != end; ++it)
    			{
    				aiLoopTrace.pass();
    				iOtherTotalCombatMods += it->second.m_iExtraUnitCombatModifier;
    			}
    		}
    	}

	return iTotalCombatMods >= iOtherTotalCombatMods;
}

CvUnit* CvSelectionGroupAI::AI_getBestGroupAttacker(
	const CvPlot* pPlot,
	bool bPotentialEnemy,
	int& iUnitOdds,
	bool bForce,
	CvUnit** ppDefender,
	bool bAssassinate,
	bool bSuprise,
	bool bIgnoreMadeAttack,
	const std::set<int>& ignoreUnitID) const
{
	AI_LOOP_TRACE(getOwner(), getID());
	PROFILE_FUNC();

	const bool bIsHuman = isHuman();

	const MoveCheck::flags moveCheckFlags = MoveCheck::Attack |
		(bPotentialEnemy ? MoveCheck::DeclareWar : MoveCheck::None) |
		MoveCheck::CheckForBest |
		(bAssassinate ? MoveCheck::Assassinate : MoveCheck::None) |
		(bSuprise ? MoveCheck::Suprise : MoveCheck::None);

	int iBestOdds = 0;
	int iBestValue = 0;
	CvUnit* pBestUnit = NULL;

	foreach_(CvUnit* unitX, units())
	{
		aiLoopTrace.pass();
		if (unitX->isDead()
		|| ignoreUnitID.find(unitX->getID()) != ignoreUnitID.end()
		|| pBestUnit && isClearlySuperior(pBestUnit, unitX, pPlot))
		{
			continue;
		}
		if (
			(
				unitX->getDomainType() == DOMAIN_AIR
				?
				unitX->canAirAttack()
				:
				unitX->canAttack()
				&&
				(
					bIgnoreMadeAttack
					||
					unitX->isBlitz()
					||
					!unitX->isMadeAttack()
				)
			)
		&& (bSuprise || !unitX->AI_getHasAttacked())
		&& (bForce || unitX->canMove()))
		{
			CvUnit* pBestDefender = NULL;
			if (bForce || unitX->canEnterPlot(pPlot, moveCheckFlags, &pBestDefender))
			{
				PROFILE("AI_getBestGroupAttacker.RegularAttackOdds");

				const int iOdds =
				(
					pBestDefender
					?
					unitX->AI_attackOddsAtPlot(pPlot, (CvUnitAI*)pBestDefender)
					:
					unitX->AI_attackOdds(pPlot, bPotentialEnemy, 0, bAssassinate)
				);
				int iValue = iOdds;
				FAssertMsg(iValue > 0, "iValue is expected to be greater than 0");

				if (unitX->collateralDamage() > 0)
				{
					const int iPossibleTargets = std::min((pPlot->getNumVisiblePotentialEnemyDefenders(unitX) - 1), unitX->collateralDamageMaxUnits());

					if (iPossibleTargets > 0)
					{
						iValue *= (100 + ((unitX->collateralDamage() * iPossibleTargets) / 5));
						iValue /= 100;
					}
				}

				// if non-human, prefer the last unit that has the best value (so as to avoid splitting the group)
				if (iValue > iBestValue || (!bIsHuman && iValue > 0 && iValue == iBestValue))
				{
					iBestValue = iValue;
					iBestOdds = iOdds;
					pBestUnit = unitX;
				}
			}
		}
	}

	if (ppDefender && pBestUnit)
	{
		PROFILE("AI_getBestGroupAttacker.FinalOdds");

		// Recalculate, this time modifying the predicted hitpoints that will result
		// if the battle occurs.  This will return a better odds estimate than we
		//	had previously, but should not change the unit choice
		iBestOdds = pBestUnit->AI_attackOdds(pPlot, bPotentialEnemy, ppDefender);
	}
	iUnitOdds = iBestOdds;
	return pBestUnit;
}

CvUnit* CvSelectionGroupAI::AI_getBestGroupSacrifice(const CvPlot* pPlot, bool bForce, bool bNoBlitz) const
{
	AI_LOOP_TRACE(getOwner(), getID());
	PROFILE_EXTRA_FUNC();

	int iBestValue = 0;
	CvUnit* pBestUnit = NULL;

	foreach_(CvUnit* unitX, units())
	{
		aiLoopTrace.pass();
		if (!unitX->isDead()
		&& (
				unitX->getDomainType() == DOMAIN_AIR
				?
				unitX->canAirAttack()
				:
				unitX->canAttack()
				&&
				(bNoBlitz ? !unitX->isMadeAttack() : unitX->isBlitz() || !unitX->isMadeAttack())
			)
		&& (bForce || unitX->canMove() && unitX->canEnterPlot(pPlot, MoveCheck::Attack)))
		{
			const int iValue = unitX->AI_sacrificeValue(pPlot);
			FASSERT_NOT_NEGATIVE(iValue);

			// we want to pick the last unit of highest value, so pick the last unit with a good value
			if (iValue > 0 && iValue >= iBestValue)
			{
				iBestValue = iValue;
				pBestUnit = unitX;
			}
		}
	}
	return pBestUnit;
}

// Returns ratio of strengths of stacks times 100
// (so 100 is even ratio, numbers over 100 mean this group is more powerful than the stack on a plot)
int CvSelectionGroupAI::AI_compareStacks(const CvPlot* pPlot, StackCompare::flags flags /*= StackCompare::None*/, int iRange /*= 0*/) const
{
	PROFILE_FUNC();

	FAssert(pPlot != NULL);

	DomainTypes eDomainType = getDomainType();

	// if not aircraft, then choose based on the plot, not the head unit (mainly for transport carried units)
	if (eDomainType != DOMAIN_AIR)
	{
		if (pPlot->isWater())
			eDomainType = DOMAIN_SEA;
		else
			eDomainType = DOMAIN_LAND;
	}

	bool bDivideFirst = false;
	int iAttackStrength = AI_sumStrength(pPlot, eDomainType, flags);
	int compareRatio = iAttackStrength;
	if (compareRatio >= (MAX_INT/100))
	{
		compareRatio /= 100;
		bDivideFirst = true;
	}
	compareRatio *= 100;

	PlayerTypes eOwner = getOwner();
	if (eOwner == NO_PLAYER)
	{
		eOwner = getHeadOwner();
	}
	FAssert(eOwner != NO_PLAYER);

/* original bts code
	int defenderSum = pPlot->AI_sumStrength(NO_PLAYER, getOwner(), eDomainType, true, !bPotentialEnemy, bPotentialEnemy);
*/
	// Clearly meant to use eOwner here ...
	//	Koshling - changed final param from 'bPotentialEnemy' to '!bPotentialEnemy' since the param is whether
	//	to test, and the value we have here is an assertion.  This bug was causing the AI to send inadequate stacks
	//	against cities of players it was not YET at war with and causing a premature war
	const bool bPotentialEnemy = flags & StackCompare::PotentialEnemy;
	const bool bFast = flags & StackCompare::Fast;
	StrengthFlags::flags strengthFlags = bFast? StrengthFlags::None : StrengthFlags::DefensiveBonuses;
	if (!bFast && !bPotentialEnemy)
	{
		strengthFlags |= StrengthFlags::TestAtWar;
		strengthFlags |= StrengthFlags::TestPotentialEnemy;
	}
	int defenderSum = pPlot->AI_sumStrength(NO_PLAYER, eOwner, eDomainType, strengthFlags, iRange);
	if (bDivideFirst)
	{
		defenderSum /= 100;
	}
	compareRatio /= std::max(1, defenderSum);

	return compareRatio;
}

int CvSelectionGroupAI::AI_sumStrength(const CvPlot* pAttackedPlot, DomainTypes eDomainType, StackCompare::flags flags /*= StackCompare::None*/) const
{
	AI_LOOP_TRACE(getOwner(), getID());
	PROFILE_EXTRA_FUNC();
	if (getNumUnits() == 0)
		return 0;

	uint64_t strSum = 0;
	const int COLLATERAL_COMBAT_DAMAGE = GC.getCOLLATERAL_COMBAT_DAMAGE(); // K-Mod. (currently this number is "10")

	const bool bCheckCanAttack = flags & StackCompare::CheckCanAttack;
	const bool bCheckCanMove = flags & StackCompare::CheckCanMove;
	const bool bFastMode = flags & StackCompare::Fast;

	const int iNumPotentialDefenders = pAttackedPlot->getNumVisiblePotentialEnemyDefenders(getHeadUnit()) - 1;

	foreach_ (const CvUnit* unit, units() | filtered(!CvUnit::fn::isDead()))
	{
		aiLoopTrace.pass();
		if ((
				!bCheckCanAttack
				|| (unit->getDomainType() == DOMAIN_AIR && unit->canAirAttack())
				|| (unit->getDomainType() != DOMAIN_AIR && unit->canAttack())
			)
			&& (!bCheckCanMove || unit->canMove())
			//TB: canEnterPlot may need simplified here somehow.
			&& (!bCheckCanMove || pAttackedPlot == NULL || unit->canEnterPlot(pAttackedPlot, MoveCheck::Attack | MoveCheck::DeclareWar | MoveCheck::IgnoreLocation))
			&& (eDomainType == NO_DOMAIN || unit->getDomainType() == eDomainType)
			)
		{
			//strSum += (uint64_t)unit->currEffectiveStr(pAttackedPlot, pLoopUnit);
			//TB Simplify for speed:
			strSum += (uint64_t)unit->currCombatStr(NULL,NULL);
			// K-Mod estimate the attack power of collateral units
			if (!bFastMode && unit->collateralDamage() > 0 && pAttackedPlot != plot())
			{
				const int iPossibleTargets = std::min(iNumPotentialDefenders, unit->collateralDamageMaxUnits());

				if (iPossibleTargets > 0)
				{
					// collateral damage is not trivial to calculate. This estimate is pretty rough.
					// ×100 like the currCombatStr terms this same accumulator receives -- the human read here made the
					// collateral leg 100x under-weighted, and put it on a different scale from its defender-side twin
					// in CvPlot::AI_sumStrength, which AI_compareStacks divides one by the other.
					strSum += (uint64_t)unit->baseCombatStr() * COLLATERAL_COMBAT_DAMAGE * unit->collateralDamage() * iPossibleTargets / 100;
				}
			}

			if (strSum >= MAX_INT)
				break;
			// K-Mod end
		}
	}
	return static_cast<int>(std::min<uint64_t>(MAX_INT, strSum));
}

void CvSelectionGroupAI::AI_queueGroupAttack(int iX, int iY)
{
	m_bGroupAttack = true;

	m_iGroupAttackX = iX;
	m_iGroupAttackY = iY;
}

inline void CvSelectionGroupAI::AI_cancelGroupAttack()
{
	m_bGroupAttack = false;
}

inline bool CvSelectionGroupAI::AI_isGroupAttack() const
{
	return m_bGroupAttack;
}

bool CvSelectionGroupAI::AI_isControlled() const
{
	return (!isHuman() || isAutomated());
}


bool CvSelectionGroupAI::AI_isDeclareWar(const CvPlot* pPlot) const
{
	FAssert(getHeadUnit() != NULL);

	if (isHuman())
	{
		return false;
	}

	bool bLimitedWar = false;
	if (pPlot != NULL)
	{
		TeamTypes ePlotTeam = pPlot->getTeam();
		if (ePlotTeam != NO_TEAM && GET_TEAM(getTeam()).AI_getWarPlan(ePlotTeam) == WARPLAN_LIMITED)
		{
			bLimitedWar = true;
		}
	}

	CvUnit* pHeadUnit = getHeadUnit();

	switch (pHeadUnit->AI_getUnitAIType())
	{
	case UNITAI_UNKNOWN:
	case UNITAI_ANIMAL:
	case UNITAI_SETTLE:
	case UNITAI_WORKER:
	case UNITAI_SUBDUED_ANIMAL:
	case UNITAI_HUNTER:
	case UNITAI_HUNTER_ESCORT:
	case UNITAI_HEALER:
	case UNITAI_PROPERTY_CONTROL:
	case UNITAI_HEALER_SEA:
	case UNITAI_PROPERTY_CONTROL_SEA:
	case UNITAI_INVESTIGATOR:
	case UNITAI_INFILTRATOR:
	case UNITAI_SEE_INVISIBLE:
	case UNITAI_SEE_INVISIBLE_SEA:
	case UNITAI_ESCORT:
		break;
	case UNITAI_ATTACK_CITY:
	case UNITAI_ATTACK_CITY_LEMMING:
		return true;
		break;

	case UNITAI_ATTACK:
	case UNITAI_COLLATERAL:
	case UNITAI_PILLAGE:
		if (bLimitedWar)
		{
			return true;
		}
		break;

	case UNITAI_PARADROP:
	case UNITAI_RESERVE:
	case UNITAI_COUNTER:
	case UNITAI_PILLAGE_COUNTER:
	case UNITAI_CITY_DEFENSE:
	case UNITAI_CITY_COUNTER:
	case UNITAI_CITY_SPECIAL:
	case UNITAI_EXPLORE:
	case UNITAI_MISSIONARY:
	case UNITAI_PROPHET:
	case UNITAI_ARTIST:
	case UNITAI_SCIENTIST:
	case UNITAI_GENERAL:
	case UNITAI_GREAT_HUNTER:
	case UNITAI_GREAT_ADMIRAL:
	case UNITAI_MERCHANT:
	case UNITAI_ENGINEER:
	case UNITAI_SPY:
	case UNITAI_ICBM:
	case UNITAI_WORKER_SEA:
	case UNITAI_BARB_CRIMINAL:
		break;

	case UNITAI_ATTACK_SEA:
	case UNITAI_RESERVE_SEA:
	case UNITAI_ESCORT_SEA:
		if (bLimitedWar)
		{
			return true;
		}
		break;
	case UNITAI_EXPLORE_SEA:
		break;

	case UNITAI_ASSAULT_SEA:
		if (hasCargo())
		{
			return true;
		}
		break;

	case UNITAI_SETTLER_SEA:
	case UNITAI_MISSIONARY_SEA:
	case UNITAI_SPY_SEA:
	case UNITAI_CARRIER_SEA:
	case UNITAI_MISSILE_CARRIER_SEA:
	case UNITAI_PIRATE_SEA:
	case UNITAI_ATTACK_AIR:
	case UNITAI_DEFENSE_AIR:
	case UNITAI_CARRIER_AIR:
	case UNITAI_MISSILE_AIR:
		break;

	default:
		FErrorMsg("error");
		break;
	}

	return false;
}


CvPlot* CvSelectionGroupAI::AI_getMissionAIPlot() const
{
	return GC.getMap().plotSorenINLINE(m_iMissionAIX, m_iMissionAIY);
}


bool CvSelectionGroupAI::AI_isForceSeparate() const
{
	return m_bForceSeparate;
}


void CvSelectionGroupAI::AI_makeForceSeparate()
{
	m_bForceSeparate = true;
}


MissionAITypes CvSelectionGroupAI::AI_getMissionAIType() const
{
	return m_eMissionAIType;
}

void CvSelectionGroupAI::AI_noteSizeChange(int iChange, int iVolume)
{
	if ( m_eMissionAIType != NO_MISSIONAI )
	{
		const CvPlot* pPlot = AI_getMissionAIPlot();

		if ( pPlot != NULL )
		{
			GET_PLAYER(getOwner()).AI_noteMissionAITargetCountChange(m_eMissionAIType, pPlot, iChange, NULL, iVolume);
		}
	}
}

void CvSelectionGroupAI::AI_setMissionAI(MissionAITypes eNewMissionAI, const CvPlot* newPlot, const CvUnit* pNewUnit)
{
	AI_LOOP_TRACE(getOwner(), getID());
	PROFILE_FUNC();
	const CvPlot* oldPlot = AI_getMissionAIPlot();
	const MissionAITypes eOldMissionAI = m_eMissionAIType;

	// [UNT/mission] -- a group/unit commits to a mission AI + target. This is the
	// authoritative per-unit decision outcome and the safe place to log it (the
	// group is valid here, unlike post-routine state in doUnitAIMove where a unit
	// may have been consumed). The CvUnitAI move loops are the prime refactor
	// target, so trace every committed mission intent here.
	if (eNewMissionAI != NO_MISSIONAI && (eNewMissionAI != eOldMissionAI || newPlot != oldPlot))
	{
		const CvUnit* pHead = getHeadUnit();
		logUnitAI(2, "[UNT/mission] owner=%d unit=%d unitAI=%d missionAI=%d -> target=(%d,%d) stack=%d",
			(int)getOwner(), pHead ? pHead->getID() : -1, pHead ? (int)pHead->AI_getUnitAIType() : -1,
			(int)eNewMissionAI, newPlot ? newPlot->getX() : -1, newPlot ? newPlot->getY() : -1, getNumUnits());
		eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_UNIT, UNT_MISSION_ID, 2)
			.addI(UNTF_OWNER, (int)getOwner()).addI(UNTF_UNIT, pHead ? pHead->getID() : -1)
			.addI(UNTF_UNITAI, pHead ? (int)pHead->AI_getUnitAIType() : -1).addI(UNTF_MISSIONAI, (int)eNewMissionAI)
			.addI(UNTF_TARGETX, newPlot ? newPlot->getX() : -1).addI(UNTF_TARGETY, newPlot ? newPlot->getY() : -1)
			.addI(UNTF_STACK, getNumUnits()));
	}

	if (oldPlot && eOldMissionAI != NO_MISSIONAI)
	{
		GET_PLAYER(getOwner()).AI_noteMissionAITargetCountChange(eOldMissionAI, oldPlot, -getNumUnits(), plot(), -getNumUnitCargoVolumeTotal());
	}


	// Worker city tracking
	{
		const CvPlot* plotX = newPlot ? newPlot : plot();
		CvCity* cityX = plotX ? plotX->getWorkingCity() : NULL;

		foreach_(CvUnit* unitX, units())
		{
			aiLoopTrace.pass();
			UnitCompWorker* workerComp = unitX->getWorkerComponent();
			if (workerComp)
			{
				const int iAssignedCityID = workerComp->getAssignedCity();

				if (cityX && cityX->getOwner() == getOwner())
				{
					if (iAssignedCityID != cityX->getID())
					{
						if (iAssignedCityID != -1)
						{
							CvCity* city = GET_PLAYER(getOwner()).getCity(iAssignedCityID);
							if (city)
							{
								city->setWorkerHave(unitX->getID(), false);
							}
							else
							{
								FErrorMsg("Worker assigned to a NULL city...")
								workerComp->setCityAssignment(-1);
							}
						}
						cityX->setWorkerHave(unitX->getID(), true);
					}
				}
				else if (iAssignedCityID != -1)
				{
					CvCity* city = GET_PLAYER(getOwner()).getCity(iAssignedCityID);
					if (city)
					{
						city->setWorkerHave(unitX->getID(), false);
					}
					else
					{
						FErrorMsg("Worker assigned to a NULL city...")
						workerComp->setCityAssignment(-1);
					}
				}
			}
		}
	}
	// Set mission AI
	m_eMissionAIType = eNewMissionAI;

	if (newPlot)
	{
		m_iMissionAIX = newPlot->getX();
		m_iMissionAIY = newPlot->getY();

		if (eNewMissionAI != NO_MISSIONAI)
		{
			GET_PLAYER(getOwner()).AI_noteMissionAITargetCountChange(eNewMissionAI, newPlot, getNumUnits(), plot(), getNumUnitCargoVolumeTotal());
		}
	}
	else
	{
		m_iMissionAIX = INVALID_PLOT_COORD;
		m_iMissionAIY = INVALID_PLOT_COORD;
	}

	if (pNewUnit)
	{
		m_missionAIUnit = pNewUnit->getIDInfo();
	}
	else m_missionAIUnit.reset();
}


CvUnit* CvSelectionGroupAI::AI_getMissionAIUnit() const
{
	return getUnit(m_missionAIUnit);
}

bool CvSelectionGroupAI::AI_isFull() const
{
	AI_LOOP_TRACE(getOwner(), getID());
	PROFILE_EXTRA_FUNC();
	FAssert(getNumUnits() > 0);

	const UnitAITypes eUnitAI = getHeadUnitAI();
	// do two passes, the first pass, we ignore units with speical cargo
	int iSpecialCargoCount = 0;
	int iCargoCount = 0;

	// first pass, count but ignore special cargo units
	foreach_(const CvUnit* pLoopUnit, units())
	{
		aiLoopTrace.pass();
		if (pLoopUnit->AI_getUnitAIType() == eUnitAI)
		{
			if (pLoopUnit->cargoSpace() > 0)
			{
				iCargoCount++;
			}

			if (pLoopUnit->getSpecialCargo() != NO_SPECIALUNIT)
			{
				iSpecialCargoCount++;
			}
			else if (!pLoopUnit->isFull())
			{
				return false;
			}
		}
	}

	// if every unit in the group has special cargo, then check those, otherwise, consider ourselves full
	if (iSpecialCargoCount >= iCargoCount)
	{
		foreach_(const CvUnit* pLoopUnit, units())
		{
			aiLoopTrace.pass();
			if (pLoopUnit->AI_getUnitAIType() == eUnitAI && !pLoopUnit->isFull())
			{
				return false;
			}
		}
	}

	return true;
}

int CvSelectionGroupAI::AI_getGenericValue(UnitValueFlags eFlags) const
{
	AI_LOOP_TRACE(getOwner(), getID());
	PROFILE_EXTRA_FUNC();
	int iResult = 0;

	foreach_(const CvUnit* pLoopUnit, units())
	{
		aiLoopTrace.pass();
		iResult += pLoopUnit->AI_genericUnitValue(eFlags);
	}

	return iResult;
}

bool CvSelectionGroupAI::AI_hasBeneficialPropertyEffectForCity(const CvCity* pCity, PropertyTypes pProperty) const
{
	AI_LOOP_TRACE(getOwner(), getID());
	PROFILE_EXTRA_FUNC();
	foreach_(const CvUnit* pLoopUnit, units())
	{
		aiLoopTrace.pass();
		if (pLoopUnit->AI_beneficialPropertyValueToCity(pCity, pProperty) > 0)
		{
			return true;
		}
	}

	return false;
}

CvUnit* CvSelectionGroupAI::AI_ejectBestPropertyManipulator(const CvCity* pTargetCity)
{
	AI_LOOP_TRACE(getOwner(), getID());
	PROFILE_EXTRA_FUNC();
	CvUnit* pBestUnit = NULL;
	int iBestUnitValue = 0;

	foreach_(CvUnit* pLoopUnit, units())
	{
		aiLoopTrace.pass();
		const int iValue = pLoopUnit->AI_beneficialPropertyValueToCity(pTargetCity, NO_PROPERTY);

		if (iValue > iBestUnitValue)
		{
			iBestUnitValue = iValue;
			pBestUnit = pLoopUnit;
		}
	}

	if (NULL != pBestUnit && getNumUnits() > 1)
	{
		pBestUnit->joinGroup(NULL);
	}

	return pBestUnit;
}

CvUnit* CvSelectionGroupAI::AI_findBestDefender(const CvPlot* pDefendPlot, bool allowAllDefenders, bool bConsiderPropertyValues) const
{
	AI_LOOP_TRACE(getOwner(), getID());
	PROFILE_EXTRA_FUNC();
	CvUnit* pBestUnit = NULL;
	int iBestUnitValue = 0;

	foreach_(CvUnit* pLoopUnit, units())
	{
		aiLoopTrace.pass();
		if (!pLoopUnit->noDefensiveBonus() || (allowAllDefenders && pLoopUnit->canDefend()))
		{
			int iPropertyValue = 0;
			int iValue = pLoopUnit->currEffectiveStr(pDefendPlot, NULL) * 100;

			if (pDefendPlot->isCity(true, getTeam()))
			{
				if ( bConsiderPropertyValues )
				{
					iPropertyValue = GET_PLAYER(getOwner()).AI_unitPropertyValue(pLoopUnit->getUnitType())*200;
					iValue += iPropertyValue;
				}

				iValue *= 100 + pLoopUnit->cityDefenseModifier();

				iValue /= 100;
			}

			if (plot()->isCity(true, getTeam()))
			{
				if ( bConsiderPropertyValues )
				{
					iPropertyValue = GET_PLAYER(getOwner()).AI_unitPropertyValue(pLoopUnit->getUnitType())*200;
					iValue -= iPropertyValue;
				}

				iValue *= 100;
				iValue /= std::max(1,100 + pLoopUnit->cityDefenseModifier());
			}

			iValue *= 100;
			iValue /= std::max(1,100 + pLoopUnit->cityAttackModifier());

			iValue /= 2 + pLoopUnit->getLevel();

			if (iValue > iBestUnitValue || (pBestUnit == NULL && allowAllDefenders))
			{
				iBestUnitValue = iValue;
				pBestUnit = pLoopUnit;
			}
		}
	}

	return pBestUnit;
}

CvUnit* CvSelectionGroupAI::AI_ejectBestDefender(const CvPlot* pDefendPlot, bool allowAllDefenders)
{
	CvUnit*	pBestUnit = AI_findBestDefender(pDefendPlot, allowAllDefenders, true);

	if (NULL != pBestUnit && getNumUnits() > 1)
	{
		pBestUnit->joinGroup(NULL);
	}

	return pBestUnit;
}

bool CvSelectionGroupAI::AI_isCityGarrison(const CvCity* pCity) const
{
	const CvUnit* pHeadUnit = getHeadUnit();
	return pHeadUnit ? pHeadUnit->AI_isCityGarrison(pCity) : false;
}

void CvSelectionGroupAI::AI_setAsGarrison(const CvCity* pCity)
{
	CvUnit* pHeadUnit = getHeadUnit();
	if (pHeadUnit != NULL)
	{
		pHeadUnit->AI_setAsGarrison(pCity);
	}
}


// Protected Functions...

void CvSelectionGroupAI::read(FDataStreamBase* pStream)
{
	CvSelectionGroup::read(pStream);

	pStream->Read(&m_iMissionAIX);
	pStream->Read(&m_iMissionAIY);

	pStream->Read(&m_bForceSeparate);

	pStream->Read((int*)&m_eMissionAIType);

	pStream->Read((int*)&m_missionAIUnit.eOwner);
	pStream->Read(&m_missionAIUnit.iID);

	pStream->Read(&m_bGroupAttack);
	pStream->Read(&m_iGroupAttackX);
	pStream->Read(&m_iGroupAttackY);
}


void CvSelectionGroupAI::write(FDataStreamBase* pStream)
{
	CvSelectionGroup::write(pStream);

	pStream->Write(m_iMissionAIX);
	pStream->Write(m_iMissionAIY);

	pStream->Write(m_bForceSeparate);

	pStream->Write(m_eMissionAIType);

	pStream->Write(m_missionAIUnit.eOwner);
	pStream->Write(m_missionAIUnit.iID);

	pStream->Write(m_bGroupAttack);
	pStream->Write(m_iGroupAttackX);
	pStream->Write(m_iGroupAttackY);
}

bool CvSelectionGroupAI::AI_isAwaitingContract() const
{
	return (getHeadUnit() != NULL && getHeadUnit()->AI_isAwaitingContract());
}

// Private Functions...
