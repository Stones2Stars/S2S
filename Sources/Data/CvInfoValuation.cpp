//
//	InfoValuation -- the ONE per-GROUP what-if valuation walk + the §2a fold seams (see the header). The walk
//	reads ONLY load-compiled forms: the (family, kind, scope, unit) unconditioned slot sums straight, the
//	family-sorted conditioned entry ranges through the ONE evaluator/resolver -- no anatomy, no strings, no
//	requires evaluation (the entity verdict is fed in via the enabler's operating set).
//

#include "CvGameCoreDLL.h"                // PCH umbrella
#include "Data/CvInfoValuation.h"
#include "Data/CvDepositRead.h"           // MMKernel::applies / audienceOk / perScale (the entry carrier)
#include "Conditions/CvConditionEval.h"   // CvCascadeEvalCtx -- the eval state the contexts fill
#include "CvModifiers.h"                  // the compiled read surface (sum / conditioned ranges / entries)
#include "CvTraitInfo.h"                  // the ACTIVE trait set's record -- the §4 specialist-keyed leg
#include "CvUnitInfo.h"                   // the unitBuildRate battery's candidate axes (domain / combat classes)
#include "CvBuildingInfo.h"               // the empire-keyed buildRate author compile
#include "CvModEntry.h"                   // the compiled §3.9 entry + modSegmentLookup (the plots target id)
#include "Engine/CityContext.h"           // fillEvalCtx (city/plot) + plotAttrs (the plot-predicate COUNTS)
#include "Engine/EmpireContext.h"         // fillEvalCtx (player/team)
#include "Enabler/CvEnablerKernel.h"      // wireOperatingBuildings -- the FED-IN active/dormant verdict
#include "Engine/CvPlayer.h"              // isHuman -- the audience resolution
#include "CvCascadeChannelRegistry.h"     // the roll-up's channel identity + the per-scope/receiver layout
#include "Engine/CvCity.h"                // the roll-up's city package + its area/owner axes
#include "Engine/CvCityBreakdown.h"       // the city hover's breakdown the yield combine fills
#include "CvProcessInfo.h"                // the process a commerce breakdown names
#include "CvCultureLevelInfo.h"           // the city's culture level, one of the sources the deposit audit walks
#include "CvCivicInfo.h"                  // a route-gated deposit's civic, the SHARES_CIVIC source slot
#include "Data/CvDepositIndex.h"          // the deposits gated on the trade-route predicates
#include "Conditions/CvConditionQuery.h"  // hasPredicate -- a deposit gated on both route predicates is counted once
#include "Engine/CvPlot.h"                // the roll-up's plot package
#include "Engine/CvTeam.h"                // the roll-up's team package
#include "AI/CvPlayerAI.h"                // GET_PLAYER -- the city's owning empire
#include "AI/CvTeamAI.h"                  // GET_TEAM -- the empire's team
#include "Engine/CvGame.h"                // isOption -- the resolvedCityLimit gate
#include "Engine/CvMap.h"                 // getWorldSize -- the resolvedCityLimit scale
#include "Defines/CvGlobals.h"            // GC
#include "CvWorldInfo.h"                  // getCityLimitsScalePercent

namespace
{
	//	The interned ids of the target SEGMENTS these reads key on, resolved once rather than per call
	//	(modSegmentCached, CvModEntry.h). These sit under the citizen-assignment loop, so a per-call
	//	heap string construction plus a map walk is real turn-time cost.
	int s_segPlots = -1;
	int s_segUnitCombat = -1;

	//
	//	The scope FOLD SET of the experienced-here answer (modifier.md §1 scope principle: the realized value is
	//	the trivial sum of the scope packages a city sits under -- world/team/empire/city). Plot-scope and
	//	the sub-city scopes are NOT city-experienced sums (plot output is the isolated per-plot base package;
	//	unit-scope is a self-accumulator); the plots-TARGET group has its own endpoint.
	//
	const CvCascScope VAL_FOLD_SCOPES[] =
	{
		CASC_SCOPE_WORLD, CASC_SCOPE_TEAM, CASC_SCOPE_EMPIRE, CASC_SCOPE_CITY
	};
	const int NUM_VAL_FOLD_SCOPES = (int)(sizeof(VAL_FOLD_SCOPES) / sizeof(VAL_FOLD_SCOPES[0]));

	bool val_scopeFolds(CvCascScope eScope)
	{
		for (int i = 0; i < NUM_VAL_FOLD_SCOPES; ++i)
		{
			if (VAL_FOLD_SCOPES[i] == eScope)
			{
				return true;
			}
		}
		return false;
	}

	// The asking player's audience (json §3.9 `ai`): aiOnly deposits count only for an AI asker.
	bool val_aiAudience(const CvCascadeEvalCtx& evalCtx)
	{
		return evalCtx.empireContext != NULL && !evalCtx.empireContext->isHuman();
	}

	// Resolve a `plots`-target deposit's predicate to a cityContext.plotAttrs COUNT (contexts.md: "how many,
	// not which" -- the count IS the aggregate, keyed on the CASC_PRED_* id). A bare single predicate reads its
	// key directly; a one-child `all` group collapses onto its child. A compound/parameterized/presence
	// predicate has no counted key in the aggregate yet -- it answers 0 (visibly wrong, never a guessed engine
	// walk; the plotAttrs key set is OPEN and grows with the contexts, contexts.md).
	int val_plotPredicateCount(const CvCondition* pPredicate, const CityContext& cityContext)
	{
		if (pPredicate == NULL)
		{
			return 0;   // an unpredicated plots deposit names no counted key -- no "all plots" aggregate exists yet
		}
		if (pPredicate->kind == CASC_COND_PREDICATE && pPredicate->param.empty())
		{
			return cityContext.plotAttrs.count((int)pPredicate->predKind);
		}
		if (pPredicate->kind == CASC_COND_GROUP && pPredicate->all.size() == 1
			&& pPredicate->anyOf.empty() && pPredicate->noneOf.empty())
		{
			return val_plotPredicateCount(pPredicate->all[0], cityContext);
		}
		return 0;
	}

	// The shared plots-TARGET fold for one channel family: Σ over the family's plots-target flat entries of
	// value × plotAttrs-count(predicate), audience-gated. Walks entries() (a targeted entry never
	// point-folds, and an UNconditioned targeted entry is not in the conditioned list either).
	int64_t val_plotsTarget(const CvModifiers* modifiers, ModifierFamily eFamily,
		const CvCascadeEvalCtx& evalCtx, const CityContext& cityContext)
	{
		const int iPlotsSeg = modSegmentCached("plots", s_segPlots);
		if (iPlotsSeg < 0)
		{
			return 0;   // never authored anywhere
		}
		int64_t iTotal = 0;
		const std::vector<CvModEntry*>& entries = modifiers->entries();
		for (size_t i = 0; i < entries.size(); ++i)
		{
			const CvModEntry* pEntry = entries[i];
			if (pEntry->family != eFamily || pEntry->targetSeg != iPlotsSeg)
			{
				continue;
			}
			if (pEntry->unit != CASC_UNIT_FLAT)
			{
				continue;   // a per-plot percent resolves inside the isolated plot package, never here (modifier.md §2)
			}
			if (!MMKernel::audienceOk(pEntry->aiOnly, evalCtx))
			{
				continue;
			}
			if (pEntry->disabled != NULL && !MMKernel::applies(NULL, pEntry->disabled, evalCtx))
			{
				continue;   // a plots entry's `enabled` is the per-plot FILTER (json §6.1); `disabled` stays a gate
			}
			iTotal += (int64_t)pEntry->value * val_plotPredicateCount(pEntry->enabled, cityContext);
		}
		return iTotal;
	}

	// val_filterTagId's two non-id answers, kept out of the tag id space (a minted id is always >= 0).
	const int VAL_FILTER_NOT_A_TAG     = -1;   // not a bare IS_TAG filter at all -- decline the entry
	const int VAL_FILTER_UNMINTED_TAG  = -2;   // a bare IS_TAG naming a tag nothing minted -- unknown => IGNORED

	// The `units`-target twin of val_plotPredicateCount: which TAG does this entry's per-unit FILTER name?
	// A plural-target entry's `enabled` is the filter rather than a gate (json §6.1, as above), and on the units
	// plane the filter names a classification TAG -- so the candidate answers it off its OWN info and no live
	// CvUnit, eval ctx or condition evaluator is involved ([modifier.md] §4).
	//
	// ⚠ The tag id resolves LAZILY exactly as the evaluator's own IS_TAG case does: the TAG_* infotypes mint
	// after condition parse, so the node's `id` is -1 and `param` carries the TAG_<SUFFIX> name. An UNMINTED tag
	// is an unknown predicate and is IGNORED -- true, json §3.5 -- which is the evaluator's semantic and is
	// deliberately not second-guessed here (docs/architecture/patterns.md §DRY (single implementation): one meaning for one predicate).
	// ⛔ Anything that is not a BARE IS_TAG predicate answers NOT_A_TAG. A combinator, a negation or a
	// parameterized predicate is a filter this read cannot honour, and declining is the fail-safe direction: the
	// deposit goes unserved and visibly missing, never applied to a unit that does not match.
	int val_filterTagId(const CvCondition* pFilter)
	{
		if (pFilter == NULL)
		{
			return VAL_FILTER_NOT_A_TAG;   // an unfiltered units deposit applies to EVERY unit -- not this population
		}
		if (pFilter->kind == CASC_COND_GROUP && pFilter->all.size() == 1
			&& pFilter->anyOf.empty() && pFilter->noneOf.empty())
		{
			return val_filterTagId(pFilter->all[0]);
		}
		if (pFilter->kind != CASC_COND_PREDICATE || pFilter->predKind != CASC_PRED_IS_TAG)
		{
			return VAL_FILTER_NOT_A_TAG;
		}
		const int iTagId = pFilter->id >= 0
			? pFilter->id
			: GC.getInfoTypeForString(pFilter->param.c_str(), /*bHideAssert*/true);
		return iTagId < 0 ? VAL_FILTER_UNMINTED_TAG : iTagId;
	}
}



namespace
{
	//	The keyed-combat axis -> its interned segment id, resolved ONCE per axis. An axis token the data never
	//	authored answers TARGET_SEGMENT_NONE, so the id can be forwarded straight into the keyed reads and
	//	matches nothing -- never the raw -1, which is the live DIRECT-KEYED address shape there.
	int keyedCombatSegment(InfoValuation::CombatTargetAxis eAxis)
	{
		static bool s_resolved[6] = { false, false, false, false, false, false };
		static int s_segments[6] = { 0, 0, 0, 0, 0, 0 };
		if (!s_resolved[eAxis])
		{
			static const char* const kAxisSegments[6] = { "terrain", "feature", "unitCombat", "vsUnit", "domain", "flanking" };
			const int iSegment = modSegmentLookup(kAxisSegments[eAxis]);
			s_segments[eAxis] = iSegment < 0 ? (int)InfoValuation::TARGET_SEGMENT_NONE : iSegment;
			s_resolved[eAxis] = true;
		}
		return s_segments[eAxis];
	}

	bool keyedCombatEntryMatches(const CvModEntry& kEntry, int iSegment, int iKind)
	{
		return kEntry.family == MODFAM_COMBAT
			&& kEntry.targetSeg == iSegment
			&& kEntry.kind == iKind
			&& kEntry.targetFk >= 0;
	}
}

bool InfoValuation::authorsAnySigned(const CvModifiers* modifiers, ModifierFamily eFamily, int iSign,
	int iKind, int iScope)
{
	if (modifiers == NULL)
	{
		return false;
	}
	const std::vector<CvModEntry*>& kEntries = modifiers->entries();
	for (size_t iEntry = 0; iEntry < kEntries.size(); ++iEntry)
	{
		const CvModEntry* pEntry = kEntries[iEntry];
		if (pEntry == NULL || pEntry->family != eFamily)
		{
			continue;
		}
		if (iKind >= 0 && pEntry->kind != iKind)
		{
			continue;
		}
		if (iScope >= 0 && (int)pEntry->scope != iScope)
		{
			continue;
		}
		if (iSign >= 0 ? (pEntry->value > 0) : (pEntry->value < 0))
		{
			return true;
		}
	}
	return false;
}

int InfoValuation::overThresholdPenalty(const CvModifiers* modifiers, ModifierFamily eFamily,
	const char* szAboveToken)
{
	if (modifiers == NULL || szAboveToken == NULL)
	{
		return 0;
	}
	int iWorst = 0;
	const std::vector<CvModEntry*>& kEntries = modifiers->entries();
	for (size_t iEntry = 0; iEntry < kEntries.size(); ++iEntry)
	{
		const CvModEntry* pEntry = kEntries[iEntry];
		if (pEntry == NULL || pEntry->family != eFamily || !pEntry->hasAbove)
		{
			continue;
		}
		if (pEntry->perAboveToken != szAboveToken)
		{
			continue;
		}
		// authored NEGATIVE (it is a penalty on a positive channel); hand it back positive
		if (pEntry->value < 0 && -pEntry->value > iWorst)
		{
			iWorst = -pEntry->value;
		}
	}
	return iWorst;
}

int InfoValuation::keyedTargetSegment(const char* szTargetSegment)
{
	const int iSegment = modSegmentLookup(szTargetSegment);
	//	modSegmentLookup answers -1 for "never authored", which is the LIVE direct-keyed address shape here --
	//	so it is re-coded to the distinct not-in-the-data answer the keyed reads match nothing against.
	return iSegment < 0 ? (int)TARGET_SEGMENT_NONE : iSegment;
}
void InfoValuation::collectKeyedTarget(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind,
	int iTargetSegment, std::vector<std::pair<int, int> >& targetValues, int iScope)
{
	targetValues.clear();
	if (modifiers == NULL || iTargetSegment == TARGET_SEGMENT_NONE)
	{
		return;
	}
	// The KEYED view, not the whole entry list: m_keyed already holds every keyed entry,
	// family-sorted, so the family filter becomes a RANGE rather than a test against every deposit the entity
	// carries. A trait carries hundreds and this runs per city per candidate, which is what made it measurable.
	size_t iBegin = 0;
	size_t iEnd = 0;
	modifiers->keyedRange(eFamily, iBegin, iEnd);
	const std::vector<const CvModEntry*>& kEntries = modifiers->keyed();
	for (size_t iEntry = iBegin; iEntry < iEnd; ++iEntry)
	{
		const CvModEntry& kEntry = *kEntries[iEntry];
		if (kEntry.targetSeg != iTargetSegment
		|| (iKind >= 0 && kEntry.kind != iKind)
		|| (iScope >= 0 && (int)kEntry.scope != iScope)
		||  kEntry.enabled != NULL || kEntry.disabled != NULL)   // the point read wants UNGATED entries only
		{
			continue;
		}
		size_t iRow = 0;
		while (iRow < targetValues.size() && targetValues[iRow].first != kEntry.targetFk)
		{
			++iRow;
		}
		if (iRow == targetValues.size())
		{
			targetValues.push_back(std::make_pair(kEntry.targetFk, 0));
		}
		targetValues[iRow].second += kEntry.value;
	}
}

const std::vector<int>& InfoValuation::empireBuildingKeyedBuildRateAuthors()
{
	static std::vector<int> s_authors;
	static bool s_bCompiled = false;
	if (!s_bCompiled)
	{
		s_bCompiled = true;
		const int iBuildingsSegment = keyedTargetSegment("buildings");
		std::vector<std::pair<int, int> > kRows;
		for (int iBuilding = 0; iBuilding < GC.getNumBuildingInfos(); ++iBuilding)
		{
			collectKeyedTarget(GC.getBuildingInfo((BuildingTypes)iBuilding).getModifiers(),
				MODFAM_BUILD_RATE, -1, iBuildingsSegment, kRows, (int)CASC_SCOPE_EMPIRE);
			if (!kRows.empty())
			{
				s_authors.push_back(iBuilding);
			}
		}
	}
	return s_authors;
}

int InfoValuation::keyedTarget(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind,
	int iTargetSegment, int iTargetFk, int iScope)
{
	if (modifiers == NULL || iTargetFk < 0 || iTargetSegment == TARGET_SEGMENT_NONE)
	{
		return 0;
	}
	int iTotal = 0;
	// The keyed view, family-ranged -- the same read its collect twin takes.
	size_t iBegin = 0;
	size_t iEnd = 0;
	modifiers->keyedRange(eFamily, iBegin, iEnd);
	const std::vector<const CvModEntry*>& kEntries = modifiers->keyed();
	for (size_t iEntry = iBegin; iEntry < iEnd; ++iEntry)
	{
		const CvModEntry& kEntry = *kEntries[iEntry];
		if (kEntry.targetSeg == iTargetSegment
		&&  kEntry.targetFk == iTargetFk
		&& (iKind < 0 || kEntry.kind == iKind)
		&& (iScope < 0 || (int)kEntry.scope == iScope)
		&&  kEntry.enabled == NULL && kEntry.disabled == NULL)   // ungated only, as its collect twin
		{
			iTotal += kEntry.value;
		}
	}
	return iTotal;
}

int InfoValuation::keyedCombat(const CvModifiers* modifiers, CombatTargetAxis eAxis, int iTargetFk, int iKind)
{
	return keyedTarget(modifiers, MODFAM_COMBAT, iKind, keyedCombatSegment(eAxis), iTargetFk);
}

