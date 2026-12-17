#include "CvGameCoreDLL.h"
#include "CvAiLoopTrace.h"
#include "AI/CvEventChoiceAI.h"
#include "AI/CvPlayerAI.h"
#include "AI/CvCityAI.h"
#include "AI/CvTeamAI.h"
#include "Engine/CvCity.h"
#include "Engine/CvPlot.h"
#include "Engine/CvUnit.h"
#include "Engine/CvVerbs.h"
#include "Engine/CvGameSpeedScale.h"
#include "Infos/CvTriggers.h"
#include "Infos/CvGrants.h"
#include "Infos/CvModifiers.h"
#include "Infos/CvModEntry.h"
#include "Infos/CvEventInfo.h"
#include "Infos/CvBuildingInfo.h"
#include "Infos/CvUnitInfo.h"
#include "Infos/CvFeatureInfo.h"
#include "Repos/InfoRepo.h"
#include "Data/CvInfoValuation.h"
#include "Tally/CvTally.h"           // buildingGroupMembers -- a group's value counts on each member

// The turns a lasting value on a city is counted over.
static const int ECA_HORIZON_TURNS = 20;

// What one unit of a yield, commerce, happiness or health is worth on a city each turn, in gold.
static const int ECA_FOOD_PER_TURN = 5;
static const int ECA_PRODUCTION_PER_TURN = 5;
static const int ECA_COMMERCE_PER_TURN = 3;
static const int ECA_RESEARCH_PER_TURN = 3;
static const int ECA_GOLD_PER_TURN = 3;
static const int ECA_CULTURE_PER_TURN = 1;
static const int ECA_ESPIONAGE_PER_TURN = 2;
static const int ECA_HAPPY_PER_TURN = 8;
static const int ECA_HEALTH_PER_TURN = 6;

// A thing that is built is worth twice the production it would cost.
static const int ECA_PRODUCTION_TO_GOLD = 2;

// The follow-up events an action's value looks into.
static const int ECA_MAX_DEPTH = 2;

// A value that recurs every turn, over the horizon, at the game's speed.
static int eca_overHorizon(int iPerTurn)
{
	return iPerTurn * ECA_HORIZON_TURNS * CvGameSpeedScale::speedPercent() / 100;
}

// A thing worth iCost production, at the game's speed.
static int eca_builtWorth(int iCost)
{
	return iCost * ECA_PRODUCTION_TO_GOLD * CvGameSpeedScale::hammerCostPercent() / 100;
}

// One unit of a family on a city for one turn, in gold; 0 for a family with no worth per turn.
static int eca_perTurnWorth(ModifierFamily eFamily)
{
	if (eFamily == MODFAM_HAPPINESS) return ECA_HAPPY_PER_TURN;
	if (eFamily == MODFAM_HEALTH) return ECA_HEALTH_PER_TURN;
	if (eFamily == infoYieldFamily(YIELD_FOOD)) return ECA_FOOD_PER_TURN;
	if (eFamily == infoYieldFamily(YIELD_PRODUCTION)) return ECA_PRODUCTION_PER_TURN;
	if (eFamily == infoYieldFamily(YIELD_COMMERCE)) return ECA_COMMERCE_PER_TURN;
	if (eFamily == infoCommerceFamily(COMMERCE_RESEARCH)) return ECA_RESEARCH_PER_TURN;
	if (eFamily == infoCommerceFamily(COMMERCE_GOLD)) return ECA_GOLD_PER_TURN;
	if (eFamily == infoCommerceFamily(COMMERCE_CULTURE)) return ECA_CULTURE_PER_TURN;
	if (eFamily == infoCommerceFamily(COMMERCE_ESPIONAGE)) return ECA_ESPIONAGE_PER_TURN;
	return 0;
}

// A city's unrest for one turn: what it stops producing grows with its size.
static int eca_unrestTurnWorth(const CvCity& city)
{
	return 12 + city.getPopulation() * 16;
}

