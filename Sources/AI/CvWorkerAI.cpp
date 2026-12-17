#include "CvGameCoreDLL.h"
#include "CvAiLoopTrace.h"
#include "CvWorkerAI.h"

#include "Tools/FProfiler.h"

#include "CvBonusInfo.h"
#include "Engine/CvCity.h"
#include "CvCityAI.h"
#include "CvGameAI.h"
#include "Defines/CvGlobals.h"
#include "CvImprovementInfo.h"
#include "CvInfos.h"
#include "Engine/CvMap.h"
#include "CvPlayerAI.h"
#include "Engine/CvPlot.h"
#include "Engine/CvReachablePlotSet.h"
#include "Engine/CvSelectionGroup.h"
#include "CvTeamAI.h"
#include "CvUnitAI.h"
#include "Repos/BuildsRepo.h"
#include "Spine/CvEventSpine.h" // #430 logging consolidation: route [WAI] lines through the event spine (shadow)

// ---------------------------------------------------------------------------
// #430 logging: WAI -> event spine (CvWorkerAI). Each distinct log-line template is one event id whose prefix captures
// the constant tag + constant labels; variable name=value pairs are fields rendered by the spine's logging consumer.
// Self-registers via a static-init registrar so the spine stays domain-agnostic (Clean-Architecture isolation; no spine
// file ever names WAI). Shadow discipline: these emits run ALONGSIDE the existing logBuildEvaluation calls (diff on
// /events, then cut the old path). Lines with TYPED INDEX names (bonus/build/improvement getType()) now
// carry those indices as SFT_BONUS / SFT_IMPROVEMENT / SFT_INT(BuildTypes) fields -- the renderer resolves them.
// Lines with RUNTIME INSTANCE names (pCity->getName()) remain on the legacy path only (not type-resolvable).
namespace
{
	// ---- event ids (one per distinct line template) ----
	enum WaiEvent
	{
		// improveBonus outer bookkeeping
		WAI_BEGIN                         =  0, // [WAI/begin] (constant labels none)
		WAI_PLOTSET_EMPTY                 =  1, // [WAI/plotset-empty]
		// [WAI/plot/skip] cached variants (reason constant per id)
		WAI_PLOT_SKIP_CACHED_OWNERSHIP    =  2, // [WAI/plot/skip] reason=ownership cached=1
		WAI_PLOT_SKIP_CACHED_PLOTINVALID  =  3, // [WAI/plot/skip] reason=plotInvalid cached=1
		WAI_PLOT_SKIP_CACHED_AREAMISMATCH =  4, // [WAI/plot/skip] reason=areaMismatch cached=1
		WAI_PLOT_SKIP_CACHED_NOBONUS      =  5, // [WAI/plot/skip] reason=noBonus cached=1
		WAI_PLOT_SKIP_CACHED_NOTCLOSE     =  6, // [WAI/plot/skip] reason=notCloseEnough cached=1
		// [WAI/plot/skip] live variants
		WAI_PLOT_SKIP_OWNERSHIP           =  7, // [WAI/plot/skip] reason=ownership
		WAI_PLOT_SKIP_PLOTINVALID         =  8, // [WAI/plot/skip] reason=plotInvalid
		WAI_PLOT_SKIP_AREAMISMATCH        =  9, // [WAI/plot/skip] reason=areaMismatch
		WAI_PLOT_SKIP_NOBONUS             = 10, // [WAI/plot/skip] reason=noBonus
		WAI_PLOT_SKIP_NOTCLOSEENOUGH      = 11, // [WAI/plot/skip] reason=notCloseEnough
		WAI_PLOT_SKIP_INACCESSIBLE        = 12, // [WAI/plot/skip] reason=inaccessible
		WAI_PLOT_SKIP_VISIBLEENEMY        = 13, // [WAI/plot/skip] reason=visibleEnemy
		WAI_PLOT_SKIP_NOPATH              = 14, // [WAI/plot/skip] reason=noPath
		// dedup
		WAI_DEDUP_MAXWORKERS              = 15, // [WAI/dedup] reason=maxWorkers
		WAI_DEDUP_BUILDTIMEVSPATH         = 16, // [WAI/dedup] reason=buildTimeVsPath
		// mission / end (improveBonus)
		WAI_END_NOTARGET                  = 17, // [WAI/end] result=noTarget
		WAI_MISSION_ROUTE                 = 18, // [WAI/mission] build=ROUTE mission=connectPlot
		WAI_END_ROUTE                     = 19, // [WAI/end] result=route
		WAI_END_FALLTHROUGH               = 20, // [WAI/end] result=fallthrough
		// improveCity
		WAI_CITY_PLOT_SKIP_SAFEAUTOMATION = 21, // [WAI/city/plot/skip] reason=safeAutomation
		WAI_CITY_DEDUP                    = 22, // [WAI/city/dedup]
		// build/cand (per-candidate inner-loop)
		WAI_BUILD_CAND                    = 23, // [WAI/build/cand]
		// plot/close (close-enough check for non-owned plots)
		WAI_PLOT_CLOSE                    = 24, // [WAI/plot/close]
		// build/hit (cache hit in the inner build pick)
		WAI_BUILD_HIT                     = 25, // [WAI/build/hit]
		// build/winner (inner-loop final pick)
		WAI_BUILD_WINNER                  = 26, // [WAI/build/winner] (qualified > 0)
		WAI_BUILD_WINNER_NOBUILD          = 27, // [WAI/build/winner] bonus -> NO_BUILD
		// score (per-plot scoring)
		WAI_SCORE                         = 28, // [WAI/score]
		// best (new best plot)
		WAI_BEST_IMPROVE                  = 29, // [WAI/best] mode=improve
		WAI_BEST_CONNECT                  = 30, // [WAI/best] mode=connect
		// mission / end (pushBuildMission variants)
		WAI_MISSION_BUILD                 = 31, // [WAI/mission] (not substituted)
		WAI_MISSION_BUILD_SUBST           = 32, // [WAI/mission] (substituted)
		WAI_END_BUILD_ATPLOT              = 33, // [WAI/end] result=build (atPlot, not substituted)
		WAI_END_BUILD_ATPLOT_SUBST        = 34, // [WAI/end] result=build (atPlot, substituted)
		WAI_END_BUILD                     = 35, // [WAI/end] result=build (not substituted)
		WAI_END_BUILD_SUBST               = 36, // [WAI/end] result=build (substituted)
		// city eval/hit, eval/new
		WAI_CITY_EVAL_HIT                 = 37, // [WAI/city/eval/hit]
		WAI_CITY_EVAL_NEW                 = 38, // [WAI/city/eval/new]
		// city/plot/skip: enemyUnit + noPath
		WAI_CITY_PLOT_SKIP_ENEMY          = 39, // [WAI/city/plot/skip] reason=enemyUnit
		WAI_CITY_PLOT_SKIP_NOPATH         = 40, // [WAI/city/plot/skip] reason=noPath
		// city/score, city/best
		WAI_CITY_SCORE                    = 41, // [WAI/city/score]
		WAI_CITY_BEST                     = 42, // [WAI/city/best]
		// city/plot/skip: the unit cannot operate on this plot at all (a land worker and a water tile)
		WAI_CITY_PLOT_SKIP_PLOTINVALID    = 43, // [WAI/city/plot/skip] reason=plotInvalid
		// city/eval/nobuild: why the best-build search found nothing (one id per BestBuildOutcome)
		WAI_CITY_NOBUILD_NOT_OWNED        = 44, // [WAI/city/eval/nobuild] reason=notOwned
		WAI_CITY_NOBUILD_NO_TECH          = 45, // [WAI/city/eval/nobuild] reason=noTech
		WAI_CITY_NOBUILD_CANNOT_BUILD     = 46, // [WAI/city/eval/nobuild] reason=cannotBuild
		WAI_CITY_NOBUILD_KEEP_FEATURE     = 47, // [WAI/city/eval/nobuild] reason=keepFeature
		WAI_CITY_NOBUILD_NO_GAIN          = 48, // [WAI/city/eval/nobuild] reason=noGain
		WAI_CITY_NOBUILD_KEEP_CURRENT     = 49, // [WAI/city/eval/nobuild] reason=keepCurrent
		WAI_CITY_NOBUILD_BUSY             = 50, // [WAI/city/eval/nobuild] reason=busy
		// city/eval/fallback: the city's pick is outside this unit's repertoire; what the unit builds instead
		WAI_CITY_EVAL_FALLBACK            = 51, // [WAI/city/eval/fallback]
		// plot/skip: already worth no more than the best plot so far, so no path was searched (total= its value, value= the best)
		WAI_PLOT_SKIP_CANNOTWIN           = 52, // [WAI/plot/skip] reason=cannotWin
	};

	// The reason line for a best-build search that found nothing.
	int workerNoBuildEvent(BestBuildOutcome eOutcome)
	{
		switch (eOutcome)
		{
		case BEST_BUILD_NONE_NO_TECH:      return WAI_CITY_NOBUILD_NO_TECH;
		case BEST_BUILD_NONE_CANNOT_BUILD: return WAI_CITY_NOBUILD_CANNOT_BUILD;
		case BEST_BUILD_NONE_KEEP_FEATURE: return WAI_CITY_NOBUILD_KEEP_FEATURE;
		case BEST_BUILD_NONE_NO_GAIN:      return WAI_CITY_NOBUILD_NO_GAIN;
		case BEST_BUILD_NONE_KEEP_CURRENT: return WAI_CITY_NOBUILD_KEEP_CURRENT;
		case BEST_BUILD_NONE_BUSY:         return WAI_CITY_NOBUILD_BUSY;
		default:                           return WAI_CITY_NOBUILD_NOT_OWNED;
		}
	}