void InfoValuation::collectKeyedCombat(const CvModifiers* modifiers, CombatTargetAxis eAxis, int iKind,
	std::vector<std::pair<int, int> >& targetPercents)
{
	targetPercents.clear();
	if (modifiers == NULL)
	{
		return;
	}
	const int iSegment = keyedCombatSegment(eAxis);
	if (iSegment < 0)
	{
		return;
	}
	const std::vector<CvModEntry*>& kEntries = modifiers->entries();
	for (size_t iEntry = 0; iEntry < kEntries.size(); ++iEntry)
	{
		const CvModEntry& kEntry = *kEntries[iEntry];
		if (!keyedCombatEntryMatches(kEntry, iSegment, iKind))
		{
			continue;
		}
		size_t iRow = 0;
		while (iRow < targetPercents.size() && targetPercents[iRow].first != kEntry.targetFk)
		{
			++iRow;
		}
		if (iRow == targetPercents.size())
		{
			targetPercents.push_back(std::make_pair(kEntry.targetFk, 0));
		}
		targetPercents[iRow].second += kEntry.value;
	}
}

void InfoValuation::collectHealByUnitCombat(const CvModifiers* modifiers, std::vector<HealByUnitCombat>& healRows)
{
	healRows.clear();
	if (modifiers == NULL)
	{
		return;
	}
	// ⚠ SINGULAR, and deliberately: the heal family authors `heal.unit.unitCombat` (the member), which is a
	// different segment from the PLURAL `unitCombats` keyed target the combat/buildRate families use. Both are
	// live in the data, so the spelling is not interchangeable -- a wrong one interns to -1 and answers
	// "nothing is keyed on this" for every building, silently.
	const int iUnitCombatSeg = modSegmentCached("unitCombat", s_segUnitCombat);
	if (iUnitCombatSeg < 0)
	{
		return;   // nothing anywhere authored a unitCombat-keyed deposit
	}
	const std::vector<CvModEntry*>& kEntries = modifiers->entries();
	for (size_t iEntry = 0; iEntry < kEntries.size(); ++iEntry)
	{
		const CvModEntry& kEntry = *kEntries[iEntry];
		if (kEntry.family != MODFAM_HEAL || kEntry.targetSeg != iUnitCombatSeg || kEntry.targetFk < 0)
		{
			continue;
		}
		if (kEntry.kind != HEAL_RATE && kEntry.kind != HEAL_ADJACENT)
		{
			continue;
		}
		size_t iRow = 0;
		while (iRow < healRows.size() && healRows[iRow].iUnitCombat != kEntry.targetFk)
		{
			++iRow;
		}
		if (iRow == healRows.size())
		{
			HealByUnitCombat kNew;
			kNew.iUnitCombat = kEntry.targetFk;
			healRows.push_back(kNew);
		}
		if (kEntry.kind == HEAL_RATE)
		{
			healRows[iRow].iHeal += kEntry.value;
		}
		else
		{
			healRows[iRow].iAdjacentHeal += kEntry.value;
		}
	}
}

void InfoValuation::fillEvalCtxAtPlot(const CvPlot& plot, CvCascadeEvalCtx& evalCtx)
{
	//	the ctx carries the SILOS, never the objects ([contexts.md]) -- the plot's own, its owner's empire silo
	//	(which answers every team fact too), and the working city's, which also feeds in the enabler's operating
	//	set. The CITY fill is deliberately not used: it would overwrite the PLOT silo with the city centre's,
	//	and this walk is anchored on THIS plot, so only the city half is taken.
	evalCtx.plotContext = &plot.getPlotContext();
	evalCtx.target = CASC_TARGET_PLOT;
	const PlayerTypes eOwner = plot.getOwner();
	if (eOwner != NO_PLAYER)
	{
		evalCtx.empireContext = &GET_PLAYER(eOwner).getEmpireContext();
	}
	const CvCity* pWorkingCity = plot.getWorkingCity();
	if (pWorkingCity != NULL)
	{
		evalCtx.cityContext = &pWorkingCity->getCityContext();
		EnablerKernel::wireOperatingBuildings(pWorkingCity, evalCtx);
	}
}

void InfoValuation::fillEvalCtx(const CityContext& cityContext, const EmpireContext& empireContext,
	const CvPlotGroup* plotGroup, CvCascadeEvalCtx& evalCtx)
{
	//	Each context hands the ctx ITSELF -- the isolated live-state SILO, never the object holding it
	//	([contexts.md]). The city's fill also feeds in the FED-IN entity verdict (patterns.md what-if driver):
	//	the enabler's standing operating set -- active + obsolete buildings + vicinity-provided bonuses -- so a
	//	building-presence or vicinity predicate reads the cascade-computed state and the walk itself never
	//	evaluates `requires`.
	cityContext.fillEvalCtx(evalCtx);     // the city silo + its centre plot's + the operating set
	empireContext.fillEvalCtx(evalCtx);   // the empire silo -- which answers every team fact too
	// the reserved TRADED-bonus source (contexts.md): a city-bound ctx answers connection:"trade" through the
	// city's own plot-group-backed maintained count; this explicit pass-in serves the city-less what-if.
	evalCtx.plotGroup = plotGroup;
}

int64_t InfoValuation::groupSum(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind, CvCascUnit eUnit,
	const CvCascadeEvalCtx& evalCtx)
{
	if (modifiers == NULL)
	{
		return 0;
	}
	const bool bAiAudience = val_aiAudience(evalCtx);
	int64_t iTotal = 0;
	// (1) the compiled unconditioned sums, fetched straight -- one slot load per folded scope, 0 calculation
	for (int iScopeIdx = 0; iScopeIdx < NUM_VAL_FOLD_SCOPES; ++iScopeIdx)
	{
		iTotal += modifiers->sum(eFamily, iKind, VAL_FOLD_SCOPES[iScopeIdx], eUnit, bAiAudience);
	}
	// (2) the family's conditioned tail, through the ONE evaluator + the ONE §3.7 resolver
	return iTotal + conditionedSum(modifiers, eFamily, iKind, eUnit, evalCtx);
}

int64_t InfoValuation::conditionedSum(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind,
	CvCascUnit eUnit, const CvCascadeEvalCtx& evalCtx)
{
	if (modifiers == NULL)
	{
		return 0;
	}
	int64_t iTotal = 0;
	size_t iBegin = 0;
	size_t iEnd = 0;
	modifiers->conditionedRange(eFamily, iBegin, iEnd);
	const std::vector<const CvModEntry*>& conditioned = modifiers->conditioned();
	for (size_t i = iBegin; i < iEnd; ++i)
	{
		const CvModEntry* pEntry = conditioned[i];
		if (pEntry->kind != iKind || pEntry->unit != eUnit)
		{
			continue;
		}
		if (pEntry->targetSeg >= 0 || pEntry->targetFk >= 0)
		{
			continue;   // targeted entries are their own reads (plots -> expectedPlotYields; keyed -> entry-list consumers)
		}
		if (!val_scopeFolds(pEntry->scope))
		{
			continue;
		}
		if (pEntry->unitQual != NULL)
		{
			continue;
		}
		if (!MMKernel::audienceOk(pEntry->aiOnly, evalCtx))
		{
			continue;
		}
		if (!MMKernel::applies(pEntry->enabled, pEntry->disabled, evalCtx))
		{
			continue;
		}
		iTotal += MMKernel::perScale(*pEntry, evalCtx, pEntry->value);
	}
	return iTotal;
}

int64_t InfoValuation::groupSumAt(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind, CvCascUnit eUnit,
	CvCascScope eScope, const CvCascadeEvalCtx& evalCtx)
{
	if (modifiers == NULL)
	{
		return 0;
	}
	const bool bAiAudience = val_aiAudience(evalCtx);
	int64_t iTotal = modifiers->sum(eFamily, iKind, eScope, eUnit, bAiAudience);
	size_t iBegin = 0;
	size_t iEnd = 0;
	modifiers->conditionedRange(eFamily, iBegin, iEnd);
	const std::vector<const CvModEntry*>& conditioned = modifiers->conditioned();
	for (size_t i = iBegin; i < iEnd; ++i)
	{
		const CvModEntry* pEntry = conditioned[i];
		if (pEntry->kind != iKind || pEntry->unit != eUnit || pEntry->scope != eScope)
		{
			continue;
		}
		if (pEntry->targetSeg >= 0 || pEntry->targetFk >= 0)
		{
			continue;   // targeted entries are their own reads (plot-keyed at the plot fold; landed boosts target-side)
		}
		if (pEntry->unitQual != NULL)
		{
			continue;
		}
		if (!MMKernel::audienceOk(pEntry->aiOnly, evalCtx))
		{
			continue;
		}
		if (!MMKernel::applies(pEntry->enabled, pEntry->disabled, evalCtx))
		{
			continue;
		}
		iTotal += MMKernel::perScale(*pEntry, evalCtx, pEntry->value);
	}
	return iTotal;
}

int64_t InfoValuation::plotOwnYield(const CvModifiers* modifiers, ModifierFamily eFamily, const CvCascadeEvalCtx& evalCtx)
{
	if (modifiers == NULL)
	{
		return 0;
	}
	const bool bAiAudience = val_aiAudience(evalCtx);
	// (1) the compiled unconditioned PLOT slot, fetched straight
	int64_t iTotal = modifiers->sum(eFamily, CHANNEL_AMOUNT, CASC_SCOPE_PLOT, CASC_UNIT_FLAT, bAiAudience);
	// (2) the plot-scope conditioned tail -- incl. the reverse-landed entries (CvReversePass lands a source's
	// substrate-keyed boost HERE at plot scope) -- under PLOT-EVAL semantics: a bare {HAS_BONUS:X} reads the
	// ctx's TARGET plot (bonusFromPlot), exactly the isolated plot-as-base reading of modifier.md §2.
	CvCascadeEvalFlags plotEvalFlags;
	plotEvalFlags.bonusFromPlot = true;
	size_t iBegin = 0;
	size_t iEnd = 0;
	modifiers->conditionedRange(eFamily, iBegin, iEnd);
	const std::vector<const CvModEntry*>& conditioned = modifiers->conditioned();
	for (size_t i = iBegin; i < iEnd; ++i)
	{
		const CvModEntry* pEntry = conditioned[i];
		if (pEntry->kind != (int)CHANNEL_AMOUNT || pEntry->unit != CASC_UNIT_FLAT || pEntry->scope != CASC_SCOPE_PLOT)
		{
			continue;
		}
		if (pEntry->targetSeg >= 0 || pEntry->targetFk >= 0)
		{
			continue;   // targeted entries land on their targets (the general reverse pass) -- never double-read here
		}
		if (pEntry->unitQual != NULL)
		{
			continue;
		}
		if (!MMKernel::audienceOk(pEntry->aiOnly, evalCtx))
		{
			continue;
		}
		if (pEntry->enabled != NULL && !cascadeEvalCondition(pEntry->enabled, evalCtx, plotEvalFlags))
		{
			continue;
		}
		if (pEntry->disabled != NULL && cascadeEvalCondition(pEntry->disabled, evalCtx, plotEvalFlags))
		{
			continue;
		}
		iTotal += MMKernel::perScale(*pEntry, evalCtx, pEntry->value);
	}
	return iTotal;
}

void InfoValuation::plotBaseYields(const CvModifiers* terrainModifiers, const CvModifiers* featureModifiers,
	const CvModifiers* bonusModifiers, const CvModifiers* improvementModifiers, const CvModifiers* routeModifiers,
	const CvCascadeEvalCtx& evalCtx, int (&plotYields)[NUM_YIELD_TYPES], int (*pNatureYields)[NUM_YIELD_TYPES])
{
	// THE ISOLATED PLOT-AS-BASE CALC (modifier.md §2 plot note): per
	// channel -- nature = max(0, terrain + feature + bonus own-output); the improvement floored at −nature
	// (an improvement can consume the nature yield, never drive the pre-route base negative); + route; the
	// whole package floored at 0. Every term is the substrate's own untargeted plot-scope output
	// (plotOwnYield), so the reverse-landed conditioned boosts ride each term automatically.
	for (int iYield = 0; iYield < NUM_YIELD_TYPES; ++iYield)
	{
		const ModifierFamily eFamily = infoYieldFamily(iYield);
		int64_t iNature = plotOwnYield(terrainModifiers, eFamily, evalCtx)
		                + plotOwnYield(featureModifiers, eFamily, evalCtx)
		                + plotOwnYield(bonusModifiers, eFamily, evalCtx);
		if (iNature < 0)
		{
			iNature = 0;
		}
		int64_t iImprovement = plotOwnYield(improvementModifiers, eFamily, evalCtx);
		if (iImprovement < -iNature)
		{
			iImprovement = -iNature;   // floored at −nature (modifier.md §2a basePlotYield row)
		}
		int64_t iTotal = iNature + iImprovement + plotOwnYield(routeModifiers, eFamily, evalCtx);
		if (iTotal < 0)
		{
			iTotal = 0;
		}
		plotYields[iYield] = (int)iTotal;
		if (pNatureYields != NULL)
		{
			// The SUBSTRATE segment, handed back from the one place that already derives it -- a caller
			// needing the pre-improvement value never re-sums the substrate legs itself.
			(*pNatureYields)[iYield] = (int)iNature;
		}
	}
}

int64_t InfoValuation::plotScaledYield(int64_t iBaseTotal, int64_t iInterval, int64_t iAmount)
{
	// A non-positive interval means no scaling is fed in for this channel -- the overwhelmingly common case, so
	// it is the first test rather than a guard tacked on the end.
	if (iInterval <= 0 || iBaseTotal <= 0 || iAmount == 0)
	{
		return iBaseTotal;
	}
	const int64_t iSteps = iBaseTotal / iInterval;   // WHOLE intervals only -- integer division is the mechanic
	if (iSteps <= 0)
	{
		return iBaseTotal;
	}
	const int64_t iScaled = iBaseTotal + iSteps * iAmount;
	return (iScaled < 0) ? 0 : iScaled;
}

int64_t InfoValuation::cityRate(int64_t base, int64_t specialists, int iPercentSum, int64_t extra,
	int64_t* pStackedOut, int64_t* pExtraOut)
{
	// modifier.md §2a: ONE additive percent stack applied once, floored at zero; the EXTRA tier truncates to
	// whole units before re-scaling (the engine's getExtraYield100 order -- a documented integer-truncation
	// gotcha mirrored verbatim, never "fixed").
	//
	// SCALE: iPercentSum is a plain percent (25 = +25%), which is what a percent IS everywhere on this surface --
	// readJson does not scale one (docs/specs/curators/fixed-point-and-scales.md §1 (the x100 fixed-point model): a percentage has no decimals to carry), so the stored
	// sums are plain too and every consumer combines them the same way.
	int64_t iModifier = 100 + (int64_t)iPercentSum;
	if (iModifier < 0)
	{
		iModifier = 0;
	}
	const int64_t iStacked = (base + specialists) * iModifier / 100;
	const int64_t iExtra = 100 * (extra / 100);
	if (pStackedOut != NULL)
	{
		*pStackedOut = iStacked;
	}
	if (pExtraOut != NULL)
	{
		*pExtraOut = iExtra;
	}
	return iStacked + iExtra;
}

int64_t InfoValuation::commerceSplit(int64_t commerceYieldRate, int iSliderPercent, int64_t channelPercentSum,
	int64_t channelDeposits, int64_t productionYieldRate, int iProductionToCommerce,
	CvCommerceSplitTerms* pTerms)
{
	// TIER 1 -- the slider's share of the COMMERCE yield; the slider is a percent (json §3.1).
	int64_t iShare = commerceYieldRate * (int64_t)iSliderPercent / 100;
	// The ONE additive stack (modifier.md §2a), floored at zero exactly as the yield rate's is -- a stack below
	// -100% zeroes the share, it never flips its sign. A stored percent is PLAIN, so it combines directly.
	int64_t iModifier = 100 + channelPercentSum;
	if (iModifier < 0)
	{
		iModifier = 0;
	}
	// TIER 2 -- the process conversion, added AFTER the percentages and never multiplied by them. The production
	// yield truncates to whole hammers BEFORE the authored percent converts it (the engine's order).
	int64_t iProcessConversion = (productionYieldRate / 100) * (int64_t)iProductionToCommerce;
	const int64_t iStackedShare = iShare * iModifier / 100;
	const int64_t iRate = iStackedShare + channelDeposits + iProcessConversion;
	if (pTerms != NULL)
	{
		pTerms->commerceYield = commerceYieldRate;
		pTerms->sliderPercent = iSliderPercent;
		pTerms->share = iShare;
		pTerms->percentSum = (int)channelPercentSum;
		pTerms->stackedShare = iStackedShare;
		pTerms->deposits = channelDeposits;
		pTerms->processConversion = iProcessConversion;
		pTerms->rate = iRate;
	}
	return iRate;
}

namespace
{
	// The channel's CANONICAL AUTHORED UNIT at the reading scope, resolved from the channel's own identity axes
	// -- the census's flat-vs-percent verdict lives beside the vocabulary (infoKindUnit) and is consumed here,
	// never re-decided per getter. A PROPERTY-plane channel carries kind 0 and answers the table's flat default.
	CvCascUnit val_channelCanonicalUnit(int iChannel, CvCascScope eScope)
	{
		const ModifierFamily eFamily = CascadeChannelRegistry::channelFamily(iChannel);
		const int iKind = CascadeChannelRegistry::channelKind(iChannel);
		return infoKindUnit(eFamily, iKind, eScope);
	}

	// WHICH commerce channel this is, or -1 for any other channel. Resolved by CHANNEL IDENTITY through the same
	// family lookup every other read uses -- never by a slot order and never by a hand-kept id list, so a
	// re-minted registry cannot silently re-point it.
	int val_commerceIndexOfChannel(int iChannel)
	{
		if (iChannel < 0)
		{
			return -1;
		}
		for (int iCommerce = 0; iCommerce < NUM_COMMERCE_TYPES; ++iCommerce)
		{
			if (CascadeChannelRegistry::channelLookup(infoCommerceFamily(iCommerce), (int)CHANNEL_AMOUNT, -1) == iChannel)
			{
				return iCommerce;
			}
		}
		return -1;
	}
}