static int eca_unrestTurnWorthEveryCity(const CvPlayer& player)
{
	AI_LOOP_TRACE(-1, -1);
	int iWorth = 0;
	foreach_(const CvCity* pLoopCity, player.cities())
	{
		aiLoopTrace.pass();
		iWorth += eca_unrestTurnWorth(*pLoopCity);
	}
	return iWorth;
}

// A resource on the map, at the game's speed.
static int eca_bonusWorth(const CvPlayerAI& player, int eBonus)
{
	return player.AI_bonusVal((BonusTypes)eBonus) * 15 * CvGameSpeedScale::speedPercent() / 100;
}

// One building the city could lose to a `random` destroy: the average of what it may take.
static int eca_randomBuildingWorth(const CvCity& city)
{
	AI_LOOP_TRACE(-1, -1);
	std::vector<BuildingTypes> candidates;
	CvVerbs::destroyableBuildings(city, candidates);
	if (candidates.empty())
	{
		return 0;
	}
	int iSum = 0;
	for (size_t i = 0; i < candidates.size(); ++i)
	{
		aiLoopTrace.pass();
		iSum += eca_builtWorth(GC.getBuildingInfo(candidates[i]).getCost());
	}
	return iSum / (int)candidates.size();
}

// The gold an amount handed over is worth, by the channel it lands in; false for a channel with no worth in gold.
static bool eca_amountWorth(int iChannel, int iAmount, int& iWorth)
{
	static const int iKeyGold       = CvGrants::key("gold");
	static const int iKeyResearch   = CvGrants::key("research");
	static const int iKeyEspionage  = CvGrants::key("espionage");
	static const int iKeyFood       = CvGrants::key("food");
	static const int iKeyProduction = CvGrants::key("production");
	static const int iKeyCommerce   = CvGrants::key("commerce");
	static const int iKeyCulture    = CvGrants::key("culture");
	static const int iKeyPopulation = CvGrants::key("population");

	if (iChannel == iKeyGold || iChannel == iKeyResearch || iChannel == iKeyEspionage
	|| iChannel == iKeyFood || iChannel == iKeyCommerce)
	{
		iWorth = iAmount;
		return true;
	}
	if (iChannel == iKeyProduction)
	{
		iWorth = iAmount * ECA_PRODUCTION_TO_GOLD;
		return true;
	}
	if (iChannel == iKeyCulture)
	{
		iWorth = iAmount / 2;
		return true;
	}
	if (iChannel == iKeyPopulation)
	{
		iWorth = iAmount * 30;
		return true;
	}
	return false;
}

