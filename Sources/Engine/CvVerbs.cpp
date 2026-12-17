#include "CvGameCoreDLL.h"
#include "Engine/CvVerbs.h"
#include "AI/CvPlayerAI.h"
#include "AI/CvTeamAI.h"
#include "Engine/CvCity.h"
#include "Engine/CvPlot.h"
#include "Engine/CvUnit.h"
#include "CvUnitInfo.h"
#include "Infos/CvClassificationIds.h"   // CLS_SKILL_ALWAYS_HOSTILE -- a spawn hostile to everyone
#include "CvGrants.h"
#include "CvTriggers.h"                   // CvTriggerAction -- the one action object
#include "Engine/CvMap.h"                 // the map walk of a spawn's `anywhere`
#include "Conditions/CvConditionEval.h"   // CvCascadeEvalCtx + the ONE evaluator
#include "Data/CvDepositRead.h"           // MMKernel -- applies / audienceOk / perScale
#include "Data/CvInfoValuation.h"         // fillEvalCtxAtPlot -- a plot-bound evaluation
#include "Enabler/CvEnablerKernel.h"      // canPlaceBuilding -- the one placement gate
#include "Conditions/CvConditionQuery.h"  // collectIds -- the religions / corporations a building's `requires` names
#include "Engine/CvGameSpeedScale.h"      // the purge's compensation scales with game speed
#include "CvBuildingInfo.h"
#include "Infos/CvClassificationRegistry.h"   // keyId -- an action's policies are set by key
#include "Tally/CvTally.h"                    // buildingGroupMembers -- a value left on a group lands on each member
#include "Engine/CvRankedSelection.h"         // orderAndCut -- the one ordering step a ranked reach takes

bool CvVerbs::research(CvPlayer& player, int iPoints, TechTypes eTech)
{
	const TechTypes eInto = (eTech != NO_TECH) ? eTech : player.getCurrentResearch();
	if (eInto == NO_TECH)
	{
		return false;
	}
	GET_TEAM(player.getTeam()).changeResearchProgress(eInto, iPoints, player.getID());
	return true;
}

// The plot a spawn is created on (json §8): its own, unless a unit there is at war with it. A created unit neither
// moves nor fights to get where it stands, so only its placement keeps it off its enemies: it goes to the nearest
// ring around holding an empty plot it can stand on, out to the widest city vicinity, one of that ring's picked off
// the synchronized stream. With none, it is not spawned.
static const CvPlot* vb_spawnPlot(const CvPlayer& receiver, const CvUnitInfo& kUnit, const CvPlot& plot)
{
	const int iAlwaysHostile = kUnit.hasSkill(CLS_SKILL_ALWAYS_HOSTILE) ? 1 : 0;
	if (plot.plotCount(PUF_isEnemy, receiver.getID(), iAlwaysHostile) == 0)
	{
		return &plot;
	}
	for (int iRadius = 1; iRadius <= CITY_PLOTS_RADIUS; ++iRadius)
	{
		std::vector<const CvPlot*> ring;
		foreach_(const CvPlot* pLoopPlot, plot.rect(iRadius, iRadius))
		{
			if (stepDistance(plot.getX(), plot.getY(), pLoopPlot->getX(), pLoopPlot->getY()) != iRadius
			|| pLoopPlot->getNumUnits() > 0 || pLoopPlot->isCity() || pLoopPlot->isImpassable(receiver.getTeam())
			|| (kUnit.getDomain() == DOMAIN_SEA && !pLoopPlot->isWater())
			|| (kUnit.getDomain() == DOMAIN_LAND && pLoopPlot->isWater()))
			{
				continue;
			}
			ring.push_back(pLoopPlot);
		}
		if (!ring.empty())
		{
			return ring[(ring.size() == 1) ? 0 : GC.getGame().getSorenRandNum((int)ring.size(), "Spawn Plot")];
		}
	}
	return NULL;
}

CvUnit* CvVerbs::spawn(CvPlayer& receiver, int eUnit, int eUnitAI, const CvPlot& plot)
{
	const CvUnitInfo& kUnit = GC.getUnitInfo((UnitTypes)eUnit);
	const CvPlot* pPlace = vb_spawnPlot(receiver, kUnit, plot);
	if (pPlace == NULL)
	{
		return NULL;
	}
	const UnitAITypes eAI = (eUnitAI >= 0) ? (UnitAITypes)eUnitAI : (UnitAITypes)kUnit.getDefaultUnitAI();
	CvUnit* pUnit = receiver.createUnit((UnitTypes)eUnit, pPlace->getX(), pPlace->getY(), eAI);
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
	const int iReduce = std::min(iTurns, city.getStatus(CITYSTATUS_UNREST));
	if (iReduce > 0)
	{
		city.changeStatus(CITYSTATUS_UNREST, -iReduce);
	}
	return std::max(iReduce, 0);
}

bool CvVerbs::canPlaceBonus(const CvPlot& plot, int eBonus, int eAsTerrain, int eAsFeature, bool bAsNoBonus, bool bAsNoFeature)
{
	return (bAsNoBonus || plot.getBonusType(NO_TEAM) == NO_BONUS)
		&& plot.canHaveBonus((BonusTypes)eBonus, false, (TerrainTypes)eAsTerrain, (FeatureTypes)eAsFeature, bAsNoBonus,
			bAsNoFeature);
}