int64_t InfoValuation::realizedChannel(int64_t flatSum, int64_t percentSum, CvCascUnit eCanonicalUnit)
{
	// A PERCENT-unit channel has no flat plane of its own: the ONE additive stack IS its realized value
	// (modifier.md §2a -- purely additive, applied once wherever it later scales something).
	if (eCanonicalUnit == CASC_UNIT_PERCENT || eCanonicalUnit == CASC_UNIT_RAW_PERCENT)
	{
		return percentSum;
	}
	// A FLAT-unit channel is the flat sum the stack scales: the §2 combine with no external base and multiplier
	// deposits identity. The stack floors at zero exactly as the §2a rate's does -- a stack below -100% zeroes
	// the value, it never flips its sign.
	int64_t iModifier = 100 + percentSum;
	if (iModifier < 0)
	{
		iModifier = 0;
	}
	return flatSum * iModifier / 100;
}

int InfoValuation::realizedAtPlot(const CvPlot& plot, int iChannel)
{
	if (iChannel < 0)
	{
		return 0;
	}
	// PLOT is the bottom of the spine and the ONE scope with no upper chain: a per-plot value resolves in
	// isolation as one base package BEFORE any city-level stack runs (modifier.md §2 plot-as-base), so an upper
	// scope's percent must never reach it -- that percent applies once, later, to the city's already-summed
	// base, and applying it here as well would scale the same magnitude twice. The plot carries no receiver
	// slot (nothing is consumed at plot scope), so there is no maintained sum to prefer over the combine.
	const int64_t iFlatSum = plot.getCascadePackage().readFlat(iChannel);
	const int64_t iPercentSum = plot.getCascadePackage().readPercent(iChannel);
	return (int)realizedChannel(iFlatSum, iPercentSum, val_channelCanonicalUnit(iChannel, CASC_SCOPE_PLOT));
}

// The TIERED form (modifier.md §2a): the UPPER legs are TIER 1 BASE -- an empire/team flat is a free-city
// yield or its kin, which the percent stack MULTIPLIES -- while the CITY's own flat is the TIER 2 EXTRA that
// is added after it. Only building flats belong in that second tier, and they are exactly what a city-scope
// flat is. ⛔ Summing the three into one number and passing it as `extra` silently strips the multiplier from
// every upper-scope flat.
void InfoValuation::rolledLegsAtCity(const CvCity& city, int iChannel, int64_t& upperFlatSum,
	int64_t& cityFlatSum, int64_t& percentSum)
{
	upperFlatSum = 0;
	cityFlatSum = 0;
	percentSum = 0;
	if (iChannel < 0)
	{
		return;
	}
	const PlayerTypes eOwner = city.getOwner();
	if (eOwner != NO_PLAYER)
	{
		const CvPlayer& owner = GET_PLAYER(eOwner);
		const CvTeam& team = GET_TEAM(owner.getTeam());
		upperFlatSum += team.getCascadePackage().readFlat(iChannel);
		percentSum += team.getCascadePackage().readPercent(iChannel);
		upperFlatSum += owner.getCascadePackage().readFlat(iChannel);
		percentSum += owner.getCascadePackage().readPercent(iChannel);
	}
	cityFlatSum += city.getBuildingYields().readFlat(iChannel);
	percentSum += city.getCityPercents().readPercent(iChannel);
	// what events and votes left on the city: persisted beside the packages, summed here (cascade §03)
	cityFlatSum += city.eventBuildingFlat(iChannel);
	percentSum += city.eventPercent(iChannel);
}

void InfoValuation::rolledLegsAtCity(const CvCity& city, int iChannel, int64_t& flatSum, int64_t& percentSum)
{
	flatSum = 0;
	percentSum = 0;
	if (iChannel < 0)
	{
		return;
	}
	// The UPPER legs exist only while the city has an owner: an ownerless city has no empire or team to sit
	// under, so its chain is its own package alone rather than an invalid index.
	const PlayerTypes eOwner = city.getOwner();
	if (eOwner != NO_PLAYER)
	{
		const CvPlayer& owner = GET_PLAYER(eOwner);
		const CvTeam& team = GET_TEAM(owner.getTeam());
		flatSum += team.getCascadePackage().readFlat(iChannel);
		percentSum += team.getCascadePackage().readPercent(iChannel);
		flatSum += owner.getCascadePackage().readFlat(iChannel);
		percentSum += owner.getCascadePackage().readPercent(iChannel);
	}
	flatSum += city.getBuildingYields().readFlat(iChannel);
	//	⛔ THE SPECIALIST PLANE IS PART OF THIS SUM, AND OMITTING IT DROPPED EVERY DEPOSIT ON IT.
	//	§2 is ONE formula with ONE Σflat -- `(base + Σflat) × (100 + Σpercent)/100` -- so every flat on the
	//	channel sums here, whichever plane holds it. A specialist's flats live on their own plane only because
	//	their COMBINE POSITION differs in the two-tier RATE (§2a: BASE × modifier + EXTRA), which is the
	//	yield/commerce rate cityReceiverRate computes and which takes the planes as separate arguments.
	//	⚠ THIS leg serves the channels that have no such rate, where §2 applies unreduced and there is one flat
	//	sum with no tier to keep apart -- so leaving the plane out preserved no distinction, it simply discarded
	//	the deposits. A yield is one channel and they combine where needed; a specialist is not excluded from
	//	the combine.
	//	⚑ Measured: 26 specialists author a wellbeing channel alone (SPECIALIST_CELEBRITY +2 happiness,
	//	SPECIALIST_DOCTOR +1.5 health, the settled citizen/slave penalties), and not one reached a city.
	flatSum += city.getSpecialistYields().readFlat(iChannel);
	percentSum += city.getCityPercents().readPercent(iChannel);
	flatSum += city.eventBuildingFlat(iChannel);
	percentSum += city.eventPercent(iChannel);
}


namespace
{
	//	The owner's HELD traits, as their ACTIVE-SET records: a BARE FETCH of the maintained store, reached through
	//	the empire context the eval ctx already carries ([contexts.md] -- the HAVE axis is read through the scope's
	//	context, never by an ad-hoc reach into CvPlayer).
	//	⚑ The store exists because ENUMERATING the held set is a SCAN while TESTING one trait is a hop: off the
	//	has-array this question walked all 369 trait records to rediscover the handful a leader carries, on every
	//	realized read. It is now fed by the trait facts and read here as a fetch (Engine/TraitContext.h).
	void val_collectHeldTraits(const CvCascadeEvalCtx& evalCtx, std::vector<TraitContext::HeldTrait>& heldTraits)
	{
		if (evalCtx.empireContext == NULL)
		{
			return;
		}
		evalCtx.empireContext->heldTraits(heldTraits);
	}

	//	One specialist's per-unit value contributed by the owner's HELD traits, keyed by that specialist
	//	(modifier.md §4). The caller collects the active-set records once and passes them in, so this is a walk
	//	of the handful a player holds rather than of the trait registry.
	//	⚠ Every authored entry of this shape is a FLAT at empire scope (1232 across the seven yield/commerce
	//	families), which is why the keyed sum -- which matches family/kind/target but no unit axis -- is exact
	//	here; a percent authored on this address later would need the unit split before this could stay.
}

// THE SPECIALIST TERM (see the header): the ONE fold every reader of it uses.
int64_t InfoValuation::specialistTerm(const CvCity& city, int iChannel, const CvCascadeEvalCtx& evalCtx,
	std::vector<SpecialistTermRow>* pRowsOut, const std::vector<TraitContext::HeldTrait>* pHeldTraits)
{
	if (pRowsOut != NULL)
	{
		// Cleared before any early return, so a caller never reads rows left over from a previous channel.
		pRowsOut->clear();
	}
	if (iChannel < 0)
	{
		return 0;
	}
	int64_t iSpecialists = 0;
	const ModifierFamily eFamily = CascadeChannelRegistry::channelFamily(iChannel);
	const int iKind = CascadeChannelRegistry::channelKind(iChannel);
	// ⚖ THE TRAIT LEG (modifier.md §4, the per-set carve-out). A trait's specialist boost stays SOURCE-SIDE,
	// keyed by the specialist, because a specialist is ONE shared file while a split trait carries DIFFERENT
	// values in the simple and complex sets -- inverting it onto the specialist would force one value across
	// both and break that separation. So it is read from the ACTIVE trait set and applied x the city's count,
	// exactly like the specialist's own per-unit value beside it.
	// ⚑ The held set is fetched ONCE here, never per specialist: the fold is (specialists x held traits), so the
	// inner loop iterates the handful the player holds and nothing rediscovers it per item.
	const int iSpecialistsSegment = keyedTargetSegment("specialists");
	// ⛔ The caller normally hands its own list in -- cityReceiverRate needs the same one for the improvement leg,
	// and a shared list is what keeps the two legs reading identical state within one call.
	std::vector<TraitContext::HeldTrait> kOwnHeldTraits;
	if (pHeldTraits == NULL && iSpecialistsSegment != (int)TARGET_SEGMENT_NONE)
	{
		val_collectHeldTraits(evalCtx, kOwnHeldTraits);
	}
	const std::vector<TraitContext::HeldTrait>& heldTraits =
		(pHeldTraits != NULL) ? *pHeldTraits : kOwnHeldTraits;
	//	⛔ THE TRAIT FOLD IS COLLECTED ONCE PER TRAIT, NOT RE-WALKED PER SPECIALIST. keyedTargetSum walks the
	//	trait's whole CONDITIONED range and evaluates each entry's gate, so asking it per (specialist x trait)
	//	re-walked and re-evaluated that range ~40 times per trait -- specialists x traits x entries, on the
	//	city rate read. The collect twin answers every specialist key in ONE walk, which is exactly why it
	//	exists; the totals are then indexed per specialist below.
	std::vector<int64_t> aiTraitPerSpecialist;
	if (iSpecialistsSegment != (int)TARGET_SEGMENT_NONE && !heldTraits.empty())
	{
		aiTraitPerSpecialist.assign((size_t)GC.getNumSpecialistInfos(), (int64_t)0);
		std::vector<int64_t> aiOneTrait;
		for (size_t iHeld = 0; iHeld < heldTraits.size(); ++iHeld)
		{
			if (heldTraits[iHeld].info == NULL) continue;
			collectKeyedTargetSums(heldTraits[iHeld].info->getModifiers(), eFamily, iKind,
				iSpecialistsSegment, evalCtx, aiOneTrait);
			const size_t iLimit = std::min(aiOneTrait.size(), aiTraitPerSpecialist.size());
			for (size_t k = 0; k < iLimit; ++k)
			{
				aiTraitPerSpecialist[k] += aiOneTrait[k];
			}
		}
	}

	//	⛔ The FREE-TYPED counts are fetched ONCE, for the same reason the held traits above are: the per-type
	//	read is a slice of a walk over the eval ctx, the city's operating set and the whole empire, so asking
	//	it per specialist makes the census quadratic. Paid only when a census is actually being built.
	std::vector<int64_t> aiFreeSpecialists;
	if (pRowsOut != NULL)
	{
		city.getFreeSpecialists(aiFreeSpecialists);
	}
	for (int iSpecialist = 0; iSpecialist < GC.getNumSpecialistInfos(); ++iSpecialist)
	{
		const int iCount = city.getSpecialistCount((SpecialistTypes)iSpecialist);
		if (iCount > 0)
		{
			const int64_t iPerUnit = groupSumAt(
				GC.getSpecialistInfo((SpecialistTypes)iSpecialist).getModifiers(),
				eFamily, iKind, CASC_UNIT_FLAT, CASC_SCOPE_CITY, evalCtx)
				+ (iSpecialist < (int)aiTraitPerSpecialist.size()
					? aiTraitPerSpecialist[iSpecialist] : (int64_t)0);
			iSpecialists += iCount * iPerUnit;
			if (pRowsOut != NULL)
			{
				SpecialistTermRow kRow;
				kRow.specialist = iSpecialist;
				kRow.assigned = iCount;
				kRow.freeTyped = (int)(aiFreeSpecialists[iSpecialist] / 100);
				kRow.perUnit = iPerUnit;
				kRow.contribution = iCount * iPerUnit;
				pRowsOut->push_back(kRow);
			}
		}
		else if (pRowsOut != NULL)
		{
			// CENSUS ONLY -- a type the city holds ONLY as free-typed contributes nothing today, and an absent row
			// would report that as "the city has no such specialist" rather than as the gap it is. The extra fold
			// is paid only when the census asks; the value path above never reaches here.
			const int iFreeTyped = (int)(aiFreeSpecialists[iSpecialist] / 100);
			if (iFreeTyped > 0)
			{
				SpecialistTermRow kRow;
				kRow.specialist = iSpecialist;
				kRow.assigned = 0;
				kRow.freeTyped = iFreeTyped;
				kRow.perUnit = groupSumAt(
					GC.getSpecialistInfo((SpecialistTypes)iSpecialist).getModifiers(),
					eFamily, iKind, CASC_UNIT_FLAT, CASC_SCOPE_CITY, evalCtx)
					+ (iSpecialist < (int)aiTraitPerSpecialist.size()
						? aiTraitPerSpecialist[iSpecialist] : (int64_t)0);
				kRow.contribution = 0;
				pRowsOut->push_back(kRow);
			}
		}
	}
	return iSpecialists;
}