static int eca_grantWorth(const CvGrants& grant, const CvActionContext& context, int& iUnvalued)
{
	AI_LOOP_TRACE(-1, -1);
	const CvPlayerAI& player = GET_PLAYER(context.player->getID());
	const CvCity* pCity = context.city;
	const int iCities = std::max(1, player.getNumCities());
	static const int iCitiesSegment = InfoValuation::keyedTargetSegment("cities");
	int iWorth = 0;

	const std::vector<CvModEntry*>& amounts = grant.amounts();
	for (size_t i = 0; i < amounts.size(); ++i)
	{
		aiLoopTrace.pass();
		int iAmount = 0;
		int iAmountWorth = 0;
		if (!CvVerbs::grantedAmount(grant, i, player, pCity, *context.evalCtx, true, iAmount)
		|| !eca_amountWorth(grant.amountChannel(i), iAmount, iAmountWorth))
		{
			++iUnvalued;
			continue;
		}
		if (amounts[i]->targetSeg == iCitiesSegment)
		{
			std::vector<CvCity*> reached;
			CvVerbs::reachedCities(*amounts[i], player, pCity, true, reached);
			iAmountWorth *= (int)reached.size();
		}
		iWorth += iAmountWorth;
	}

	static const int iKeyBuildings   = CvGrants::key("buildings");
	static const int iKeyUnits       = CvGrants::key("units");
	static const int iKeySpecialists = CvGrants::key("specialists");
	static const int iKeyBonuses     = CvGrants::key("bonuses");
	static const int iKeyTechs       = CvGrants::key("techs");
	static const int iKeyEmpire      = CvGrants::key("empire");
	static const int iKeyGoldenAge   = CvGrants::key("goldenAge");

	const std::map<int, std::vector<int> >& lists = grant.lists();
	for (std::map<int, std::vector<int> >::const_iterator it = lists.begin(); it != lists.end(); ++it)
	{
		aiLoopTrace.pass();
		const int iBucket = it->first;
		const std::vector<int>& ids = it->second;
		for (size_t i = 0; i < ids.size(); ++i)
		{
			aiLoopTrace.pass();
			const int iCount = CvVerbs::grantedCount(grant.listCountEntries(iBucket, i), grant.listCount(iBucket, i), context);
			if (iBucket == iKeyBuildings)
			{
				const int iLanding = (grant.listScope(iBucket, i) == iKeyEmpire) ? iCities : 1;
				iWorth += iCount * iLanding * eca_builtWorth(GC.getBuildingInfo((BuildingTypes)ids[i]).getCost());
			}
			else if (iBucket == iKeyUnits)
			{
				iWorth += iCount * eca_builtWorth(GC.getUnitInfo((UnitTypes)ids[i]).getProductionCost());
			}
			else if (iBucket == iKeySpecialists && pCity != NULL)
			{
				iWorth += iCount * eca_overHorizon(
					static_cast<const CvCityAI*>(pCity)->AI_specialistValue((SpecialistTypes)ids[i], false, false) / 300);
			}
			else if (iBucket == iKeyBonuses)
			{
				iWorth += iCount * eca_bonusWorth(player, ids[i]);
			}
			else if (iBucket == iKeyTechs)
			{
				iWorth += GET_TEAM(player.getTeam()).getResearchCost((TechTypes)ids[i]);
			}
			else
			{
				++iUnvalued;
			}
		}
	}
	// an entry naming a combination of tags is worth what the engine would pick for it
	const CvCascadeEvalFlags kFlags;
	const std::vector<CvGrantPick>& picks = grant.picks();
	for (size_t i = 0; i < picks.size(); ++i)
	{
		aiLoopTrace.pass();
		const CvGrantPick& kPick = picks[i];
		if (kPick.bucket == iKeyUnits)
		{
			const UnitTypes eUnit = player.getBestUnitTypeDescribedBy(kPick.tags);
			if (eUnit == NO_UNIT)
			{
				++iUnvalued;
				continue;
			}
			iWorth += CvVerbs::grantedCount(&kPick.countEntries, kPick.count, context)
				* eca_builtWorth(GC.getUnitInfo(eUnit).getProductionCost());
		}
		else if (kPick.bucket == iKeyBuildings)
		{
			// each receiving city takes its own pick
			std::vector<const CvCity*> receivers;
			if (kPick.scope == iKeyEmpire)
			{
				foreach_(const CvCity* pLoopCity, player.cities())
				{
					aiLoopTrace.pass();
					receivers.push_back(pLoopCity);
				}
			}
			else
			{
				receivers.push_back(pCity);
			}
			for (size_t iReceiver = 0; iReceiver < receivers.size(); ++iReceiver)
			{
				aiLoopTrace.pass();
				const int iBuilding = CvVerbs::pickBuilding(receivers[iReceiver], kPick.tags, kPick.enabled, kFlags);
				if (iBuilding >= 0)
				{
					iWorth += eca_builtWorth(GC.getBuildingInfo((BuildingTypes)iBuilding).getCost());
				}
			}
		}
		else
		{
			++iUnvalued;
		}
	}
	if (grant.flag(iKeyGoldenAge))
	{
		iWorth += player.AI_calculateGoldenAgeValue();
	}
	iUnvalued += (int)grant.statuses().size();   // a status's worth is what it does, which no gold figure here says
	return iWorth;
}

