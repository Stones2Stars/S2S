#include "CvGameCoreDLL.h"
#include "Engine/CvVerbs.h"
#include "AI/CvPlayerAI.h"
#include "AI/CvTeamAI.h"
#include "Engine/CvCity.h"
#include "Engine/CvPlot.h"
#include "Engine/CvUnit.h"
#include "CvUnitInfo.h"
#include "CvGrants.h"
#include "CvTriggers.h"                   // CvTriggerAction -- the one action object
#include "Engine/CvMap.h"                 // the map walk of a spawn's `anywhere`
#include "Conditions/CvConditionEval.h"   // CvCascadeEvalCtx + the ONE evaluator
#include "Data/CvDepositRead.h"           // MMKernel -- applies / audienceOk / perScale
#include "Data/CvInfoValuation.h"         // fillEvalCtxAtPlot -- a plot-bound evaluation
#include "Enabler/CvEnablerKernel.h"      // canPlaceBuilding -- the one placement gate

bool CvVerbs::research(CvPlayer& player, int iPoints)
{
	const TechTypes eTech = player.getCurrentResearch();
	if (eTech == NO_TECH)
	{
		return false;
	}
	GET_TEAM(player.getTeam()).changeResearchProgress(eTech, iPoints, player.getID());
	return true;
}

CvUnit* CvVerbs::spawn(CvPlayer& receiver, int eUnit, int eUnitAI, const CvPlot& plot)
{
	const UnitAITypes eAI = (eUnitAI >= 0) ? (UnitAITypes)eUnitAI : (UnitAITypes)GC.getUnitInfo((UnitTypes)eUnit).getDefaultUnitAI();
	CvUnit* pUnit = receiver.createUnit((UnitTypes)eUnit, plot.getX(), plot.getY(), eAI);
	if (pUnit == NULL)
	{
		return NULL;
	}
	// the two things a spawn owes of its own (triggers.md, one step creates a unit): an exile cannot stay where it
	// surfaced, and a spawned unit has had its turn
	if (pUnit->isExcile())
	{
		pUnit->jumpToNearestValidPlot(false);
	}
	pUnit->finishMoves();
	return pUnit;
}

int CvVerbs::healFull(CvCity& city, int iCount)
{
	// ⛔ The pick shuffles on the SYNCHRONIZED stream, so how many values it consumes is shared state
	// (docs/reference/engine.md, the synchronized RNG): one shuffle per action that heals.
	UnitVector damagedUnits;
	algo::push_back(damagedUnits,
		city.plot()->units() | filtered(CvUnit::fn::getTeam() == city.getTeam() && CvUnit::fn::getDamage() > 0));
	algo::random_shuffle(damagedUnits, CvGame::SorenRand("Unit Full Heals"));
	const int iMax = std::min<int>(iCount, (int)damagedUnits.size());
	int iHealed = 0;
	foreach_(CvUnit* pUnit, damagedUnits | sliced(0, iMax))
	{
		pUnit->setDamage(0, city.getOwner(), false);
		++iHealed;
	}
	return iHealed;
}

bool CvVerbs::promote(CvUnit& unit, int ePromotion)
{
	const PromotionTypes eKind = (PromotionTypes)ePromotion;
	if (unit.isHasPromotion(eKind)
	|| !unit.canAcquirePromotion(eKind, PromotionRequirements::Promote | PromotionRequirements::ForFree))
	{
		return false;
	}
	unit.setHasPromotion(eKind, true);
	return true;
}

int CvVerbs::reduceOccupation(CvCity& city, int iTurns)
{
	const int iReduce = std::min(iTurns, city.getOccupationTimer());
	if (iReduce > 0)
	{
		city.changeOccupationTimer(-iReduce);
	}
	return std::max(iReduce, 0);
}

bool CvVerbs::canPlaceBonus(const CvPlot& plot, int eBonus)
{
	return plot.getBonusType(NO_TEAM) == NO_BONUS && plot.canHaveBonus((BonusTypes)eBonus);
}

bool CvVerbs::canPlaceFeature(const CvPlot& plot, int eFeature)
{
	return plot.canHaveFeature((FeatureTypes)eFeature);
}

bool CvVerbs::canPlaceImprovement(const CvPlot& plot, int eImprovement)
{
	return plot.canHaveImprovement((ImprovementTypes)eImprovement, plot.getTeam());
}