bool CvVerbs::canPlaceFeature(const CvPlot& plot, int eFeature, int eAsTerrain, bool bAsNoBonus, bool bAsNoImprovement)
{
	// over the plot's own feature: a placed feature replaces it in one step, keeping an improvement the new feature
	// leaves valid, so what the plot becomes is the engine's and the data only names it
	return plot.canHaveFeature((FeatureTypes)eFeature, true, (TerrainTypes)eAsTerrain, bAsNoBonus, bAsNoImprovement);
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

bool CvVerbs::destroyOnPlot(CvPlot& plot, int eKind, int iId)
{
	switch (eKind)
	{
	case TRIGGER_DESTROY_IMPROVEMENT:
		if (plot.getImprovementType() == NO_IMPROVEMENT || (iId >= 0 && plot.getImprovementType() != iId)) return false;
		plot.setImprovementType(NO_IMPROVEMENT);
		return true;
	case TRIGGER_DESTROY_BONUS:
		if (plot.getBonusType(NO_TEAM) == NO_BONUS || (iId >= 0 && plot.getBonusType(NO_TEAM) != iId)) return false;
		plot.setBonusType(NO_BONUS);
		return true;
	case TRIGGER_DESTROY_FEATURE:
		if (plot.getFeatureType() == NO_FEATURE || (iId >= 0 && plot.getFeatureType() != iId)) return false;
		plot.setFeatureType(NO_FEATURE);
		return true;
	case TRIGGER_DESTROY_ROUTE:
		if (plot.getRouteType() == NO_ROUTE || (iId >= 0 && plot.getRouteType() != iId)) return false;
		plot.setRouteType(NO_ROUTE, true);
		return true;
	}
	return false;
}

void CvVerbs::destroyableBuildings(const CvCity& city, std::vector<BuildingTypes>& out)
{
	const std::vector<BuildingTypes> held = city.getHasBuildings();
	for (size_t i = 0; i < held.size(); ++i)
	{
		if (!isLimitedWonder(held[i]) && !GC.getBuildingInfo(held[i]).isNotConstructible())
		{
			out.push_back(held[i]);
		}
	}
}

int CvVerbs::destroyBuildings(CvCity& city, int eBuilding, int iMin, int iMax)
{
	if (eBuilding >= 0)
	{
		if (!city.hasBuilding((BuildingTypes)eBuilding))
		{
			return 0;
		}
		city.changeHasBuilding((BuildingTypes)eBuilding, false);
		return 1;
	}
	std::vector<BuildingTypes> candidates;
	destroyableBuildings(city, candidates);
	const int iHigh = std::min<int>(iMax, (int)candidates.size());
	if (iHigh < iMin || iHigh <= 0)
	{
		return 0;
	}
	const int iCount = (iHigh > iMin) ? iMin + GC.getGame().getSorenRandNum(iHigh - iMin + 1, "Destroy buildings count") : iHigh;
	algo::random_shuffle(candidates, CvGame::SorenRand("Destroy buildings"));
	for (int i = 0; i < iCount; ++i)
	{
		city.changeHasBuilding(candidates[i], false);
	}
	return iCount;
}

int CvVerbs::collateral(CvPlot& plot, int iDamage, int iLimit, int iMaxUnits)
{
	UnitVector units;
	algo::push_back(units, plot.units());
	if (iMaxUnits > 0 && (int)units.size() > iMaxUnits)
	{
		algo::random_shuffle(units, CvGame::SorenRand("Collateral units"));
		units.resize(iMaxUnits);
	}
	int iHit = 0;
	foreach_(CvUnit* pUnit, units)
	{
		const int iCap = pUnit->getMaxHP() * iLimit / 100;
		if (pUnit->getDamage() >= iCap)
		{
			continue;
		}
		pUnit->setDamage(std::min(iCap, pUnit->getDamage() + pUnit->getMaxHP() * iDamage / 100), NO_PLAYER);
		++iHit;
	}
	return iHit;
}

int CvVerbs::discoverResearch(TeamTypes eTeam, int iBase, int iMultiplier, TechTypes eTech)
{
	int iResearch = iBase + iMultiplier * GET_TEAM(eTeam).getTotalPopulation();
	if (iResearch <= 0)
	{
		return 0;
	}
	iResearch = iResearch * CvGameSpeedScale::speedPercent() / 100;
	return (eTech != NO_TECH) ? std::min(GET_TEAM(eTeam).getResearchLeft(eTech), iResearch) : iResearch;
}

int CvVerbs::discover(CvPlayer& player, int iBase, int iMultiplier)
{
	const TechTypes eTech = ::getDiscoveryTech(NO_UNIT, player.getID());
	if (eTech == NO_TECH)
	{
		return 0;
	}
	const int iResearch = discoverResearch(player.getTeam(), iBase, iMultiplier, eTech);
	if (iResearch > 0)
	{
		GET_TEAM(player.getTeam()).changeResearchProgress(eTech, iResearch, player.getID());
	}
	return iResearch;
}

bool CvVerbs::canDeclareWar(const CvPlayer& player, int eCounterpartTeam)
{
	return eCounterpartTeam >= 0 && eCounterpartTeam != player.getTeam()
		&& GET_TEAM(player.getTeam()).canDeclareWar((TeamTypes)eCounterpartTeam);
}

bool CvVerbs::canForcePeace(const CvPlayer& player, int eCounterpartTeam)
{
	return eCounterpartTeam >= 0 && eCounterpartTeam != player.getTeam()
		&& GET_TEAM(player.getTeam()).isAtWar((TeamTypes)eCounterpartTeam)
		&& GET_TEAM(player.getTeam()).canChangeWarPeace((TeamTypes)eCounterpartTeam);
}

bool CvVerbs::declareWar(const CvPlayer& player, int eCounterpartTeam)
{
	if (!canDeclareWar(player, eCounterpartTeam))
	{
		return false;
	}
	GET_TEAM(player.getTeam()).declareWar((TeamTypes)eCounterpartTeam, false, NO_WARPLAN);
	return true;
}

bool CvVerbs::forcePeace(const CvPlayer& player, int eCounterpartTeam)
{
	if (!canForcePeace(player, eCounterpartTeam))
	{
		return false;
	}
	GET_TEAM(player.getTeam()).makePeace((TeamTypes)eCounterpartTeam);
	return true;
}

bool CvVerbs::spreadInto(CvCity& city, bool bCorporation, int iId, int iStrength)
{
	if (iId < 0)
	{
		return false;
	}
	if (bCorporation
		? (!GC.getGame().isCorporationFounded((CorporationTypes)iId) || city.isHasCorporation((CorporationTypes)iId))
		: (!GC.getGame().isReligionFounded((ReligionTypes)iId) || city.isHasReligion((ReligionTypes)iId)))
	{
		return false;
	}
	if (iStrength < 100 && GC.getGame().getSorenRandNum(100, "Action spread") >= iStrength)
	{
		return false;
	}
	if (bCorporation)
	{
		city.setHasCorporation((CorporationTypes)iId, true, true, true);
	}
	else
	{
		city.setHasReligion((ReligionTypes)iId, true, true, true);
	}
	return true;
}

// What a purge takes from the city, and what shields it there (50 for a holy city of one of them, or a
// headquarters, which keeps its own corporation: the engine has nowhere to move a headquarters to).
static void vb_purgeTargets(const CvCity& city, PlayerTypes eActor, bool bCorporation, int iId, std::vector<int>& targets,
	int& iShield)
{
	const ReligionTypes eStateReligion = GET_PLAYER(eActor).getStateReligion();
	iShield = 0;
	if (bCorporation)
	{
		for (int iCorp = 0; iCorp < GC.getNumCorporationInfos(); ++iCorp)
		{
			if (!city.isHasCorporation((CorporationTypes)iCorp) || (iId >= 0 && iId != iCorp))
			{
				continue;
			}
			if (GC.getGame().getHeadquarters((CorporationTypes)iCorp) == &city)
			{
				iShield = 50;   // a headquarters keeps its own corporation: the engine has nowhere to move it to
				continue;
			}
			targets.push_back(iCorp);
		}
	}
	else
	{
		for (int iReligion = 0; iReligion < GC.getNumReligionInfos(); ++iReligion)
		{
			if (iReligion == (int)eStateReligion || !city.isHasReligion((ReligionTypes)iReligion) || (iId >= 0 && iId != iReligion))
			{
				continue;
			}
			targets.push_back(iReligion);
			if (city.isHolyCity((ReligionTypes)iReligion))
			{
				iShield = 50;
			}
		}
	}
}

// The city a purge acts on: the one on the plot in context -- the city a unit's mission stands in, which may be
// another player's -- else the city in context.
static CvCity* vb_purgeCity(const CvActionContext& context)
{
	CvCity* pPlotCity = (context.plot != NULL) ? context.plot->getPlotCity() : NULL;
	return (pPlotCity != NULL) ? pPlotCity : context.city;
}

bool CvVerbs::canPurge(const CvCity& city, PlayerTypes eActor, bool bCorporation, int iId)
{
	std::vector<int> targets;
	int iShield = 0;
	vb_purgeTargets(city, eActor, bCorporation, iId, targets, iShield);
	return !targets.empty();
}

bool CvVerbs::purge(CvCity& city, PlayerTypes eActor, bool bCorporation, int iId, int& iCompensationGold)
{
	const CvPlayer& actor = GET_PLAYER(eActor);
	const ReligionTypes eStateReligion = actor.getStateReligion();
	std::vector<int> targets;
	int iShield = 0;
	vb_purgeTargets(city, eActor, bCorporation, iId, targets, iShield);
	if (targets.empty())
	{
		return false;
	}
	if (GC.getGame().getSorenRandNum(100, "Inquisition Persection Chance") >= std::max(25, 95 - iShield - 5 * (int)targets.size()))
	{
		return false;
	}

	// a player who sees it and holds a removed faith -- its holy city, or as the state religion -- remembers it
	const CvPlot* pPlot = city.plot();
	for (int iPlayer = 0; iPlayer < MAX_PC_PLAYERS && !bCorporation; ++iPlayer)
	{
		CvPlayer& watcher = GET_PLAYER((PlayerTypes)iPlayer);
		if (!watcher.isAlive() || !(pPlot->isVisible(watcher.getTeam(), false) || pPlot->isRevealed(watcher.getTeam(), false))
		|| !GET_TEAM(watcher.getTeam()).isHasMet(actor.getTeam()))
		{
			continue;
		}
		for (size_t i = 0; i < targets.size(); ++i)
		{
			const ReligionTypes eReligion = (ReligionTypes)targets[i];
			if (watcher.hasHolyCity(eReligion) || watcher.getStateReligion() == eReligion)
			{
				watcher.AI_changeMemoryCount(eActor, MEMORY_INQUISITION, 1);
				break;
			}
		}
	}

	// the buildings that require what is removed: a building a religion survivor -- the state religion -- satisfies
	// stays. A building's religion or corporation prerequisite is an ordinary `requires` atom, so its own tree names
	// what it depends on (CvConditionQuery reads what a tree MENTIONS).
	std::vector<BuildingTypes> lost;
	foreach_(const BuildingTypes eType, city.getHasBuildings())
	{
		const CvBuildingInfo& building = GC.getBuildingInfo(eType);
		const CvRequires* pRequires = building.getRequires();
		if (pRequires == NULL)
		{
			continue;
		}
		std::vector<int> required;
		const EnEdgeBucket eBucket = bCorporation ? EDGEB_CORPORATIONS : EDGEB_RELIGIONS;
		CvConditionQuery::collectIds(pRequires->build, eBucket, required);
		CvConditionQuery::collectIds(pRequires->operate, eBucket, required);
		bool bNeedsRemoved = false;
		bool bSurvives = false;
		for (size_t iNeed = 0; iNeed < required.size(); ++iNeed)
		{
			if (!bCorporation && required[iNeed] == (int)eStateReligion)
			{
				bSurvives = true;
			}
			if (std::find(targets.begin(), targets.end(), required[iNeed]) != targets.end())
			{
				bNeedsRemoved = true;
			}
		}
		if (bNeedsRemoved && !bSurvives)
		{
			lost.push_back(eType);
			iCompensationGold += building.getCost() * CvGameSpeedScale::hammerCostPercent() / std::max(1, GC.getDefineINT("INQUISITION_BUILDING_GOLD_DIVISOR"));
		}
	}
	foreach_(const BuildingTypes eType, lost)
	{
		city.changeHasBuilding(eType, false);
	}

	// the faiths themselves; a removed holy city moves to the player with most of that religion
	for (size_t i = 0; i < targets.size(); ++i)
	{
		if (bCorporation)
		{
			city.setHasCorporation((CorporationTypes)targets[i], false, false, false);
			iCompensationGold += GC.getDefineINT("RELIGION_REMOVAL_GOLD");
			continue;
		}
		const ReligionTypes eReligion = (ReligionTypes)targets[i];
		if (city.isHolyCity(eReligion) && GC.getDefineINT("OC_RESPAWN_HOLY_CITIES"))
		{
			GC.getGame().setHolyCity(eReligion, NULL, false);
			iCompensationGold += GC.getDefineINT("HOLYCITY_REMOVAL_GOLD");
			city.setHasReligion(eReligion, false, false, false);
			PlayerTypes eBestPlayer = NO_PLAYER;
			int iBestCount = 0;
			for (int iPlayer = 0; iPlayer < MAX_PC_PLAYERS; ++iPlayer)
			{
				const CvPlayer& candidate = GET_PLAYER((PlayerTypes)iPlayer);
				if (candidate.isAlive() && candidate.getHasReligionCount(eReligion) > iBestCount)
				{
					iBestCount = candidate.getHasReligionCount(eReligion);
					eBestPlayer = (PlayerTypes)iPlayer;
				}
			}
			if (eBestPlayer != NO_PLAYER)
			{
				foreach_(const CvCity* pLoopCity, GET_PLAYER(eBestPlayer).cities())
				{
					if (pLoopCity->isHasReligion(eReligion))
					{
						GC.getGame().setHolyCity(eReligion, pLoopCity, true);
						AddDLLMessage(GC.getGame().getActivePlayer(), true, GC.getEVENT_MESSAGE_TIME(),
							gDLL->getText("TXT_KEY_MSG_HOLY_CITY_RESPAWNED"), "AS2D_DISCOVERBONUS", MESSAGE_TYPE_MAJOR_EVENT,
							"Art/Interface/Buttons/TerrainFeatures/Forest.dds", ColorTypes(8), city.getX(), city.getY(), false, false);
						break;
					}
				}
			}
		}
		else if (!city.isHolyCity(eReligion))
		{
			city.setHasReligion(eReligion, false, false, false);
			iCompensationGold += GC.getDefineINT("RELIGION_REMOVAL_GOLD");
		}
	}
	return true;
}

// The religion or corporation one `spread` carries in this context: the one it names, or the religion in context
// (-1 = none in hand).
int CvVerbs::spreadMaxCities(const CvTriggerSpread& kSpread, const CvCascadeEvalCtx& ec)
{
	return (kSpread.maxEntry != NULL) ? expectedAmount(*kSpread.maxEntry, ec) / 100 : kSpread.maxCities;
}

static int vb_spreadId(const CvTriggerSpread& kSpread, const CvActionContext& context)
{
	if (kSpread.id >= 0)
	{
		return kSpread.id;
	}
	return (!kSpread.corporation && context.evalCtx != NULL) ? context.evalCtx->religion : -1;
}

// The cities a plural `spread` may reach: the empire's, or every living player's, that do not have it yet and that
// its `enabled` admits, each asked in its own evaluation.
static void vb_spreadCandidates(const CvTriggerSpread& kSpread, int iId, const CvPlayer& player, std::vector<CvCity*>& out)
{
	for (int iPlayer = 0; iPlayer < MAX_PLAYERS; ++iPlayer)
	{
		const CvPlayer& owner = GET_PLAYER((PlayerTypes)iPlayer);
		if (!owner.isAlive() || (!kSpread.world && owner.getID() != player.getID()))
		{
			continue;
		}
		foreach_(CvCity* pLoopCity, owner.cities())
		{
			if (kSpread.corporation ? pLoopCity->isHasCorporation((CorporationTypes)iId) : pLoopCity->isHasReligion((ReligionTypes)iId))
			{
				continue;
			}
			if (kSpread.enabled != NULL)
			{
				CvCascadeEvalCtx cityEc;
				InfoValuation::fillEvalCtx(pLoopCity->getCityContext(), owner.getEmpireContext(), NULL, cityEc);
				if (!MMKernel::applies(kSpread.enabled, NULL, cityEc))
				{
					continue;
				}
			}
			out.push_back(pLoopCity);
		}
	}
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

// One human amount onto its channel's receiver -- the player, the city, the unit in context, or the counterpart's
// team for espionage; research into eNamedTech when the entry names one. False when the channel has no receiver here.
static bool vb_land(int iChannel, int iAmount, CvPlayer& player, CvCity* pCity, CvUnit* pUnit, int eCounterpartTeam,
	TechTypes eNamedTech)
{
	static const int iKeyExperience = CvGrants::key("experience");
	if (iChannel == iKeyExperience)
	{
		if (pUnit == NULL)
		{
			return false;
		}
		pUnit->changeExperience(iAmount);
		return true;
	}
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
		return CvVerbs::research(player, iAmount, eNamedTech);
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
		CvVerbs::research(player, iAmount * player.getCommercePercent(COMMERCE_RESEARCH) / 100, NO_TECH);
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

// The tech a `research` entry names by its §6 key (`research.empire.techs.{TECH_X}`); NO_TECH when it names none.
static TechTypes vb_namedTech(const CvModEntry& entry, int iChannel)
{
	static const int iKeyResearch  = CvGrants::key("research");
	static const int iTechsSegment = InfoValuation::keyedTargetSegment("techs");
	return (iChannel == iKeyResearch && entry.targetSeg == iTechsSegment && entry.targetFk >= 0)
		? (TechTypes)entry.targetFk : NO_TECH;
}

// What a granted percent of the channel is taken of, as a human amount; -1 where the channel holds nothing here.
static int vb_percentBase(int iChannel, const CvPlayer& player, const CvCity* pCity, TechTypes eNamedTech)
{
	static const int iKeyResearch   = CvGrants::key("research");
	static const int iKeyFood       = CvGrants::key("food");
	static const int iKeyPopulation = CvGrants::key("population");

	if (iChannel == iKeyResearch)
	{
		const TechTypes eTech = (eNamedTech != NO_TECH) ? eNamedTech : player.getCurrentResearch();
		return (eTech != NO_TECH) ? GET_TEAM(player.getTeam()).getResearchCost(eTech) : -1;
	}
	if (iChannel == iKeyFood)
	{
		return (pCity != NULL) ? pCity->getFood() : -1;
	}
	if (iChannel == iKeyPopulation)
	{
		return (pCity != NULL) ? pCity->getPopulation() : -1;
	}
	return -1;
}

bool CvVerbs::grantedAmount(const CvGrants& grant, size_t i, const CvPlayer& player, const CvCity* pCity,
	const CvCascadeEvalCtx& ec, bool bExpected, int& iAmount)
{
	const CvModEntry& entry = *grant.amounts()[i];
	static const int iCitiesSegment = InfoValuation::keyedTargetSegment("cities");
	const TechTypes eNamedTech = vb_namedTech(entry, grant.amountChannel(i));
	if (eNamedTech != NO_TECH)
	{
		if (GET_TEAM(player.getTeam()).isHasTech(eNamedTech))
		{
			return false;   // a tech the team holds takes no more research
		}
	}
	else if ((entry.targetSeg >= 0 && entry.targetSeg != iCitiesSegment) || entry.targetFk >= 0)
	{
		return false;   // any other named target has no receiver
	}
	const int iValue = bExpected ? expectedAmount(entry, ec) : entryAmount(entry, ec);
	if (entry.unit == CASC_UNIT_FLAT)
	{
		iAmount = iValue / 100;
		return true;
	}
	if (entry.unit == CASC_UNIT_PERCENT)
	{
		const int iBase = vb_percentBase(grant.amountChannel(i), player, pCity, eNamedTech);
		if (iBase < 0)
		{
			return false;
		}
		iAmount = (int)((int64_t)iBase * iValue / 100);
		return true;
	}
	return false;
}

// How many cities a ranked entry reaches: its `max`, or a count within `min` and `max`; -1 = every city admitted.
static int vb_reachCount(const CvModEntry& entry, bool bExpected)
{
	if (entry.rankMax < 0)
	{
		return -1;
	}
	if (entry.rankMin < 0 || entry.rankMin >= entry.rankMax)
	{
		return entry.rankMax;
	}
	if (bExpected)
	{
		return (entry.rankMin + entry.rankMax) / 2;
	}
	return entry.rankMin + GC.getGame().getSorenRandNum(entry.rankMax - entry.rankMin + 1, "Action reach");
}

void CvVerbs::reachedCities(const CvModEntry& entry, const CvPlayer& player, const CvCity* pOrigin, bool bExpected,
	std::vector<CvCity*>& out)
{
	foreach_(CvCity* pLoopCity, player.cities())
	{
		CvCascadeEvalCtx cityEc;
		InfoValuation::fillEvalCtx(pLoopCity->getCityContext(), player.getEmpireContext(), NULL, cityEc);
		if (MMKernel::applies(entry.enabled, entry.disabled, cityEc))
		{
			out.push_back(pLoopCity);
		}
	}
	if (entry.hasRankQual)
	{
		CvRankedSelection::orderAndCut(out, entry.orderedBySeg, entry.orderedDescending,
			(pOrigin != NULL) ? pOrigin->plot() : NULL, vb_reachCount(entry, bExpected));
	}
}

int CvVerbs::handOver(const CvGrants& grant, CvPlayer& player, CvCity* pCity, CvUnit* pUnit, int eCounterpartTeam,
	const CvCascadeEvalCtx& ec, std::vector<std::pair<int, int> >& applied)
{
	int iUnlanded = 0;
	static const int iCitiesSegment = InfoValuation::keyedTargetSegment("cities");
	const std::vector<CvModEntry*>& entries = grant.amounts();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		// `<scope>.cities`: every city of the empire it reaches takes it, each asked in its own evaluation
		if (entries[i]->targetSeg == iCitiesSegment && entries[i]->targetFk < 0)
		{
			int iEachAmount = 0;
			bool bLanded = false;
			std::vector<CvCity*> reached;
			reachedCities(*entries[i], player, pCity, false, reached);
			for (size_t iCity = 0; iCity < reached.size(); ++iCity)
			{
				CvCity* pLoopCity = reached[iCity];
				CvCascadeEvalCtx cityEc;
				InfoValuation::fillEvalCtx(pLoopCity->getCityContext(), player.getEmpireContext(), NULL, cityEc);
				int iCityAmount = 0;
				if (grantedAmount(grant, i, player, pLoopCity, cityEc, false, iCityAmount) && iCityAmount != 0
				&& vb_land(grant.amountChannel(i), iCityAmount, player, pLoopCity, NULL, eCounterpartTeam, NO_TECH))
				{
					iEachAmount = iCityAmount;
					bLanded = true;
				}
			}
			if (bLanded)
			{
				applied.push_back(std::make_pair(grant.amountChannel(i), iEachAmount));
			}
			else
			{
				++iUnlanded;
			}
			continue;
		}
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
		if (vb_land(grant.amountChannel(i), iAmount, player, pCity, pUnit, eCounterpartTeam,
			vb_namedTech(*entries[i], grant.amountChannel(i))))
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

// Whether a plural empire target's `enabled` holds for one empire: a predicate is evaluated against the target
// (json §3.5), so that empire is the empire in context and the acting empire its counterpart.
static bool vb_holdsForEmpire(const CvCondition* pCondition, const CvActionContext& context, const CvPlayer& target)
{
	if (pCondition == NULL)
	{
		return true;
	}
	if (context.evalCtx == NULL)
	{
		return false;
	}
	CvCascadeEvalCtx asked = *context.evalCtx;
	asked.counterpart = &target.getEmpireContext();
	asked.counterpartCity = NULL;
	static const CvCascadeEvalFlags kFlags;
	return cascadeEvalCondition(pCondition, cascadeCounterpartView(asked), kFlags);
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
		plot.terraform((TerrainTypes)place.id);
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

int CvVerbs::grantedCount(const std::vector<CvModEntry*>* pEntries, int iCount, const CvActionContext& context)
{
	if (pEntries == NULL || pEntries->empty())
	{
		return iCount;
	}
	const CvCascadeEvalCtx kNoContext;
	const CvCascadeEvalCtx& ec = (context.evalCtx != NULL) ? *context.evalCtx : kNoContext;
	int iCount100 = 0;
	for (size_t iEntry = 0; iEntry < pEntries->size(); ++iEntry)
	{
		iCount100 += expectedAmount(*(*pEntries)[iEntry], ec);
	}
	return iCount100 / 100;
}

int CvVerbs::pickBuilding(const CvCity* pCity, const CvCondition* pTags, const CvCondition* pEnabled, const CvCascadeEvalFlags& kFlags)
{
	const std::vector<int>& tagged = CvBuildingInfo::taggedBuildings();
	for (size_t i = 0; pCity != NULL && i < tagged.size(); ++i)
	{
		if (cascadeTypeHolds(pTags, *GC.getBuildingInfo((BuildingTypes)tagged[i]).getTags(), NO_DOMAIN)
			&& EnablerKernel::canPlaceBuilding(pCity, tagged[i], pEnabled, kFlags))
		{
			return tagged[i];
		}
	}
	return -1;
}

// The grant verb: its lists placed, its amounts handed over, everything else counted.
static void vb_grant(const CvGrants& grant, const CvActionContext& context, CvActionReport& report)
{
	static const int iKeyBuildings   = CvGrants::key("buildings");
	static const int iKeyUnits       = CvGrants::key("units");
	static const int iKeyCivics      = CvGrants::key("civics");
	static const int iKeyBonuses     = CvGrants::key("bonuses");
	static const int iKeySpecialists = CvGrants::key("specialists");
	static const int iKeyEmpire      = CvGrants::key("empire");
	const CvCascadeEvalFlags kFlags;
	const std::map<int, std::vector<int> >& buckets = grant.lists();
	for (std::map<int, std::vector<int> >::const_iterator bucketIt = buckets.begin(); bucketIt != buckets.end(); ++bucketIt)
	{
		const int iBucket = bucketIt->first;
		for (size_t i = 0; i < bucketIt->second.size(); ++i)
		{
			const int iId = bucketIt->second[i];
			// an entry's own condition (json §3.9): a building's is asked of each receiving city by its placement
			// gate below; any other entry whose condition does not hold here is not handed over
			if (iBucket != iKeyBuildings && !vb_holds(grant.listCond(iBucket, i), context))
			{
				continue;
			}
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
				const int iCount = CvVerbs::grantedCount(grant.listCountEntries(iBucket, i), grant.listCount(iBucket, i), context);
				for (int iUnit = 0; iUnit < iCount; ++iUnit)
				{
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
			}
			else if (iBucket == iKeyCivics && iId >= 0)
			{
				// the civic is adopted in its own column, where the empire can adopt it
				if (context.player->canDoCivics((CivicTypes)iId))
				{
					context.player->setCivics((CivicOptionTypes)GC.getCivicInfo((CivicTypes)iId).getCivicOption(), (CivicTypes)iId);
					++report.granted;
				}
				else
				{
					++report.unapplied;
				}
			}
			else if (iBucket == iKeyBonuses && iId >= 0)
			{
				// the city's event-granted supply, persisted (CvCity::changeFreeBonusEvent)
				if (context.city != NULL)
				{
					context.city->changeFreeBonusEvent((BonusTypes)iId, CvVerbs::grantedCount(grant.listCountEntries(iBucket, i), grant.listCount(iBucket, i), context));
					++report.granted;
				}
				else
				{
					++report.unapplied;
				}
			}
			else if (iBucket == iKeySpecialists && iId >= 0)
			{
				// handed over once, outliving its source: the city's unattributed free specialists (json §5)
				if (context.city != NULL)
				{
					context.city->changeFreeSpecialistCount((SpecialistTypes)iId, CvVerbs::grantedCount(grant.listCountEntries(iBucket, i), grant.listCount(iBucket, i), context), true);
					++report.granted;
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
	// the entries naming a combination of tags: the engine picks what each grants (json §5)
	const std::vector<CvGrantPick>& picks = grant.picks();
	for (size_t i = 0; i < picks.size(); ++i)
	{
		const CvGrantPick& kPick = picks[i];
		if (kPick.bucket == iKeyBuildings)
		{
			// the entry's condition is asked of each receiving city by the placement gate, as for a named building
			if (kPick.scope == iKeyEmpire)
			{
				foreach_(CvCity* pLoopCity, context.player->cities())
				{
					const int iBuilding = CvVerbs::pickBuilding(pLoopCity, kPick.tags, kPick.enabled, kFlags);
					if (iBuilding >= 0)
					{
						report.buildings += CvVerbs::placeGrantedBuilding(pLoopCity, iBuilding, kPick.enabled, kFlags);
					}
				}
				continue;
			}
			const int iBuilding = CvVerbs::pickBuilding(context.city, kPick.tags, kPick.enabled, kFlags);
			if (iBuilding >= 0)
			{
				report.buildings += CvVerbs::placeGrantedBuilding(context.city, iBuilding, kPick.enabled, kFlags);
			}
			else
			{
				++report.unapplied;
			}
			continue;
		}
		if (!vb_holds(kPick.enabled, context))
		{
			continue;
		}
		if (kPick.bucket != iKeyUnits)
		{
			++report.unapplied;
			continue;
		}
		const CvPlot* pPlot = context.city != NULL ? context.city->plot() : context.plot;
		CvPlayer& receiver = context.unitReceiver != NULL ? *context.unitReceiver : *context.player;
		const UnitTypes eUnit = receiver.getBestUnitTypeDescribedBy(kPick.tags);
		const int iCount = CvVerbs::grantedCount(&kPick.countEntries, kPick.count, context);
		for (int iUnit = 0; iUnit < iCount; ++iUnit)
		{
			CvUnit* pUnit = (pPlot != NULL && eUnit != NO_UNIT) ? CvVerbs::spawn(receiver, eUnit, -1, *pPlot) : NULL;
			if (pUnit != NULL)
			{
				report.spawned.push_back(std::make_pair(pUnit, context.city != NULL));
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
			report.unapplied += CvVerbs::handOver(grant, *context.player, context.city, context.unit,
				context.counterpartTeam, *context.evalCtx, report.amounts);
		}
		else
		{
			report.unapplied += grant.amountCount();
		}
	}
	// the statuses (state.md): the engine reads each name -- a unit's status lands on the unit in context, a city's
	// on the city in context or on every city of the empire; a name neither holds, or a holder not in context, is
	// not applied
	const std::vector<CvGrantStatus>& statuses = grant.statuses();
	for (size_t i = 0; i < statuses.size(); ++i)
	{
		const CvGrantStatus& kStatus = statuses[i];
		const int iUnitStatus = unitStatusOfName(kStatus.name.c_str());
		const int iCityStatus = cityStatusOfName(kStatus.name.c_str());
		bool bLanded = false;
		if (kStatus.everyCity)
		{
			if (iCityStatus >= 0)
			{
				foreach_(CvCity* pLoopCity, context.player->cities())
				{
					pLoopCity->changeStatus((CityStatus)iCityStatus, kStatus.turns);
					bLanded = true;
				}
			}
		}
		else if (iUnitStatus >= 0 && context.unit != NULL)
		{
			context.unit->changeStatus((UnitStatus)iUnitStatus, kStatus.turns);
			bLanded = true;
		}
		else if (iCityStatus >= 0 && context.city != NULL)
		{
			context.city->changeStatus((CityStatus)iCityStatus, kStatus.turns);
			bLanded = true;
		}
		if (bLanded)
		{
			++report.granted;
		}
		else
		{
			++report.unapplied;
		}
	}
}

// --- the plot verbs: destroy on a plot, terraform, places, collateral (json §5, §8) ---

// Does the destroy entry remove a thing of a plot, rather than buildings or units?
static bool vb_isPlotDestroy(const CvTriggerDestroy& kDestroy)
{
	return kDestroy.kind != TRIGGER_DESTROY_BUILDING && kDestroy.kind != TRIGGER_DESTROY_UNITS;
}

// The plot's thing of a destroy kind (-1 = none there).
static int vb_plotThing(const CvPlot& plot, int eKind)
{
	switch (eKind)
	{
	case TRIGGER_DESTROY_IMPROVEMENT: return plot.getImprovementType();
	case TRIGGER_DESTROY_BONUS:       return plot.getBonusType(NO_TEAM);
	case TRIGGER_DESTROY_FEATURE:     return plot.getFeatureType();
	case TRIGGER_DESTROY_ROUTE:       return plot.getRouteType();
	}
	return -1;
}

// Does one of the action's destroy entries whose condition holds remove the plot's thing of this kind?
static bool vb_destroysOn(const CvTriggerAction& action, const CvPlot& plot, int eKind, const CvActionContext& context)
{
	const int iThere = vb_plotThing(plot, eKind);
	for (size_t i = 0; i < action.destroys.size() && iThere >= 0; ++i)
	{
		const CvTriggerDestroy& kDestroy = *action.destroys[i];
		if (kDestroy.kind == eKind && (kDestroy.id < 0 || kDestroy.id == iThere) && vb_holds(kDestroy.enabled, context))
		{
			return true;
		}
	}
	return false;
}

// The terrain the action's terraform leaves the plot with (-1 = its own): the first entry whose condition holds.
static int vb_terrainAfter(const CvTriggerAction& action, const CvActionContext& context)
{
	for (size_t i = 0; i < action.terraforms.size(); ++i)
	{
		if (vb_holds(action.terraforms[i]->enabled, context))
		{
			return action.terraforms[i]->id;
		}
	}
	return -1;
}

// The feature the action's own `places` set on the plot before a bonus it places after it; -1 = none.
static int vb_featureAfter(const CvTriggerAction& action, const CvActionContext& context, const CvTriggerPlace& before)
{
	for (size_t i = 0; i < action.places.size() && action.places[i] != &before; ++i)
	{
		if (action.places[i]->kind == TRIGGER_PLACE_FEATURE && vb_holds(action.places[i]->enabled, context))
		{
			return action.places[i]->id;
		}
	}
	return -1;
}

// Whether one placed thing can land on the plot -- the query its applier asks, of the plot as the action's own
// destroy, terraform and earlier places leave it, since they apply first.
static bool vb_canPlace(const CvPlot& plot, const CvTriggerPlace& place, const CvTriggerAction& action,
	const CvActionContext& context)
{
	switch (place.kind)
	{
	case TRIGGER_PLACE_BONUS:
		return CvVerbs::canPlaceBonus(plot, place.id, vb_terrainAfter(action, context),
			vb_featureAfter(action, context, place), vb_destroysOn(action, plot, TRIGGER_DESTROY_BONUS, context),
			vb_destroysOn(action, plot, TRIGGER_DESTROY_FEATURE, context));
	case TRIGGER_PLACE_FEATURE:
		return CvVerbs::canPlaceFeature(plot, place.id, vb_terrainAfter(action, context),
			vb_destroysOn(action, plot, TRIGGER_DESTROY_BONUS, context),
			vb_destroysOn(action, plot, TRIGGER_DESTROY_IMPROVEMENT, context));
	case TRIGGER_PLACE_IMPROVEMENT: return CvVerbs::canPlaceImprovement(plot, place.id);
	case TRIGGER_PLACE_TERRAIN:     return true;
	}
	return false;
}

// Every `places` entry whose condition holds can land on the plot in context; with `any`, at least one of them. An
// entry whose condition does not hold is the entry not applying, never a refusal.
static bool vb_canPlaceAll(const CvTriggerAction& action, const CvActionContext& context)
{
	bool bAnyHolding = false;
	for (size_t i = 0; i < action.places.size(); ++i)
	{
		if (!vb_holds(action.places[i]->enabled, context))
		{
			continue;
		}
		bAnyHolding = true;
		const bool bLands = context.plot != NULL && vb_canPlace(*context.plot, *action.places[i], action, context);
		if (action.placesAny && bLands)
		{
			return true;
		}
		if (!action.placesAny && !bLands)
		{
			return false;
		}
	}
	return !action.placesAny || !bAnyHolding;
}

// Whether the action's plot verbs land on the plot in context: what it places can stand there, and every thing it
// names to destroy is there. `random` destroys whatever is there, so it lands on a plot holding none too.
static bool vb_plotVerbsLand(const CvTriggerAction& action, const CvActionContext& context)
{
	if (!vb_canPlaceAll(action, context))
	{
		return false;
	}
	for (size_t i = 0; i < action.destroys.size(); ++i)
	{
		const CvTriggerDestroy& kDestroy = *action.destroys[i];
		if (vb_isPlotDestroy(kDestroy) && kDestroy.id >= 0 && vb_holds(kDestroy.enabled, context)
		&& (context.plot == NULL || vb_plotThing(*context.plot, kDestroy.kind) != kDestroy.id))
		{
			return false;
		}
	}
	return true;
}

// Whether the action's plot verbs DO something on the plot in context: something to destroy, place or terraform
// there, a value to leave there, or units for its collateral. A plot its address reaches is one where they do.
static bool vb_plotVerbsAct(const CvTriggerAction& action, const CvActionContext& context)
{
	const CvPlot& plot = *context.plot;
	for (size_t i = 0; i < action.destroys.size(); ++i)
	{
		const CvTriggerDestroy& kDestroy = *action.destroys[i];
		if (vb_isPlotDestroy(kDestroy) && vb_destroysOn(action, plot, kDestroy.kind, context))
		{
			return true;
		}
	}
	for (size_t i = 0; i < action.places.size(); ++i)
	{
		if (vb_holds(action.places[i]->enabled, context) && vb_canPlace(plot, *action.places[i], action, context))
		{
			return true;
		}
	}
	if (vb_terrainAfter(action, context) >= 0)
	{
		return true;
	}
	// a value left on the plot (json §5), where its own condition holds
	for (size_t i = 0; action.deposits != NULL && i < action.deposits->entries().size(); ++i)
	{
		const CvModEntry& entry = *action.deposits->entries()[i];
		if (entry.scope == CASC_SCOPE_PLOT
		&& (context.evalCtx == NULL || MMKernel::applies(entry.enabled, entry.disabled, *context.evalCtx)))
		{
			return true;
		}
	}
	return action.collateral.damage > 0 && plot.getNumUnits() > 0;
}

// Does the action carry a plot address that reaches more than the plot in context (`on: plot, relation: near`)?
static bool vb_hasNearAddress(const CvTriggerAction& action)
{
	return action.spatialOn == "plot" && action.spatialRelation == "near";
}

// One plot the address reaches, with the evaluation its verbs' conditions are asked in there.
struct VbAddressedPlot
{
	CvPlot* pPlot;
	CvCascadeEvalCtx ec;
};

// The plots the address reaches (json §5): those within `distance` of the plot in context where the plot verbs
// land and act, `count` of them, `min` at least, `max` up to -- a range drawn off the synchronized stream, which
// plots off it too. False when fewer than it needs are there; bDraw = false only asks that.
static bool vb_addressPlots(const CvTriggerAction& action, const CvActionContext& context, bool bDraw,
	std::vector<VbAddressedPlot>& out)
{
	if (context.plot == NULL || context.player == NULL)
	{
		return false;
	}
	std::vector<VbAddressedPlot> eligible;
	foreach_(CvPlot* pLoopPlot, context.plot->rect(action.spatialDistance, action.spatialDistance))
	{
		VbAddressedPlot kAt;
		kAt.pPlot = pLoopPlot;
		vb_fillPlotCtx(*context.player, context.unit, *pLoopPlot, kAt.ec);
		CvActionContext at = context;
		at.plot = pLoopPlot;
		at.evalCtx = &kAt.ec;
		if (vb_plotVerbsLand(action, at) && vb_plotVerbsAct(action, at))
		{
			eligible.push_back(kAt);
		}
	}
	const int iMin = (action.reachMin >= 0) ? action.reachMin : 1;
	const int iMax = std::min<int>((action.reachMax >= 0) ? action.reachMax : (int)eligible.size(), (int)eligible.size());
	if (iMax < iMin)
	{
		return false;
	}
	if (!bDraw)
	{
		return true;
	}
	const bool bRange = action.reachMin >= 0 && action.reachMax > action.reachMin;
	const int iCount = bRange ? iMin + GC.getGame().getSorenRandNum(iMax - iMin + 1, "Action address count") : iMax;
	algo::random_shuffle(eligible, CvGame::SorenRand("Action address plots"));
	out.assign(eligible.begin(), eligible.begin() + iCount);
	return true;
}

// Whether the action's building destroys land in the city in context: a named building is there, and a `random`
// one finds as many as its `min`.
static bool vb_buildingDestroysLand(const CvTriggerAction& action, const CvActionContext& context)
{
	for (size_t i = 0; i < action.destroys.size(); ++i)
	{
		const CvTriggerDestroy& kDestroy = *action.destroys[i];
		if (kDestroy.kind != TRIGGER_DESTROY_BUILDING || !vb_holds(kDestroy.enabled, context))
		{
			continue;
		}
		if (context.city == NULL)
		{
			return false;
		}
		if (kDestroy.id >= 0)
		{
			if (!context.city->hasBuilding((BuildingTypes)kDestroy.id))
			{
				return false;
			}
			continue;
		}
		std::vector<BuildingTypes> candidates;
		CvVerbs::destroyableBuildings(*context.city, candidates);
		if ((int)candidates.size() < kDestroy.min)
		{
			return false;
		}
	}
	return true;
}

// The plot verbs on the plot in context, in their order: destroy, terraform, places, collateral.
// The yield or commerce a family names; -1 when it names neither.
static int vb_yieldOf(ModifierFamily eFamily)
{
	for (int iYield = 0; iYield < NUM_YIELD_TYPES; ++iYield)
	{
		if (infoYieldFamily(iYield) == eFamily)
		{
			return iYield;
		}
	}
	return -1;
}

static int vb_commerceOf(ModifierFamily eFamily)
{
	for (int iCommerce = 0; iCommerce < NUM_COMMERCE_TYPES; ++iCommerce)
	{
		if (infoCommerceFamily(iCommerce) == eFamily)
		{
			return iCommerce;
		}
	}
	return -1;
}

// A value an action leaves on one of a city's buildings, in whole units, into the store the city's read adds.
static bool vb_depositOnBuilding(CvCity& city, const CvModEntry& entry, BuildingTypes eBuilding, int iAmount, int eEvent)
{
	const int iYield = vb_yieldOf(entry.family);
	const int iCommerce = vb_commerceOf(entry.family);
	if (iYield >= 0)
	{
		city.changeBuildingYieldChange(eBuilding, (YieldTypes)iYield, iAmount);
	}
	else if (iCommerce >= 0)
	{
		city.recordBuildingCommerceGrant((EventTypes)eEvent, eBuilding, (CommerceTypes)iCommerce, iAmount);
	}
	else if (entry.family == MODFAM_HAPPINESS)
	{
		city.setBuildingHappyChange(eBuilding, city.getBuildingHappyChange(eBuilding) + iAmount);
	}
	else if (entry.family == MODFAM_HEALTH)
	{
		city.setBuildingHealthChange(eBuilding, city.getBuildingHealthChange(eBuilding) + iAmount);
	}
	else
	{
		return false;
	}
	return true;
}

// A value an action leaves where it lands (json §5): into the store that holds what events left on that object,
// which the object's own read adds (cascade §03). False when its address has no store there.
static bool vb_deposit(const CvModEntry& entry, const CvActionContext& context, CvPlot* pPlot)
{
	if (context.player == NULL || context.evalCtx == NULL)
	{
		return false;
	}
	CvPlayer& player = *context.player;
	static const int iBuildingsSegment = InfoValuation::keyedTargetSegment("buildings");
	static const int iBuildingGroupsSegment = InfoValuation::keyedTargetSegment("buildingGroups");
	static const int iCitiesSegment = InfoValuation::keyedTargetSegment("cities");
	const bool bFlat = (entry.unit == CASC_UNIT_FLAT);

	// on a building, or on each building of a group: in the city in context, or in every city of the empire
	if ((entry.targetSeg == iBuildingsSegment || entry.targetSeg == iBuildingGroupsSegment) && entry.targetFk >= 0 && bFlat)
	{
		const std::vector<int> single(1, entry.targetFk);
		const std::vector<int>& buildings = (entry.targetSeg == iBuildingsSegment)
			? single : CvCascadeTally::buildingGroupMembers(entry.targetFk);
		std::vector<CvCity*> receivers;
		if (entry.scope == CASC_SCOPE_CITY && context.city != NULL)
		{
			receivers.push_back(context.city);
		}
		else if (entry.scope == CASC_SCOPE_EMPIRE)
		{
			foreach_(CvCity* pLoopCity, player.cities())
			{
				receivers.push_back(pLoopCity);
			}
		}
		bool bLanded = false;
		for (size_t iReceiver = 0; iReceiver < receivers.size(); ++iReceiver)
		{
			CvCity& city = *receivers[iReceiver];
			CvCascadeEvalCtx ec;
			InfoValuation::fillEvalCtx(city.getCityContext(), player.getEmpireContext(), NULL, ec);
			const CvCascadeEvalCtx& kAmountCtx = (&city == context.city) ? *context.evalCtx : ec;
			const int iAmount = CvVerbs::entryAmount(entry, kAmountCtx) / 100;
			for (size_t iBuilding = 0; iBuilding < buildings.size(); ++iBuilding)
			{
				bLanded = vb_depositOnBuilding(city, entry, (BuildingTypes)buildings[iBuilding], iAmount, context.eventId) || bLanded;
			}
		}
		return bLanded;
	}
	if (entry.targetSeg >= 0 && entry.targetSeg != iCitiesSegment)
	{
		return false;
	}
	const int iAmount = CvVerbs::entryAmount(entry, *context.evalCtx);
	const int iYield = vb_yieldOf(entry.family);
	if (entry.scope == CASC_SCOPE_PLOT && bFlat && iYield >= 0 && pPlot != NULL)
	{
		if (iAmount / 100 != 0)
		{
			pPlot->setExtraYield((YieldTypes)iYield, (short)(iAmount / 100));
		}
		return true;
	}
	if (entry.scope == CASC_SCOPE_CITY && bFlat && context.city != NULL)
	{
		if (entry.family == MODFAM_HAPPINESS)
		{
			context.city->changeExtraHappiness(iAmount / 100);
			return true;
		}
		if (entry.family == MODFAM_HEALTH)
		{
			context.city->changeExtraHealth(iAmount / 100);
			return true;
		}
		return false;
	}
	if (entry.scope == CASC_SCOPE_EMPIRE && bFlat)
	{
		if (entry.family == MODFAM_HAPPINESS)
		{
			player.changeExtraHappiness(iAmount / 100);
			return true;
		}
		if (entry.family == MODFAM_HEALTH)
		{
			player.changeExtraHealth(iAmount / 100);
			return true;
		}
		if (entry.family == MODFAM_UPKEEP && entry.kind == (int)UPKEEP_FREE_CIVILIAN)
		{
			player.changeFreeUnitUpkeepCivilianEvents(iAmount / 100);
			return true;
		}
		return false;
	}
	if (entry.scope == CASC_SCOPE_EMPIRE && entry.unit == CASC_UNIT_PERCENT && entry.family == MODFAM_INFLATION)
	{
		player.changeInflationModifier(iAmount);
		return true;
	}
	return false;
}

// Every deposit of the action on one side of the plot line: the plot's own where `bPlot`, every other otherwise.
static void vb_applyDeposits(const CvTriggerAction& action, const CvActionContext& context, bool bPlot, CvActionReport& report)
{
	if (action.deposits == NULL)
	{
		return;
	}
	const std::vector<CvModEntry*>& entries = action.deposits->entries();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		if ((entries[i]->scope == CASC_SCOPE_PLOT) != bPlot)
		{
			continue;
		}
		if (vb_deposit(*entries[i], context, bPlot ? context.plot : NULL))
		{
			++report.deposited;
		}
		else
		{
			++report.unapplied;
		}
	}
}

static void vb_applyPlotVerbs(const CvTriggerAction& action, const CvActionContext& context, CvActionReport& report)
{
	vb_applyDeposits(action, context, true, report);
	for (size_t i = 0; i < action.destroys.size(); ++i)
	{
		const CvTriggerDestroy& kDestroy = *action.destroys[i];
		if (!vb_isPlotDestroy(kDestroy) || !vb_holds(kDestroy.enabled, context))
		{
			continue;
		}
		if (context.plot != NULL && CvVerbs::destroyOnPlot(*context.plot, kDestroy.kind, kDestroy.id))
		{
			++report.destroyed;
		}
		else if (kDestroy.id >= 0)
		{
			++report.unapplied;   // a named thing that is not there; `random` on an empty plot destroys nothing
		}
	}
	vb_placeAll(action.terraforms, false, context, report);
	vb_placeAll(action.places, action.placesAny, context, report);
	if (action.collateral.damage > 0)
	{
		if (context.plot != NULL)
		{
			report.collateralHit += CvVerbs::collateral(*context.plot, action.collateral.damage,
				action.collateral.limit > 0 ? action.collateral.limit : 100, action.collateral.maxUnits);
		}
		else
		{
			++report.unapplied;
		}
	}
}

// A timed family run in a city for N turns: the status or engine timer each family names, and nothing else. A
// sized status is a new instance of its size (json §8); an unsized timer's negative turns shorten it.
static void vb_runTimer(CvCity& city, const CvTriggerDuration& kDuration, const CvCascadeEvalCtx& ec, CvActionReport& report)
{
	const int iTurns = CvVerbs::entryAmount(*kDuration.entry, ec) / 100;
	if (iTurns == 0)
	{
		return;
	}
	switch (kDuration.timer)
	{
	case TRIGGER_TIMER_HAPPY:
	{
		const int iSize = (kDuration.size != NULL) ? CvVerbs::entryAmount(*kDuration.size, ec) / 100 : 0;
		if (iTurns < 0 || iSize == 0)
		{
			++report.unapplied;
			return;
		}
		city.addStatus(CITYSTATUS_HAPPINESS, iSize, iTurns);
		report.happinessTurns = iTurns;
		report.happinessSize = iSize;
		break;
	}
	case TRIGGER_TIMER_HURRY_ANGER:
		city.changeHurryAngerTimer(iTurns);
		break;
	case TRIGGER_TIMER_OCCUPATION:
		city.changeStatus(CITYSTATUS_UNREST, iTurns);
		break;
	default:
		++report.unapplied;   // the empire's anarchy is not a city timer
		return;
	}
	++report.timers;
}

bool CvVerbs::canLand(const CvTriggerAction& action, const CvActionContext& context)
{
	if (vb_hasNearAddress(action))
	{
		std::vector<VbAddressedPlot> none;
		if (!vb_addressPlots(action, context, false, none))
		{
			return false;
		}
	}
	else if (!vb_plotVerbsLand(action, context))
	{
		return false;
	}
	if (!vb_buildingDestroysLand(action, context))
	{
		return false;
	}
	// a relation verb needs a counterpart it is allowed with
	if (action.war && (context.player == NULL || !canDeclareWar(*context.player, context.counterpartTeam)))
	{
		return false;
	}
	if (action.forcePeace && (context.player == NULL || !canForcePeace(*context.player, context.counterpartTeam)))
	{
		return false;
	}
	// an attitude toward the counterpart needs a counterpart (the plural form names its own)
	for (size_t i = 0; i < action.attitudes.size(); ++i)
	{
		if (!action.attitudes[i]->plural && (context.counterpartPlayer < 0
			|| (context.player != NULL && context.counterpartPlayer == context.player->getID())))
		{
			return false;
		}
	}
	// a discovery needs a tech to pick
	if (action.discover && (context.player == NULL || ::getDiscoveryTech(NO_UNIT, context.player->getID()) == NO_TECH))
	{
		return false;
	}
	// a purge needs a city with something to take
	if (action.purge && (vb_purgeCity(context) == NULL || context.player == NULL
		|| !canPurge(*vb_purgeCity(context), context.player->getID(), action.purgeCorporation, action.purgeId)))
	{
		return false;
	}
	// a spread needs its religion or corporation in hand, and a city that does not have it yet
	for (size_t i = 0; i < action.spreads.size(); ++i)
	{
		const CvTriggerSpread& kSpread = action.spreads[i];
		const int iId = vb_spreadId(kSpread, context);
		if (iId < 0 || context.player == NULL)
		{
			return false;
		}
		if (kSpread.plural)
		{
			std::vector<CvCity*> candidates;
			vb_spreadCandidates(kSpread, iId, *context.player, candidates);
			if (candidates.empty())
			{
				return false;
			}
		}
		else if (context.city == NULL
			|| (kSpread.corporation ? context.city->isHasCorporation((CorporationTypes)iId) : context.city->isHasReligion((ReligionTypes)iId)))
		{
			return false;
		}
	}
	// a timer in the city in context needs a city there
	for (size_t i = 0; i < action.durations.size() && context.city == NULL; ++i)
	{
		if (action.durations[i]->timer != TRIGGER_TIMER_ANARCHY && !action.durations[i]->everyCity)
		{
			return false;
		}
	}
	// and so does a value left on the city
	for (size_t i = 0; action.deposits != NULL && context.city == NULL && i < action.deposits->entries().size(); ++i)
	{
		if (action.deposits->entries()[i]->scope == CASC_SCOPE_CITY)
		{
			return false;
		}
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
		// and a city-scoped one named by its tags needs one of them able to stand there
		const std::vector<CvGrantPick>& picks = action.grant->picks();
		for (size_t i = 0; i < picks.size(); ++i)
		{
			if (picks[i].bucket == iKeyBuildings && picks[i].scope != iKeyEmpire
			&& CvVerbs::pickBuilding(context.city, picks[i].tags, picks[i].enabled, kFlags) < 0)
			{
				return false;
			}
		}
		// a granted civic lands only where the empire can adopt it
		static const int iKeyCivics = CvGrants::key("civics");
		const std::vector<int>* pCivics = action.grant->list(iKeyCivics);
		for (size_t i = 0; pCivics != NULL && context.player != NULL && i < pCivics->size(); ++i)
		{
			if (vb_holds(action.grant->listCond(iKeyCivics, i), context)
			&& !context.player->canDoCivics((CivicTypes)(*pCivics)[i]))
			{
				return false;
			}
		}
		// gold paid out lands only from a treasury that holds it
		static const int iKeyGold = CvGrants::key("gold");
		for (size_t i = 0; i < action.grant->amounts().size() && context.player != NULL && context.evalCtx != NULL; ++i)
		{
			int iAmount = 0;
			if (action.grant->amountChannel(i) == iKeyGold
			&& grantedAmount(*action.grant, i, *context.player, context.city, *context.evalCtx, true, iAmount)
			&& iAmount < 0 && context.player->getGold() + iAmount < 0)
			{
				return false;
			}
		}
		// a percent amount is a share of what its channel holds, and research into a named tech needs that tech still
		// to research; with nothing there to take it of or put it into, it cannot land
		const std::vector<CvModEntry*>& amounts = action.grant->amounts();
		for (size_t i = 0; i < amounts.size() && context.player != NULL && context.evalCtx != NULL; ++i)
		{
			int iAmount = 0;
			const bool bShare = amounts[i]->unit == CASC_UNIT_PERCENT && amounts[i]->targetSeg < 0 && amounts[i]->targetFk < 0;
			const bool bNamedTech = vb_namedTech(*amounts[i], action.grant->amountChannel(i)) != NO_TECH;
			if ((bShare || bNamedTech)
			&& expectedAmount(*amounts[i], *context.evalCtx) != 0
			&& !grantedAmount(*action.grant, i, *context.player, context.city, *context.evalCtx, true, iAmount))
			{
				return false;
			}
		}
	}
	// `destroy: self` needs a self in context: the feature that carries the action, a unit or a city
	if (action.destroySelf && context.selfFeature == NULL && context.unit == NULL && context.city == NULL)
	{
		return false;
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
		// who receives it: the action's receiver, or through the plural address every empire `enabled` holds for
		std::vector<CvPlayer*> receivers;
		if (kSpawn.plural)
		{
			for (int iEmpire = 0; iEmpire < MAX_PLAYERS; ++iEmpire)
			{
				CvPlayer& empire = GET_PLAYER((PlayerTypes)iEmpire);
				if (empire.isAlive() && vb_holdsForEmpire(kSpawn.enabled, context, empire))
				{
					receivers.push_back(&empire);
				}
			}
		}
		else
		{
			receivers.push_back(context.unitReceiver != NULL ? context.unitReceiver : &player);
		}
		// how many: its count entries summed, one when it authors none
		const int iCount = CvVerbs::grantedCount(&kSpawn.count, 1, context);
		if (pPlot == NULL || receivers.empty() || iCount <= 0)
		{
			++report.unapplied;
			continue;
		}
		for (size_t iReceiver = 0; iReceiver < receivers.size(); ++iReceiver)
		{
			for (int iUnit = 0; iUnit < iCount; ++iUnit)
			{
				CvUnit* pUnit = spawn(*receivers[iReceiver], kSpawn.unit, kSpawn.unitAI, *pPlot);
				if (pUnit == NULL)
				{
					++report.unapplied;
					continue;
				}
				for (size_t iPromotion = 0; iPromotion < kSpawn.promotions.size(); ++iPromotion)
				{
					promote(*pUnit, kSpawn.promotions[iPromotion]);
				}
				report.spawned.push_back(std::make_pair(pUnit, bToCity));
			}
		}
	}

	if (action.grant != NULL)
	{
		vb_grant(*action.grant, context, report);
	}
	// what the action leaves on the city and the empire (the plot's own land with the plot verbs below)
	vb_applyDeposits(action, context, false, report);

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
	// the timed families: each duration runs its family's timer (json §8), in the city in context, in every city of
	// the empire, or the empire's own; its turns are its entry asked where it runs
	for (size_t i = 0; i < action.durations.size(); ++i)
	{
		const CvTriggerDuration& kDuration = *action.durations[i];
		if (kDuration.timer == TRIGGER_TIMER_ANARCHY)
		{
			const int iTurns = (context.evalCtx != NULL) ? entryAmount(*kDuration.entry, *context.evalCtx) / 100 : 0;
			if (iTurns != 0)
			{
				player.changeAnarchyTurns(iTurns);
				++report.timers;
			}
		}
		else if (kDuration.everyCity)
		{
			foreach_(CvCity* pLoopCity, player.cities())
			{
				CvCascadeEvalCtx ec;
				InfoValuation::fillEvalCtx(pLoopCity->getCityContext(), player.getEmpireContext(), NULL, ec);
				vb_runTimer(*pLoopCity, kDuration, ec, report);
			}
		}
		else if (context.city != NULL && context.evalCtx != NULL)
		{
			vb_runTimer(*context.city, kDuration, *context.evalCtx, report);
		}
		else
		{
			++report.unapplied;
		}
	}

	// the plot verbs: on the plot in context, or on each plot the address reaches
	if (vb_hasNearAddress(action))
	{
		std::vector<VbAddressedPlot> plots;
		if (!vb_addressPlots(action, context, true, plots))
		{
			++report.unapplied;
		}
		for (size_t i = 0; i < plots.size(); ++i)
		{
			CvActionContext at = context;
			at.plot = plots[i].pPlot;
			at.evalCtx = &plots[i].ec;
			vb_applyPlotVerbs(action, at, report);
		}
	}
	else
	{
		vb_applyPlotVerbs(action, context, report);
	}

	// destroy in the city, and the empire's units a condition picks
	for (size_t i = 0; i < action.destroys.size(); ++i)
	{
		const CvTriggerDestroy& kDestroy = *action.destroys[i];
		if (kDestroy.kind == TRIGGER_DESTROY_BUILDING && vb_holds(kDestroy.enabled, context))
		{
			const int iLost = (context.city != NULL) ? destroyBuildings(*context.city, kDestroy.id, kDestroy.min, kDestroy.max) : 0;
			if (iLost > 0)
			{
				report.destroyed += iLost;
			}
			else
			{
				++report.unapplied;
			}
		}
		else if (kDestroy.kind == TRIGGER_DESTROY_UNITS)
		{
			std::vector<CvUnit*> doomed;
			foreach_(CvUnit* pLoopUnit, player.units())
			{
				if (vb_holdsAt(kDestroy.enabled, player, pLoopUnit, *pLoopUnit->plot()))
				{
					doomed.push_back(pLoopUnit);
				}
			}
			for (size_t iUnit = 0; iUnit < doomed.size(); ++iUnit)
			{
				doomed[iUnit]->kill(false);
				++report.destroyed;
			}
		}
	}

	// the relation verbs, between the empire and its counterpart
	if (action.war)
	{
		if (declareWar(player, context.counterpartTeam))
		{
			++report.relations;
		}
		else
		{
			++report.unapplied;
		}
	}
	if (action.forcePeace)
	{
		if (forcePeace(player, context.counterpartTeam))
		{
			++report.relations;
		}
		else
		{
			++report.unapplied;
		}
	}
	// policies: set on every empire (json §9); a key the data mints nowhere is not applied
	for (size_t i = 0; i < action.policies.size(); ++i)
	{
		const int iPolicy = ClassificationRegistry::keyId(CLSD_POLICY, action.policies[i]);
		if (iPolicy < 0)
		{
			++report.unapplied;
			continue;
		}
		for (int iPlayer = 0; iPlayer < MAX_PLAYERS; ++iPlayer)
		{
			if (GET_PLAYER((PlayerTypes)iPlayer).isAlive())
			{
				GET_PLAYER((PlayerTypes)iPlayer).setPolicy(iPolicy, true);
			}
		}
		++report.granted;
	}

	// attitude: the counterpart's toward the empire, and with `mutual` the empire's toward the counterpart; the
	// plural form with each empire its `enabled` holds for, asked of that empire
	for (size_t i = 0; i < action.attitudes.size(); ++i)
	{
		const CvTriggerAttitude& kAttitude = *action.attitudes[i];
		std::vector<PlayerTypes> others;
		if (kAttitude.plural)
		{
			for (int iOther = 0; iOther < MAX_PC_PLAYERS; ++iOther)
			{
				const CvPlayer& other = GET_PLAYER((PlayerTypes)iOther);
				if (!other.isAlive() || other.getID() == player.getID() || !vb_holdsForEmpire(kAttitude.enabled, context, other))
				{
					continue;
				}
				others.push_back(other.getID());
			}
		}
		else if (context.counterpartPlayer >= 0 && context.counterpartPlayer != player.getID())
		{
			others.push_back((PlayerTypes)context.counterpartPlayer);
		}
		else
		{
			++report.unapplied;
		}
		for (size_t iOther = 0; iOther < others.size(); ++iOther)
		{
			GET_PLAYER(others[iOther]).addAttitudeRecord(player.getID(), kAttitude.value, kAttitude.duration, kAttitude.reasonKey);
			if (kAttitude.mutual)
			{
				player.addAttitudeRecord(others[iOther], kAttitude.value, kAttitude.duration, kAttitude.reasonKey);
			}
			++report.relations;
		}
	}

	// discover: research into the tech the engine picks
	if (action.discover)
	{
		const int iResearch = discover(player, action.discoverBase, action.discoverMultiplier);
		if (iResearch > 0)
		{
			report.amounts.push_back(std::make_pair(CvGrants::key("research"), iResearch));
		}
		else
		{
			++report.unapplied;
		}
	}

	// purge: the inquisition in the city in context; what was removed is worth compensation to an inquisitor only
	if (action.purge)
	{
		int iCompensationGold = 0;
		CvCity* pPurgeCity = vb_purgeCity(context);
		if (pPurgeCity == NULL)
		{
			++report.unapplied;
		}
		else if (purge(*pPurgeCity, player.getID(), action.purgeCorporation, action.purgeId, iCompensationGold))
		{
			++report.destroyed;
		}
	}

	// spread: into the city in context, or into up to its `max` of the cities its plural target reaches
	for (size_t i = 0; i < action.spreads.size(); ++i)
	{
		const CvTriggerSpread& kSpread = action.spreads[i];
		const int iId = vb_spreadId(kSpread, context);
		std::vector<CvCity*> cities;
		if (iId >= 0 && kSpread.plural)
		{
			vb_spreadCandidates(kSpread, iId, player, cities);
			const CvCascadeEvalCtx kNoContext;
			const int iMaxCities = spreadMaxCities(kSpread, (context.evalCtx != NULL) ? *context.evalCtx : kNoContext);
			if (kSpread.orderedBySeg >= 0)
			{
				const CvPlot* pOrigin = (context.plot != NULL) ? context.plot : (context.city != NULL) ? context.city->plot() : NULL;
				CvRankedSelection::orderAndCut(cities, kSpread.orderedBySeg, kSpread.orderedDescending, pOrigin,
					(iMaxCities > 0) ? iMaxCities : -1);
			}
			else
			{
				algo::random_shuffle(cities, CvGame::SorenRand("Action spread cities"));
				if (iMaxCities > 0 && (int)cities.size() > iMaxCities)
				{
					cities.resize(iMaxCities);
				}
			}
		}
		else if (iId >= 0 && context.city != NULL)
		{
			cities.push_back(context.city);
		}
		if (cities.empty())
		{
			++report.unapplied;
		}
		for (size_t iCity = 0; iCity < cities.size(); ++iCity)
		{
			if (spreadInto(*cities[iCity], kSpread.corporation, iId, kSpread.strength))
			{
				++report.spread;
			}
		}
	}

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
	// `self` is the object the action happens on (triggers.md): the feature that carries it, else the unit in
	// context, else the city -- which the caller disbands once it is done with it
	if (action.destroySelf)
	{
		if (context.selfFeature != NULL && context.selfFeature->getFeatureType() != NO_FEATURE)
		{
			context.selfFeature->setFeatureType(NO_FEATURE);
			report.destroyedSelf = true;
		}
		else if (context.unit != NULL)
		{
			context.unit->kill(true);
			report.destroyedSelf = true;
		}
		else if (context.city != NULL)
		{
			report.selfCity = context.city;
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
			report.healed += healFull(*context.city, action.reachMax > 0 ? action.reachMax : 1);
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