// A value left behind (json §5), counted on the cities it reaches each turn over the horizon; inflation by the
// costs it raises; free civilian upkeep by the gold it saves.
static int eca_depositWorth(const CvModEntry& entry, const CvActionContext& context, int& iUnvalued)
{
	AI_LOOP_TRACE(-1, -1);
	const CvPlayerAI& player = GET_PLAYER(context.player->getID());
	static const int iBuildingsSegment = InfoValuation::keyedTargetSegment("buildings");
	static const int iBuildingGroupsSegment = InfoValuation::keyedTargetSegment("buildingGroups");
	static const int iCitiesSegment = InfoValuation::keyedTargetSegment("cities");
	const int iAmount = CvVerbs::expectedAmount(entry, *context.evalCtx);

	if (entry.family == MODFAM_INFLATION && entry.unit == CASC_UNIT_PERCENT)
	{
		const int64_t iCostsRaised = player.calculatePreInflatedCosts() * iAmount / 100;
		return -eca_overHorizon((int)iCostsRaised);
	}
	if (entry.family == MODFAM_UPKEEP && entry.kind == (int)UPKEEP_FREE_CIVILIAN && entry.unit == CASC_UNIT_FLAT)
	{
		return eca_overHorizon(iAmount / 100);
	}
	const int iPerTurn = eca_perTurnWorth(entry.family);
	if (iPerTurn == 0 || entry.unit != CASC_UNIT_FLAT)
	{
		++iUnvalued;
		return 0;
	}

	int iCities = 0;
	if ((entry.targetSeg == iBuildingsSegment || entry.targetSeg == iBuildingGroupsSegment) && entry.targetFk >= 0)
	{
		// a group's value lands on each of its buildings, so each one the empire has counts
		const std::vector<int> single(1, entry.targetFk);
		const std::vector<int>& buildings = (entry.targetSeg == iBuildingsSegment)
			? single : CvCascadeTally::buildingGroupMembers(entry.targetFk);
		for (size_t iBuilding = 0; iBuilding < buildings.size(); ++iBuilding)
		{
			aiLoopTrace.pass();
			const BuildingTypes eBuilding = (BuildingTypes)buildings[iBuilding];
			if (entry.scope == CASC_SCOPE_CITY)
			{
				iCities += (context.city != NULL && context.city->hasFullyActiveBuilding(eBuilding)) ? 1 : 0;
			}
			else
			{
				iCities += player.getBuildingCount(eBuilding);
			}
		}
	}
	else if (entry.targetSeg == iCitiesSegment || (entry.scope == CASC_SCOPE_EMPIRE && entry.targetSeg < 0))
	{
		iCities = player.getNumCities();
	}
	else if (entry.targetSeg < 0)
	{
		iCities = 1;   // the city or the plot in context
	}
	else
	{
		++iUnvalued;
		return 0;
	}
	return eca_overHorizon(iCities * iPerTurn * iAmount / 100);
}