bool CvVerbs::placeBonus(CvPlot& plot, int eBonus)
{
	if (!canPlaceBonus(plot, eBonus))
	{
		return false;
	}
	plot.setBonusType((BonusTypes)eBonus);
	return true;
}

bool CvVerbs::placeFeature(CvPlot& plot, int eFeature)
{
	if (!canPlaceFeature(plot, eFeature))
	{
		return false;
	}
	plot.setFeatureType((FeatureTypes)eFeature);
	return true;
}

bool CvVerbs::placeImprovement(CvPlot& plot, int eImprovement)
{
	if (!canPlaceImprovement(plot, eImprovement))
	{
		return false;
	}
	plot.setImprovementType((ImprovementTypes)eImprovement);
	return true;
}

// A range's step: a percent carries no decimals, every other unit is ×100.
static int vb_rangeStep(const CvModEntry& entry)
{
	return (entry.unit == CASC_UNIT_PERCENT || entry.unit == CASC_UNIT_RAW_PERCENT) ? 1 : 100;
}

int CvVerbs::entryAmount(const CvModEntry& entry, const CvCascadeEvalCtx& ec)
{
	if (!MMKernel::audienceOk(entry.aiOnly, ec) || !MMKernel::applies(entry.enabled, entry.disabled, ec))
	{
		return 0;
	}
	int64_t iValue = entry.value;
	if (entry.hasRange)
	{
		const int iStep = vb_rangeStep(entry);
		const int iSteps = (entry.rangeMax - entry.value) / iStep;
		if (iSteps > 0)
		{
			iValue += (int64_t)iStep * GC.getGame().getSorenRandNum(iSteps + 1, "Grant range");
		}
	}
	return (int)MMKernel::perScale(entry, ec, iValue);
}

int CvVerbs::expectedAmount(const CvModEntry& entry, const CvCascadeEvalCtx& ec)
{
	if (!MMKernel::audienceOk(entry.aiOnly, ec) || !MMKernel::applies(entry.enabled, entry.disabled, ec))
	{
		return 0;
	}
	const int64_t iValue = entry.hasRange ? ((int64_t)entry.value + entry.rangeMax) / 2 : entry.value;
	return (int)MMKernel::perScale(entry, ec, iValue);
}

// One human amount onto its channel's receiver. False when the channel has no receiver here.
static bool vb_land(int iChannel, int iAmount, CvPlayer& player, CvCity* pCity, int eCounterpartTeam)
{
	static const int iKeyGold       = CvGrants::key("gold");
	static const int iKeyResearch   = CvGrants::key("research");
	static const int iKeyEspionage  = CvGrants::key("espionage");
	static const int iKeyFood       = CvGrants::key("food");
	static const int iKeyProduction = CvGrants::key("production");
	static const int iKeyCommerce   = CvGrants::key("commerce");
	static const int iKeyCulture    = CvGrants::key("culture");
	static const int iKeyPopulation = CvGrants::key("population");

	if (iChannel == iKeyGold)
	{
		player.changeGold(iAmount);
		return true;
	}
	if (iChannel == iKeyResearch)
	{
		return CvVerbs::research(player, iAmount);
	}
	if (iChannel == iKeyEspionage)
	{
		if (eCounterpartTeam == NO_TEAM)
		{
			return false;
		}
		CvTeam& team = GET_TEAM(player.getTeam());
		team.changeEspionagePointsEver(iAmount);
		team.changeEspionagePointsAgainstTeam((TeamTypes)eCounterpartTeam, iAmount);
		return true;
	}
	if (iChannel == iKeyCommerce)
	{
		// the commerce YIELD, split as the player's own commerce is: each slider takes its share
		player.changeGold(iAmount * player.getCommercePercent(COMMERCE_GOLD) / 100);
		CvVerbs::research(player, iAmount * player.getCommercePercent(COMMERCE_RESEARCH) / 100);
		const int iEspionage = iAmount * player.getCommercePercent(COMMERCE_ESPIONAGE) / 100;
		if (iEspionage != 0 && eCounterpartTeam != NO_TEAM)
		{
			CvTeam& team = GET_TEAM(player.getTeam());
			team.changeEspionagePointsEver(iEspionage);
			team.changeEspionagePointsAgainstTeam((TeamTypes)eCounterpartTeam, iEspionage);
		}
		const int iCulture = iAmount * player.getCommercePercent(COMMERCE_CULTURE) / 100;
		if (iCulture != 0 && pCity != NULL)
		{
			pCity->changeCulture(player.getID(), iCulture, true, true);
		}
		return true;
	}
	if (pCity == NULL)
	{
		return false;
	}
	if (iChannel == iKeyFood)
	{
		pCity->changeFood(iAmount, true);
		return true;
	}
	if (iChannel == iKeyProduction)
	{
		pCity->changeProduction(iAmount);
		return true;
	}
	if (iChannel == iKeyCulture)
	{
		pCity->changeCulture(player.getID(), iAmount, true, true);
		return true;
	}
	if (iChannel == iKeyPopulation)
	{
		pCity->changePopulation(iAmount);
		return true;
	}
	return false;
}