// THE CITY RECEIVER (see the header): the §2a rate, re-summed from the members it is made of.
int64_t InfoValuation::cityReceiverRate(const CvCity& city, int iChannel, CityRateTerms* pTermsOut)
{
	if (pTermsOut != NULL)
	{
		// Fully defined before any early return, so a caller never reads a half-filled census.
		pTermsOut->plotBase = 0;
		pTermsOut->plotNature = 0;
		pTermsOut->plotImprovement = 0;
		pTermsOut->plotRest = 0;
		pTermsOut->plotRoute = 0;
		pTermsOut->tradeYield = 0;
		pTermsOut->goldenAge = 0;
		pTermsOut->upperFlat = 0;
		pTermsOut->specialists = 0;
		pTermsOut->cityFlat = 0;
		pTermsOut->percentSum = 0;
		pTermsOut->workedPlots = 0;
		pTermsOut->traitImprovements = 0;
		pTermsOut->stackInput = 0;
		pTermsOut->stacked = 0;
		pTermsOut->extraAdded = 0;
		pTermsOut->rate = 0;
		pTermsOut->specialistRows.clear();
		pTermsOut->traitImprovementRows.clear();
	}
	if (iChannel < 0)
	{
		return 0;
	}
	// BASE -- the Σ over this city's WORKED PLOTS of their own package flats, read as a MAINTAINED SLOT.
	//
	// ⛔ IT IS NOT RE-SUMMED HERE ANY MORE, and that is the whole point: this function is reached from
	// CvCity::getYields, which is specified as a BARE FETCH, and it was walking the city's entire plot ring on
	// every call. [state-repositories.md] names this exact shape with this exact caller -- "re-summing the radius
	// on every getPlotYield call turns the game's hottest read O(radius) ... measured at 913M plot reads in one
	// turn inside the governor's valuation" -- and it hung a late-game turn outright, on a saturated core with
	// every log silent, because a spin emits nothing.
	// ⛑ The slot is maintained by two legs that are total together: the RESOLVE delta (foldPlotSegment in
	// CvModifierConsumer) and the WORKED membership fact (applyWorkedPlot). See CvCascadePackage::plotBaseFlat.
	int64_t iPlotBase = city.getPlotYields().readPlotBaseFlat(iChannel);
	int64_t iPlotNature = 0;
	int64_t iPlotImprovement = 0;
	int64_t iPlotRest = 0;
	int64_t iPlotRoute = 0;
	int iWorkedPlots = 0;
	std::map<int, int> kWorkedImprovements;   // improvement id -> worked tiles carrying it (the trait leg's key)
	int64_t iBase = iPlotBase;
	int64_t iTraitImprovements = 0;
	// ⛔ ONE ctx and ONE held-trait fetch per call, shared by both trait legs below -- building either per leg
	// would resolve the same state twice for one read.
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(city.getCityContext(), GET_PLAYER(city.getOwner()).getEmpireContext(), NULL, evalCtx);
	std::vector<TraitContext::HeldTrait> kHeldTraits;
	val_collectHeldTraits(evalCtx, kHeldTraits);

	// ⚖ THE RING WALK SURVIVES, BUT ONLY FOR THE TWO THINGS THE SLOT CANNOT ANSWER -- and neither is on the
	// hot path. The CENSUS wants the per-segment decomposition and the worked-plot count; the TRAIT IMPROVEMENT
	// LEG below wants which improvements this city actually works. A plain rate read (pTermsOut == NULL) with no
	// improvement-keyed trait entry needs neither, and that is the read the AI takes per candidate.
	// ⚠ The pre-check mirrors the leg's own filter exactly; if the two ever drift, the leg silently stops
	// contributing. It is written here rather than shared because the leg needs the MATCHED entry and this needs
	// only to know one exists.
	bool bNeedWorkedImprovements = false;
	{
		const int iPrecheckSegment = keyedTargetSegment("improvements");
		if (iPrecheckSegment != (int)TARGET_SEGMENT_NONE)
		{
			const ModifierFamily ePrecheckFamily = CascadeChannelRegistry::channelFamily(iChannel);
			const int iPrecheckKind = CascadeChannelRegistry::channelKind(iChannel);
			for (size_t iTrait = 0; iTrait < kHeldTraits.size() && !bNeedWorkedImprovements; ++iTrait)
			{
				const CvModifiers* pPrecheckModifiers = kHeldTraits[iTrait].info->getModifiers();
				if (pPrecheckModifiers == NULL)
				{
					continue;
				}
				// ⚑ The keyed view, family-ranged, for the same reason the legs below take it: this
				// ran over EVERY entry of every held trait, on every call, only to decide whether the ring walk
				// below is needed at all -- and the answer is a constant for a (player, channel), so the scan was
				// the cost of asking a question whose answer could not have moved.
				size_t iPrecheckBegin = 0;
				size_t iPrecheckEnd = 0;
				pPrecheckModifiers->keyedRange(ePrecheckFamily, iPrecheckBegin, iPrecheckEnd);
				const std::vector<const CvModEntry*>& kPrecheckEntries = pPrecheckModifiers->keyed();
				for (size_t iEntry = iPrecheckBegin; iEntry < iPrecheckEnd; ++iEntry)
				{
					const CvModEntry& kEntry = *kPrecheckEntries[iEntry];
					if (kEntry.targetSeg == iPrecheckSegment
					&& (iPrecheckKind < 0 || kEntry.kind == iPrecheckKind)
					&&  kEntry.unitQual == NULL
					&&  val_scopeFolds(kEntry.scope))
					{
						bNeedWorkedImprovements = true;
						break;
					}
				}
			}
		}
	}
	if (pTermsOut != NULL || bNeedWorkedImprovements)
	{
		const int iNumPlots = city.getNumCityPlots();
		for (int iPlotIndex = 0; iPlotIndex < iNumPlots; ++iPlotIndex)
		{
			if (!city.isWorkingPlot(iPlotIndex))
			{
				continue;
			}
			const CvPlot* pWorkedPlot = city.getCityIndexPlot(iPlotIndex);
			if (pWorkedPlot != NULL)
			{
				// ⚠ The census reads the SEGMENTS the total is made of rather than re-deriving them beside it
				// (docs/architecture/patterns.md §DRY (single implementation)). It deliberately does NOT re-sum the total: pTermsOut->plotBase
				// reports the SLOT, which is the number every consumer actually uses. ⛔ The two are NOT expected
				// to agree, and reading a gap as drift is the standing misreading: the whole §2a plot resolve
				// sits between them -- the floors, the city-centre block, both scaling legs, the golden-age
				// addend and the MinCity floor, none of which is a stored segment ([http-endpoints.md] carries
				// the attribution).
				if (pTermsOut != NULL)
				{
					iPlotNature += pWorkedPlot->getCascadePackage().readSubstrateFlat(iChannel);
					iPlotImprovement += pWorkedPlot->getCascadePackage().readImprovementFlat(iChannel);
					iPlotRest += pWorkedPlot->getCascadePackage().readRestFlat(iChannel);
					iPlotRoute += pWorkedPlot->getCascadePackage().readRouteFlat(iChannel);
				}
				// the improvement this worked tile carries -- the key the trait leg below is summed against
				const ImprovementTypes eWorkedImprovement = pWorkedPlot->getImprovementType();
				if (eWorkedImprovement != NO_IMPROVEMENT)
				{
					++kWorkedImprovements[(int)eWorkedImprovement];
				}
				++iWorkedPlots;
			}
		}
	}
	// ⚖ THE TRAIT IMPROVEMENT LEG (modifier.md §4, the per-set carve-out). A building's / civic's / tech's
	// `<yield>.<scope>.improvements.{IMPROVEMENT_X}` is REVERSE-LANDED onto the improvement at plot scope and so
	// arrives inside plotBase above; a TRAIT's is deliberately NEVER landed (CvReversePass::rp_landOwnOutput),
	// because a split trait carries different values in the simple and complex sets while an improvement is ONE
	// shared file -- landing it would force a single value across both sets.
	// ⇒ So the trait side is read SOURCE-SIDE here, per worked tile carrying that improvement, which is exactly
	// what the landed path resolves to. 610 authored entries reached nothing before this.
	// ⚠ It joins BASE (not the post-stack EXTRA) for the same reason: the landed equivalents are plot flats, so
	// they sit inside the percent stack, and a trait entry that skipped it would be worth measurably less than
	// the identical civic entry beside it.
	if (!kWorkedImprovements.empty())
	{
		const int iImprovementsSegment = keyedTargetSegment("improvements");
		if (iImprovementsSegment != (int)TARGET_SEGMENT_NONE)
		{
			// ⚖ ONE WALK PER SOURCE, not a keyed lookup per (improvement x trait) -- "the read is per-source and
			// cheap because it iterates the handful an entity AUTHORED" ([modifier.md §5]). Each held trait's
			// compiled entry list is walked ONCE and its improvements-keyed rows are matched against the tiles
			// this city actually works; the alternative re-walked the family's conditioned range once per
			// (improvement x trait), which is the per-read cost the compiled plane exists to remove.
			// ⚠ The entry list is COMPLETE -- unconditioned entries are retained beside the conditioned ones
			// ([patterns.md]: the folded sums are a derived fast plane, never a replacement) -- so this single
			// pass covers both, and an unconditioned entry simply has no gate for `applies` to refuse.
			const ModifierFamily eImprovementFamily = CascadeChannelRegistry::channelFamily(iChannel);
			const int iImprovementKind = CascadeChannelRegistry::channelKind(iChannel);
			for (size_t iTrait = 0; iTrait < kHeldTraits.size(); ++iTrait)
			{
				const CvModifiers* pTraitModifiers = kHeldTraits[iTrait].info->getModifiers();
				if (pTraitModifiers == NULL)
				{
					continue;
				}
				const std::vector<CvModEntry*>& kTraitEntries = pTraitModifiers->entries();
				for (size_t iEntry = 0; iEntry < kTraitEntries.size(); ++iEntry)
				{
					const CvModEntry& kEntry = *kTraitEntries[iEntry];
					if (kEntry.family != eImprovementFamily
					||  kEntry.targetSeg != iImprovementsSegment
					||  kEntry.targetFk < 0
					|| (iImprovementKind >= 0 && kEntry.kind != iImprovementKind)
					||  kEntry.unitQual != NULL
					|| !val_scopeFolds(kEntry.scope))    // the experienced-here fold set, as the point form
					{
						continue;
					}
					const std::map<int, int>::const_iterator itWorked =
						kWorkedImprovements.find(kEntry.targetFk);
					if (itWorked == kWorkedImprovements.end())
					{
						continue;   // authored for an improvement no worked tile of this city carries
					}
					if (!MMKernel::audienceOk(kEntry.aiOnly, evalCtx)
					|| !MMKernel::applies(kEntry.enabled, kEntry.disabled, evalCtx))
					{
						continue;
					}
					const int64_t iPerTile = MMKernel::perScale(kEntry, evalCtx, kEntry.value);
					const int64_t iContribution = iPerTile * itWorked->second;
					iBase += iContribution;
					iTraitImprovements += iContribution;
					// ⚑ The census row comes OUT of this fold, never a second walk beside it: a decomposition
					// that recomputed itself could disagree with the number it claims to explain
					// (docs/architecture/patterns.md §DRY (single implementation)).
					if (pTermsOut != NULL)
					{
						TraitImprovementRow kTraitRow;
						kTraitRow.trait = kHeldTraits[iTrait].id;
						kTraitRow.improvement = kEntry.targetFk;
						kTraitRow.workedTiles = itWorked->second;
						kTraitRow.perTile = iPerTile;
						kTraitRow.contribution = iContribution;
						pTermsOut->traitImprovementRows.push_back(kTraitRow);
					}
				}
			}
		}
	}
	int64_t iTradeYield = 0;
	int64_t iGoldenAgeYield = 0;
	// ⚖ THE TRADE-ROUTE YIELD IS TIER 1 BASE, NOT AN EXTRA (modifier.md §2a): it is the ONE sanctioned live-yield
	// INPUT -- the cascade cannot re-derive the trade NETWORK, so the engine owns that calculation
	// (north-star.md KEEP) and its value is FOLDED IN here, where the percent stack still multiplies it.
	// ⛔ It is NOT commerce-only: the yield a route delivers per channel is the route PROFIT scaled by the
	// PLAYER's own per-yield trade modifier (CvCity::calculateTradeYield -> CvPlayer::getTradeYieldModifier), so
	// a player carrying a food trade modifier genuinely eats off its routes. There is no per-yield modifier on
	// CvYieldInfo to consult, and assuming one reads food's contribution as zero.
	// ⚑ NO CONVERSION HAPPENS HERE, and the absence is deliberate: the store is ×100 like every other amount, so
	// the fold is a plain add. ⛔ A `× 100` on this line would mean the store had been reduced somewhere upstream
	// — a round trip that keeps the scale and throws the FRACTION away, right under the percent stack
	// ([fixed-point-and-scales.md §4c-bis]).
	for (int iYield = 0; iYield < NUM_YIELD_TYPES; ++iYield)
	{
		if (CascadeChannelRegistry::channelLookup(infoYieldFamily(iYield), (int)CHANNEL_AMOUNT, -1) == iChannel)
		{
			iTradeYield = (int64_t)city.getTradeYield((YieldTypes)iYield);
			iBase += iTradeYield;
			break;
		}
	}
	// ⚖ THE GOLDEN-AGE YIELD IS TIER 1 BASE TOO (modifier.md §2a / §3, golden-age.md): the player-wide
	// golden-age yield is the PERMANENT engine member-mirror `{ch}.empire.goldenAge.flat`, so it carries its own
	// MEMBER and therefore its own channel -- a plain package read at the empire, never a re-walk of the traits
	// that fed it. It applies only while the golden age holds, which is the whole of what the mirror means.
	const PlayerTypes eBaseOwner = city.getOwner();
	if (eBaseOwner != NO_PLAYER && GET_PLAYER(eBaseOwner).hasStatus(PLAYERSTATUS_GOLDEN_AGE))
	{
		for (int iYield = 0; iYield < NUM_YIELD_TYPES; ++iYield)
		{
			if (CascadeChannelRegistry::channelLookup(infoYieldFamily(iYield), (int)CHANNEL_AMOUNT, -1) != iChannel)
			{
				continue;
			}
			const int iGoldenChannel = CascadeChannelRegistry::channelLookup(
				infoYieldFamily(iYield), (int)CHANNEL_GOLDEN_AGE, -1);
			if (iGoldenChannel >= 0)
			{
				iGoldenAgeYield = GET_PLAYER(eBaseOwner).getCascadePackage().readFlat(iGoldenChannel);
				iBase += iGoldenAgeYield;
			}
			break;
		}
	}
	int64_t iUpperFlatSum = 0;
	int64_t iCityFlatSum = 0;
	int64_t iPercentSum = 0;
	rolledLegsAtCity(city, iChannel, iUpperFlatSum, iCityFlatSum, iPercentSum);
	// the upper legs join the BASE the stack multiplies; only the city's own flats are the post-stack EXTRA
	// ⚖ THE SPECIALIST TERM IS A BARE FETCH off the city's SPECIALIST plane -- a maintained sum, applied by the
	// specialist fact ([state-repositories.md] § THE ORIGIN RULE), never a read-time walk over the registry.
	// It holds FLATS ONLY: a percent a specialist authors is an ordinary city modifier and is already in the
	// stack below, so this joins BASE and takes that one stack exactly as the worked plots do.
	const int64_t iSpecialists = city.getSpecialistYields().readFlat(iChannel);
	// The per-type census ROWS only -- the decomposition the [MODIFIER] specialistRead line renders, which a
	// summed plane cannot itemise. ⛔ Its return is NOT the value: that is the plane above.
	if (pTermsOut != NULL)
	{
		specialistTerm(city, iChannel, evalCtx, &pTermsOut->specialistRows, &kHeldTraits);
	}
	int64_t iStacked = 0;
	int64_t iExtraAdded = 0;
	const int64_t iRate = cityRate(iBase + iUpperFlatSum, iSpecialists, (int)iPercentSum, iCityFlatSum, &iStacked, &iExtraAdded);
	if (pTermsOut != NULL)
	{
		pTermsOut->traitImprovements = iTraitImprovements;
		pTermsOut->stackInput = iBase + iUpperFlatSum + iSpecialists;
		pTermsOut->stacked = iStacked;
		pTermsOut->extraAdded = iExtraAdded;
		pTermsOut->plotBase = iPlotBase;
		pTermsOut->plotNature = iPlotNature;
		pTermsOut->plotImprovement = iPlotImprovement;
		pTermsOut->plotRest = iPlotRest;
		pTermsOut->plotRoute = iPlotRoute;
		pTermsOut->tradeYield = iTradeYield;
		pTermsOut->goldenAge = iGoldenAgeYield;
		pTermsOut->upperFlat = iUpperFlatSum;
		pTermsOut->specialists = iSpecialists;
		pTermsOut->cityFlat = iCityFlatSum;
		pTermsOut->percentSum = (int)iPercentSum;
		pTermsOut->workedPlots = iWorkedPlots;
		pTermsOut->rate = iRate;
	}
	return iRate;
}

int64_t InfoValuation::cityYieldBreakdown(const CvCity& city, YieldTypes eYield, CvCityBreakdown& kBreakdown)
{
	return cityRateBreakdown(city,
		CascadeChannelRegistry::channelLookup(infoYieldFamily(eYield), (int)CHANNEL_AMOUNT, -1), kBreakdown, NULL);
}

int64_t InfoValuation::cityRateBreakdown(const CvCity& city, int iChannel, CvCityBreakdown& kBreakdown,
	const CvCommerceSplitTerms* pShare)
{
	if (iChannel < 0 || city.getOwner() == NO_PLAYER)
	{
		return 0;
	}
	CityRateTerms kTerms;
	const int64_t iRate = cityReceiverRate(city, iChannel, &kTerms);
	int64_t iShare = 0;
	int64_t iStackedShare = 0;
	if (pShare != NULL)
	{
		iShare = pShare->share;
		iStackedShare = pShare->stackedShare;
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_SLIDER_SHARE, iShare, pShare->sliderPercent);
	}

	// ---- BASE, in the combine's order ----
	kBreakdown.addAmount(CITY_BREAKDOWN_TERM_WORKED_TILES, kTerms.plotBase, kTerms.workedPlots);
	{
		std::map<const CvInfo*, int64_t> kPerTrait;
		for (size_t iRow = 0; iRow < kTerms.traitImprovementRows.size(); ++iRow)
		{
			kPerTrait[(const CvInfo*)MMKernel::traitData(kTerms.traitImprovementRows[iRow].trait)] +=
				kTerms.traitImprovementRows[iRow].contribution;
		}
		kBreakdown.addSourceLines(kPerTrait, CITY_BREAKDOWN_AMOUNT, kTerms.traitImprovements);
	}
	kBreakdown.addAmount(CITY_BREAKDOWN_TERM_TRADE_ROUTES, kTerms.tradeYield);
	kBreakdown.addAmount(CITY_BREAKDOWN_TERM_GOLDEN_AGE, kTerms.goldenAge);
	{
		// The team and empire flats rolled down to this city, one line per source that deposited them.
		std::vector<RefusedDeposit> kUpperDeposits;
		upperScopeDeposits(GET_PLAYER(city.getOwner()), iChannel, kUpperDeposits);
		std::map<const CvInfo*, int64_t> kPerSource;
		for (size_t iDeposit = 0; iDeposit < kUpperDeposits.size(); ++iDeposit)
		{
			const RefusedDeposit& kDeposit = kUpperDeposits[iDeposit];
			if (kDeposit.bApplied && !kDeposit.bPercentSide && kDeposit.iChannel == iChannel && kDeposit.pSource != NULL)
			{
				kPerSource[kDeposit.pSource] += kDeposit.iValue;
			}
		}
		kBreakdown.addSourceLines(kPerSource, CITY_BREAKDOWN_AMOUNT, kTerms.upperFlat);
	}
	{
		int64_t iNamedSpecialists = 0;
		for (size_t iRow = 0; iRow < kTerms.specialistRows.size(); ++iRow)
		{
			const SpecialistTermRow& kRow = kTerms.specialistRows[iRow];
			kBreakdown.addSourceAmount(&GC.getSpecialistInfo((SpecialistTypes)kRow.specialist), kRow.contribution, kRow.assigned);
			iNamedSpecialists += kRow.contribution;
		}
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_OTHER, kTerms.specialists - iNamedSpecialists);
	}

	// ---- the PERCENT stack over BASE + specialists (+ the slider share, stacked on its own) ----
	if (kTerms.percentSum != 0)
	{
		kBreakdown.addSubtotal(kTerms.stackInput + iShare);
		kBreakdown.addPercentSources(city, iChannel, kTerms.percentSum);
		const int64_t iModifier = std::max<int64_t>(0, 100 + (int64_t)kTerms.percentSum);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_FRACTION_DROPPED,
			kTerms.stacked + iStackedShare - (kTerms.stackInput + iShare) * iModifier / 100);
	}

	// ---- EXTRA: the city's own flats, added after the stack with their fraction dropped ----
	if (kTerms.cityFlat != 0)
	{
		kBreakdown.addSubtotal(kTerms.stacked + iStackedShare);
		std::vector<RefusedDeposit> kCityDeposits;
		cityRefusedDeposits(city, iChannel, kCityDeposits);
		std::map<const CvInfo*, int64_t> kPerSource;
		for (size_t iDeposit = 0; iDeposit < kCityDeposits.size(); ++iDeposit)
		{
			const RefusedDeposit& kDeposit = kCityDeposits[iDeposit];
			if (kDeposit.bApplied && !kDeposit.bPercentSide && kDeposit.iChannel == iChannel && kDeposit.pSource != NULL)
			{
				kPerSource[kDeposit.pSource] += kDeposit.iValue;
			}
		}
		kBreakdown.addSourceLines(kPerSource, CITY_BREAKDOWN_AMOUNT, kTerms.cityFlat);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_FRACTION_DROPPED, kTerms.extraAdded - kTerms.cityFlat);
	}
	return iRate;
}