static int eca_destroyWorth(const CvTriggerDestroy& kDestroy, const CvActionContext& context, int& iUnvalued)
{
	const CvPlayerAI& player = GET_PLAYER(context.player->getID());
	const int iSpeed = CvGameSpeedScale::speedPercent();
	const int iCount = (kDestroy.min + kDestroy.max) / 2;
	switch (kDestroy.kind)
	{
	case TRIGGER_DESTROY_BUILDING:
		if (context.city == NULL)
		{
			return 0;
		}
		if (kDestroy.id >= 0)
		{
			return -eca_builtWorth(GC.getBuildingInfo((BuildingTypes)kDestroy.id).getCost());
		}
		return -iCount * eca_randomBuildingWorth(*context.city);
	case TRIGGER_DESTROY_IMPROVEMENT:
		return -iCount * 30 * iSpeed / 100;
	case TRIGGER_DESTROY_ROUTE:
		return -iCount * 10 * iSpeed / 100;
	case TRIGGER_DESTROY_BONUS:
	{
		const int eBonus = (kDestroy.id >= 0) ? kDestroy.id
			: (context.plot != NULL ? (int)context.plot->getBonusType(player.getTeam()) : -1);
		return (eBonus >= 0) ? -eca_bonusWorth(player, eBonus) : 0;
	}
	case TRIGGER_DESTROY_FEATURE:
	{
		const int eFeature = (kDestroy.id >= 0) ? kDestroy.id
			: (context.plot != NULL ? (int)context.plot->getFeatureType() : -1);
		return (eFeature >= 0)
			? -GC.getFeatureInfo((FeatureTypes)eFeature).getWellbeingModifier(WELLBEING_HEALTH, CASC_SCOPE_PLOT) * iSpeed / 100
			: 0;
	}
	case TRIGGER_DESTROY_UNITS:
		++iUnvalued;
		return 0;
	}
	return 0;
}

static int eca_placeWorth(const CvTriggerPlace& kPlace, const CvActionContext& context, int& iUnvalued)
{
	const CvPlayerAI& player = GET_PLAYER(context.player->getID());
	const int iSpeed = CvGameSpeedScale::speedPercent();
	switch (kPlace.kind)
	{
	case TRIGGER_PLACE_BONUS:
		return eca_bonusWorth(player, kPlace.id);
	case TRIGGER_PLACE_IMPROVEMENT:
		return 30 * iSpeed / 100;
	case TRIGGER_PLACE_FEATURE:
		return GC.getFeatureInfo((FeatureTypes)kPlace.id).getWellbeingModifier(WELLBEING_HEALTH, CASC_SCOPE_PLOT) * iSpeed / 100;
	case TRIGGER_PLACE_TERRAIN:
		++iUnvalued;
		return 0;
	}
	return 0;
}

static int eca_durationWorth(const CvTriggerDuration& kDuration, const CvActionContext& context)
{
	const CvPlayer& player = *context.player;
	const int iTurns = CvVerbs::expectedAmount(*kDuration.entry, *context.evalCtx) / 100;
	const bool bEveryCity = kDuration.everyCity || context.city == NULL;
	const int iCities = bEveryCity ? player.getNumCities() : 1;
	switch (kDuration.timer)
	{
	case TRIGGER_TIMER_HAPPY:
	{
		const int iSize = (kDuration.size != NULL) ? CvVerbs::expectedAmount(*kDuration.size, *context.evalCtx) / 100 : 0;
		return iCities * iTurns * iSize * 10;
	}
	case TRIGGER_TIMER_HURRY_ANGER:
		return -iCities * iTurns * 6 * GC.getHURRY_ANGER_DIVISOR() * CvGameSpeedScale::speedPercent() / 100;
	case TRIGGER_TIMER_OCCUPATION:
		return -iTurns * (bEveryCity ? eca_unrestTurnWorthEveryCity(player) : eca_unrestTurnWorth(*context.city));
	case TRIGGER_TIMER_ANARCHY:
		return -iTurns * eca_unrestTurnWorthEveryCity(player);
	}
	return 0;
}

// What the relations an attitude leaves are worth: toward an empire we like, a better attitude is worth more the
// stronger it is beside us; toward one we hate, a worse one is.
static int eca_attitudeWorth(const CvTriggerAttitude& kAttitude, const CvActionContext& context, int& iUnvalued)
{
	AI_LOOP_TRACE(-1, -1);
	if (!kAttitude.plural)
	{
		++iUnvalued;   // toward the one counterpart: valued by nothing here
		return 0;
	}
	const CvPlayerAI& player = GET_PLAYER(context.player->getID());
	const int64_t iOwnPower = std::max<int64_t>(1, player.getPower());
	int64_t iWorth = 0;
	for (int iOther = 0; iOther < MAX_PC_PLAYERS; ++iOther)
	{
		aiLoopTrace.pass();
		const CvPlayer& other = GET_PLAYER((PlayerTypes)iOther);
		if (!other.isAlive() || other.getID() == player.getID() || !GET_TEAM(player.getTeam()).isHasMet(other.getTeam()))
		{
			continue;
		}
		iWorth += (int64_t)(player.AI_getAttitudeWeight(other.getID()) + 50) * kAttitude.value * other.getPower() / iOwnPower;
	}
	return (int)(iWorth * CvGameSpeedScale::speedPercent() / 100);
}