// What a granted percent of the channel is taken of, as a human amount; -1 where the channel holds nothing here.
static int vb_percentBase(int iChannel, const CvPlayer& player, const CvCity* pCity)
{
	static const int iKeyResearch = CvGrants::key("research");
	static const int iKeyFood     = CvGrants::key("food");

	if (iChannel == iKeyResearch)
	{
		const TechTypes eTech = player.getCurrentResearch();
		return (eTech != NO_TECH) ? GET_TEAM(player.getTeam()).getResearchCost(eTech) : -1;
	}
	if (iChannel == iKeyFood)
	{
		return (pCity != NULL) ? pCity->getFood() : -1;
	}
	return -1;
}

bool CvVerbs::grantedAmount(const CvGrants& grant, size_t i, const CvPlayer& player, const CvCity* pCity,
	const CvCascadeEvalCtx& ec, bool bExpected, int& iAmount)
{
	const CvModEntry& entry = *grant.amounts()[i];
	if (entry.targetSeg >= 0 || entry.targetFk >= 0)
	{
		return false;   // a plural or named target: not landed by this applier yet
	}
	const int iValue = bExpected ? expectedAmount(entry, ec) : entryAmount(entry, ec);
	if (entry.unit == CASC_UNIT_FLAT)
	{
		iAmount = iValue / 100;
		return true;
	}
	if (entry.unit == CASC_UNIT_PERCENT)
	{
		const int iBase = vb_percentBase(grant.amountChannel(i), player, pCity);
		if (iBase < 0)
		{
			return false;
		}
		iAmount = (int)((int64_t)iBase * iValue / 100);
		return true;
	}
	return false;
}

int CvVerbs::handOver(const CvGrants& grant, CvPlayer& player, CvCity* pCity, int eCounterpartTeam,
	const CvCascadeEvalCtx& ec, std::vector<std::pair<int, int> >& applied)
{
	int iUnlanded = 0;
	const std::vector<CvModEntry*>& entries = grant.amounts();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		int iAmount = 0;
		if (!grantedAmount(grant, i, player, pCity, ec, false, iAmount))
		{
			++iUnlanded;
			continue;
		}
		if (iAmount == 0)
		{
			continue;
		}
		if (vb_land(grant.amountChannel(i), iAmount, player, pCity, eCounterpartTeam))
		{
			applied.push_back(std::make_pair(grant.amountChannel(i), iAmount));
		}
		else
		{
			++iUnlanded;
		}
	}
	return iUnlanded;
}

int CvVerbs::placeGrantedBuilding(CvCity* pCity, int eBuilding, const CvCondition* pEnabled, const CvCascadeEvalFlags& kFlags)
{
	// WHERE it may stand is the building's OWN `requires.build`, evaluated by the ONE placement gate; a grant changes
	// the lifetime of the provision and skips the production cost, never whether the receiver can hold it.
	if (pCity == NULL || !EnablerKernel::canPlaceBuilding(pCity, eBuilding, pEnabled, kFlags))
	{
		return 0;
	}
	pCity->changeHasBuilding((BuildingTypes)eBuilding, true);
	return 1;
}

// The evaluation for a condition asked about one map plot, for this player and acting unit.
static void vb_fillPlotCtx(const CvPlayer& player, const CvUnit* pUnit, const CvPlot& plot, CvCascadeEvalCtx& ctx)
{
	InfoValuation::fillEvalCtxAtPlot(plot, ctx);
	ctx.empireContext = &player.getEmpireContext();
	if (pUnit != NULL)
	{
		ctx.unit = pUnit;
		ctx.target = CASC_TARGET_UNIT;
	}
}

static bool vb_holdsAt(const CvCondition* pCondition, const CvPlayer& player, const CvUnit* pUnit, const CvPlot& plot)
{
	CvCascadeEvalCtx ctx;
	vb_fillPlotCtx(player, pUnit, plot, ctx);
	static const CvCascadeEvalFlags kFlags;
	return cascadeEvalCondition(pCondition, ctx, kFlags);
}