	const char* workerLinePrefix(int iEventId)
	{
		switch (iEventId)
		{
		case WAI_BEGIN:                         return "[WAI/begin]";
		case WAI_PLOTSET_EMPTY:                 return "[WAI/plotset-empty]";
		case WAI_PLOT_SKIP_CACHED_OWNERSHIP:    return "[WAI/plot/skip] reason=ownership cached=1";
		case WAI_PLOT_SKIP_CACHED_PLOTINVALID:  return "[WAI/plot/skip] reason=plotInvalid cached=1";
		case WAI_PLOT_SKIP_CACHED_AREAMISMATCH: return "[WAI/plot/skip] reason=areaMismatch cached=1";
		case WAI_PLOT_SKIP_CACHED_NOBONUS:      return "[WAI/plot/skip] reason=noBonus cached=1";
		case WAI_PLOT_SKIP_CACHED_NOTCLOSE:     return "[WAI/plot/skip] reason=notCloseEnough cached=1";
		case WAI_PLOT_SKIP_OWNERSHIP:           return "[WAI/plot/skip] reason=ownership";
		case WAI_PLOT_SKIP_PLOTINVALID:         return "[WAI/plot/skip] reason=plotInvalid";
		case WAI_PLOT_SKIP_AREAMISMATCH:        return "[WAI/plot/skip] reason=areaMismatch";
		case WAI_PLOT_SKIP_NOBONUS:             return "[WAI/plot/skip] reason=noBonus";
		case WAI_PLOT_SKIP_NOTCLOSEENOUGH:      return "[WAI/plot/skip] reason=notCloseEnough";
		case WAI_PLOT_SKIP_INACCESSIBLE:        return "[WAI/plot/skip] reason=inaccessible";
		case WAI_PLOT_SKIP_VISIBLEENEMY:        return "[WAI/plot/skip] reason=visibleEnemy";
		case WAI_PLOT_SKIP_NOPATH:              return "[WAI/plot/skip] reason=noPath";
		case WAI_PLOT_SKIP_CANNOTWIN:           return "[WAI/plot/skip] reason=cannotWin";
		case WAI_DEDUP_MAXWORKERS:              return "[WAI/dedup] reason=maxWorkers";
		case WAI_DEDUP_BUILDTIMEVSPATH:         return "[WAI/dedup] reason=buildTimeVsPath";
		case WAI_END_NOTARGET:                  return "[WAI/end] result=noTarget";
		case WAI_MISSION_ROUTE:                 return "[WAI/mission] build=ROUTE mission=connectPlot";
		case WAI_END_ROUTE:                     return "[WAI/end] result=route";
		case WAI_END_FALLTHROUGH:               return "[WAI/end] result=fallthrough";
		case WAI_CITY_PLOT_SKIP_SAFEAUTOMATION: return "[WAI/city/plot/skip] reason=safeAutomation";
		case WAI_CITY_DEDUP:                    return "[WAI/city/dedup]";
		case WAI_BUILD_CAND:                    return "[WAI/build/cand]";
		case WAI_PLOT_CLOSE:                    return "[WAI/plot/close]";
		case WAI_BUILD_HIT:                     return "[WAI/build/hit]";
		case WAI_BUILD_WINNER:                  return "[WAI/build/winner]";
		case WAI_BUILD_WINNER_NOBUILD:          return "[WAI/build/winner]";
		case WAI_SCORE:                         return "[WAI/score]";
		case WAI_BEST_IMPROVE:                  return "[WAI/best] mode=improve";
		case WAI_BEST_CONNECT:                  return "[WAI/best] mode=connect";
		case WAI_MISSION_BUILD:                 return "[WAI/mission]";
		case WAI_MISSION_BUILD_SUBST:           return "[WAI/mission] substituted=1";
		case WAI_END_BUILD_ATPLOT:              return "[WAI/end] result=build at=atPlot";
		case WAI_END_BUILD_ATPLOT_SUBST:        return "[WAI/end] result=build at=atPlot substituted=1";
		case WAI_END_BUILD:                     return "[WAI/end] result=build";
		case WAI_END_BUILD_SUBST:               return "[WAI/end] result=build substituted=1";
		case WAI_CITY_EVAL_HIT:                 return "[WAI/city/eval/hit]";
		case WAI_CITY_EVAL_NEW:                 return "[WAI/city/eval/new]";
		case WAI_CITY_PLOT_SKIP_ENEMY:          return "[WAI/city/plot/skip] reason=enemyUnit";
		case WAI_CITY_PLOT_SKIP_NOPATH:         return "[WAI/city/plot/skip] reason=noPath";
		case WAI_CITY_SCORE:                    return "[WAI/city/score]";
		case WAI_CITY_BEST:                     return "[WAI/city/best]";
		case WAI_CITY_PLOT_SKIP_PLOTINVALID:    return "[WAI/city/plot/skip] reason=plotInvalid";
		case WAI_CITY_NOBUILD_NOT_OWNED:        return "[WAI/city/eval/nobuild] reason=notOwned";
		case WAI_CITY_NOBUILD_NO_TECH:          return "[WAI/city/eval/nobuild] reason=noTech";
		case WAI_CITY_NOBUILD_CANNOT_BUILD:     return "[WAI/city/eval/nobuild] reason=cannotBuild";
		case WAI_CITY_NOBUILD_KEEP_FEATURE:     return "[WAI/city/eval/nobuild] reason=keepFeature";
		case WAI_CITY_NOBUILD_NO_GAIN:          return "[WAI/city/eval/nobuild] reason=noGain";
		case WAI_CITY_NOBUILD_KEEP_CURRENT:     return "[WAI/city/eval/nobuild] reason=keepCurrent";
		case WAI_CITY_NOBUILD_BUSY:             return "[WAI/city/eval/nobuild] reason=busy";
		case WAI_CITY_EVAL_FALLBACK:            return "[WAI/city/eval/fallback]";
		default:                                return NULL;
		}
	}

	// WAI's LOCAL field tags (all plain ints unless noted).
	enum WaiField
	{
		WAIF_owner        =  0,
		WAIF_unit         =  1,
		WAIF_x            =  2,
		WAIF_y            =  3,
		WAIF_allowedTurns =  4,
		WAIF_searchRange  =  5,
		WAIF_canRoute     =  6,
		WAIF_owner_skip   =  7,  // alias: "owner" on plot/skip ownership line (distinct tag for clarity)
		WAIF_others       =  8,
		WAIF_max          =  9,
		WAIF_value        = 10,
		// type-index fields added for name-string recovery (#430)
		WAIF_bonus        = 11,  // BonusTypes      -> SFT_BONUS
		WAIF_build        = 12,  // BuildTypes      -> SFT_INT  (no SFT_BUILD in spine)
		WAIF_impr         = 13,  // ImprovementTypes-> SFT_IMPROVEMENT
		WAIF_chosen_build = 14,  // BuildTypes (chosen before AI_betterPlotBuild) -> SFT_INT
		WAIF_actual_build = 15,  // BuildTypes (after  AI_betterPlotBuild) -> SFT_INT
		// plain numeric fields added for the new emits
		WAIF_yield        = 16,
		WAIF_time         = 17,
		WAIF_timeScore    = 18,
		WAIF_closeEnough  = 19,
		WAIF_qualified    = 20,
		WAIF_base         = 21,
		WAIF_def          = 22,
		WAIF_counter      = 23,
		WAIF_aiObj        = 24,
		WAIF_noTrade      = 25,
		WAIF_total        = 26,
		WAIF_path         = 27,
		WAIF_cityRad      = 28,
		WAIF_atPlot       = 29,
		WAIF_ok           = 30,
		WAIF_canBuild     = 31,
		WAIF_goldShort    = 32,
		WAIF_scored       = 33,
		WAIF_border       = 34,
		WAIF_dist         = 35,
		WAIF_adjOwn       = 36,
		WAIF_adjForeign   = 37,
		WAIF_adjWater     = 38,
		WAIF_adjPeak      = 39,
		WAIF_culture      = 40,  // 1 = culture-extending branch (BuildsRepo::cultureBuilds()), 0 = in-radius branch
	};

	const char* workerFieldInfo(int iFieldTag, SpineFieldType* peType)
	{
		*peType = SFT_INT;
		switch (iFieldTag)
		{
		case WAIF_owner:        return "owner";
		case WAIF_unit:         return "unit";
		case WAIF_x:            return "x";
		case WAIF_y:            return "y";
		case WAIF_allowedTurns: return "allowedTurns";
		case WAIF_searchRange:  return "searchRange";
		case WAIF_canRoute:     return "canRoute";
		case WAIF_owner_skip:   return "owner";
		case WAIF_others:       return "others";
		case WAIF_max:          return "max";
		case WAIF_value:        return "value";
		case WAIF_bonus:        *peType = SFT_BONUS;       return "bonus";
		case WAIF_build:        return "build";      // BuildTypes; SFT_INT (no SFT_BUILD in spine)
		case WAIF_impr:         *peType = SFT_IMPROVEMENT; return "impr";
		case WAIF_chosen_build: return "chosen";
		case WAIF_actual_build: return "actual";
		case WAIF_yield:        return "yield";
		case WAIF_time:         return "time";
		case WAIF_timeScore:    return "timeScore";
		case WAIF_closeEnough:  return "closeEnough";
		case WAIF_qualified:    return "qualified";
		case WAIF_base:         return "base";
		case WAIF_def:          return "def";
		case WAIF_counter:      return "counter";
		case WAIF_aiObj:        return "aiObj";
		case WAIF_noTrade:      return "noTrade";
		case WAIF_total:        return "total";
		case WAIF_path:         return "path";
		case WAIF_cityRad:      return "cityRad";
		case WAIF_atPlot:       return "atPlot";
		case WAIF_ok:           return "ok";
		case WAIF_canBuild:     return "canBuild";
		case WAIF_goldShort:    return "goldShort";
		case WAIF_scored:       return "scored";
		case WAIF_border:       return "border";
		case WAIF_dist:         return "dist";
		case WAIF_adjOwn:       return "adjOwn";
		case WAIF_adjForeign:   return "adjForeign";
		case WAIF_adjWater:     return "adjWater";
		case WAIF_adjPeak:      return "adjPeak";
		case WAIF_culture:      return "culture";
		default:              return NULL;
		}
	}

	// Its OWN file: the legacy helper still writes BuildEvaluation.log through the EXE's logger, and two writers on
	// one file means the one that opens second is dropped for the whole session.
	struct WorkerLogRegistrar { WorkerLogRegistrar() { spineRegisterDomain(SD_WORKER, &workerLinePrefix, "WorkerAI.log", &workerFieldInfo); } };
	WorkerLogRegistrar s_workerLogRegistrar; // static-init registration (g_domains is zero-init first; safe)
} // namespace (WAI spine block)

// ---------------------------------------------------------------------------
// WorkerScoringWeights -- legacy defaults preserved.
// ---------------------------------------------------------------------------
WorkerScoringWeights::WorkerScoringWeights()
	: timeScoreNumerator(10000)
	, improvementYieldInCityRadius(20)
	, natureYieldInCityRadius(10)
	, defenseDivisor(10)
	, zocSourceBonus(3)
	, aiObjectiveScale(100)
	, bonusValueMultiplier(1000)
	, atPlotBonus(3)
	, cityRadiusBonus(2)
	, noTradeableBonusMultiplier(2)
{
}

// ---------------------------------------------------------------------------
// CvWorkerAI lifecycle & cache + claim ledger.
// ---------------------------------------------------------------------------
CvWorkerAI::CvWorkerAI(PlayerTypes owner)
	: m_owner(owner)
	, m_lastTurn(-1)
	, m_weights()
	, m_pathMemoUnitId(-1)
	, m_pathMemoUnitPlot(-1)
	, m_pathMemoTurn(-1)
{
}

void CvWorkerAI::onTurnBegin(int gameTurn)
{
	m_lastTurn = gameTurn;
	m_bonusEvalCache.clear();
	m_cityEvalCache.clear();
	m_outerRejected.clear();
	m_pathUnreachable.clear();
	m_pathMemoUnitId = -1;
	m_pathMemoUnitPlot = -1;
	m_pathMemoTurn = -1;
}

// Per-worker path-unreachable memo. Refreshes (clears) when the planning context
// -- (unit, unit's plot, turn) -- changes, so it only ever holds results valid for
// the worker currently planning at its current position.
bool CvWorkerAI::isPathKnownUnreachable(const CvUnitAI* unit, const CvPlot* pPlot)
{
	const int iTurn     = GC.getGame().getGameTurn();
	const int iUnitId   = unit->getID();
	const int iUnitPlot = GC.getMap().plotNum(unit->getX(), unit->getY());

	if (m_pathMemoUnitId != iUnitId || m_pathMemoUnitPlot != iUnitPlot || m_pathMemoTurn != iTurn)
	{
		m_pathUnreachable.clear();
		m_pathMemoUnitId   = iUnitId;
		m_pathMemoUnitPlot = iUnitPlot;
		m_pathMemoTurn     = iTurn;
		return false;
	}
	return m_pathUnreachable.find(GC.getMap().plotNum(pPlot->getX(), pPlot->getY())) != m_pathUnreachable.end();
}

void CvWorkerAI::markPathUnreachable(const CvUnitAI* unit, const CvPlot* pPlot)
{
	// Context is current here: callers invoke isPathKnownUnreachable for the same
	// unit/plot/turn immediately before the generatePath whose failure we record.
	m_pathUnreachable.insert(GC.getMap().plotNum(pPlot->getX(), pPlot->getY()));
}

CvWorkerAI::OuterRejectReason CvWorkerAI::lookupOuterReject(int plotIdx, UnitTypes unitType) const
{
	std::map<EvalKey, OuterRejectReason>::const_iterator it =
		m_outerRejected.find(EvalKey(plotIdx, (int)unitType));
	return (it == m_outerRejected.end()) ? REJECT_NONE : it->second;
}

void CvWorkerAI::markOuterRejected(int plotIdx, UnitTypes unitType, OuterRejectReason reason)
{
	m_outerRejected[EvalKey(plotIdx, (int)unitType)] = reason;
}