int InfoValuation::routeGatedTradeModifier(const CvCity& city, const CvCity& partner, CvCityBreakdown* pBreakdown)
{
	if (city.getOwner() == NO_PLAYER || partner.getOwner() == NO_PLAYER)
	{
		return 0;
	}
	const CvPlayer& owner = GET_PLAYER(city.getOwner());
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(city.getCityContext(), owner.getEmpireContext(), NULL, evalCtx);
	evalCtx.counterpart = &GET_PLAYER(partner.getOwner()).getEmpireContext();
	// A gated deposit counts where its source deposited -- the city's buildings into the city's package, the
	// owner's civics, traits and techs into the empire and team packages -- at the multiplicity it applied there.
	const CvCascScope aeScopes[3] = { CASC_SCOPE_CITY, CASC_SCOPE_EMPIRE, CASC_SCOPE_TEAM };
	const ContextDict* apApplied[3] = {
		&city.getBuildingYields().appliedSources,
		&owner.getCascadePackage().appliedSources,
		&GET_TEAM(owner.getTeam()).getCascadePackage().appliedSources
	};
	const CvCascPredKind aePredicates[2] = { CASC_PRED_IS_FOREIGN, CASC_PRED_SHARES_CIVIC };
	int64_t iModifier = 0;
	for (int iPredicate = 0; iPredicate < 2; ++iPredicate)
	{
		const std::vector<DepositIndex::GatedDeposit>* pGated = DepositIndex::gatedByPredicate(aePredicates[iPredicate]);
		if (pGated == NULL)
		{
			continue;
		}
		for (size_t iGated = 0; iGated < pGated->size(); ++iGated)
		{
			const DepositIndex::GatedDeposit& kGated = (*pGated)[iGated];
			if (kGated.deposit == NULL || kGated.deposit->entry == NULL)
			{
				continue;
			}
			const CvModEntry& kEntry = *kGated.deposit->entry;
			if (kEntry.family != MODFAM_TRADE_ROUTES || kEntry.kind != (int)TRADE_ROUTE_MODIFIER)
			{
				continue;
			}
			// A deposit gated on both predicates sits in both lists; the IS_FOREIGN pass has counted it.
			if (aePredicates[iPredicate] == CASC_PRED_SHARES_CIVIC
				&& (CvConditionQuery::hasPredicate(kEntry.enabled, CASC_PRED_IS_FOREIGN)
					|| CvConditionQuery::hasPredicate(kEntry.disabled, CASC_PRED_IS_FOREIGN)))
			{
				continue;
			}
			int iScope = 0;
			while (iScope < 3 && !apApplied[iScope]->has(kGated.sourceIndex))
			{
				++iScope;
			}
			if (iScope == 3)
			{
				continue;
			}
			// SHARES_CIVIC asks about the deposit's own civic, so the walk names it (the source slot).
			CvCascadeEvalCtx kSourceCtx = evalCtx;
			if (dynamic_cast<const CvCivicInfo*>(kGated.source) != NULL)
			{
				kSourceCtx.civic = GC.getInfoTypeForString(kGated.source->getType());
			}
			// THE ONE RESOLVE decides the scope the entry lands at; the first package its source deposited into
			// where it resolves is where it counts.
			for (; iScope < 3; ++iScope)
			{
				const int iMultiplicity = apApplied[iScope]->count(kGated.sourceIndex);
				int iEntryChannel = -1;
				bool bEntryPercent = false;
				int64_t iEntryValue = 0;
				if (iMultiplicity > 0 && MMKernel::resolveEntry(kEntry, iMultiplicity, aeScopes[iScope], kSourceCtx, NULL,
					false, iEntryChannel, bEntryPercent, iEntryValue))
				{
					iModifier += iEntryValue;
					if (pBreakdown != NULL)
					{
						pBreakdown->addSourcePercent(kGated.source, (int)iEntryValue);
					}
					break;
				}
			}
		}
	}
	return (int)iModifier;
}

void InfoValuation::addFlatSourceLines(const CvCity& city, int iChannel, int64_t iFlatSum, CvCityBreakdown& kBreakdown)
{
	if (iChannel < 0 || city.getOwner() == NO_PLAYER)
	{
		return;
	}
	// The specialists by type, with how many are assigned.
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(city.getCityContext(), GET_PLAYER(city.getOwner()).getEmpireContext(), NULL, evalCtx);
	std::vector<SpecialistTermRow> kRows;
	specialistTerm(city, iChannel, evalCtx, &kRows);
	int64_t iSpecialists = 0;
	for (size_t iRow = 0; iRow < kRows.size(); ++iRow)
	{
		kBreakdown.addSourceAmount(&GC.getSpecialistInfo((SpecialistTypes)kRows[iRow].specialist), kRows[iRow].contribution,
			kRows[iRow].assigned);
		iSpecialists += kRows[iRow].contribution;
	}
	// Every other source, summed over every scope it reached.
	std::vector<RefusedDeposit> kDeposits;
	std::vector<RefusedDeposit> kUpperDeposits;
	cityRefusedDeposits(city, iChannel, kDeposits);
	upperScopeDeposits(GET_PLAYER(city.getOwner()), iChannel, kUpperDeposits);
	kDeposits.insert(kDeposits.end(), kUpperDeposits.begin(), kUpperDeposits.end());
	std::map<const CvInfo*, int64_t> kPerSource;
	for (size_t iDeposit = 0; iDeposit < kDeposits.size(); ++iDeposit)
	{
		const RefusedDeposit& kDeposit = kDeposits[iDeposit];
		if (kDeposit.bApplied && !kDeposit.bPercentSide && kDeposit.iChannel == iChannel && kDeposit.pSource != NULL)
		{
			kPerSource[kDeposit.pSource] += kDeposit.iValue;
		}
	}
	kBreakdown.addSourceLines(kPerSource, CITY_BREAKDOWN_AMOUNT, iFlatSum - iSpecialists);
}

int64_t InfoValuation::cityDefenseBreakdown(const CvCity& city, CvCityBreakdown& kBreakdown)
{
	kBreakdown.reset(CITY_BREAKDOWN_DEFENSE);
	int aiDefenses[NUM_DEFENSE_KINDS];
	city.getDefenseKinds(aiDefenses);
	if (city.getOwner() == NO_PLAYER)
	{
		kBreakdown.setTotal(aiDefenses[DEFENSE_AMOUNT]);
		return aiDefenses[DEFENSE_AMOUNT];
	}
	// Buildings, culture levels, civics and traits all deposit the one defense stack, a percent channel: its
	// number is the percent sum alone.
	const int iChannel = CascadeChannelRegistry::channelLookup(MODFAM_DEFENSE, (int)DEFENSE_AMOUNT, -1);
	int64_t iFlatSum = 0;
	int64_t iPercentSum = 0;
	rolledLegsAtCity(city, iChannel, iFlatSum, iPercentSum);
	if (iPercentSum != 0)
	{
		kBreakdown.addPercentSources(city, iChannel, (int)iPercentSum);
	}
	kBreakdown.setTotal(aiDefenses[DEFENSE_AMOUNT]);
	return aiDefenses[DEFENSE_AMOUNT];
}

int64_t InfoValuation::cityGreatPeopleBreakdown(const CvCity& city, CvCityBreakdown& kBreakdown)
{
	kBreakdown.reset(CITY_BREAKDOWN_GREAT_PEOPLE);
	if (city.getOwner() == NO_PLAYER)
	{
		kBreakdown.setTotal(0);
		return 0;
	}
	if (city.isDisorder())
	{
		kBreakdown.addNote(CITY_BREAKDOWN_TERM_DISORDER);
		kBreakdown.setTotal(0);
		return 0;
	}
	// The base is the channel's own combine (its flats under its percents); the city's GP stack applies on top.
	const int iChannel = CascadeChannelRegistry::channelLookup(MODFAM_GREAT_PEOPLE_RATE, (int)CHANNEL_AMOUNT, -1);
	int64_t iFlatSum = 0;
	int64_t iPercentSum = 0;
	rolledLegsAtCity(city, iChannel, iFlatSum, iPercentSum);
	addFlatSourceLines(city, iChannel, iFlatSum, kBreakdown);
	const int64_t iBase = city.getBaseGreatPeopleRate();
	if (iPercentSum != 0)
	{
		kBreakdown.addSubtotal(iFlatSum);
		kBreakdown.addPercentSources(city, iChannel, (int)iPercentSum);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_FRACTION_DROPPED,
			iBase - iFlatSum * std::max<int64_t>(0, 100 + iPercentSum) / 100);
	}
	CvCityBreakdown kStack;
	const int iModifier = city.getTotalGreatPeopleRateModifier(&kStack);
	if (iModifier != 100)
	{
		kBreakdown.addSubtotal(iBase);
		const std::vector<CityBreakdownLine>& kStackLines = kStack.getLines();
		for (size_t iLine = 0; iLine < kStackLines.size(); ++iLine)
		{
			kBreakdown.addPercent(kStackLines[iLine].term, (int)kStackLines[iLine].value);
		}
	}
	const int64_t iRate = city.getGreatPeopleRate();
	kBreakdown.setTotal(iRate);
	return iRate;
}

int64_t InfoValuation::cityWellbeingBreakdown(const CvCity& city, WellbeingChannel eWellbeing, CvCityBreakdown& kBreakdown)
{
	const CityBreakdownSubject aeSubjects[NUM_WELLBEING_CHANNELS] = {
		CITY_BREAKDOWN_HAPPINESS, CITY_BREAKDOWN_ANGER, CITY_BREAKDOWN_HEALTH, CITY_BREAKDOWN_UNHEALTH
	};
	kBreakdown.reset(aeSubjects[eWellbeing]);
	if (city.getOwner() == NO_PLAYER)
	{
		kBreakdown.setTotal(0);
		return 0;
	}
	int aiRealized[NUM_WELLBEING_CHANNELS];
	CvCity::WellbeingTerms kTerms;
	city.realizedWellbeing(0, aiRealized, &kTerms);
	if (eWellbeing == WELLBEING_ANGER && kTerms.noUnhappiness)
	{
		kBreakdown.addNote(CITY_BREAKDOWN_TERM_NO_UNHAPPINESS);
		kBreakdown.setTotal(aiRealized[eWellbeing]);
		return aiRealized[eWellbeing];
	}

	// ---- the deposits: the specialists' share, then every other source ----
	int aiDeposits[NUM_WELLBEING_CHANNELS];
	city.getWellbeing(aiDeposits);
	int aiSpecialists[NUM_WELLBEING_CHANNELS];
	city.getWellbeingFrom(CvCity::WELLBEING_LEG_SPECIALISTS, aiSpecialists);
	kBreakdown.addAmount(CITY_BREAKDOWN_TERM_SPECIALISTS_WELLBEING, aiSpecialists[eWellbeing]);
	// what the city's happiness statuses deposit on this side: their buffs on happiness, their debuffs on anger
	const int iStatusHappiness = (eWellbeing == WELLBEING_HAPPINESS || eWellbeing == WELLBEING_ANGER)
		? 100 * city.getStatusSize(CITYSTATUS_HAPPINESS, eWellbeing == WELLBEING_ANGER) : 0;
	{
		// A side's deposits are authored on the pair's positive channel and land on its twin when negative.
		const bool bHealthPair = (eWellbeing == WELLBEING_HEALTH || eWellbeing == WELLBEING_UNHEALTH);
		const int iAuthoredChannel = CascadeChannelRegistry::channelLookup(
			infoWellbeingFamily(bHealthPair ? WELLBEING_HEALTH : WELLBEING_HAPPINESS), (int)CHANNEL_AMOUNT, -1);
		const int iSideChannel = (eWellbeing == WELLBEING_ANGER || eWellbeing == WELLBEING_UNHEALTH)
			? CascadeChannelRegistry::wellbeingTwin(iAuthoredChannel) : iAuthoredChannel;
		std::map<const CvInfo*, int64_t> kPerSource;
		if (iAuthoredChannel >= 0 && iSideChannel >= 0)
		{
			std::vector<RefusedDeposit> kDeposits;
			std::vector<RefusedDeposit> kUpperDeposits;
			cityRefusedDeposits(city, iAuthoredChannel, kDeposits);
			upperScopeDeposits(GET_PLAYER(city.getOwner()), iAuthoredChannel, kUpperDeposits);
			kDeposits.insert(kDeposits.end(), kUpperDeposits.begin(), kUpperDeposits.end());
			for (size_t iDeposit = 0; iDeposit < kDeposits.size(); ++iDeposit)
			{
				const RefusedDeposit& kDeposit = kDeposits[iDeposit];
				if (kDeposit.bApplied && !kDeposit.bPercentSide && kDeposit.iChannel == iSideChannel && kDeposit.pSource != NULL)
				{
					kPerSource[kDeposit.pSource] += kDeposit.iValue;
				}
			}
		}
		// A happiness STATUS deposits with no source of its own; it is the temporary-happiness line below.
		kBreakdown.addSourceLines(kPerSource, CITY_BREAKDOWN_AMOUNT,
			aiDeposits[eWellbeing] - aiSpecialists[eWellbeing] - iStatusHappiness);
	}

	// ---- the raw-state terms the calculation adds ----
	switch (eWellbeing)
	{
	case WELLBEING_HAPPINESS:
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_MILITARY_UNITS, kTerms.militaryHappiness);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_CELEBRITIES, kTerms.celebrityHappiness);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_VASSALS, kTerms.vassalHappiness);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_REVOLUTION_SUCCESS, kTerms.revSuccessHappiness);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_EVENTS, kTerms.eventGrantedHappiness);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_TEMPORARY_HAPPINESS, iStatusHappiness, city.getStatus(CITYSTATUS_HAPPINESS));
		break;
	case WELLBEING_ANGER:
	{
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_TEMPORARY_HAPPINESS, iStatusHappiness, city.getStatus(CITYSTATUS_HAPPINESS));
		// The percent terms are summed and applied to the citizens once, cut to whole citizens; each line is its
		// share before the cut, and the cut is its own line.
		const int64_t iCitizens = city.getPopulation();
		const int64_t iDivisor = GC.getPERCENT_ANGER_DIVISOR();
		const int aiPercents[10] = {
			kTerms.overcrowdingPercentAnger, kTerms.noMilitaryPercentAnger, kTerms.culturePercentAnger,
			kTerms.religionPercentAnger, kTerms.hurryPercentAnger, kTerms.conscriptPercentAnger,
			kTerms.defyResolutionPercentAnger, kTerms.warWearinessPercentAnger, kTerms.revRequestPercentAnger,
			kTerms.revIndexPercentAnger
		};
		const CityBreakdownTerm aeTerms[10] = {
			CITY_BREAKDOWN_TERM_OVERCROWDING, CITY_BREAKDOWN_TERM_NO_MILITARY, CITY_BREAKDOWN_TERM_FOREIGN_CULTURE,
			CITY_BREAKDOWN_TERM_RELIGION_STRIFE, CITY_BREAKDOWN_TERM_HURRY_ANGER, CITY_BREAKDOWN_TERM_CONSCRIPT_ANGER,
			CITY_BREAKDOWN_TERM_DEFIED_RESOLUTION, CITY_BREAKDOWN_TERM_WAR_WEARINESS,
			CITY_BREAKDOWN_TERM_REVOLUTION_REQUEST, CITY_BREAKDOWN_TERM_REVOLUTION_INDEX
		};
		int64_t iShares = 0;
		for (int iTerm = 0; iTerm < 10; ++iTerm)
		{
			const int64_t iShare = iDivisor > 0 ? 100 * aiPercents[iTerm] * iCitizens / iDivisor : 0;
			kBreakdown.addAmount(aeTerms[iTerm], iShare);
			iShares += iShare;
		}
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_FRACTION_DROPPED, kTerms.angerFromPercents - iShares);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_VASSAL_UNREST, kTerms.vassalUnhappiness);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_ESPIONAGE, kTerms.espionageHappinessCounter);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_EVENTS, kTerms.eventAnger + kTerms.eventGrantedAnger);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_LANDMARKS, kTerms.landmarkAnger);
		break;
	}
	case WELLBEING_HEALTH:
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_EVENTS, kTerms.eventGrantedHealth);
		break;
	case WELLBEING_UNHEALTH:
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_EVENTS, kTerms.eventGrantedUnhealth);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_ESPIONAGE, kTerms.espionageHealthCounter);
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_POPULATION, kTerms.populationUnhealth, kTerms.populationUnhealth / 100);
		break;
	default:
		break;
	}
	kBreakdown.setTotal(aiRealized[eWellbeing]);
	return aiRealized[eWellbeing];
}