CvPlot* CvVerbs::randomPlotWhere(const CvCondition* pCondition, const CvPlayer& player, const CvUnit* pUnit)
{
	const CvMap& kMap = GC.getMap();
	int iMatching = 0;
	for (int iPlot = 0; iPlot < kMap.numPlots(); iPlot++)
	{
		if (vb_holdsAt(pCondition, player, pUnit, *kMap.plotByIndex(iPlot)))
		{
			iMatching++;
		}
	}
	if (iMatching == 0)
	{
		return NULL;
	}
	int iChosen = iMatching > 1 ? GC.getGame().getSorenRandNum(iMatching, "Outcome spawn anywhere") : 0;
	for (int iPlot = 0; iPlot < kMap.numPlots(); iPlot++)
	{
		CvPlot* pPlot = kMap.plotByIndex(iPlot);
		if (vb_holdsAt(pCondition, player, pUnit, *pPlot))
		{
			if (iChosen == 0)
			{
				return pPlot;
			}
			iChosen--;
		}
	}
	return NULL;
}

// A verb's own condition, asked in the action's evaluation. No evaluation in hand -> it cannot be asked, so it does
// not hold.
static bool vb_holds(const CvCondition* pCondition, const CvActionContext& context)
{
	if (pCondition == NULL)
	{
		return true;
	}
	static const CvCascadeEvalFlags kFlags;
	return context.evalCtx != NULL && cascadeEvalCondition(pCondition, *context.evalCtx, kFlags);
}

// One placed thing onto the plot through its applier; whether the plot can hold it is the applier's rule alone.
static bool vb_place(CvPlot& plot, const CvTriggerPlace& place, CvActionReport& report)
{
	switch (place.kind)
	{
	case TRIGGER_PLACE_BONUS:
		if (!CvVerbs::placeBonus(plot, place.id)) return false;
		report.placedBonuses.push_back(place.id);
		return true;
	case TRIGGER_PLACE_FEATURE:
		if (!CvVerbs::placeFeature(plot, place.id)) return false;
		report.placedFeatures.push_back(place.id);
		return true;
	case TRIGGER_PLACE_IMPROVEMENT:
		if (!CvVerbs::placeImprovement(plot, place.id)) return false;
		report.placedImprovements.push_back(place.id);
		return true;
	case TRIGGER_PLACE_TERRAIN:
		plot.setTerrainType((TerrainTypes)place.id, true, true);
		report.terraformed = true;
		return true;
	}
	return false;
}

// Every entry whose condition holds is placed; with bAny, the first that lands counting from a drawn start.
static void vb_placeAll(const std::vector<CvTriggerPlace*>& places, bool bAny, const CvActionContext& context,
	CvActionReport& report)
{
	if (places.empty())
	{
		return;
	}
	if (context.plot == NULL)
	{
		report.unapplied += bAny ? 1 : (int)places.size();
		return;
	}
	const int iCount = (int)places.size();
	const int iStart = (bAny && iCount > 1) ? GC.getGame().getSorenRandNum(iCount, "Places any") : 0;
	for (int i = 0; i < iCount; ++i)
	{
		const CvTriggerPlace& place = *places[(iStart + i) % iCount];
		if (!vb_holds(place.enabled, context))
		{
			continue;   // a condition that does not hold is the entry not applying, never a failure
		}
		if (vb_place(*context.plot, place, report))
		{
			if (bAny)
			{
				return;
			}
		}
		else if (!bAny)
		{
			++report.unapplied;
		}
	}
	if (bAny)
	{
		++report.unapplied;
	}
}