const char* CvWorkerAI::outerRejectReasonName(OuterRejectReason reason)
{
	switch (reason)
	{
	case REJECT_OWNERSHIP:        return "ownership";
	case REJECT_PLOT_INVALID:     return "plotInvalid";
	case REJECT_AREA_MISMATCH:    return "areaMismatch";
	case REJECT_NO_BONUS:         return "noBonus";
	case REJECT_NOT_CLOSE_ENOUGH: return "notCloseEnough";
	default:                      return "none";
	}
}

const CvWorkerAI::BonusEval* CvWorkerAI::lookup(int plotIdx, UnitTypes unitType,
                                                int gameTurn, BonusTypes currentBonus) const
{
	std::map<EvalKey, BonusEval>::const_iterator it =
		m_bonusEvalCache.find(EvalKey(plotIdx, (int)unitType));
	if (it == m_bonusEvalCache.end())            return NULL;
	if (it->second.turnComputed != gameTurn)     return NULL;
	if (it->second.bonus       != currentBonus)  return NULL;
	return &it->second;
}

void CvWorkerAI::record(int plotIdx, UnitTypes unitType, const BonusEval& eval)
{
	m_bonusEvalCache[EvalKey(plotIdx, (int)unitType)] = eval;
}

const CvWorkerAI::CityPlotEval* CvWorkerAI::lookupCity(int plotIdx, UnitTypes unitType,
                                                       int gameTurn, int cityId) const
{
	std::map<EvalKey, CityPlotEval>::const_iterator it =
		m_cityEvalCache.find(EvalKey(plotIdx, (int)unitType));
	if (it == m_cityEvalCache.end())          return NULL;
	if (it->second.turnComputed != gameTurn)  return NULL;
	if (it->second.cityId       != cityId)    return NULL;
	return &it->second;
}

void CvWorkerAI::recordCity(int plotIdx, UnitTypes unitType, const CityPlotEval& eval)
{
	m_cityEvalCache[EvalKey(plotIdx, (int)unitType)] = eval;
}

// ---------------------------------------------------------------------------
// improveBonus inner-loop helper.
//
// Apply the per-build filters that survive after the sparse iteration source
// has already established the build-improvement-bonus relationship, then update
// the running best-candidate state if this build wins on (yield, then time).
//
// Returns true if this candidate was qualified (passed all filters), false
// otherwise. The qualified-count is incremented by the caller.
//
// `bCultureBranch` toggles between the two iteration sources:
//   - false: bonus-trading branch (came from getProvidedByImprovementTypes).
//            Condition B requires BOTH culture > 0 AND outsideBorders on non-owned plots.
//   - true:  culture-extending branch (came from BuildsRepo::cultureBuilds()).
//            Condition B only requires outsideBorders (culture > 0 is guaranteed by
//            the iteration source).
// ---------------------------------------------------------------------------
namespace {

struct CandidateContext
{
	CvUnitAI*       unit;
	CvPlot*         plot;
	FeatureTypes    feature;
	PlayerTypes     plotOwner;
	PlayerTypes     player;
	bool            bLeaveForests;
};

struct CandidateBest
{
	int        yieldScore;
	int        timeScore;
	BuildTypes build;
	int        qualified;
};

bool considerCandidate(const CandidateContext& ctx,
                       const CvImprovementInfo& kImpr, ImprovementTypes eImpr,
                       BuildTypes eBuild, int iYieldSum, bool bCultureBranch,
                       const WorkerScoringWeights& weights,
                       CandidateBest& best)
{
	const CvBuildInfo& kBuild = GC.getBuildInfo(eBuild);

	// Filter A: leave-forests option blocks builds that would remove a feature.
	if (ctx.bLeaveForests && ctx.feature != NO_FEATURE && kBuild.isFeatureRemove(ctx.feature))
	{
		return false;
	}

	// Filter B: ownership / outside-borders eligibility.
	if (ctx.plotOwner != ctx.player)
	{
		if (bCultureBranch)
		{
			// In culture branch, getCulture() > 0 is guaranteed by the iteration source.
			if (!kImpr.isOutsideBorders()) return false;
		}
		else
		{
			if (!(kImpr.getFlatCommerce(COMMERCE_CULTURE, CASC_SCOPE_PLOT) > 0 && kImpr.isOutsideBorders())) return false;
		}
	}

	// Filter D: per-unit can-build check.
	if (!ctx.unit->canBuild(ctx.plot, eBuild)) return false;

	++best.qualified;

	const int iTimeScore = weights.timeScoreNumerator / (kBuild.getTime() + 1);

	if (gPlayerLogLevel >= 3)
	{
		logBuildEvaluation(3, "  [WAI/build/cand] build=%s impr=%s%s yield=%d time=%d timeScore=%d",
			kBuild.getType(), kImpr.getType(),
			bCultureBranch ? " (culture)" : "",
			iYieldSum, kBuild.getTime(), iTimeScore);
		eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_BUILD_CAND, 3)
			.addI(WAIF_build, (int)eBuild).addI(WAIF_impr, (int)eImpr).addI(WAIF_culture, bCultureBranch ? 1 : 0)
			.addI(WAIF_yield, iYieldSum).addI(WAIF_time, kBuild.getTime()).addI(WAIF_timeScore, iTimeScore));
	}

	// Primary: improvement yield change on this plot. Tiebreaker: time score (faster wins).
	if (iYieldSum > best.yieldScore
	|| (iYieldSum == best.yieldScore && iTimeScore > best.timeScore))
	{
		best.yieldScore = iYieldSum;
		best.timeScore  = iTimeScore;
		best.build      = eBuild;
		return true;
	}
	return true;
}

// Sum of improvement yield change across all yield types on this plot.
// Yield depends only on the improvement, not on the build that creates it, so
// this is hoisted out of the per-build inner loop in the bonus-trading branch.
int computeYieldSum(CvPlot* plot, ImprovementTypes eImpr, PlayerTypes ePlayer)
{
	AI_LOOP_TRACE(-1, -1);
	int iYieldSum = 0;
	for (int iK = 0; iK < NUM_YIELD_TYPES; iK++)
	{
		aiLoopTrace.pass();
		iYieldSum += plot->calculateImprovementYieldChange(eImpr, (YieldTypes)iK);
	}
	return iYieldSum;
}

} // namespace

// ---------------------------------------------------------------------------
// CvWorkerAI::pushBuildMission -- shared mission-push tail for the two planners.
//
// Both improveBonus and improveCity decide their best plot + build + mission
// type by different rules, then run the identical sequence: AI_betterPlotBuild
// substitution, [<section>/mission] log, atPlot fast-path, moves guard, push
// the move + build pair, log success or pushFailed. Extracted here so the
// two callers don't drift.
//
// `section` is the log-tag prefix -- "WAI" for the bonus planner (emits
// [WAI/mission] / [WAI/end]) and "WAI/city" for the city planner (emits
// [WAI/city/mission] / [WAI/city/end]). The bonus planner keeps its own
// [WAI/end] result=noTarget and result=route exits inline because they
// happen *before* eMission is decided.
//
// Returns true if a mission was pushed onto the unit's group.
// ---------------------------------------------------------------------------
bool CvWorkerAI::pushBuildMission(CvUnitAI* unit, CvPlot* pBestPlot, BuildTypes eBestBuild,
                                  MissionTypes eMission, int iBestValue, const char* section)
{
	AI_LOOP_TRACE(-1, -1);
	FAssertMsg(unit != NULL && pBestPlot != NULL, "pushBuildMission requires unit+plot");
	FAssertMsg(eBestBuild != NO_BUILD, "pushBuildMission requires a build");
	FAssertMsg(eBestBuild < GC.getNumBuildInfos(), "BestBuild is assigned a corrupt value");

	// AI_betterPlotBuild can substitute the chosen improvement build with a
	// route build (typically BUILD_TRAIL) so the worker lays the road first.
	// Log both the originally chosen and the substituted build so the analyst
	// sees both the planner's decision and the mission's actual payload.
	const BuildTypes eChosenBuild = eBestBuild;
	eBestBuild = unit->AI_betterPlotBuild(pBestPlot, eBestBuild);
	const bool bSubstituted = (eBestBuild != eChosenBuild);
	const bool bAtBestPlot  = unit->atPlot(pBestPlot);

	if (gPlayerLogLevel >= 2)
	{
		const char* missionName = bAtBestPlot ? "BUILD_HERE"
			: (eMission == MISSION_ROUTE_TO ? "ROUTE_TO" : "MOVE_TO");
		if (bSubstituted)
		{
			logBuildEvaluation(2, "[%s/mission] at=(%d,%d) chosen=%s actual=%s mission=%s value=%d",
				section,
				pBestPlot->getX(), pBestPlot->getY(),
				GC.getBuildInfo(eChosenBuild).getType(),
				GC.getBuildInfo(eBestBuild).getType(),
				missionName, iBestValue);
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_MISSION_BUILD_SUBST, 2)
				.addI(WAIF_x, pBestPlot->getX()).addI(WAIF_y, pBestPlot->getY())
				.addI(WAIF_chosen_build, (int)eChosenBuild).addI(WAIF_actual_build, (int)eBestBuild)
				.addI(WAIF_value, iBestValue));
		}
		else
		{
			logBuildEvaluation(2, "[%s/mission] at=(%d,%d) build=%s mission=%s value=%d",
				section,
				pBestPlot->getX(), pBestPlot->getY(),
				GC.getBuildInfo(eBestBuild).getType(),
				missionName, iBestValue);
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_MISSION_BUILD, 2)
				.addI(WAIF_x, pBestPlot->getX()).addI(WAIF_y, pBestPlot->getY())
				.addI(WAIF_build, (int)eBestBuild).addI(WAIF_value, iBestValue));
		}
	}

	// Fast path: unit already standing on the chosen plot. BTS rejects
	// pushMissionInternal(MISSION_MOVE_TO|ROUTE_TO, ...) when from == to;
	// without this guard those cases surface as result=pushFailed even
	// though the plan was sound.
	if (bAtBestPlot)
	{
		unit->getGroup()->pushMission(MISSION_BUILD, eBestBuild, -1, 0,
			false, false, MISSIONAI_BUILD, pBestPlot);

		if (gPlayerLogLevel >= 1)
		{
			if (bSubstituted)
			{
				logBuildEvaluation(1, "[%s/end] unit=%d result=build at=(%d,%d) chosen=%s actual=%s value=%d (atPlot)",
					section, unit->getID(), pBestPlot->getX(), pBestPlot->getY(),
					GC.getBuildInfo(eChosenBuild).getType(),
					GC.getBuildInfo(eBestBuild).getType(), iBestValue);
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_END_BUILD_ATPLOT_SUBST, 1)
					.addI(WAIF_unit, unit->getID())
					.addI(WAIF_x, pBestPlot->getX()).addI(WAIF_y, pBestPlot->getY())
					.addI(WAIF_chosen_build, (int)eChosenBuild).addI(WAIF_actual_build, (int)eBestBuild)
					.addI(WAIF_value, iBestValue));
			}
			else
			{
				logBuildEvaluation(1, "[%s/end] unit=%d result=build at=(%d,%d) build=%s value=%d (atPlot)",
					section, unit->getID(), pBestPlot->getX(), pBestPlot->getY(),
					GC.getBuildInfo(eBestBuild).getType(), iBestValue);
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_END_BUILD_ATPLOT, 1)
					.addI(WAIF_unit, unit->getID())
					.addI(WAIF_x, pBestPlot->getX()).addI(WAIF_y, pBestPlot->getY())
					.addI(WAIF_build, (int)eBestBuild).addI(WAIF_value, iBestValue));
			}
		}
		return true;
	}

	// Moves guard: BTS validates the first step at push time and rejects
	// when no move is possible. Converts what would otherwise surface as a
	// noisy pushFailed into a clean noMoves exit.
	if (!unit->canMove())
	{
		if (gPlayerLogLevel >= 1)
			logBuildEvaluation(1, "[%s/end] unit=%d result=noMoves at=(%d,%d) target=(%d,%d) mission=%s",
				section, unit->getID(), unit->getX(), unit->getY(),
				pBestPlot->getX(), pBestPlot->getY(),
				eMission == MISSION_ROUTE_TO ? "ROUTE_TO" : "MOVE_TO");
		return false;
	}

	if (unit->getGroup()->pushMissionInternal(eMission, pBestPlot->getX(), pBestPlot->getY(),
		unit->isHuman() ? 0 : MOVE_WITH_CAUTION, false, false, MISSIONAI_BUILD, pBestPlot))
	{
		unit->getGroup()->pushMission(MISSION_BUILD, eBestBuild, -1, 0,
			(unit->getGroup()->getLengthMissionQueue() > 0), false, MISSIONAI_BUILD, pBestPlot);

		if (gPlayerLogLevel >= 1)
		{
			if (bSubstituted)
			{
				logBuildEvaluation(1, "[%s/end] unit=%d result=build at=(%d,%d) chosen=%s actual=%s value=%d",
					section, unit->getID(), pBestPlot->getX(), pBestPlot->getY(),
					GC.getBuildInfo(eChosenBuild).getType(),
					GC.getBuildInfo(eBestBuild).getType(), iBestValue);
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_END_BUILD_SUBST, 1)
					.addI(WAIF_unit, unit->getID())
					.addI(WAIF_x, pBestPlot->getX()).addI(WAIF_y, pBestPlot->getY())
					.addI(WAIF_chosen_build, (int)eChosenBuild).addI(WAIF_actual_build, (int)eBestBuild)
					.addI(WAIF_value, iBestValue));
			}
			else
			{
				logBuildEvaluation(1, "[%s/end] unit=%d result=build at=(%d,%d) build=%s value=%d",
					section, unit->getID(), pBestPlot->getX(), pBestPlot->getY(),
					GC.getBuildInfo(eBestBuild).getType(), iBestValue);
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_END_BUILD, 1)
					.addI(WAIF_unit, unit->getID())
					.addI(WAIF_x, pBestPlot->getX()).addI(WAIF_y, pBestPlot->getY())
					.addI(WAIF_build, (int)eBestBuild).addI(WAIF_value, iBestValue));
			}
		}
		return true;
	}

	// pushMissionInternal returned false: typically busy with a prior mission,
	// or path now invalid (enemy revealed, etc.). Log enough context to
	// diagnose without re-running the game.
	if (gPlayerLogLevel >= 1)
		logBuildEvaluation(1, "[%s/end] unit=%d result=pushFailed from=(%d,%d) to=(%d,%d) mission=%s moves=%d isBusy=%d",
			section, unit->getID(),
			unit->getX(), unit->getY(),
			pBestPlot->getX(), pBestPlot->getY(),
			eMission == MISSION_ROUTE_TO ? "ROUTE_TO" : "MOVE_TO",
			unit->getMoves(),
			unit->getGroup()->isBusy() ? 1 : 0);
	return false;
}