int64_t InfoValuation::cityBreakdown(const CvCity& city, CityBreakdownSubject eSubject, CvCityBreakdown& kBreakdown)
{
	switch (eSubject)
	{
	case CITY_BREAKDOWN_FOOD:
		city.foodDifference(true, true, false, &kBreakdown);
		break;
	case CITY_BREAKDOWN_PRODUCTION:
		// The production the head order receives this turn -- the call CvCity::doProduction applies.
		city.getCurrentProductionDifference(ProductionCalc::FoodProduction | ProductionCalc::Overflow, &kBreakdown);
		break;
	case CITY_BREAKDOWN_COMMERCE:
		kBreakdown.reset(CITY_BREAKDOWN_COMMERCE);
		kBreakdown.setTotal(cityYieldBreakdown(city, YIELD_COMMERCE, kBreakdown));
		break;
	case CITY_BREAKDOWN_GOLD:
		cityCommerceBreakdown(city, COMMERCE_GOLD, kBreakdown);
		break;
	case CITY_BREAKDOWN_RESEARCH:
		cityCommerceBreakdown(city, COMMERCE_RESEARCH, kBreakdown);
		break;
	case CITY_BREAKDOWN_CULTURE:
		cityCommerceBreakdown(city, COMMERCE_CULTURE, kBreakdown);
		break;
	case CITY_BREAKDOWN_ESPIONAGE:
		cityCommerceBreakdown(city, COMMERCE_ESPIONAGE, kBreakdown);
		break;
	case CITY_BREAKDOWN_MAINTENANCE:
		city.getMaintenanceTimes100(&kBreakdown);
		break;
	case CITY_BREAKDOWN_HAPPINESS:
		cityWellbeingBreakdown(city, WELLBEING_HAPPINESS, kBreakdown);
		break;
	case CITY_BREAKDOWN_ANGER:
		cityWellbeingBreakdown(city, WELLBEING_ANGER, kBreakdown);
		break;
	case CITY_BREAKDOWN_HEALTH:
		cityWellbeingBreakdown(city, WELLBEING_HEALTH, kBreakdown);
		break;
	case CITY_BREAKDOWN_UNHEALTH:
		cityWellbeingBreakdown(city, WELLBEING_UNHEALTH, kBreakdown);
		break;
	case CITY_BREAKDOWN_GREAT_PEOPLE:
		cityGreatPeopleBreakdown(city, kBreakdown);
		break;
	case CITY_BREAKDOWN_DEFENSE:
		cityDefenseBreakdown(city, kBreakdown);
		break;
	default:
		kBreakdown.reset(eSubject);
		kBreakdown.setTotal(0);
		break;
	}
	return kBreakdown.getTotal();
}

int64_t InfoValuation::cityCommerceBreakdown(const CvCity& city, CommerceTypes eCommerce, CvCityBreakdown& kBreakdown)
{
	const CityBreakdownSubject aeSubjects[NUM_COMMERCE_TYPES] = {
		CITY_BREAKDOWN_GOLD, CITY_BREAKDOWN_RESEARCH, CITY_BREAKDOWN_CULTURE, CITY_BREAKDOWN_ESPIONAGE
	};
	kBreakdown.reset(aeSubjects[eCommerce]);
	if (city.getOwner() == NO_PLAYER)
	{
		kBreakdown.setTotal(0);
		return 0;
	}
	CvCommerceSplitTerms kTerms;
	city.getCommerceTerms(eCommerce, kTerms);
	const int iChannel = CascadeChannelRegistry::channelLookup(infoCommerceFamily((int)eCommerce), (int)CHANNEL_AMOUNT, -1);

	if (CascadeChannelRegistry::scopeReceiverIndex(CASC_SCOPE_CITY, iChannel) >= 0)
	{
		// A channel the city consumes (culture) is a rate of its own, built like a yield; the slider share is
		// one more part under its stack.
		cityRateBreakdown(city, iChannel, kBreakdown, &kTerms);
	}
	else
	{
		// The slider share and every scope's flats, under one stack: the share stacks on its own and the flats
		// together (realizedChannel), and the fraction line carries the difference.
		kBreakdown.addAmount(CITY_BREAKDOWN_TERM_SLIDER_SHARE, kTerms.share, kTerms.sliderPercent);
		int64_t iFlatSum = 0;
		int64_t iPercentSum = 0;
		rolledLegsAtCity(city, iChannel, iFlatSum, iPercentSum);
		addFlatSourceLines(city, iChannel, iFlatSum, kBreakdown);
		if (kTerms.percentSum != 0)
		{
			kBreakdown.addSubtotal(kTerms.share + iFlatSum);
			kBreakdown.addPercentSources(city, iChannel, kTerms.percentSum);
			const int64_t iModifier = std::max<int64_t>(0, 100 + (int64_t)kTerms.percentSum);
			kBreakdown.addAmount(CITY_BREAKDOWN_TERM_FRACTION_DROPPED,
				kTerms.stackedShare + kTerms.deposits - (kTerms.share + iFlatSum) * iModifier / 100);
		}
	}

	// ---- TIER 2: the process converting production, never under the stack ----
	if (kTerms.processConversion != 0)
	{
		kBreakdown.addSubtotal(kTerms.rate - kTerms.processConversion);
		kBreakdown.addSourceAmount(&GC.getProcessInfo(city.getProductionProcess()), kTerms.processConversion);
	}
	kBreakdown.setTotal(kTerms.rate);
	return kTerms.rate;
}

namespace
{
	// |value| descending -- the biggest refusal is the one worth reading first.
	bool val_refusedBigger(const InfoValuation::RefusedDeposit& kLeft, const InfoValuation::RefusedDeposit& kRight)
	{
		const int64_t iLeft = kLeft.iValue < 0 ? -kLeft.iValue : kLeft.iValue;
		const int64_t iRight = kRight.iValue < 0 ? -kRight.iValue : kRight.iValue;
		return iLeft > iRight;
	}

	// ONE source's entries of (eFamily, iKind) at eScope, applied or refused -- the per-entry half both audits share,
	// so the city walk and the upper-scope walk cannot disagree about what counts as a refusal.
	void val_auditSourceEntries(const CvInfo* pSourceInfo, int iMultiplicity, CvCascScope eScope,
		const CvCascadeEvalCtx& evalCtx, ModifierFamily eFamily, int iKind,
		std::vector<InfoValuation::RefusedDeposit>& auditOut)
	{
		const CvModifiers* pModifiers = (pSourceInfo != NULL) ? pSourceInfo->getModifiers() : NULL;
		if (pModifiers == NULL || pModifiers->empty())
		{
			return;
		}
		const std::vector<CvModEntry*>& entries = pModifiers->entries();
		for (size_t iEntry = 0; iEntry < entries.size(); ++iEntry)
		{
			const CvModEntry* pEntry = entries[iEntry];
			// ⛔ THE SCOPE TEST IS resolveEntry's, NEVER A HAND-ROLLED `entry->scope == CITY`. A civic's per-city
			// buff is authored at EMPIRE scope with a `cities` TARGET (json §3.3) and only RESOLVES at city scope,
			// so a raw scope comparison drops every rolled-down source -- which is precisely what the cascade is
			// for. Measured: the hand-rolled test admitted 190 entries and explained 82 of a 155-point stack; the
			// rolled-down half was invisible to it (docs/architecture/patterns.md §DRY (single implementation)).
			if (pEntry == NULL || pEntry->family != eFamily || pEntry->kind != iKind)
			{
				continue;
			}
			// THE ONE RESOLVE decides whether this entry lands here and as what -- scope, target fan, audience,
			// unit side and the §3.9 gate, all of it. A census that re-implemented any of that could disagree
			// with the apply it claims to explain (docs/architecture/patterns.md §DRY (single implementation)).
			int iEntryChannel = -1;
			bool bEntryPercent = false;
			int64_t iEntryValue = 0;
			const bool bResolved = MMKernel::resolveEntry(*pEntry, iMultiplicity, eScope, evalCtx, NULL, false,
				iEntryChannel, bEntryPercent, iEntryValue);
			const bool bConditioned = (pEntry->enabled != NULL || pEntry->disabled != NULL);
			if (!bResolved)
			{
				// It declined. Only a §3.9 gate makes that a REFUSAL worth reporting -- every other decline
				// (wrong scope, wrong audience, no target here) means the entry was never this scope's to take.
				if (!bConditioned || MMKernel::applies(pEntry->enabled, pEntry->disabled, evalCtx))
				{
					continue;
				}
			}
			InfoValuation::RefusedDeposit kAudit;
			kAudit.szSource = pSourceInfo->getType();
			kAudit.pSource = pSourceInfo;
			kAudit.iChannel = bResolved ? iEntryChannel : -1;
			kAudit.iValue = bResolved ? iEntryValue : pEntry->value;
			kAudit.bPercentSide = bResolved ? bEntryPercent : MMKernel::unitIsPercentSide(pEntry->unit);
			kAudit.pCondition = (pEntry->enabled != NULL) ? pEntry->enabled : pEntry->disabled;
			kAudit.bApplied = bResolved;
			auditOut.push_back(kAudit);
		}
	}
}

void InfoValuation::cityRefusedDeposits(const CvCity& city, int iChannel,
	std::vector<RefusedDeposit>& refusedOut)
{
	refusedOut.clear();
	if (iChannel < 0)
	{
		return;
	}
	const ModifierFamily eFamily = CascadeChannelRegistry::channelFamily(iChannel);
	const int iKind = CascadeChannelRegistry::channelKind(iChannel);
	// the SAME ctx the apply path builds, so a refusal reported here is the refusal that actually happened --
	// a tooltip evaluating against a differently-filled ctx would invent refusals nobody experienced
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(city.getCityContext(), GET_PLAYER(city.getOwner()).getEmpireContext(),
		city.plotGroup(city.getOwner()), evalCtx);
	EnablerKernel::wireOperatingBuildings(&city, evalCtx);

	// ⛔ BUILDINGS ARE ONLY HALF OF IT. The cascade ROLLS DOWN: an empire-level source -- a civic, a trait, a
	// tech, a heritage, a project -- lands its CITY-scope entries in every city of the owner
	// (mc_applySourceDeposits' city branch walks the owner's cities for exactly this). An audit that walked only
	// the city's own buildings therefore explained 82 of a 155-point food percent stack and left 73 unattributed,
	// which reads identically to an over-apply. What rolls down is part of the answer, not context for it.
	std::vector<const CvInfo*> kSources;
	const OperatingBuildings& kOperating = EnablerKernel::operatingBuildings(&city);
	for (std::set<int>::const_iterator itActive = kOperating.active.begin(); itActive != kOperating.active.end(); ++itActive)
	{
		kSources.push_back(&GC.getBuildingInfo((BuildingTypes)(*itActive)));
	}
	const CvPlayer& kOwner = GET_PLAYER(city.getOwner());
	const EmpireContext& kEmpire = kOwner.getEmpireContext();
	int iId = 0;
	for (iId = 0; iId < GC.getNumCivicInfos(); ++iId)
	{
		if (kEmpire.hasCivic(iId)) { kSources.push_back(&GC.getCivicInfo((CivicTypes)iId)); }
	}
	for (iId = 0; iId < GC.getNumTraitInfos(); ++iId)
	{
		if (kEmpire.hasTrait(iId))
		{
			const CvTraitInfo* pTrait = MMKernel::traitData(iId);
			if (pTrait != NULL) { kSources.push_back((const CvInfo*)pTrait); }
		}
	}
	for (iId = 0; iId < GC.getNumTechInfos(); ++iId)
	{
		if (kEmpire.teamHasTech(iId)) { kSources.push_back(&GC.getTechInfo((TechTypes)iId)); }
	}
	for (iId = 0; iId < GC.getNumHeritageInfos(); ++iId)
	{
		if (kEmpire.hasHeritage(iId)) { kSources.push_back(&GC.getHeritageInfo((HeritageTypes)iId)); }
	}
	for (iId = 0; iId < GC.getNumProjectInfos(); ++iId)
	{
		if (kEmpire.teamProjectCount(iId) > 0) { kSources.push_back(&GC.getProjectInfo((ProjectTypes)iId)); }
	}
	// ⛔ THE CITY'S OWN NON-BUILDING SOURCES, and they are not a footnote: a city holding 258 resources has 258
	// sources depositing into its packages, and every one was missing from this walk. A census that omits a whole
	// source CLASS reports a shortfall that looks exactly like an over-apply -- the same total, the wrong story.
	const CityContext& kCityContext = city.getCityContext();
	std::vector<int> kTradedHeld;
	std::vector<int> kOnSiteHeld;
	kCityContext.collectBonusStores(kTradedHeld, kOnSiteHeld);
	std::set<int> kHeldBonuses(kTradedHeld.begin(), kTradedHeld.end());
	kHeldBonuses.insert(kOnSiteHeld.begin(), kOnSiteHeld.end());
	for (std::set<int>::const_iterator itBonus = kHeldBonuses.begin(); itBonus != kHeldBonuses.end(); ++itBonus)
	{
		if (*itBonus >= 0 && *itBonus < GC.getNumBonusInfos())
		{
			kSources.push_back(&GC.getBonusInfo((BonusTypes)(*itBonus)));
		}
	}
	for (iId = 0; iId < GC.getNumReligionInfos(); ++iId)
	{
		if (kCityContext.hasReligion(iId)) { kSources.push_back(&GC.getReligionInfo((ReligionTypes)iId)); }
	}
	for (iId = 0; iId < GC.getNumCorporationInfos(); ++iId)
	{
		if (kCityContext.hasCorporation(iId)) { kSources.push_back(&GC.getCorporationInfo((CorporationTypes)iId)); }
	}
	// The city's culture level authors city-scope entries too (defense among them).
	if (city.getCultureLevel() != NO_CULTURELEVEL)
	{
		kSources.push_back(&GC.getCultureLevelInfo(city.getCultureLevel()));
	}

	for (size_t iSource = 0; iSource < kSources.size(); ++iSource)
	{
		val_auditSourceEntries(kSources[iSource], 1, CASC_SCOPE_CITY, evalCtx, eFamily, iKind, refusedOut);
	}
	std::sort(refusedOut.begin(), refusedOut.end(), val_refusedBigger);
}

void InfoValuation::upperScopeDeposits(const CvPlayer& owner, int iChannel,
	std::vector<RefusedDeposit>& depositsOut)
{
	depositsOut.clear();
	if (iChannel < 0)
	{
		return;
	}
	const ModifierFamily eFamily = CascadeChannelRegistry::channelFamily(iChannel);
	const int iKind = CascadeChannelRegistry::channelKind(iChannel);
	// the ctx the apply path builds for EMPIRE and TEAM alike -- team is the tech bridge and holds no context
	CvCascadeEvalCtx evalCtx;
	owner.getEmpireContext().fillEvalCtx(evalCtx);

	const CvCascScope aeScopes[2] = { CASC_SCOPE_EMPIRE, CASC_SCOPE_TEAM };
	const ContextDict* apRecords[2] = {
		&owner.getCascadePackage().appliedSources,
		&GET_TEAM(owner.getTeam()).getCascadePackage().appliedSources
	};
	for (int iScope = 0; iScope < 2; ++iScope)
	{
		// The package's own record of what deposited into it, at the multiplicity it applied -- a wonder once, a
		// religion once per city holding it. A source held but dormant never applied, so it is correctly absent.
		for (std::map<int, int>::const_iterator itSource = apRecords[iScope]->m.begin();
			itSource != apRecords[iScope]->m.end(); ++itSource)
		{
			if (itSource->second > 0)
			{
				val_auditSourceEntries(DepositIndex::sourceAt(itSource->first), itSource->second, aeScopes[iScope],
					evalCtx, eFamily, iKind, depositsOut);
			}
		}
	}
	std::sort(depositsOut.begin(), depositsOut.end(), val_refusedBigger);
}

void InfoValuation::buildingEffectsAtCity(const CvCity& city, BuildingTypes eBuilding,
	std::vector<SourceEffectAtCity>& effectsOut)
{
	effectsOut.clear();
	if ((int)eBuilding < 0 || city.getOwner() == NO_PLAYER || !city.hasBuilding(eBuilding))
	{
		return;
	}
	const CvBuildingInfo& kBuilding = GC.getBuildingInfo(eBuilding);
	const OperatingBuildings& kOperating = EnablerKernel::operatingBuildings(&city);
	const bool bObsolete = kOperating.obsolete.find((int)eBuilding) != kOperating.obsolete.end();
	const bool bActive = kOperating.active.find((int)eBuilding) != kOperating.active.end();
	const CvModifiers* pModifiers = bObsolete ? kBuilding.getWhenObsolete() : kBuilding.getModifiers();
	if (pModifiers == NULL || pModifiers->empty())
	{
		return;
	}
	// The two contexts the apply path resolves a building's entries in: its city for city-scope entries (and an
	// empire entry aimed at the cities), its owner for the empire- and team-scope ones.
	CvCascadeEvalCtx cityEvalCtx;
	fillEvalCtx(city.getCityContext(), GET_PLAYER(city.getOwner()).getEmpireContext(),
		city.plotGroup(city.getOwner()), cityEvalCtx);
	EnablerKernel::wireOperatingBuildings(&city, cityEvalCtx);
	CvCascadeEvalCtx empireEvalCtx;
	GET_PLAYER(city.getOwner()).getEmpireContext().fillEvalCtx(empireEvalCtx);
	const int iCitiesSegment = modSegmentLookup("cities");

	const std::vector<CvModEntry*>& entries = pModifiers->entries();
	for (size_t iEntry = 0; iEntry < entries.size(); ++iEntry)
	{
		const CvModEntry* pEntry = entries[iEntry];
		if (pEntry == NULL)
		{
			continue;
		}
		SourceEffectAtCity kEffect;
		kEffect.entry = pEntry;
		kEffect.value = pEntry->value;
		if (!bActive && !bObsolete)
		{
			kEffect.state = SOURCE_EFFECT_OFF;
			effectsOut.push_back(kEffect);
			continue;
		}
		const bool bCitiesTarget = iCitiesSegment >= 0 && pEntry->targetSeg == iCitiesSegment;
		// An entry aimed at every unit or plot (or qualified by unit) is resolved per object, and its condition is
		// asked of that object, never of the city: judged against the city it would read as off when it is not.
		if (pEntry->unitQual != NULL || (pEntry->targetSeg >= 0 && pEntry->targetFk < 0 && !bCitiesTarget))
		{
			kEffect.state = SOURCE_EFFECT_PER_OBJECT;
			effectsOut.push_back(kEffect);
			continue;
		}
		const bool bCityResolved = pEntry->scope == CASC_SCOPE_CITY || (pEntry->scope == CASC_SCOPE_EMPIRE && bCitiesTarget);
		const CvCascScope eScope = bCityResolved ? CASC_SCOPE_CITY : pEntry->scope;
		const CvCascadeEvalCtx& evalCtx = bCityResolved ? cityEvalCtx : empireEvalCtx;
		int iChannel = -1;
		bool bPercentSide = false;
		int64_t iValue = 0;
		if (MMKernel::resolveEntry(*pEntry, 1, eScope, evalCtx, NULL, false, iChannel, bPercentSide, iValue))
		{
			kEffect.state = SOURCE_EFFECT_APPLIES;
			kEffect.value = iValue;
		}
		else if ((pEntry->enabled != NULL || pEntry->disabled != NULL)
			&& !MMKernel::applies(pEntry->enabled, pEntry->disabled, evalCtx))
		{
			kEffect.state = SOURCE_EFFECT_OFF;
		}
		else
		{
			// Neither one value here nor refused here: a unit or plot target, a unit qualifier or a keyed effect
			// the engine applies object by object as each one comes up.
			kEffect.state = SOURCE_EFFECT_PER_OBJECT;
		}
		effectsOut.push_back(kEffect);
	}
}

