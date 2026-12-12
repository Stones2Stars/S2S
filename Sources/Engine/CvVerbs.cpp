#include "CvGameCoreDLL.h"
#include "Engine/CvVerbs.h"
#include "AI/CvPlayerAI.h"
#include "AI/CvTeamAI.h"
#include "Engine/CvCity.h"
#include "Engine/CvPlot.h"
#include "Engine/CvUnit.h"
#include "CvUnitInfo.h"
#include "CvGrants.h"
#include "Conditions/CvConditionEval.h"   // CvCascadeEvalCtx
#include "Data/CvDepositRead.h"           // MMKernel -- applies / audienceOk / perScale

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

CvUnit* CvVerbs::spawn(CvPlayer& player, int eUnit, const CvPlot& plot)
{
	CvUnit* pUnit = player.createUnit((UnitTypes)eUnit, plot.getX(), plot.getY(), GC.getUnitInfo((UnitTypes)eUnit).getDefaultUnitAI());
	if (pUnit != NULL)
	{
		pUnit->finishMoves();
	}
	return pUnit;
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

void CvVerbs::greatPeople(CvCity& city, int iPoints, int eGreatPerson)
{
	city.changeGreatPeopleProgress(iPoints);
	if (eGreatPerson > NO_UNIT)
	{
		city.changeGreatPeopleUnitProgress((UnitTypes)eGreatPerson, iPoints);
	}
}

bool CvVerbs::placeBonus(CvPlot& plot, int eBonus)
{
	if (plot.getBonusType(NO_TEAM) != NO_BONUS || !plot.canHaveBonus((BonusTypes)eBonus))
	{
		return false;
	}
	plot.setBonusType((BonusTypes)eBonus);
	return true;
}

bool CvVerbs::placeFeature(CvPlot& plot, int eFeature)
{
	if (!plot.canHaveFeature((FeatureTypes)eFeature))
	{
		return false;
	}
	plot.setFeatureType((FeatureTypes)eFeature);
	return true;
}

bool CvVerbs::placeImprovement(CvPlot& plot, int eImprovement)
{
	if (!plot.canHaveImprovement((ImprovementTypes)eImprovement, plot.getTeam()))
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

int CvVerbs::handOver(const CvGrants& grant, CvPlayer& player, CvCity* pCity, int eCounterpartTeam,
	const CvCascadeEvalCtx& ec, std::vector<std::pair<int, int> >& applied)
{
	int iUnlanded = 0;
	const std::vector<CvModEntry*>& entries = grant.amounts();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		const CvModEntry& entry = *entries[i];
		if (entry.unit != CASC_UNIT_FLAT || entry.targetSeg >= 0 || entry.targetFk >= 0)
		{
			++iUnlanded;   // a percent, a plural or named target: not landed by this applier yet
			continue;
		}
		const int iAmount = entryAmount(entry, ec) / 100;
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