static int eca_spreadWorth(const CvTriggerSpread& kSpread, const CvActionContext& context, int& iUnvalued)
{
	if (kSpread.corporation || kSpread.id < 0)
	{
		++iUnvalued;
		return 0;
	}
	const CvPlayer& player = *context.player;
	const ReligionTypes eReligion = (ReligionTypes)kSpread.id;
	int iPerCity = 15;
	if (player.getStateReligion() == eReligion)
	{
		iPerCity += 15;
	}
	if (player.hasHolyCity(eReligion))
	{
		iPerCity += 15;
	}
	const int iCities = kSpread.plural ? std::max(1, CvVerbs::spreadMaxCities(kSpread, *context.evalCtx)) : 1;
	return iCities * iPerCity * CvGameSpeedScale::speedPercent() / 100;
}

static int eca_promoteWorth(const CvTriggerAction& action, const CvActionContext& context)
{
	AI_LOOP_TRACE(-1, -1);
	if (context.plot == NULL)
	{
		return 0;
	}
	int iWorth = 0;
	foreach_(const CvUnit* pUnit, context.plot->units())
	{
		aiLoopTrace.pass();
		if (pUnit->getOwner() != context.player->getID())
		{
			continue;
		}
		for (size_t i = 0; i < action.promotePromotions.size(); ++i)
		{
			aiLoopTrace.pass();
			if (!pUnit->isHasPromotion((PromotionTypes)action.promotePromotions[i]->promotionId))
			{
				iWorth += 5 * pUnit->baseCombatStrHuman();
			}
		}
	}
	return iWorth * CvGameSpeedScale::speedPercent() / 100;
}

// A follow-up event: what it does, or the best of its choices.
static int eca_firedEventWorth(int iEvent, const CvActionContext& context, int iDepth, int& iUnvalued)
{
	AI_LOOP_TRACE(-1, -1);
	const CvInfo* pEvent = InfoRepo<CvEventInfo>::get().get(iEvent);
	if (pEvent == NULL || pEvent->getTriggers() == NULL || pEvent->getTriggers()->entries().empty())
	{
		return 0;
	}
	const CvTriggerEntry& kEntry = *pEvent->getTriggers()->entries()[0];
	if (kEntry.choices.empty())
	{
		return CvEventChoiceAI::actionValue(kEntry.action, context, iDepth + 1, iUnvalued);
	}
	int iBest = MIN_INT;
	for (size_t i = 0; i < kEntry.choices.size(); ++i)
	{
		aiLoopTrace.pass();
		iBest = std::max(iBest, CvEventChoiceAI::actionValue(kEntry.choices[i]->action, context, iDepth + 1, iUnvalued));
	}
	return iBest;
}