int InfoValuation::realizedAtCity(const CvCity& city, int iChannel)
{
	if (iChannel < 0)
	{
		return 0;
	}
	// The channels the CITY consumes (food/production/commerce/culture) answer the maintained receiver sum the
	// gather's §2a combine already wrote AT THE MARK -- the realized RATE, which the generic combine below
	// cannot reproduce (it carries no specialist term and no post-percent EXTRA tier).
	if (CascadeChannelRegistry::scopeReceiverIndex(CASC_SCOPE_CITY, iChannel) >= 0)
	{
		return (int)cityReceiverRate(city, iChannel);
	}
	int64_t iFlatSum = 0;
	int64_t iPercentSum = 0;
	rolledLegsAtCity(city, iChannel, iFlatSum, iPercentSum);
	return (int)realizedChannel(iFlatSum, iPercentSum, val_channelCanonicalUnit(iChannel, CASC_SCOPE_CITY));
}

int64_t InfoValuation::realizedAtCityWith(const CvCity& city, int iChannel, int64_t iUnderStack, int64_t iAfterStack,
	int iPercent)
{
	if (iChannel < 0)
	{
		return 0;
	}
	if (CascadeChannelRegistry::scopeReceiverIndex(CASC_SCOPE_CITY, iChannel) >= 0)
	{
		CityRateTerms kTerms;
		cityReceiverRate(city, iChannel, &kTerms);
		return cityRate(kTerms.stackInput - kTerms.specialists + iUnderStack, kTerms.specialists,
			kTerms.percentSum + iPercent, kTerms.cityFlat + iAfterStack, NULL, NULL);
	}
	int64_t iFlatSum = 0;
	int64_t iPercentSum = 0;
	rolledLegsAtCity(city, iChannel, iFlatSum, iPercentSum);
	return realizedChannel(iFlatSum + iUnderStack + iAfterStack, iPercentSum + iPercent,
		val_channelCanonicalUnit(iChannel, CASC_SCOPE_CITY));
}

int InfoValuation::realizedAtEmpire(const CvPlayer& player, int iChannel)
{
	if (iChannel < 0)
	{
		return 0;
	}
	// The channels the EMPIRE consumes (gold/research/culture/espionage) answer their maintained receiver sum --
	// the per-city realized rates already summed by the gather; culture is the lone dual consumer and answers a
	// receiver sum at BOTH scopes, each over its own combine.
	if (CascadeChannelRegistry::scopeReceiverIndex(CASC_SCOPE_EMPIRE, iChannel) >= 0)
	{
		// ⚖ THE Σ OF ITS MEMBERS' REALIZED VALUES, re-summed here (owner: "the receiver re-sums its
		// participating members, and nothing is built to avoid that"). ⛔ The empire's OWN package is NEVER
		// added on top: its deposits roll DOWN and are therefore already inside every city's realized value,
		// so adding them again would count each empire-scope deposit once per city PLUS once more.
		// ⚠ PARTICIPATION is a gate on the Σ, not a term in the combine: a city under DISORDER or celebrating
		// WLTKD keeps its real value and simply is not contributed (economy.md).
		//
		// ⛔ A COMMERCE RECEIVER'S PER-CITY QUANTITY IS THE WHOLE §2a SPLIT, NEVER THE CHANNEL'S DEPOSITS ALONE
		// (state-repositories.md § A CROSS-SCOPE receiver total). A city does not RECEIVE gold/research/culture/
		// espionage as four independent channels -- it receives the COMMERCE yield, and the EMPIRE'S SLIDERS
		// divide that yield across the four, each adding its own deposits and the process conversion. So the
		// member value is the city's realized COMMERCE group read, which is the ONE implementation of that split
		// (docs/architecture/patterns.md §DRY (single implementation)); cityReceiverRate answers the deposits leg and is the wrong member here.
		// ⚑ Without this the sliders moved nothing at the empire: the Σ summed a yield-shaped combine over the
		// gold channel, which the slider is not an input to.
		const int iCommerceIndex = val_commerceIndexOfChannel(iChannel);
		int64_t iTotal = 0;
		for (CvPlayer::city_iterator cityIterator = player.beginCities(); cityIterator != player.endCities(); ++cityIterator)
		{
			const CvCity* pCity = *cityIterator;
			if (pCity == NULL || pCity->isDisorder())
			{
				continue;
			}
			if (iCommerceIndex >= 0)
			{
				int aiCityCommerces[NUM_COMMERCE_TYPES];
				pCity->getCommerces(aiCityCommerces);
				iTotal += aiCityCommerces[iCommerceIndex];
			}
			// ⛔ MAINTENANCE'S PER-CITY QUANTITY IS THE CITY'S REALIZED MAINTENANCE, NEVER ITS AMOUNT DEPOSITS: the
			// distance / numCities / colony kinds each resolve against their own modifiers before the amount stack
			// applies, and cityReceiverRate over the amount channel sees none of them (economy.md § Gold expense).
			// The city read also carries the WLTKD/disorder decline itself.
			else if (CascadeChannelRegistry::channelFamily(iChannel) == MODFAM_MAINTENANCE)
			{
				iTotal += pCity->getMaintenanceTimes100();
			}
			else
			{
				FErrorMsg("an empire receiver with no member value");
			}
		}
		return (int)iTotal;
	}
	// AREA is deliberately absent from the empire chain: an area-scope value belongs to ONE area while an empire
	// spans several, so it is read by each CITY for its own area id -- folding it here would credit every city
	// with every area's deposits.
	int64_t iFlatSum = 0;
	int64_t iPercentSum = 0;
	// The TEAM leg exists only while the player is on one (an unassigned player slot is on none), so its chain
	// is its own package alone rather than an invalid index.
	if (player.getTeam() != NO_TEAM)
	{
		const CvTeam& team = GET_TEAM(player.getTeam());
		iFlatSum += team.getCascadePackage().readFlat(iChannel);
		iPercentSum += team.getCascadePackage().readPercent(iChannel);
	}
	iFlatSum += player.getCascadePackage().readFlat(iChannel);
	iPercentSum += player.getCascadePackage().readPercent(iChannel);
	return (int)realizedChannel(iFlatSum, iPercentSum, val_channelCanonicalUnit(iChannel, CASC_SCOPE_EMPIRE));
}

int InfoValuation::realizedAtTeam(const CvTeam& team, int iChannel)
{
	if (iChannel < 0)
	{
		return 0;
	}
	// TEAM is the top scope carrying a package (WORLD is CONFIG and has none -- state-repositories.md), so its
	// chain is itself alone.
	const int64_t iFlatSum = team.getCascadePackage().readFlat(iChannel);
	const int64_t iPercentSum = team.getCascadePackage().readPercent(iChannel);
	return (int)realizedChannel(iFlatSum, iPercentSum, val_channelCanonicalUnit(iChannel, CASC_SCOPE_TEAM));
}

void InfoValuation::expectedFlatYields(const CvModifiers* modifiers,
	const CityContext& cityContext, const EmpireContext& empireContext, const CvPlotGroup* plotGroup,
	int (&flatYields)[NUM_YIELD_TYPES],
	const CvCascadeHypothetical* pHypothetical)
{
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(cityContext, empireContext, plotGroup, evalCtx);
	evalCtx.hypothetical = pHypothetical;
	for (int iYield = 0; iYield < NUM_YIELD_TYPES; ++iYield)
	{
		flatYields[iYield] = (int)groupSum(modifiers, infoYieldFamily(iYield), CHANNEL_AMOUNT, CASC_UNIT_FLAT, evalCtx);
	}
}

void InfoValuation::expectedYieldModifiers(const CvModifiers* modifiers,
	const CityContext& cityContext, const EmpireContext& empireContext, const CvPlotGroup* plotGroup,
	int (&yieldModifiers)[NUM_YIELD_TYPES],
	const CvCascadeHypothetical* pHypothetical)
{
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(cityContext, empireContext, plotGroup, evalCtx);
	evalCtx.hypothetical = pHypothetical;
	for (int iYield = 0; iYield < NUM_YIELD_TYPES; ++iYield)
	{
		yieldModifiers[iYield] = (int)groupSum(modifiers, infoYieldFamily(iYield), CHANNEL_AMOUNT, CASC_UNIT_PERCENT, evalCtx);
	}
}

void InfoValuation::expectedCommerceModifiers(const CvModifiers* modifiers,
	const CityContext& cityContext, const EmpireContext& empireContext, const CvPlotGroup* plotGroup,
	int (&commerceModifiers)[NUM_COMMERCE_TYPES],
	const CvCascadeHypothetical* pHypothetical)
{
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(cityContext, empireContext, plotGroup, evalCtx);
	evalCtx.hypothetical = pHypothetical;
	for (int iCommerce = 0; iCommerce < NUM_COMMERCE_TYPES; ++iCommerce)
	{
		commerceModifiers[iCommerce] = (int)groupSum(modifiers, infoCommerceFamily(iCommerce), CHANNEL_AMOUNT, CASC_UNIT_PERCENT, evalCtx);
	}
}

void InfoValuation::expectedDefenseKinds(const CvModifiers* modifiers,
	const CityContext& cityContext, const EmpireContext& empireContext, const CvPlotGroup* plotGroup,
	int (&defenseKinds)[NUM_DEFENSE_KINDS],
	const CvCascadeHypothetical* pHypothetical)
{
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(cityContext, empireContext, plotGroup, evalCtx);
	evalCtx.hypothetical = pHypothetical;
	for (int iKind = 0; iKind < NUM_DEFENSE_KINDS; ++iKind)
	{
		defenseKinds[iKind] = (int)groupSum(modifiers, MODFAM_DEFENSE, iKind, CASC_UNIT_PERCENT, evalCtx);
	}
}

void InfoValuation::expectedPlotYields(const CvModifiers* modifiers,
	const CityContext& cityContext, const EmpireContext& empireContext, const CvPlotGroup* plotGroup,
	int (&plotYields)[NUM_YIELD_TYPES],
	const CvCascadeHypothetical* pHypothetical)
{
	for (int iYield = 0; iYield < NUM_YIELD_TYPES; ++iYield)
	{
		plotYields[iYield] = 0;
	}
	if (modifiers == NULL)
	{
		return;
	}
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(cityContext, empireContext, plotGroup, evalCtx);
	evalCtx.hypothetical = pHypothetical;
	for (int iYield = 0; iYield < NUM_YIELD_TYPES; ++iYield)
	{
		// leg 1: the plots-TARGET deposits, scaled by the plotAttrs counts (a building's radius buff);
		// leg 2: the info's OWN untargeted plot-scope output (the substrate leg -- what this
		// terrain/feature/improvement/route itself yields on the ctx's target plot).
		plotYields[iYield] = (int)val_plotsTarget(modifiers, infoYieldFamily(iYield), evalCtx, cityContext)
		                      + (int)plotOwnYield(modifiers, infoYieldFamily(iYield), evalCtx);
	}
}

void InfoValuation::expectedFlatCommerce(const CvModifiers* modifiers,
	const CityContext& cityContext, const EmpireContext& empireContext, const CvPlotGroup* plotGroup,
	int (&flatCommerce)[NUM_COMMERCE_TYPES],
	const CvCascadeHypothetical* pHypothetical)
{
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(cityContext, empireContext, plotGroup, evalCtx);
	evalCtx.hypothetical = pHypothetical;
	for (int iCommerce = 0; iCommerce < NUM_COMMERCE_TYPES; ++iCommerce)
	{
		flatCommerce[iCommerce] = (int)groupSum(modifiers, infoCommerceFamily(iCommerce), CHANNEL_AMOUNT, CASC_UNIT_FLAT, evalCtx);
	}
}

void InfoValuation::expectedWellbeing(const CvModifiers* modifiers,
	const CityContext& cityContext, const EmpireContext& empireContext, const CvPlotGroup* plotGroup,
	int (&wellbeing)[NUM_WELLBEING_CHANNELS],
	const CvCascadeHypothetical* pHypothetical)
{
	for (int iChannel = 0; iChannel < NUM_WELLBEING_CHANNELS; ++iChannel)
	{
		wellbeing[iChannel] = 0;
	}
	if (modifiers == NULL)
	{
		return;
	}
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(cityContext, empireContext, plotGroup, evalCtx);
	evalCtx.hypothetical = pHypothetical;
	const bool bAiAudience = val_aiAudience(evalCtx);
	// The two AUTHORED families, each sign-routed onto its channel pair (modifier.md §2b: a negative deposit is
	// routed to the opposing channel -- at THIS fill; the info's storage stays the two signed families).
	// Contribution granularity: PER ENTRY on both passes, exactly as the apply's resolve routes -- a mixed-sign
	// author SPLITS across the pair rather than netting (two shipped civics author both signs in one scope).
	const ModifierFamily FAMILY_OF[2] = { MODFAM_HAPPINESS, MODFAM_HEALTH };
	const WellbeingChannel GOOD_OF[2] = { WELLBEING_HAPPINESS, WELLBEING_HEALTH };
	const WellbeingChannel BAD_OF[2]  = { WELLBEING_ANGER, WELLBEING_UNHEALTH };
	for (int iPair = 0; iPair < 2; ++iPair)
	{
		const ModifierFamily eFamily = FAMILY_OF[iPair];
		// (1) the unconditioned population per folded scope, sign-split per entry
		for (int iScopeIdx = 0; iScopeIdx < NUM_VAL_FOLD_SCOPES; ++iScopeIdx)
		{
			//	⛔ TWO PLANES, exactly as the point read sums ([CvInfo.h] getFlatWellbeing). A source fans its
			//	wellbeing to the scope's cities (`happiness.empire.cities.flat` -- what [modifier.md] §2b
			//	REQUIRES of a resource, and what traits overwhelmingly author), and such an entry reaches
			//	NEITHER pass below on its own: the compiled sum excludes anything targeted, and the conditioned
			//	tail skips `targetSeg >= 0` a few lines down. Omitting it valued every one of them at zero.
			//	⚑ The asking CITY is one of the cities fanned to, so the flat IS this candidate's delta here --
			//	no city count enters a per-city valuation.
			//	⚠ A QUALIFIED plural entry stays unserved by design ([modifier.md] §5: a keyed+conditioned
			//	deposit is honestly UNSERVED rather than papered over with an unconditional sum) -- sumSigned
			//	mirrors pluralTargetSum's filter, so this cannot smuggle one in.
			static int s_iCitiesSeg = -1;
			int iPositive = 0;
			int iNegative = 0;
			modifiers->sumSigned(eFamily, CHANNEL_AMOUNT, VAL_FOLD_SCOPES[iScopeIdx], CASC_UNIT_FLAT,
				modSegmentCached("cities", s_iCitiesSeg),
				bAiAudience ? MOD_AUDIENCE_INCLUSIVE : MOD_AUDIENCE_HUMAN, iPositive, iNegative);
			wellbeing[GOOD_OF[iPair]] += iPositive;
			wellbeing[BAD_OF[iPair]] += iNegative;
		}
		// (2) the conditioned tail, routed entry by entry
		size_t iBegin = 0;
		size_t iEnd = 0;
		modifiers->conditionedRange(eFamily, iBegin, iEnd);
		const std::vector<const CvModEntry*>& conditioned = modifiers->conditioned();
		for (size_t i = iBegin; i < iEnd; ++i)
		{
			const CvModEntry* pEntry = conditioned[i];
			if (pEntry->kind != (int)CHANNEL_AMOUNT || pEntry->unit != CASC_UNIT_FLAT)
			{
				continue;
			}
			if (pEntry->targetSeg >= 0 || pEntry->targetFk >= 0)
			{
				continue;
			}
			if (!val_scopeFolds(pEntry->scope))
			{
				continue;
			}
			if (pEntry->unitQual != NULL)
			{
				continue;   // unit-carried wellbeing rides ON TOP live (docs/cascade.md §2b (unit-carried modifiers apply on top, live))
			}
			if (!MMKernel::audienceOk(pEntry->aiOnly, evalCtx))
			{
				continue;
			}
			if (!MMKernel::applies(pEntry->enabled, pEntry->disabled, evalCtx))
			{
				continue;
			}
			const int64_t iValue = MMKernel::perScale(*pEntry, evalCtx, pEntry->value);
			if (iValue >= 0)
			{
				wellbeing[GOOD_OF[iPair]] += (int)iValue;
			}
			else
			{
				wellbeing[BAD_OF[iPair]] -= (int)iValue;
			}
		}
	}
}