// The grant verb: its lists placed, its amounts handed over, everything else counted.
static void vb_grant(const CvGrants& grant, const CvActionContext& context, CvActionReport& report)
{
	static const int iKeyBuildings = CvGrants::key("buildings");
	static const int iKeyUnits     = CvGrants::key("units");
	static const int iKeyEmpire    = CvGrants::key("empire");
	const CvCascadeEvalFlags kFlags;
	const std::map<int, std::vector<int> >& buckets = grant.lists();
	for (std::map<int, std::vector<int> >::const_iterator bucketIt = buckets.begin(); bucketIt != buckets.end(); ++bucketIt)
	{
		const int iBucket = bucketIt->first;
		for (size_t i = 0; i < bucketIt->second.size(); ++i)
		{
			const int iId = bucketIt->second[i];
			if (iBucket == iKeyBuildings && iId >= 0)
			{
				const CvCondition* pEnabled = grant.listCond(iBucket, i);
				if (grant.listScope(iBucket, i) == iKeyEmpire)
				{
					foreach_(CvCity* pLoopCity, context.player->cities())
					{
						report.buildings += CvVerbs::placeGrantedBuilding(pLoopCity, iId, pEnabled, kFlags);
					}
				}
				else if (context.city != NULL)
				{
					report.buildings += CvVerbs::placeGrantedBuilding(context.city, iId, pEnabled, kFlags);
				}
				else
				{
					++report.unapplied;
				}
			}
			else if (iBucket == iKeyUnits && iId >= 0)
			{
				const CvPlot* pPlot = context.city != NULL ? context.city->plot() : context.plot;
				CvPlayer& receiver = context.unitReceiver != NULL ? *context.unitReceiver : *context.player;
				CvUnit* pUnit = (pPlot != NULL) ? CvVerbs::spawn(receiver, iId, -1, *pPlot) : NULL;
				if (pUnit != NULL)
				{
					report.spawned.push_back(std::make_pair(pUnit, context.city != NULL));
				}
				else
				{
					++report.unapplied;
				}
			}
			else
			{
				++report.unapplied;
			}
		}
	}
	report.unapplied += grant.flagCount();
	if (grant.amountCount() > 0)
	{
		if (context.evalCtx != NULL)
		{
			report.unapplied += CvVerbs::handOver(grant, *context.player, context.city, context.counterpartTeam,
				*context.evalCtx, report.amounts);
		}
		else
		{
			report.unapplied += grant.amountCount();
		}
	}
}

// Whether one placed thing can land on the plot -- the query its applier itself asks.
static bool vb_canPlace(const CvPlot& plot, const CvTriggerPlace& place)
{
	switch (place.kind)
	{
	case TRIGGER_PLACE_BONUS:       return CvVerbs::canPlaceBonus(plot, place.id);
	case TRIGGER_PLACE_FEATURE:     return CvVerbs::canPlaceFeature(plot, place.id);
	case TRIGGER_PLACE_IMPROVEMENT: return CvVerbs::canPlaceImprovement(plot, place.id);
	case TRIGGER_PLACE_TERRAIN:     return true;
	}
	return false;
}

// Every entry whose condition holds can land; with bAny, at least one of them. An entry whose condition does not
// hold is the entry not applying, never a refusal.
static bool vb_canPlaceAll(const std::vector<CvTriggerPlace*>& places, bool bAny, const CvActionContext& context)
{
	bool bAnyHolding = false;
	for (size_t i = 0; i < places.size(); ++i)
	{
		if (!vb_holds(places[i]->enabled, context))
		{
			continue;
		}
		bAnyHolding = true;
		const bool bLands = context.plot != NULL && vb_canPlace(*context.plot, *places[i]);
		if (bAny && bLands)
		{
			return true;
		}
		if (!bAny && !bLands)
		{
			return false;
		}
	}
	return !bAny || !bAnyHolding;
}

bool CvVerbs::canLand(const CvTriggerAction& action, const CvActionContext& context)
{
	if (!vb_canPlaceAll(action.places, action.placesAny, context))
	{
		return false;
	}
	if (action.grant != NULL)
	{
		static const int iKeyBuildings = CvGrants::key("buildings");
		static const int iKeyEmpire    = CvGrants::key("empire");
		const std::vector<int>* pBuildings = action.grant->list(iKeyBuildings);
		const CvCascadeEvalFlags kFlags;
		for (size_t i = 0; pBuildings != NULL && i < pBuildings->size(); ++i)
		{
			// a city-scoped building lands in the context's city; an `empire` one lands wherever it can
			if (action.grant->listScope(iKeyBuildings, i) == iKeyEmpire)
			{
				continue;
			}
			if (context.city == NULL
			|| !EnablerKernel::canPlaceBuilding(context.city, (*pBuildings)[i], action.grant->listCond(iKeyBuildings, i), kFlags))
			{
				return false;
			}
		}
		// a percent amount is a share of what its channel holds; with nothing there to take it of, it cannot land
		const std::vector<CvModEntry*>& amounts = action.grant->amounts();
		for (size_t i = 0; i < amounts.size() && context.player != NULL && context.evalCtx != NULL; ++i)
		{
			int iAmount = 0;
			if (amounts[i]->unit == CASC_UNIT_PERCENT && amounts[i]->targetSeg < 0 && amounts[i]->targetFk < 0
			&& expectedAmount(*amounts[i], *context.evalCtx) != 0
			&& !grantedAmount(*action.grant, i, *context.player, context.city, *context.evalCtx, true, iAmount))
			{
				return false;
			}
		}
	}
	return true;
}