// ---------------------------------------------------------------------------
// CvWorkerAI::improveBonus
//
// Unified worker bonus-improvement planner. Successor to the legacy CvUnitAI::
// AI_improveBonus and the deleted CvWorkerService::ImproveBonus experiment.
//
// Returns true if a mission was pushed onto the unit's group.
//
// Log taxonomy is documented in CvWorkerAI.h above the class declaration;
// each [WAI/*] tag below corresponds to a section explained there.
// ---------------------------------------------------------------------------
bool CvWorkerAI::improveBonus(CvUnitAI* unit, int allowedMovementTurns)
{
	AI_LOOP_TRACE(-1, -1);
	PROFILE_FUNC();

	// --- One-time setup: pull invariants we'll reuse across all candidate plots ---
	int iMaxDistFromBorder = -1;
	if (unit->getGroup()->getNumUnits() > 1 && unit->getGroup()->canDefend())
	{
		iMaxDistFromBorder = GC.getAI_WORKER_MAX_DISTANCE_FROM_CITY_OUT_BORDERS();
	}
	const int iBasePathFlags = MOVE_SAFE_TERRITORY | MOVE_AVOID_ENEMY_UNITS
		| (unit->isHuman() ? MOVE_OUR_TERRITORY : MOVE_IGNORE_DANGER | MOVE_RECONSIDER_ON_LEAVING_OWNED);
	const ImprovementTypes eRuins = GC.getIMPROVEMENT_CITY_RUINS();
	const PlayerTypes ePlayer    = unit->getOwner();
	const CvPlayerAI& kOwner     = GET_PLAYER(ePlayer);
	const bool bLeaveForests     = kOwner.isOption(PLAYEROPTION_LEAVE_FORESTS);
	const bool bSafeAutomation   = kOwner.isOption(PLAYEROPTION_SAFE_AUTOMATION);
	const bool bCanRoute         = unit->canBuildRoute();
	const int  iGameTurn         = GC.getGame().getGameTurn();
	const UnitTypes eUnitType    = unit->getUnitType();
	const WorkerScoringWeights& W = m_weights;

	int iPathTurns = 0;
	int iBestValue = 0;
	bool bBestBuildIsRoute = false;
	BuildTypes eBestBuild = NO_BUILD;
	CvPlot* pBestPlot = NULL;

	const int iSearchRange = (allowedMovementTurns > 0)
		? unit->AI_searchRange(allowedMovementTurns)
		: -1;

	if (gPlayerLogLevel >= 1)
	{
		logBuildEvaluation(1, "[WAI/begin] owner=%d unit=%d at=(%d,%d) allowedTurns=%d searchRange=%d canRoute=%d",
			(int)ePlayer, unit->getID(), unit->getX(), unit->getY(),
			allowedMovementTurns, iSearchRange, bCanRoute ? 1 : 0);
	}
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_BEGIN, 1)
		.addI(WAIF_owner, (int)ePlayer).addI(WAIF_unit, unit->getID())
		.addI(WAIF_x, unit->getX()).addI(WAIF_y, unit->getY())
		.addI(WAIF_allowedTurns, allowedMovementTurns).addI(WAIF_searchRange, iSearchRange)
		.addI(WAIF_canRoute, bCanRoute ? 1 : 0));

	// Populate plotSet upfront and iterate directly. The legacy code scanned
	// numPlots() and lazy-populated the set on first match, paying for the
	// hash lookup against every plot in the world (~40k on a big map).
	CvReachablePlotSet plotSet(unit->getGroup(), iBasePathFlags, iSearchRange, true,
	                           iMaxDistFromBorder == -1 ? -1 : iMaxDistFromBorder / 2 + 1);
	plotSet.Populate(MAX_INT);

	if (plotSet.begin() == plotSet.end() && gPlayerLogLevel >= 1)
	{
		logBuildEvaluation(1, "[WAI/plotset-empty] no reachable plots for unit=%d", unit->getID());
		eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_PLOTSET_EMPTY, 1)
			.addI(WAIF_unit, unit->getID()));
	}

	// =======================================================================
	// Outer loop: iterate every reachable plot, score it as an improve-bonus target.
	// =======================================================================
	for (CvReachablePlotSet::const_iterator itr = plotSet.begin(); itr != plotSet.end(); ++itr)
	{
		aiLoopTrace.pass();
		CvPlot* pLoopPlot = itr.plot();
		const int iPlotIdx = GC.getMap().plotNum(pLoopPlot->getX(), pLoopPlot->getY());

		PROFILE("CvWorkerAI::improveBonus.ConsiderPlot");

		// --- Cached outer-rejection short-circuit ---
		// If this (plot, unitType) was already rejected at the outer filter earlier
		// this turn for a STABLE reason, skip the work and the spammy level-2 log
		// line. This is the optimization that makes the cascade pattern
		// (improveBonus(2) -> improveBonus(4) -> improveBonus(-1)) cheap when no
		// candidate is viable: only the first call does the work; the next two
		// only log at level 3.
		const OuterRejectReason eCachedReject = lookupOuterReject(iPlotIdx, eUnitType);
		if (eCachedReject != REJECT_NONE)
		{
			if (gPlayerLogLevel >= 3)
				logBuildEvaluation(3, "[WAI/plot/skip] at=(%d,%d) reason=%s (cached)",
					pLoopPlot->getX(), pLoopPlot->getY(),
					outerRejectReasonName(eCachedReject));
			{
				int iCachedEvId;
				switch (eCachedReject)
				{
				case REJECT_OWNERSHIP:        iCachedEvId = WAI_PLOT_SKIP_CACHED_OWNERSHIP;    break;
				case REJECT_PLOT_INVALID:     iCachedEvId = WAI_PLOT_SKIP_CACHED_PLOTINVALID;  break;
				case REJECT_AREA_MISMATCH:    iCachedEvId = WAI_PLOT_SKIP_CACHED_AREAMISMATCH; break;
				case REJECT_NO_BONUS:         iCachedEvId = WAI_PLOT_SKIP_CACHED_NOBONUS;      break;
				case REJECT_NOT_CLOSE_ENOUGH: iCachedEvId = WAI_PLOT_SKIP_CACHED_NOTCLOSE;     break;
				default:                      iCachedEvId = WAI_PLOT_SKIP_CACHED_OWNERSHIP;    break;
				}
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, iCachedEvId, 3)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
			}
			continue;
		}

		const PlayerTypes ePlotOwner = pLoopPlot->getOwner();

		// --- [WAI/plot/skip] outer filters: ownership/visibility/area ---
		const bool bOwnerOK = (ePlotOwner == ePlayer)
			|| (ePlotOwner == NO_PLAYER && pLoopPlot->isRevealed(unit->getTeam(), false));
		if (!bOwnerOK)
		{
			markOuterRejected(iPlotIdx, eUnitType, REJECT_OWNERSHIP);
			if (gPlayerLogLevel >= 2)
				logBuildEvaluation(2, "[WAI/plot/skip] at=(%d,%d) reason=ownership owner=%d",
					pLoopPlot->getX(), pLoopPlot->getY(), (int)ePlotOwner);
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_PLOT_SKIP_OWNERSHIP, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
				.addI(WAIF_owner_skip, (int)ePlotOwner));
			continue;
		}
		if (!unit->AI_plotValid(pLoopPlot))
		{
			markOuterRejected(iPlotIdx, eUnitType, REJECT_PLOT_INVALID);
			if (gPlayerLogLevel >= 2)
				logBuildEvaluation(2, "[WAI/plot/skip] at=(%d,%d) reason=plotInvalid",
					pLoopPlot->getX(), pLoopPlot->getY());
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_PLOT_SKIP_PLOTINVALID, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
			continue;
		}
		const bool bSameArea = (pLoopPlot->area() == unit->area())
			|| (DOMAIN_SEA == unit->getDomainType() && pLoopPlot->isWater() && unit->plot()->isAdjacentToArea(pLoopPlot->area()));
		if (!bSameArea)
		{
			markOuterRejected(iPlotIdx, eUnitType, REJECT_AREA_MISMATCH);
			if (gPlayerLogLevel >= 2)
				logBuildEvaluation(2, "[WAI/plot/skip] at=(%d,%d) reason=areaMismatch",
					pLoopPlot->getX(), pLoopPlot->getY());
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_PLOT_SKIP_AREAMISMATCH, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
			continue;
		}

		const BonusTypes eNonObsoleteBonus = pLoopPlot->getNonObsoleteBonusType(unit->getTeam());
		if (eNonObsoleteBonus == NO_BONUS)
		{
			markOuterRejected(iPlotIdx, eUnitType, REJECT_NO_BONUS);
			// Plots without a non-obsolete bonus aren't this planner's concern -- they're
			// the city-improvement planner's domain. Logging this at level 3 only since
			// most reachable plots fall here.
			if (gPlayerLogLevel >= 3)
				logBuildEvaluation(3, "[WAI/plot/skip] at=(%d,%d) reason=noBonus",
					pLoopPlot->getX(), pLoopPlot->getY());
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_PLOT_SKIP_NOBONUS, 3)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
			continue;
		}

		// --- [WAI/plot/close] Super Forts close-enough check (non-owned plots only) ---
		bool bCloseEnough = false;
		if (ePlotOwner == ePlayer)
		{
			bCloseEnough = true;
		}
		else if (!unit->isHuman() || !kOwner.hasBonus(eNonObsoleteBonus))
		{
			// Automated human workers won't reach outside borders for bonuses they already own.
			PROFILE("CvWorkerAI::improveBonus.CheckConnectivity");

			const CvCity* pNearestCity = GC.getMap().findCity(
				pLoopPlot->getX(), pLoopPlot->getY(), ePlayer, NO_TEAM, false);

			if (pNearestCity != NULL
			&& plotDistance(pLoopPlot->getX(), pLoopPlot->getY(),
			                pNearestCity->getX(), pNearestCity->getY())
			   * (kOwner.hasBonus(eNonObsoleteBonus) ? 2 : 1) <= iMaxDistFromBorder
			&& unit->generatePath(pLoopPlot, 0, true, &iPathTurns, iMaxDistFromBorder / 2))
			{
				bCloseEnough = true;
			}

			if (gPlayerLogLevel >= 3)
			{
				logBuildEvaluation(3, "[WAI/plot/close] at=(%d,%d) bonus=%s closeEnough=%d",
					pLoopPlot->getX(), pLoopPlot->getY(),
					GC.getBonusInfo(eNonObsoleteBonus).getType(), bCloseEnough ? 1 : 0);
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_PLOT_CLOSE, 3)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
					.addI(WAIF_bonus, (int)eNonObsoleteBonus).addI(WAIF_closeEnough, bCloseEnough ? 1 : 0));
			}
		}

		if (!bCloseEnough)
		{
			markOuterRejected(iPlotIdx, eUnitType, REJECT_NOT_CLOSE_ENOUGH);
			if (gPlayerLogLevel >= 2)
				logBuildEvaluation(2, "[WAI/plot/skip] at=(%d,%d) reason=notCloseEnough",
					pLoopPlot->getX(), pLoopPlot->getY());
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_PLOT_SKIP_NOTCLOSEENOUGH, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
			continue;
		}

		// --- [WAI/plot/access] accessibility gate ---
		// bIsConnected is only needed when no working city and we can't route.
		// Defer the isConnectedToCapital() walk until first use.
		const bool bHasWorkingCity = pLoopPlot->getWorkingCity() != NULL;
		bool bIsConnectedKnown = false;
		bool bIsConnected = false;

		bool bAccessible;
		if (bHasWorkingCity || bCanRoute)
		{
			bAccessible = true;
		}
		else
		{
			bIsConnected = pLoopPlot->isConnectedToCapital(ePlayer);
			bIsConnectedKnown = true;
			bAccessible = bIsConnected;
		}

		if (!bAccessible || pLoopPlot->isVisibleEnemyUnit(unit))
		{
			if (gPlayerLogLevel >= 2)
				logBuildEvaluation(2, "[WAI/plot/skip] at=(%d,%d) reason=%s",
					pLoopPlot->getX(), pLoopPlot->getY(),
					!bAccessible ? "inaccessible" : "visibleEnemy");
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER,
				!bAccessible ? WAI_PLOT_SKIP_INACCESSIBLE : WAI_PLOT_SKIP_VISIBLEENEMY, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
			continue;
		}

		PROFILE("CvWorkerAI::improveBonus.CheckImprovement");

		// --- bDoImprove decision: is the plot's current improvement (if any) replaceable? ---
		const bool bCityRadius = pLoopPlot->isCityRadius();
		const ImprovementTypes eImprovement = pLoopPlot->getImprovementType();
		bool bDoImprove = false;

		if (eImprovement == NO_IMPROVEMENT)
		{
			bDoImprove = true;
		}
		else if (bCityRadius && (GC.getImprovementInfo(eImprovement).hasCharacteristic(CLS_CHARACTERISTIC_ACTS_AS_CITY)
		         || GC.getImprovementInfo(eImprovement).isImprovementBonusTrade(eNonObsoleteBonus)))
		{
			// Super Forts: re-evaluate whether a fort should remain on a city-radius plot
			// vs a bonus-trading improvement.
			bDoImprove = true;
		}

		if (!bDoImprove)
		{
			bDoImprove = (eImprovement == eRuins);
		}
		else if (bSafeAutomation && eImprovement != NO_IMPROVEMENT && eImprovement != eRuins)
		{
			// PLAYEROPTION_SAFE_AUTOMATION: don't replace existing non-ruin improvements.
			bDoImprove = false;
		}

		const FeatureTypes eFeature = pLoopPlot->getFeatureType();
		BuildTypes eBestTempBuild = NO_BUILD;

		// =================================================================
		// [WAI/build/...] Inner build pick: cache lookup or sparse iteration.
		// =================================================================
		if (bDoImprove)
		{
			PROFILE("CvWorkerAI::improveBonus.CheckBuild");

			CandidateBest best;
			best.yieldScore = INT_MIN;
			best.timeScore  = 0;
			best.build      = NO_BUILD;
			best.qualified  = 0;

			const BonusEval* pCached = lookup(iPlotIdx, eUnitType, iGameTurn, eNonObsoleteBonus);
			bool bFromCache = false;

			if (pCached != NULL)
			{
				eBestTempBuild  = pCached->bestBuild;
				best.yieldScore = (pCached->qualified > 0) ? pCached->score : INT_MIN;
				best.qualified  = pCached->qualified;
				best.build      = pCached->bestBuild;
				bFromCache      = true;

				if (gPlayerLogLevel >= 2)
				{
					logBuildEvaluation(2, "[WAI/build/hit] at=(%d,%d) bonus=%s -> %s qualified=%d yield=%d",
						pLoopPlot->getX(), pLoopPlot->getY(),
						GC.getBonusInfo(eNonObsoleteBonus).getType(),
						eBestTempBuild == NO_BUILD ? "NO_BUILD" : GC.getBuildInfo(eBestTempBuild).getType(),
						best.qualified, best.qualified ? best.yieldScore : 0);
					eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_BUILD_HIT, 2)
						.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
						.addI(WAIF_bonus, (int)eNonObsoleteBonus)
						.addI(WAIF_build, (int)eBestTempBuild)  // NO_BUILD (-1) when no winner
						.addI(WAIF_qualified, best.qualified)
						.addI(WAIF_yield, best.qualified ? best.yieldScore : 0));
				}
			}
			else
			{
				// Build the context once -- the helper reuses these across all candidates.
				CandidateContext ctx;
				ctx.unit          = unit;
				ctx.plot          = pLoopPlot;
				ctx.feature       = eFeature;
				ctx.plotOwner     = ePlotOwner;
				ctx.player        = ePlayer;
				ctx.bLeaveForests = bLeaveForests;

				// --- Branch 1: builds whose improvement trades this bonus. ---
				// yieldSum is computed once per improvement and shared across all
				// builds that produce that improvement.
				const CvBonusInfo& kBonus = GC.getBonusInfo(eNonObsoleteBonus);
				foreach_(const ImprovementTypes eImpr, kBonus.getProvidedByImprovementTypes())
				{
					aiLoopTrace.pass();
					const CvImprovementInfo& kImpr = GC.getImprovementInfo(eImpr);
					const int iYieldSum = computeYieldSum(pLoopPlot, eImpr, ePlayer);

					foreach_(const BuildTypes eBuild, kImpr.getBuildTypes())
					{
						aiLoopTrace.pass();
						considerCandidate(ctx, kImpr, eImpr, eBuild, iYieldSum,
							/*bCultureBranch=*/false, W, best);
					}
				}

				// --- Branch 2: culture-extending builds outside city radius. ---
				// Skip those that also trade this bonus -- they were scored in branch 1.
				if (!bCityRadius)
				{
					foreach_(const BuildTypes eBuild, BuildsRepo::get().cultureBuilds())
					{
						aiLoopTrace.pass();
						const ImprovementTypes eImpr =
							(ImprovementTypes)GC.getBuildInfo(eBuild).getImprovement();
						const CvImprovementInfo& kImpr = GC.getImprovementInfo(eImpr);

						if (kImpr.isImprovementBonusTrade(eNonObsoleteBonus)) continue;

						// Each culture build may have its own improvement, so yieldSum is
						// per-build here. Negligible cost since the culture list is small.
						const int iYieldSum = computeYieldSum(pLoopPlot, eImpr, ePlayer);

						considerCandidate(ctx, kImpr, eImpr, eBuild, iYieldSum,
							/*bCultureBranch=*/true, W, best);
					}
				}

				eBestTempBuild = best.build;

				// Record into the cache: store yieldSum as the score field.
				BonusEval eval;
				eval.turnComputed = iGameTurn;
				eval.bonus        = eNonObsoleteBonus;
				eval.bestBuild    = eBestTempBuild;
				eval.score        = (eBestTempBuild == NO_BUILD) ? 0 : best.yieldScore;
				eval.qualified    = best.qualified;
				record(iPlotIdx, eUnitType, eval);

				if (gPlayerLogLevel >= 2 && best.qualified > 0)
				{
					logBuildEvaluation(2, "[WAI/build/winner] at=(%d,%d) bonus=%s -> %s qualified=%d yield=%d time=%d",
						pLoopPlot->getX(), pLoopPlot->getY(),
						GC.getBonusInfo(eNonObsoleteBonus).getType(),
						eBestTempBuild == NO_BUILD ? "NO_BUILD" : GC.getBuildInfo(eBestTempBuild).getType(),
						best.qualified, best.yieldScore, best.timeScore);
					eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_BUILD_WINNER, 2)
						.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
						.addI(WAIF_bonus, (int)eNonObsoleteBonus)
						.addI(WAIF_build, (int)eBestTempBuild)
						.addI(WAIF_qualified, best.qualified)
						.addI(WAIF_yield, best.yieldScore).addI(WAIF_timeScore, best.timeScore));
				}
				else if (gPlayerLogLevel >= 3)
				{
					logBuildEvaluation(3, "[WAI/build/winner] at=(%d,%d) bonus=%s -> NO_BUILD",
						pLoopPlot->getX(), pLoopPlot->getY(),
						GC.getBonusInfo(eNonObsoleteBonus).getType());
					eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_BUILD_WINNER_NOBUILD, 3)
						.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
						.addI(WAIF_bonus, (int)eNonObsoleteBonus));
				}
			}

			(void)bFromCache; // referenced only by the [WAI/build/hit] log above
		}
		if (eBestTempBuild == NO_BUILD)
		{
			bDoImprove = false;
		}
		// Super Forts: if not building an improvement and we don't own the plot, skip
		// route building too -- we shouldn't route into someone else's land.
		if (!bDoImprove && ePlotOwner != ePlayer)
		{
			continue;
		}

		if (eBestTempBuild == NO_BUILD && !(bCanRoute && !bHasWorkingCity))
		{
			continue;
		}

		// Route fallback uses bIsConnected; compute lazily if not already known.
		if (eBestTempBuild == NO_BUILD && bCanRoute)
		{
			if (!bIsConnectedKnown)
			{
				bIsConnected = pLoopPlot->isConnectedToCapital(ePlayer);
				bIsConnectedKnown = true;
			}
			if (bIsConnected)
			{
				// Already connected and no improvement to build here -- nothing to do.
				continue;
			}
		}

		PROFILE("CvWorkerAI::improveBonus.Evaluate");

		// --- [WAI/score] per-plot scoring after inner pick ---
		int iValue = kOwner.AI_bonusVal(eNonObsoleteBonus);
		const int iValueInitial = iValue;
		int iValueYields = 0;
		int iValueDefense = 0;
		int iValueCounter = 0;

		if (bDoImprove)
		{
			// CSE the build info / improvement info we'll touch repeatedly here.
			const CvBuildInfo&       kBestBuild = GC.getBuildInfo(eBestTempBuild);
			const ImprovementTypes   eImprovementX = kBestBuild.getImprovement();
			FAssert(eImprovementX != NO_IMPROVEMENT);
			const CvImprovementInfo& kImprovementX = GC.getImprovementInfo(eImprovementX);

			// Yield contribution (city-radius only).
			if (bCityRadius)
			{
				for (int iK = 0; iK < NUM_YIELD_TYPES; iK++)
				{
					aiLoopTrace.pass();
					iValueYields += W.improvementYieldInCityRadius
						* pLoopPlot->calculateImprovementYieldChange(eImprovementX, (YieldTypes)iK);
					iValueYields += W.natureYieldInCityRadius
						* pLoopPlot->calculateNatureYield((YieldTypes)iK, eFeature == NO_FEATURE ? true : kBestBuild.isFeatureRemove(eFeature));
				}
				iValue += iValueYields;
			}

			// Defense contribution (fort-likes only).
			if (kImprovementX.hasCharacteristic(CLS_CHARACTERISTIC_ACTS_AS_CITY))
			{
				const int iDefenseRaw = kImprovementX.getDefense(DEFENSE_AIR, CASC_SCOPE_PLOT) / 100
				                      + kImprovementX.getDefense(DEFENSE_AMOUNT, CASC_SCOPE_PLOT);
				iValueDefense = iDefenseRaw / W.defenseDivisor;
				if (kImprovementX.hasCharacteristic(CLS_CHARACTERISTIC_ZONE_OF_CONTROL)) iValueDefense += W.zocSourceBonus;

				if (!bCityRadius)
				{
					iValue += iValueDefense;
					iValue += kImprovementX.getFlatCommerce(COMMERCE_CULTURE, CASC_SCOPE_PLOT) / 100;
				}
				else if (pLoopPlot->getWorkingCity() != NULL)
				{
					// Priority to replace with fort scales with city threat.
					int iThreat = iValueDefense * pLoopPlot->getWorkingCity()->AI_cityThreat() / 100;
					iValue += iThreat;
					iValueDefense = iThreat; // for logging
				}
			}

			// Penalty for replacing an existing improvement: subtract its current value.
			if (pLoopPlot->getImprovementType() != NO_IMPROVEMENT)
			{
				iValueCounter = pLoopPlot->getImprovementCurrentValue();
				if (iValueCounter == 0)
				{
					// Lazy init for plots that predate the current-value field. This is
					// a side-effect mutation; consider moving to setImprovementType().
					pLoopPlot->setImprovementCurrentValue();
					iValueCounter = pLoopPlot->getImprovementCurrentValue();
				}
				iValue -= iValueCounter;
			}
			if (iValue <= 0)
			{
				bDoImprove = false;
			}
		}

		// Hoist these out of the bDoImprove block so we can log them even when
		// bDoImprove was set to false earlier (negative-total case).
		int iAiObjective = 0;
		bool bNoTradeable = false;
		if (bDoImprove)
		{
			iAiObjective = std::max(0, W.aiObjectiveScale * GC.getBonusInfo(eNonObsoleteBonus).getAIObjective());
			iValue += iAiObjective;

			bNoTradeable = (kOwner.getNumTradeableBonuses(eNonObsoleteBonus) == 0);
			if (bNoTradeable)
			{
				iValue *= W.noTradeableBonusMultiplier;
			}
		}

		// --- [WAI/dedup] iMaxWorkers vs AI_plotTargetMissionAIs ---
		// CvPlayerAI maintains m_missionTargetCache for MISSIONAI_BUILD lookups so
		// this is amortized O(1) on the player side after the first call per turn.
		int iMaxWorkers = 1;
		if (eBestTempBuild != NO_BUILD && GC.getBuildInfo(eBestTempBuild).getTime() > 0)
		{
			iMaxWorkers = unit->AI_calculatePlotWorkersNeeded(pLoopPlot, eBestTempBuild);
		}

		const int iOtherBuilders = kOwner.AI_plotTargetMissionAIs(
			pLoopPlot, MISSIONAI_BUILD, unit->getGroup());
		if (iOtherBuilders >= iMaxWorkers)
		{
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_DEDUP_MAXWORKERS, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
				.addI(WAIF_others, iOtherBuilders).addI(WAIF_max, iMaxWorkers));
			continue;
		}

		// The atPlot flag is cached here so the [WAI/score] line can advertise
		// whether the atPlot multiplier will fire downstream.
		const bool bAtPlot = unit->atPlot(pLoopPlot);

		// Travel time only ever divides a plot's value, so the plot is scored first and a path is searched only
		// where it can still beat the best plot so far, and only as far as it could still win.
		// A plot's final value is iValueBeforeTravel / (path turns + 1) * iFinalMultiplier.
		int iValueBeforeTravel = 0;
		int iFinalMultiplier = 1;
		if (bDoImprove)
		{
			iValueBeforeTravel = iValue * W.bonusValueMultiplier * (bAtPlot ? W.atPlotBonus : 1);
			iFinalMultiplier = bCityRadius ? W.cityRadiusBonus : 1;
		}
		else if (bCanRoute && !bIsConnected && eImprovement != NO_IMPROVEMENT
		&& GC.getImprovementInfo(eImprovement).isImprovementBonusTrade(eNonObsoleteBonus))
		{
			// Route-fallback: the existing improvement trades the bonus, but the plot isn't connected.
			iValueBeforeTravel = iValue * W.bonusValueMultiplier;
		}
		const int iMaxTurnsToWin = iValueBeforeTravel / (iBestValue / iFinalMultiplier + 1) - 1;
		if (iMaxTurnsToWin < 0)
		{
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_PLOT_SKIP_CANNOTWIN, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
				.addI(WAIF_total, iValue).addI(WAIF_value, iBestValue));
			continue;
		}

		// MOVE_IGNORE_DANGER lets the worker find a target before getting spooked;
		// it can request an escort once a target is chosen.
		if (!unit->generatePath(pLoopPlot, iBasePathFlags, true, &iPathTurns, iMaxTurnsToWin))
		{
			if (gPlayerLogLevel >= 3)
				logBuildEvaluation(3, "[WAI/plot/skip] at=(%d,%d) reason=noPath",
					pLoopPlot->getX(), pLoopPlot->getY());
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_PLOT_SKIP_NOPATH, 3)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
			continue;
		}

		if (eBestTempBuild != NO_BUILD && GC.getBuildInfo(eBestTempBuild).getTime() > 0
		&& unit->getPathMovementRemaining() == 0)
		{
			iMaxWorkers = std::min((iMaxWorkers + 1) / 2,
			                       1 + kOwner.AI_baseBonusVal(eNonObsoleteBonus) / 20);
		}
		const bool bDedupOK = iOtherBuilders < iMaxWorkers;
		const bool bBuildtimeOK = !bDoImprove
			|| pLoopPlot->getBuildTurnsLeft(eBestTempBuild, 0, 0) > 2 * iPathTurns - 1;

		if (gPlayerLogLevel >= 2)
		{
			// total = (base + yield + def - counter + aiObj) * (noTrade ? 2 : 1)
			// final value (compared against best) = total * bonusValueMultiplier
			//      * (atPlot ? atPlotBonus : 1) / (path + 1) * (cityRad ? cityRadiusBonus : 1)
			// The flags here let an analyst recompute the final value from this line alone.
			logBuildEvaluation(2, "[WAI/score] at=(%d,%d) bonus=%s base=%d yield=%d def=%d counter=%d aiObj=%d noTrade=%d total=%d path=%d maxW=%d others=%d cityRad=%d atPlot=%d ok=%d",
				pLoopPlot->getX(), pLoopPlot->getY(),
				GC.getBonusInfo(eNonObsoleteBonus).getType(),
				iValueInitial, iValueYields, iValueDefense, iValueCounter,
				iAiObjective, bNoTradeable ? 1 : 0,
				iValue, iPathTurns, iMaxWorkers, iOtherBuilders,
				bCityRadius ? 1 : 0, bAtPlot ? 1 : 0,
				bDedupOK && bBuildtimeOK ? 1 : 0);
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_SCORE, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
				.addI(WAIF_bonus, (int)eNonObsoleteBonus)
				.addI(WAIF_base, iValueInitial).addI(WAIF_yield, iValueYields)
				.addI(WAIF_def, iValueDefense).addI(WAIF_counter, iValueCounter)
				.addI(WAIF_aiObj, iAiObjective).addI(WAIF_noTrade, bNoTradeable ? 1 : 0)
				.addI(WAIF_total, iValue).addI(WAIF_path, iPathTurns)
				.addI(WAIF_max, iMaxWorkers).addI(WAIF_others, iOtherBuilders)
				.addI(WAIF_cityRad, bCityRadius ? 1 : 0).addI(WAIF_atPlot, bAtPlot ? 1 : 0)
				.addI(WAIF_ok, (bDedupOK && bBuildtimeOK) ? 1 : 0));
		}

		if (!bDedupOK || !bBuildtimeOK)
		{
			if (gPlayerLogLevel >= 2)
				logBuildEvaluation(2, "[WAI/dedup] at=(%d,%d) skip reason=%s others=%d max=%d",
					pLoopPlot->getX(), pLoopPlot->getY(),
					!bDedupOK ? "maxWorkers" : "buildTimeVsPath",
					iOtherBuilders, iMaxWorkers);
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER,
				!bDedupOK ? WAI_DEDUP_MAXWORKERS : WAI_DEDUP_BUILDTIMEVSPATH, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
				.addI(WAIF_others, iOtherBuilders).addI(WAIF_max, iMaxWorkers));
			continue;
		}

		// --- Apply the travel time and compare against best so far. ---
		iValue = iValueBeforeTravel / (iPathTurns + 1) * iFinalMultiplier;
		if (bDoImprove)
		{
			if (iValue > iBestValue)
			{
				iBestValue = iValue;
				eBestBuild = eBestTempBuild;
				pBestPlot = pLoopPlot;
				bBestBuildIsRoute = false;

				if (gPlayerLogLevel >= 1)
				{
					logBuildEvaluation(1, "[WAI/best] at=(%d,%d) bonus=%s build=%s value=%d (improve)",
						pLoopPlot->getX(), pLoopPlot->getY(),
						GC.getBonusInfo(eNonObsoleteBonus).getType(),
						GC.getBuildInfo(eBestBuild).getType(), iValue);
					eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_BEST_IMPROVE, 1)
						.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
						.addI(WAIF_bonus, (int)eNonObsoleteBonus)
						.addI(WAIF_build, (int)eBestBuild).addI(WAIF_value, iValue));
				}
			}
		}
		else if (iValue > iBestValue)
		{
			// Only the route-fallback gets here: anything else has no value before travel.
			iBestValue = iValue;
			eBestBuild = NO_BUILD;
			pBestPlot = pLoopPlot;
			bBestBuildIsRoute = true;

			if (gPlayerLogLevel >= 1)
			{
				logBuildEvaluation(1, "[WAI/best] at=(%d,%d) bonus=%s build=ROUTE value=%d (connect)",
					pLoopPlot->getX(), pLoopPlot->getY(),
					GC.getBonusInfo(eNonObsoleteBonus).getType(), iValue);
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_BEST_CONNECT, 1)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
					.addI(WAIF_bonus, (int)eNonObsoleteBonus).addI(WAIF_value, iValue));
			}
		}
	}

	// =======================================================================
	// [WAI/mission] Post-loop: push the chosen mission, if any.
	// =======================================================================
	if (pBestPlot == NULL)
	{
		if (gPlayerLogLevel >= 1)
			logBuildEvaluation(1, "[WAI/end] unit=%d result=noTarget", unit->getID());
		eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_END_NOTARGET, 1)
			.addI(WAIF_unit, unit->getID()));
		return false;
	}

	if (eBestBuild != NO_BUILD)
	{
		FAssertMsg(!bBestBuildIsRoute, "BestBuild should not be a route");

		// Decide MOVE_TO vs ROUTE_TO based on connectivity and path-vs-step
		// distance. The shared pushBuildMission helper handles the atPlot
		// fast-path (which makes the mission type moot when from == to).
		MissionTypes eBestMission = MISSION_MOVE_TO;
		if (!unit->atPlot(pBestPlot))
		{
			if (pBestPlot->getWorkingCity() == NULL
			|| !pBestPlot->getWorkingCity()->isConnectedToCapital())
			{
				eBestMission = MISSION_ROUTE_TO;
			}
			else
			{
				int iPathTurnsLocal;
				if (unit->generatePath(pBestPlot, iBasePathFlags, false, &iPathTurnsLocal)
				&& iPathTurnsLocal >= stepDistance(unit->getX(), unit->getY(),
				                                   pBestPlot->getX(), pBestPlot->getY()))
				{
					eBestMission = MISSION_ROUTE_TO;
				}
			}
		}

		return pushBuildMission(unit, pBestPlot, eBestBuild, eBestMission, iBestValue, "WAI");
	}

	if (bBestBuildIsRoute)
	{
		if (gPlayerLogLevel >= 2)
			logBuildEvaluation(2, "[WAI/mission] at=(%d,%d) build=ROUTE mission=connectPlot value=%d",
				pBestPlot->getX(), pBestPlot->getY(), iBestValue);
		eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_MISSION_ROUTE, 2)
			.addI(WAIF_x, pBestPlot->getX()).addI(WAIF_y, pBestPlot->getY())
			.addI(WAIF_value, iBestValue));

		if (unit->AI_connectPlot(pBestPlot))
		{
			if (gPlayerLogLevel >= 1)
				logBuildEvaluation(1, "[WAI/end] unit=%d result=route at=(%d,%d) value=%d",
					unit->getID(), pBestPlot->getX(), pBestPlot->getY(), iBestValue);
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_END_ROUTE, 1)
				.addI(WAIF_unit, unit->getID())
				.addI(WAIF_x, pBestPlot->getX()).addI(WAIF_y, pBestPlot->getY())
				.addI(WAIF_value, iBestValue));
			return true;
		}
	}
	else
	{
		FErrorMsg("CvWorkerAI::improveBonus: pBestPlot set with neither build nor route");
	}

	if (gPlayerLogLevel >= 1)
		logBuildEvaluation(1, "[WAI/end] unit=%d result=fallthrough", unit->getID());
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_END_FALLTHROUGH, 1)
		.addI(WAIF_unit, unit->getID()));
	return false;
}