int InfoValuation::expectedSum(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind, CvCascUnit eUnit,
	const CityContext& cityContext, const EmpireContext& empireContext, const CvPlotGroup* plotGroup,
	const CvCascadeHypothetical* pHypothetical)
{
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(cityContext, empireContext, plotGroup, evalCtx);
	// The what-if rides the ctx the contexts filled: it overrides individual have-atom answers and nothing else,
	// so every other read the conditioned tail makes stays the real city's.
	evalCtx.hypothetical = pHypothetical;
	return (int)groupSum(modifiers, eFamily, iKind, eUnit, evalCtx);
}

// The SCOPE-RESTRICTED twin of expectedSum -- identical but for asking ONE scope instead of the experienced-here
// fold set. It exists for the OFF-SPINE `self` scope ([json.md §3.2]: "build THIS entity faster"), which is
// deliberately absent from VAL_FOLD_SCOPES because it is not a place in the containment hierarchy and so can
// never be part of a city-experienced sum -- while being exactly what a "what does building THIS cost me" read
// must include. ⚠ Only `buildRate` authors it (471 records), which is why this stays a narrow endpoint rather
// than a widening of the fold set: adding SELF there would leak a self-scope deposit into every family's
// scope-wide answer.
int InfoValuation::expectedSumAt(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind, CvCascUnit eUnit,
	CvCascScope eScope, const CityContext& cityContext, const EmpireContext& empireContext,
	const CvPlotGroup* plotGroup, const CvCascadeHypothetical* pHypothetical)
{
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(cityContext, empireContext, plotGroup, evalCtx);
	evalCtx.hypothetical = pHypothetical;
	return (int)groupSumAt(modifiers, eFamily, iKind, eUnit, eScope, evalCtx);
}

int64_t InfoValuation::keyedTargetSum(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind,
	int iTargetSegment, int iTargetFk, const CvCascadeEvalCtx& evalCtx)
{
	if (modifiers == NULL || iTargetFk < 0 || iTargetSegment == TARGET_SEGMENT_NONE)
	{
		return 0;
	}
	// (1) the UNCONDITIONED half, through the ONE keyed read -- no second matcher beside it.
	int64_t iTotal = keyedTarget(modifiers, eFamily, iKind, iTargetSegment, iTargetFk);
	// (2) the CONDITIONED tail, the groupSum walk with the target axis matched instead of skipped. A keyed
	// entry is in the conditioned list exactly as an untargeted one is, so the only difference from the point
	// form is WHICH entries are taken.
	size_t iBegin = 0;
	size_t iEnd = 0;
	modifiers->conditionedRange(eFamily, iBegin, iEnd);
	const std::vector<const CvModEntry*>& conditioned = modifiers->conditioned();
	for (size_t i = iBegin; i < iEnd; ++i)
	{
		const CvModEntry* pEntry = conditioned[i];
		if (pEntry->targetSeg != iTargetSegment || pEntry->targetFk != iTargetFk)
		{
			continue;
		}
		if (iKind >= 0 && pEntry->kind != iKind)
		{
			continue;
		}
		if (!val_scopeFolds(pEntry->scope))
		{
			continue;   // the experienced-here fold set, exactly as the point form (modifier.md §1)
		}
		if (pEntry->unitQual != NULL)
		{
			continue;
		}
		if (!MMKernel::audienceOk(pEntry->aiOnly, evalCtx))
		{
			continue;
		}
		if (!MMKernel::applies(pEntry->enabled, pEntry->disabled, evalCtx))
		{
			continue;
		}
		iTotal += MMKernel::perScale(*pEntry, evalCtx, pEntry->value);
	}
	return iTotal;
}

//	The ONE walk both tagged-target reads share (docs/architecture/patterns.md §DRY (single implementation)). Exactly one matcher is active:
//	iTagId >= 0 matches the entries naming THAT tag; a non-NULL candidate matches the entries naming ANY tag it
//	carries. Two public names because the two questions are genuinely different -- "what does this source give
//	military units" vs "what does this source give THIS unit" -- and a caller must not have to pick a mode.
static int64_t val_taggedTargetWalk(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind,
	CvCascScope eScope, CvCascUnit eUnit, int iTargetSegment, int iTagId, const CvInfo* pCandidate)
{
	if (modifiers == NULL || iTargetSegment == (int)InfoValuation::TARGET_SEGMENT_NONE)
	{
		return 0;
	}
	//	A conditioned entry never enters the unconditioned fold, so the conditioned list is the whole population --
	//	the same range unitQualifiedRate walks, matched on the ENTRY'S OWN gate rather than on a `unit:` qualifier.
	size_t iBegin = 0;
	size_t iEnd = 0;
	modifiers->conditionedRange(eFamily, iBegin, iEnd);
	const std::vector<const CvModEntry*>& conditioned = modifiers->conditioned();
	int64_t iTotal = 0;
	for (size_t i = iBegin; i < iEnd; ++i)
	{
		const CvModEntry* pEntry = conditioned[i];
		if (pEntry->scope != eScope || pEntry->unit != eUnit) continue;
		if (pEntry->targetSeg != iTargetSegment) continue;
		//	The FK-LESS half: a resolved FK is the NAMED-target plane and keyedTarget owns it.
		if (pEntry->targetFk >= 0) continue;
		if (iKind >= 0 && pEntry->kind != iKind) continue;
		//	⛔ FAIL CLOSED on anything this read cannot honour. A `disabled` twin, a `per` scaler or a `unit:`
		//	qualifier each make the value conditional on state a candidate-only read has none of, so folding one
		//	would be the plausible-wrong case [modifier.md] §5 names -- decline it rather than half-apply it.
		if (pEntry->disabled != NULL || pEntry->unitQual != NULL || pEntry->religionQual != NULL || pEntry->hasPer) continue;
		const int iEntryTag = val_filterTagId(pEntry->enabled);
		if (iEntryTag == VAL_FILTER_NOT_A_TAG) continue;
		//	An UNMINTED tag is an unknown predicate and is IGNORED -- true, json §3.5 -- which is the evaluator's
		//	own IS_TAG semantic and is deliberately not second-guessed here.
		if (iEntryTag != VAL_FILTER_UNMINTED_TAG)
		{
			if (pCandidate != NULL ? !pCandidate->hasTag(iEntryTag) : iEntryTag != iTagId) continue;
		}
		iTotal += pEntry->value;
	}
	return iTotal;
}

int64_t InfoValuation::candidateTaggedTargetSum(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind,
	CvCascScope eScope, CvCascUnit eUnit, int iTargetSegment, const CvInfo& kCandidate)
{
	return val_taggedTargetWalk(modifiers, eFamily, iKind, eScope, eUnit, iTargetSegment, -1, &kCandidate);
}

int64_t InfoValuation::taggedTargetSum(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind,
	CvCascScope eScope, CvCascUnit eUnit, int iTargetSegment, int iTagId)
{
	if (iTagId < 0)
	{
		return 0;
	}
	return val_taggedTargetWalk(modifiers, eFamily, iKind, eScope, eUnit, iTargetSegment, iTagId, NULL);
}

int64_t InfoValuation::unitBuildRate(const CvModifiers* modifiers, UnitTypes eUnit, CvCascScope eScope,
	bool bTypeModifiers)
{
	if (modifiers == NULL)
	{
		return 0;
	}
	//	Resolved per call: the interner is only populated after load, so a file-scope static would latch -1.
	const int iUnitsSegment = keyedTargetSegment("units");
	int64_t iTotal = keyedTarget(modifiers, MODFAM_BUILD_RATE, -1, iUnitsSegment, (int)eUnit, (int)eScope);
	if (!bTypeModifiers)
	{
		return iTotal;   // the unit opts out of every non-TYPE production modifier (the `noNonTypeProdMods` skill)
	}
	const CvUnitInfo& kUnit = GC.getUnitInfo(eUnit);
	iTotal += candidateTaggedTargetSum(modifiers, MODFAM_BUILD_RATE, -1, eScope, CASC_UNIT_PERCENT, iUnitsSegment, kUnit);
	iTotal += keyedTarget(modifiers, MODFAM_BUILD_RATE, -1, keyedTargetSegment("domains"), (int)kUnit.getDomain(), (int)eScope);
	if (kUnit.getCombatClass() != NO_UNITCOMBAT)
	{
		const int iUnitCombatsSegment = keyedTargetSegment("unitCombats");
		iTotal += keyedTarget(modifiers, MODFAM_BUILD_RATE, -1, iUnitCombatsSegment, kUnit.getCombatClass(), (int)eScope);
		const std::vector<int>& kSubCombats = kUnit.getCombatClasses();
		for (std::vector<int>::const_iterator it = kSubCombats.begin(); it != kSubCombats.end(); ++it)
		{
			iTotal += keyedTarget(modifiers, MODFAM_BUILD_RATE, -1, iUnitCombatsSegment, *it, (int)eScope);
		}
	}
	return iTotal;
}

int64_t InfoValuation::unitQualifiedRate(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind,
	const char* szUnitTagType, const CvCascadeEvalCtx& evalCtx)
{
	if (modifiers == NULL || szUnitTagType == NULL)
	{
		return 0;
	}
	// A qualified entry is never in the unconditioned fold (CvModifiers skips it there), so the conditioned
	// list is the whole population -- the same range keyedTargetSum walks, with the qualifier MATCHED instead
	// of skipped.
	size_t iBegin = 0;
	size_t iEnd = 0;
	modifiers->conditionedRange(eFamily, iBegin, iEnd);
	const std::vector<const CvModEntry*>& conditioned = modifiers->conditioned();
	int64_t iTotal = 0;
	for (size_t i = iBegin; i < iEnd; ++i)
	{
		const CvModEntry* pEntry = conditioned[i];
		if (pEntry->unitQual == NULL)
		{
			continue;
		}
		if (pEntry->unitQual->kind != CASC_COND_PREDICATE
		||  pEntry->unitQual->predKind != CASC_PRED_IS_TAG
		||  pEntry->unitQual->param != szUnitTagType)
		{
			continue;
		}
		if (iKind >= 0 && pEntry->kind != iKind)
		{
			continue;
		}
		if (!val_scopeFolds(pEntry->scope))
		{
			continue;
		}
		if (!MMKernel::audienceOk(pEntry->aiOnly, evalCtx))
		{
			continue;
		}
		if (!MMKernel::applies(pEntry->enabled, pEntry->disabled, evalCtx))
		{
			continue;
		}
		iTotal += MMKernel::perScale(*pEntry, evalCtx, pEntry->value);
	}
	return iTotal;
}

//	The COLLECT twin of keyedTargetSum: the SAME two halves and the SAME filters, accumulated across every
//	target instead of matched against one. Keeping the filter order identical to the per-target form is what
//	makes the two answer alike -- they are one walk with one predicate, not two implementations
//	(docs/architecture/patterns.md §DRY (single implementation)).
void InfoValuation::collectKeyedTargetSums(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind,
	int iTargetSegment, const CvCascadeEvalCtx& evalCtx, std::vector<int64_t>& targetTotals)
{
	if (modifiers == NULL || iTargetSegment == TARGET_SEGMENT_NONE)
	{
		return;
	}
	// (1) the UNCONDITIONED half -- the ONE keyed collect, so no second matcher stands beside it.
	std::vector<std::pair<int, int> > kRows;
	collectKeyedTarget(modifiers, eFamily, iKind, iTargetSegment, kRows);
	for (size_t iRow = 0; iRow < kRows.size(); ++iRow)
	{
		const int iFk = kRows[iRow].first;
		if (iFk >= 0 && iFk < (int)targetTotals.size())
		{
			targetTotals[iFk] += kRows[iRow].second;
		}
	}
	// (2) the CONDITIONED tail -- the keyedTargetSum walk with the target axis COLLECTED rather than matched.
	size_t iBegin = 0;
	size_t iEnd = 0;
	modifiers->conditionedRange(eFamily, iBegin, iEnd);
	const std::vector<const CvModEntry*>& conditioned = modifiers->conditioned();
	for (size_t i = iBegin; i < iEnd; ++i)
	{
		const CvModEntry* pEntry = conditioned[i];
		if (pEntry->targetSeg != iTargetSegment)
		{
			continue;
		}
		if (pEntry->targetFk < 0 || pEntry->targetFk >= (int)targetTotals.size())
		{
			continue;
		}
		if (iKind >= 0 && pEntry->kind != iKind)
		{
			continue;
		}
		if (!val_scopeFolds(pEntry->scope))
		{
			continue;   // the experienced-here fold set, exactly as the point form (modifier.md §1)
		}
		if (pEntry->unitQual != NULL)
		{
			continue;
		}
		if (!MMKernel::audienceOk(pEntry->aiOnly, evalCtx))
		{
			continue;
		}
		if (!MMKernel::applies(pEntry->enabled, pEntry->disabled, evalCtx))
		{
			continue;
		}
		targetTotals[pEntry->targetFk] += MMKernel::perScale(*pEntry, evalCtx, pEntry->value);
	}
}

int InfoValuation::expectedKeyedTarget(const CvModifiers* modifiers, ModifierFamily eFamily, int iKind,
	int iTargetSegment, int iTargetFk,
	const CityContext& cityContext, const EmpireContext& empireContext, const CvPlotGroup* plotGroup,
	const CvCascadeHypothetical* pHypothetical)
{
	CvCascadeEvalCtx evalCtx;
	fillEvalCtx(cityContext, empireContext, plotGroup, evalCtx);
	evalCtx.hypothetical = pHypothetical;
	return (int)keyedTargetSum(modifiers, eFamily, iKind, iTargetSegment, iTargetFk, evalCtx);
}

// ---- the §2a fold seams (see the header docs; pure statics, inputs in / ×100 out) ----

int64_t InfoValuation::combinedGroupSum(ModifierFamily eFamily, int iKind, int64_t sum)
{
	// modifier.md §2: non-additive combine modes are FAMILY metadata -- the ruled floor rows live beside the
	// vocabulary (infoCombineFloorAtZero); this is the ONE site that applies them to a summed group total.
	if (sum < 0 && infoCombineFloorAtZero(eFamily, iKind))
	{
		return 0;
	}
	return sum;
}

int64_t InfoValuation::netUpkeepAfterFree(int64_t upkeep, int64_t freeAmount)
{
	// ruling 28's ENGINE-side second floor: net class upkeep = max(0, upkeep − free). `freeAmount` arrives
	// already group-floored (combinedGroupSum) -- the two floors are distinct by design.
	const int64_t iNet = upkeep - freeAmount;
	return iNet > 0 ? iNet : 0;
}

int InfoValuation::resolvedCityLimit(int iBaseCityLimit)
{
	// ruling 26: the engine-side resolved limit -- the civic's identity.cityLimit base × the world-size scale
	// percent, ONLY under the overexpansion-penalties option (the archived CvCivicInfo::getCityLimit contract:
	// option off -> 0 -> no limit anywhere). The cascade's own CITY_LIMIT eval leg applies the same scale with
	// the option riding the authored deposit's `enabled` -- one formula, two entry doors, both declared here.
	if (iBaseCityLimit <= 0)
	{
		return 0;
	}
	if (!GC.getGame().isOption(GAMEOPTION_EXP_OVEREXPANSION_PENALTIES))
	{
		return 0;
	}
	return iBaseCityLimit * GC.getWorldInfo(GC.getMap().getWorldSize()).getCityLimitsScalePercent() / 100;
}


int InfoValuation::netHappiness(const int (&wellbeing)[NUM_WELLBEING_CHANNELS])
{
	// modifier.md §2b: happiness sums AGAINST anger. The result is SIGNED -- a surplus of happy faces is as
	// meaningful as a deficit, and clamping belongs to whichever final-state value wants it (angryPopulation
	// clamps the deficit; the AI reads the surplus).
	return (wellbeing[WELLBEING_HAPPINESS] - wellbeing[WELLBEING_ANGER]) / 100;
}


int InfoValuation::netHealth(const int (&wellbeing)[NUM_WELLBEING_CHANNELS])
{
	// modifier.md §2b: health sums AGAINST unhealth. Signed, for the same reason.
	return (wellbeing[WELLBEING_HEALTH] - wellbeing[WELLBEING_UNHEALTH]) / 100;
}

void InfoValuation::fillDoubleMoveTargets(const CvModifiers* modifiers,
	std::vector<int>& terrainTargets, std::vector<int>& featureTargets)
{
	terrainTargets.clear();
	featureTargets.clear();

	if (modifiers == NULL)
	{
		return;
	}
	// A memberless keyed address compiles to KIND 0 (CvModifiers.cpp mod_decodeLeaf), never a negative --
	// the COLLECT form matches the kind EXACTLY, so a wildcard would read nothing here.
	std::vector<std::pair<int, int> > rows;

	collectKeyedTarget(modifiers, MODFAM_MOVEMENT, 0, keyedTargetSegment("terrain"), rows);
	for (size_t iRow = 0; iRow < rows.size(); ++iRow)
	{
		terrainTargets.push_back(rows[iRow].first);
	}
	rows.clear();

	collectKeyedTarget(modifiers, MODFAM_MOVEMENT, 0, keyedTargetSegment("feature"), rows);
	for (size_t iRow = 0; iRow < rows.size(); ++iRow)
	{
		featureTargets.push_back(rows[iRow].first);
	}
}