void CvVerbs::apply(const CvTriggerAction& action, const CvActionContext& context, CvActionReport& report)
{
	if (context.player == NULL)
	{
		return;
	}
	CvPlayer& player = *context.player;

	// promote -- the unit in context takes each promotion whose gate holds. The caller names the unit: the acting
	// unit of an outcome, or each unit present for the city relation (`units: present`).
	for (size_t i = 0; i < action.promotePromotions.size(); ++i)
	{
		if (context.unit == NULL)
		{
			++report.unapplied;
			continue;
		}
		const CvTriggerPromotion& kPromotion = *action.promotePromotions[i];
		if (vb_holds(kPromotion.enabled, context) && promote(*context.unit, kPromotion.promotionId))
		{
			report.promoted.push_back(kPromotion.promotionId);
		}
	}

	// spawns -- on the action's plot, or the capital, or a random plot where `anywhere` holds; in the city when
	// `toCity` holds (or the engine sends every spawn there)
	for (size_t i = 0; i < action.spawns.size(); ++i)
	{
		const CvTriggerSpawn& kSpawn = *action.spawns[i];
		const bool bToCity = context.spawnToCity || (kSpawn.toCity != NULL && vb_holds(kSpawn.toCity, context));
		CvPlot* pPlot = context.plot;
		if (bToCity)
		{
			pPlot = context.city != NULL ? context.city->plot() : NULL;
		}
		else if (kSpawn.toCapital && player.getCapitalCity() != NULL)
		{
			pPlot = player.getCapitalCity()->plot();
		}
		else if (kSpawn.anywhere != NULL)
		{
			pPlot = randomPlotWhere(kSpawn.anywhere, player, context.unit);
		}
		CvPlayer& receiver = context.unitReceiver != NULL ? *context.unitReceiver : player;
		CvUnit* pUnit = (pPlot != NULL) ? spawn(receiver, kSpawn.unit, kSpawn.unitAI, *pPlot) : NULL;
		if (pUnit == NULL)
		{
			++report.unapplied;
			continue;
		}
		report.spawned.push_back(std::make_pair(pUnit, bToCity));
	}

	if (action.grant != NULL)
	{
		vb_grant(*action.grant, context, report);
	}

	// the city verbs
	if (action.reduceOccupation > 0)
	{
		if (context.city != NULL)
		{
			report.occupationReduced = reduceOccupation(*context.city, action.reduceOccupation);
		}
		else
		{
			++report.unapplied;
		}
	}
	if (action.happinessTurns != 0)
	{
		if (context.city != NULL)
		{
			context.city->changeHappinessTimer(action.happinessTurns);
			report.happinessTurns = action.happinessTurns;
		}
		else
		{
			++report.unapplied;
		}
	}

	// the plot verbs
	vb_placeAll(action.terraforms, false, context, report);
	vb_placeAll(action.places, action.placesAny, context, report);
	if (action.found)
	{
		if (context.plot != NULL)
		{
			player.found(context.plot->getX(), context.plot->getY(), context.unit);
			report.founded = true;
		}
		else
		{
			++report.unapplied;
		}
	}

	// `destroy: self` -- the carrier's own removal, where the caller names a feature as the carrier
	if (action.destroySelf)
	{
		if (context.selfFeature != NULL && context.selfFeature->getFeatureType() != NO_FEATURE)
		{
			context.selfFeature->setFeatureType(NO_FEATURE);
			report.destroyedSelf = true;
		}
		else
		{
			++report.unapplied;
		}
	}

	// `heal: "full"` on the city's plot; a heal RATE is a modifier, never applied here
	if (action.healFull)
	{
		if (context.city != NULL)
		{
			report.healed += healFull(*context.city, action.healCount > 0 ? action.healCount : 1);
		}
		else
		{
			++report.unapplied;
		}
	}
	else if (action.heal != 0)
	{
		++report.unapplied;
	}

	// what the parse could not read, and a property delta, which the property bridge applies at load
	report.unapplied += action.unreadVerbs;
	if (action.propertyId >= 0)
	{
		++report.unapplied;
	}
}