// ---------------------------------------------------------------------------
// CvWorkerAI::improveCity
//
// Successor to the legacy CvUnitAI::AI_bestCityBuild + AI_improveCity pair.
// Mirrors improveBonus's single-pass shape: one iteration over the city's
// working plots, yield-primary scoring (from the per-city precomputed
// AI_getBestBuildValue, which is the city-AI's analog of the BonusEval
// score), path-turn + dedup multipliers, mission push at the end.
//
// The legacy code ran the path generation + dedup work twice (pass 0 picked
// a naive best, pass 1 confirmed it with path turns and might fall through
// to scan again). This version computes the path-discounted value inline for
// every candidate, so the comparator always sees the same units it ranks on.
// ---------------------------------------------------------------------------
bool CvWorkerAI::improveCity(CvUnitAI* unit, CvCity* pCity)
{
	AI_LOOP_TRACE(-1, -1);
	PROFILE_FUNC();

	if (pCity == NULL || unit == NULL) return false;

	// Never service a city we don't own. Callers reach here from the tile under
	// the worker's feet (plot()->getPlotCity()/getWorkingCity()), which can be a
	// foreign city when borders overlap. canBuild would reject every foreign plot
	// anyway, but bailing up front keeps a strayed worker from committing to (and
	// pathing toward) another player's city -- see AI_workerMove / IsAbroad.
	if (pCity->getOwner() != unit->getOwner()) return false;

	const PlayerTypes ePlayer    = unit->getOwner();
	const CvPlayerAI& kOwner     = GET_PLAYER(ePlayer);
	const bool bSafeAutomation   = kOwner.isOption(PLAYEROPTION_SAFE_AUTOMATION);
	const ImprovementTypes eRuins = GC.getIMPROVEMENT_CITY_RUINS();
	const int  iGameTurn         = GC.getGame().getGameTurn();
	const UnitTypes eUnitType    = unit->getUnitType();
	const int  iCityId           = pCity->getID();
	const bool bUnitInCity       = unit->plot()->isCity();

	int        iBestValue = 0;
	int        iBestPathTurns = 0;
	CvPlot*    pBestPlot = NULL;
	BuildTypes eBestBuild = NO_BUILD;

	// Frontier diagnostics: confirm whether unimproved city tiles cluster near borders.
	int iRadiusPlots   = 0; // non-null plots in the city's work radius
	int iForeignOwned  = 0; // radius plots owned by another player (contested frontier)
	int iNotWorkedByUs = 0; // radius plots whose working city isn't this one
	int iConsidered    = 0; // plots that passed the outer build filters
	int iEnemyBlocked  = 0; // skipped: visible enemy unit sitting on the plot
	int iNoPath        = 0; // skipped: worker could not path to the plot
	int iNoPathBorder  = 0; // of the noPath skips, how many sit on a territorial border

	if (gPlayerLogLevel >= 1)
	{
		logBuildEvaluation(1, "[WAI/city/begin] owner=%d unit=%d at=(%d,%d) city=%S(%d) plots=%d",
			(int)ePlayer, unit->getID(), unit->getX(), unit->getY(),
			pCity->getName().GetCString(), iCityId, pCity->getNumCityPlots());
	}

	for (int iI = 0; iI < pCity->getNumCityPlots(); iI++)
	{
		aiLoopTrace.pass();
		CvPlot* pLoopPlot = plotCity(pCity->getX(), pCity->getY(), iI);
		if (pLoopPlot == NULL) continue;

		// Frontier census across the whole radius (before any build filtering).
		iRadiusPlots++;
		{
			const PlayerTypes ePlotOwner = pLoopPlot->getOwner();
			if (ePlotOwner != NO_PLAYER && ePlotOwner != ePlayer) iForeignOwned++;
			if (pLoopPlot->getWorkingCity() != pCity)             iNotWorkedByUs++;
		}

		// --- [WAI/city/plot/skip] outer filters mirror AI_bestCityBuild ---
		if (pLoopPlot->getWorkingCity() != pCity) continue;
		if (!unit->AI_plotValid(pLoopPlot))
		{
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_CITY_PLOT_SKIP_PLOTINVALID, 3)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
			continue;
		}

		if (bSafeAutomation)
		{
			const ImprovementTypes eImpr = pLoopPlot->getImprovementType();
			if (eImpr != NO_IMPROVEMENT && eImpr != eRuins)
			{
				if (gPlayerLogLevel >= 3)
					logBuildEvaluation(3, "[WAI/city/plot/skip] at=(%d,%d) reason=safeAutomation",
						pLoopPlot->getX(), pLoopPlot->getY());
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_CITY_PLOT_SKIP_SAFEAUTOMATION, 3)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
				continue;
			}
		}

		iConsidered++;
		const int iPlotIdx = GC.getMap().plotNum(pLoopPlot->getX(), pLoopPlot->getY());

		// --- Inner pick: read from cache, else materialise from the per-city precomputed best ---
		BuildTypes eBuild  = NO_BUILD;
		int        iValue  = 0;
		bool       bCanBuild = false;
		bool       bFromCache = false;

		const CityPlotEval* pCached = lookupCity(iPlotIdx, eUnitType, iGameTurn, iCityId);
		if (pCached != NULL)
		{
			eBuild    = pCached->bestBuild;
			iValue    = pCached->baseValue;
			bCanBuild = pCached->canBuild;
			bFromCache = true;

			if (gPlayerLogLevel >= 2)
			{
				logBuildEvaluation(2, "[WAI/city/eval/hit] at=(%d,%d) build=%s value=%d canBuild=%d goldShort=%d",
					pLoopPlot->getX(), pLoopPlot->getY(),
					eBuild == NO_BUILD ? "NO_BUILD" : GC.getBuildInfo(eBuild).getType(),
					iValue, bCanBuild ? 1 : 0,
					(eBuild != NO_BUILD && std::max<int64_t>(0, kOwner.getGold()) < kOwner.getBuildCost(pLoopPlot, eBuild)) ? 1 : 0);
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_CITY_EVAL_HIT, 2)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
					.addI(WAIF_build, (int)eBuild)
					.addI(WAIF_value, iValue).addI(WAIF_canBuild, bCanBuild ? 1 : 0)
					.addI(WAIF_goldShort, (eBuild != NO_BUILD && std::max<int64_t>(0, kOwner.getGold()) < kOwner.getBuildCost(pLoopPlot, eBuild)) ? 1 : 0));
			}
		}
		else
		{
			iValue = pCity->AI_getBestBuildValue(iI);
			eBuild = pCity->AI_getBestBuild(iI);
			bCanBuild = (eBuild != NO_BUILD) && unit->canBuild(pLoopPlot, eBuild);

			const CvCityAI* pCityAI = static_cast<const CvCityAI*>(pCity);
			if (eBuild == NO_BUILD)
			{
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, workerNoBuildEvent(pCityAI->AI_getBestBuildOutcome(iI)), 2)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
			}
			else if (!bCanBuild)
			{
				// The city's table is chosen with no unit in the question, so its pick can be a build this unit
				// cannot perform. The unit then takes the best build it CAN do -- and none at all when that would
				// be worth no more than what the plot already yields.
				const BuildTypes eCityBuild = eBuild;
				int iUnitValue = 0;
				BestBuildOutcome eUnitOutcome = BEST_BUILD_FOUND;
				const BuildTypes eUnitBuild = pCityAI->AI_bestBuildForUnit(pLoopPlot, unit, iUnitValue, eUnitOutcome);

				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_CITY_EVAL_FALLBACK, 2)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
					.addI(WAIF_chosen_build, (int)eCityBuild).addI(WAIF_actual_build, (int)eUnitBuild)
					.addI(WAIF_value, iUnitValue));

				if (eUnitBuild != NO_BUILD)
				{
					eBuild = eUnitBuild;
					iValue = iUnitValue;
					bCanBuild = true;
				}
				else
				{
					eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, workerNoBuildEvent(eUnitOutcome), 2)
						.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY()));
				}
			}

			CityPlotEval eval;
			eval.turnComputed = iGameTurn;
			eval.cityId       = iCityId;
			eval.bestBuild    = eBuild;
			eval.baseValue    = iValue;
			eval.canBuild     = bCanBuild;
			recordCity(iPlotIdx, eUnitType, eval);

			if (gPlayerLogLevel >= 2)
			{
				logBuildEvaluation(2, "[WAI/city/eval/new] at=(%d,%d) build=%s value=%d canBuild=%d goldShort=%d",
					pLoopPlot->getX(), pLoopPlot->getY(),
					eBuild == NO_BUILD ? "NO_BUILD" : GC.getBuildInfo(eBuild).getType(),
					iValue, bCanBuild ? 1 : 0,
					(eBuild != NO_BUILD && std::max<int64_t>(0, kOwner.getGold()) < kOwner.getBuildCost(pLoopPlot, eBuild)) ? 1 : 0);
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_CITY_EVAL_NEW, 2)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
					.addI(WAIF_build, (int)eBuild)
					.addI(WAIF_value, iValue).addI(WAIF_canBuild, bCanBuild ? 1 : 0)
					.addI(WAIF_goldShort, (eBuild != NO_BUILD && std::max<int64_t>(0, kOwner.getGold()) < kOwner.getBuildCost(pLoopPlot, eBuild)) ? 1 : 0));
			}
		}
		(void)bFromCache;

		if (iValue <= 0 || eBuild == NO_BUILD || !bCanBuild) continue;

		// --- Path / dedup gate ---
		int iPathTurns = 0;
		if (pLoopPlot->isVisibleEnemyUnit(unit))
		{
			iEnemyBlocked++;
			if (gPlayerLogLevel >= 2)
			{
				logBuildEvaluation(2, "[WAI/city/plot/skip] at=(%d,%d) reason=enemyUnit build=%s owner=%d border=%d dist=%d",
					pLoopPlot->getX(), pLoopPlot->getY(),
					GC.getBuildInfo(eBuild).getType(),
					(int)pLoopPlot->getOwner(),
					pLoopPlot->isBorder(true) ? 1 : 0,
					plotDistance(unit->getX(), unit->getY(), pLoopPlot->getX(), pLoopPlot->getY()));
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_CITY_PLOT_SKIP_ENEMY, 2)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
					.addI(WAIF_build, (int)eBuild)
					.addI(WAIF_owner_skip, (int)pLoopPlot->getOwner())
					.addI(WAIF_border, pLoopPlot->isBorder(true) ? 1 : 0)
					.addI(WAIF_dist, plotDistance(unit->getX(), unit->getY(), pLoopPlot->getX(), pLoopPlot->getY())));
			}
			continue;
		}
		// Skip the expensive pathfind if this worker already found this tile unreachable
		// earlier in the same planning pass (overlapping city radii re-test the same plots).
		// Counters stay accurate; the detailed line was logged on first encounter.
		if (isPathKnownUnreachable(unit, pLoopPlot))
		{
			iNoPath++;
			if (pLoopPlot->isBorder(true)) iNoPathBorder++;
			continue;
		}
		if (!unit->generatePath(pLoopPlot, 0, true, &iPathTurns))
		{
			markPathUnreachable(unit, pLoopPlot);
			iNoPath++;
			const bool bBorderPlot = pLoopPlot->isBorder(true);
			if (bBorderPlot) iNoPathBorder++;
			if (gPlayerLogLevel >= 2)
			{
				// Classify the barrier around the stranded tile so we can size the
				// reachability fix: adjForeign -> Open-Borders case, adjWater -> sea
				// transport, adjPeak -> likely unavoidable, adjOwn -> larger stranded
				// salient (whole pocket is cut off).
				int iAdjOwn = 0, iAdjForeign = 0, iAdjWater = 0, iAdjPeak = 0;
				foreach_(const CvPlot* pAdj, pLoopPlot->adjacent())
				{
					aiLoopTrace.pass();
					if (pAdj->isWater())      { iAdjWater++;   continue; }
					if (pAdj->isPeak())       { iAdjPeak++;    continue; }
					const PlayerTypes eAdjOwner = pAdj->getOwner();
					if (eAdjOwner == ePlayer)            iAdjOwn++;
					else if (eAdjOwner != NO_PLAYER)     iAdjForeign++;
				}
				logBuildEvaluation(2, "[WAI/city/plot/skip] at=(%d,%d) reason=noPath build=%s owner=%d own=%d border=%d dist=%d enemyOnPlot=%d adjOwn=%d adjForeign=%d adjWater=%d adjPeak=%d",
					pLoopPlot->getX(), pLoopPlot->getY(),
					GC.getBuildInfo(eBuild).getType(),
					(int)pLoopPlot->getOwner(),
					pLoopPlot->getOwner() == ePlayer ? 1 : 0,
					bBorderPlot ? 1 : 0,
					plotDistance(unit->getX(), unit->getY(), pLoopPlot->getX(), pLoopPlot->getY()),
					pLoopPlot->isVisibleEnemyUnit(unit) ? 1 : 0,
					iAdjOwn, iAdjForeign, iAdjWater, iAdjPeak);
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_CITY_PLOT_SKIP_NOPATH, 2)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
					.addI(WAIF_build, (int)eBuild)
					.addI(WAIF_owner_skip, (int)pLoopPlot->getOwner())
					.addI(WAIF_border, bBorderPlot ? 1 : 0)
					.addI(WAIF_dist, plotDistance(unit->getX(), unit->getY(), pLoopPlot->getX(), pLoopPlot->getY()))
					.addI(WAIF_adjOwn, iAdjOwn).addI(WAIF_adjForeign, iAdjForeign)
					.addI(WAIF_adjWater, iAdjWater).addI(WAIF_adjPeak, iAdjPeak));
			}
			continue;
		}

		int iMaxWorkers = 1;
		if (unit->getPathMovementRemaining() == 0)
		{
			iPathTurns++;
		}
		else if (iPathTurns <= 1)
		{
			iMaxWorkers = unit->AI_calculatePlotWorkersNeeded(pLoopPlot, eBuild);
		}
		// Preserves the legacy "I'm already in a city and one step away" stack bonus.
		if (bUnitInCity && iPathTurns == 1 && unit->getPathMovementRemaining() > 0)
		{
			iMaxWorkers += 10;
		}

		const int iOtherBuilders = kOwner.AI_plotTargetMissionAIs(
			pLoopPlot, MISSIONAI_BUILD, unit->getGroup());
		const bool bDedupOK = iOtherBuilders < iMaxWorkers;

		const bool bAtPlot = unit->atPlot(pLoopPlot);

		// Path-turn discount + atPlot bonus, same shape as improveBonus.
		int iScored = iValue;
		if (bAtPlot)
		{
			iScored = iScored * 3 / 2;
		}
		iScored /= (1 + iPathTurns);

		if (gPlayerLogLevel >= 2)
		{
			logBuildEvaluation(2, "[WAI/city/score] at=(%d,%d) build=%s base=%d path=%d atPlot=%d maxW=%d others=%d scored=%d ok=%d",
				pLoopPlot->getX(), pLoopPlot->getY(),
				GC.getBuildInfo(eBuild).getType(),
				iValue, iPathTurns, bAtPlot ? 1 : 0, iMaxWorkers, iOtherBuilders,
				iScored, bDedupOK ? 1 : 0);
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_CITY_SCORE, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
				.addI(WAIF_build, (int)eBuild)
				.addI(WAIF_base, iValue).addI(WAIF_path, iPathTurns)
				.addI(WAIF_atPlot, bAtPlot ? 1 : 0).addI(WAIF_max, iMaxWorkers)
				.addI(WAIF_others, iOtherBuilders).addI(WAIF_scored, iScored)
				.addI(WAIF_ok, bDedupOK ? 1 : 0));
		}

		if (!bDedupOK)
		{
			if (gPlayerLogLevel >= 2)
				logBuildEvaluation(2, "[WAI/city/dedup] at=(%d,%d) skip others=%d max=%d",
					pLoopPlot->getX(), pLoopPlot->getY(), iOtherBuilders, iMaxWorkers);
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_CITY_DEDUP, 2)
				.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
				.addI(WAIF_others, iOtherBuilders).addI(WAIF_max, iMaxWorkers));
			continue;
		}

		if (iScored > iBestValue)
		{
			iBestValue     = iScored;
			iBestPathTurns = iPathTurns;
			pBestPlot      = pLoopPlot;
			eBestBuild     = eBuild;

			if (gPlayerLogLevel >= 1)
			{
				logBuildEvaluation(1, "[WAI/city/best] at=(%d,%d) build=%s value=%d",
					pLoopPlot->getX(), pLoopPlot->getY(),
					GC.getBuildInfo(eBestBuild).getType(), iScored);
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_WORKER, WAI_CITY_BEST, 1)
					.addI(WAIF_x, pLoopPlot->getX()).addI(WAIF_y, pLoopPlot->getY())
					.addI(WAIF_build, (int)eBestBuild).addI(WAIF_value, iScored));
			}
		}
	}

	// Per-city frontier summary: aggregate this to confirm whether unimproved tiles
	// concentrate near borders (high foreignOwned / notWorkedByUs / noPathBorder / enemyBlocked).
	if (gPlayerLogLevel >= 1)
		logBuildEvaluation(1, "[WAI/city/frontier] owner=%d city=%S(%d) at=(%d,%d) radius=%d foreignOwned=%d notWorkedByUs=%d considered=%d enemyBlocked=%d noPath=%d noPathBorder=%d found=%d",
			(int)ePlayer, pCity->getName().GetCString(), iCityId,
			unit->getX(), unit->getY(),
			iRadiusPlots, iForeignOwned, iNotWorkedByUs, iConsidered,
			iEnemyBlocked, iNoPath, iNoPathBorder,
			(pBestPlot != NULL && eBestBuild != NO_BUILD) ? 1 : 0);

	if (pBestPlot == NULL || eBestBuild == NO_BUILD)
	{
		if (gPlayerLogLevel >= 1)
			logBuildEvaluation(1, "[WAI/city/end] unit=%d result=noTarget city=%S",
				unit->getID(), pCity->getName().GetCString());
		return false;
	}

	// --- Mission decision ---
	// Mirrors the legacy AI_improveCity branching: if the unit isn't already on
	// the working-city plot (or the chosen build IS a route build), the worker
	// needs to lay road as it goes; otherwise pick MOVE_TO unless the plot has
	// a movement-cost terrain that warrants ROUTE_TO anyway.
	MissionTypes eMission;
	if (unit->plot()->getWorkingCity() != pCity
	|| GC.getBuildInfo(eBestBuild).getRoute() != NO_ROUTE)
	{
		eMission = MISSION_ROUTE_TO;
	}
	else
	{
		eMission = MISSION_MOVE_TO;
		int iPathTurns;
		if (unit->generatePath(pBestPlot, MOVE_WITH_CAUTION, false, &iPathTurns)
		&& iPathTurns == 1 && unit->getPathMovementRemaining() == 0)
		{
			if (pBestPlot->getRouteType() != NO_ROUTE)
			{
				eMission = MISSION_ROUTE_TO;
			}
		}
		else if (unit->plot()->getRouteType() == NO_ROUTE)
		{
			const int iPlotMoveCost = unit->plot()->getTerrainMovementCost(unit->getOwner()) / 100;
			if (iPlotMoveCost > 1)
			{
				eMission = MISSION_ROUTE_TO;
			}
		}
	}

	(void)iBestPathTurns; // currently informational only; shared helper logs path-independent fields
	return pushBuildMission(unit, pBestPlot, eBestBuild, eMission, iBestValue, "WAI/city");
}