int CvEventChoiceAI::actionValue(const CvTriggerAction& action, const CvActionContext& context, int iDepth, int& iUnvalued)
{
	AI_LOOP_TRACE(-1, -1);
	if (context.player == NULL || context.evalCtx == NULL)
	{
		return 0;
	}
	int iValue = 0;

	if (action.grant != NULL)
	{
		iValue += eca_grantWorth(*action.grant, context, iUnvalued);
	}
	if (action.deposits != NULL)
	{
		const std::vector<CvModEntry*>& entries = action.deposits->entries();
		for (size_t i = 0; i < entries.size(); ++i)
		{
			aiLoopTrace.pass();
			iValue += eca_depositWorth(*entries[i], context, iUnvalued);
		}
	}
	for (size_t i = 0; i < action.destroys.size(); ++i)
	{
		aiLoopTrace.pass();
		iValue += eca_destroyWorth(*action.destroys[i], context, iUnvalued);
	}
	if (action.placesAny && !action.places.empty())
	{
		int iBest = MIN_INT;
		for (size_t i = 0; i < action.places.size(); ++i)
		{
			aiLoopTrace.pass();
			iBest = std::max(iBest, eca_placeWorth(*action.places[i], context, iUnvalued));
		}
		iValue += iBest;
	}
	else
	{
		for (size_t i = 0; i < action.places.size(); ++i)
		{
			aiLoopTrace.pass();
			iValue += eca_placeWorth(*action.places[i], context, iUnvalued);
		}
	}
	for (size_t i = 0; i < action.spawns.size(); ++i)
	{
		aiLoopTrace.pass();
		const CvTriggerSpawn& kSpawn = *action.spawns[i];
		// units spawned for other empires are not the chooser's: valued by nothing here
		if (kSpawn.plural)
		{
			++iUnvalued;
			continue;
		}
		if (kSpawn.unit >= 0)
		{
			int iCount = 1;
			if (!kSpawn.count.empty() && context.evalCtx != NULL)
			{
				int iCount100 = 0;
				for (size_t iEntry = 0; iEntry < kSpawn.count.size(); ++iEntry)
				{
					aiLoopTrace.pass();
					iCount100 += CvVerbs::expectedAmount(*kSpawn.count[iEntry], *context.evalCtx);
				}
				iCount = iCount100 / 100;
			}
			iValue += iCount * eca_builtWorth(GC.getUnitInfo((UnitTypes)kSpawn.unit).getProductionCost());
		}
	}
	for (size_t i = 0; i < action.durations.size(); ++i)
	{
		aiLoopTrace.pass();
		iValue += eca_durationWorth(*action.durations[i], context);
	}
	for (size_t i = 0; i < action.attitudes.size(); ++i)
	{
		aiLoopTrace.pass();
		iValue += eca_attitudeWorth(*action.attitudes[i], context, iUnvalued);
	}
	for (size_t i = 0; i < action.spreads.size(); ++i)
	{
		aiLoopTrace.pass();
		iValue += eca_spreadWorth(action.spreads[i], context, iUnvalued);
	}
	if (!action.promotePromotions.empty())
	{
		iValue += eca_promoteWorth(action, context);
	}
	if (action.reduceOccupation > 0 && context.city != NULL)
	{
		iValue += action.reduceOccupation * eca_unrestTurnWorth(*context.city);
	}
	if (iDepth < ECA_MAX_DEPTH)
	{
		for (size_t i = 0; i < action.fires.size(); ++i)
		{
			aiLoopTrace.pass();
			const CvTriggerFire& kFire = action.fires[i];
			// which event a category fire sets off is the engine's pick when it fires, so it has no worth here
			if (kFire.eventId < 0)
			{
				++iUnvalued;
				continue;
			}
			const int iWorth = eca_firedEventWorth(kFire.eventId, context, iDepth, iUnvalued);
			iValue += (kFire.chance > 0) ? (int)((int64_t)iWorth * kFire.chance / 10000) : iWorth;
		}
	}

	// the verbs with no worth in gold
	iUnvalued += (int)action.terraforms.size() + action.unreadVerbs;
	if (action.war || action.forcePeace) ++iUnvalued;
	iUnvalued += (int)action.policies.size();
	if (action.quest != NULL) ++iUnvalued;
	if (action.heal != 0 || action.healFull) ++iUnvalued;
	if (action.collateral.damage > 0) ++iUnvalued;
	if (action.purge) ++iUnvalued;
	if (action.discover) ++iUnvalued;
	if (action.found) ++iUnvalued;
	if (action.destroySelf) ++iUnvalued;
	if (action.propertyId >= 0) ++iUnvalued;
	return iValue;
}