// ---------------------------------------------------------------------------
// Stateless worker helpers (consolidated from the former CvWorkerService).
// ---------------------------------------------------------------------------
bool CvWorkerAI::shouldImproveCity(CvCity* pCity)
{
	AI_LOOP_TRACE(-1, -1);
	PROFILE_EXTRA_FUNC();
	if (pCity == NULL) return false;

	foreach_(const CvPlot * pLoopPlot, pCity->plots())
	{
		aiLoopTrace.pass();
		const int iPlotIndex = pCity->getCityPlotIndex(pLoopPlot);
		if (pLoopPlot
		&& pLoopPlot->getWorkingCity() == pCity
		&& pLoopPlot->getImprovementType() == NO_IMPROVEMENT
		&& pCity->AI_getBestBuildValue(iPlotIndex) > 0)
		{
			const BuildTypes eBuild = pCity->AI_getBestBuild(iPlotIndex);

			if (eBuild != NO_BUILD && GC.getBuildInfo(eBuild).getImprovement() != NO_IMPROVEMENT)
			{
				return true;
			}
		}
	}
	return false;
}

BuildTypes CvWorkerAI::getFastestBuildForImprovementType(
	const CvPlayer& player, ImprovementTypes eImprovement, const CvPlot* pPlot,
	const CvUnitAI* unit, bool includeCurrentImprovement)
{
	AI_LOOP_TRACE(-1, -1);
	PROFILE_EXTRA_FUNC();
	int        iFastestTime = 10000;
	BuildTypes eFastestBuild = NO_BUILD;
	const ImprovementTypes eCurrentImprovement = pPlot->getImprovementType();
	const CvImprovementInfo& kImprovement = GC.getImprovementInfo(eImprovement);
	const bool bCheckUnitBuild = (unit != NULL);

	foreach_(const BuildTypes eBuild, kImprovement.getBuildTypes())
	{
		aiLoopTrace.pass();
		if (player.canBuild(pPlot, eBuild, false, false)
		|| (includeCurrentImprovement && eImprovement == eCurrentImprovement))
		{
			if (!bCheckUnitBuild || unit->canBuild(pPlot, eBuild, false))
			{
				const int iBuildTime = GC.getBuildInfo(eBuild).getTime();
				if (iFastestTime > iBuildTime)
				{
					iFastestTime = iBuildTime;
					eFastestBuild = eBuild;
				}
			}
		}
	}
	return eFastestBuild;
}
