//  $Header:
//------------------------------------------------------------------------------------------------
//
//  FILE:	CvOutcome.cpp
//
//  PURPOSE: A single outcome from an outcome list
//
//------------------------------------------------------------------------------------------------

#include "Tools/FProfiler.h"

#include "CvGameCoreDLL.h"
#include "CvCity.h"
#include "AI/CvCityAI.h"
#include "Defines/CvGlobals.h"
#include "CvBonusInfo.h"
#include "CvTerrainInfo.h"
#include "CvInfos.h"
#include "CvMap.h"
#include "CvOutcome.h"
#include "CvProperties.h"
#include "AI/CvPlayerAI.h"
#include "CvPlot.h"
#include "Infrastructure/CvPython.h"
#include "AI/CvTeamAI.h"
#include "CvUnit.h"
#include "Infrastructure/CvXMLLoadUtility.h"
#include "Tools/CheckSum.h"
#include "AI/CvGameAI.h"
#include "Infrastructure/IntExpr.h"
#include "Conditions/CvConditionEval.h"       // the ONE evaluator + CvCascadeEvalCtx
#include "Infos/CvJsonConditionParse.h"       // cascadeParseCondition -- the ONE human->data condition boundary
#include "Infos/CvJsonParse.h"                // jsonChildObj / jsonIdInt / jsonIdFk / jsonIdBool / jsonIdStr
#include "Data/CvInfoValuation.h"             // fillEvalCtxAtPlot
#include "Engine/CvVerbs.h"                   // the verb appliers every plane calls

namespace
{
	//	The ONE eval-ctx assembly for an outcome's gates. Plot-anchored, because every gate an outcome carries is
	//	asked about a place ([contexts.md]: the ctx carries the per-scope CONTEXT SILOS, never the game objects);
	//	the unit rides the one acknowledged raw slot until the unit context lands.
	void oc_fillCtx(const CvUnit& kUnit, const CvPlot* pPlot, CvCascadeEvalCtx& ctx)
	{
		if (pPlot != NULL)
		{
			InfoValuation::fillEvalCtxAtPlot(*pPlot, ctx);
		}
		//	The ACTOR is the unit, so an empire atom (a tech, anarchy) asks about the unit's owner -- never the
		//	plot's, which is nobody on an unowned tile and a rival on a foreign one.
		if (kUnit.getOwner() != NO_PLAYER)
		{
			ctx.empireContext = &GET_PLAYER(kUnit.getOwner()).getEmpireContext();
		}
		ctx.unit = &kUnit;
		ctx.target = CASC_TARGET_UNIT;
	}

	bool oc_gateHolds(const CvCondition* pCondition, const CvUnit& kUnit, const CvPlot* pPlot)
	{
		if (pCondition == NULL)
		{
			return true;
		}
		CvCascadeEvalCtx ctx;
		oc_fillCtx(kUnit, pPlot, ctx);
		static const CvCascadeEvalFlags kFlags;
		return cascadeEvalCondition(pCondition, ctx, kFlags);
	}

	//	A numeric outcome payload: a plain int, or the {base, random} pair the curator emits for a rolled
	//	amount -- Plus(Constant, Random), which is exactly what the legacy expression tree held.
	const IntExpr* oc_intExpr(const picojson::object& o, const char* szKey)
	{
		picojson::object::const_iterator it = o.find(szKey);
		if (it == o.end())
		{
			return NULL;
		}
		if (it->second.is<double>())
		{
			return new IntExprConstant((int)it->second.get<double>());
		}
		if (it->second.is<picojson::object>())
		{
			const picojson::object& kNum = it->second.get<picojson::object>();
			const int iBase = jsonIdInt(kNum, "base");
			const int iRandom = jsonIdInt(kNum, "random");
			if (iRandom != 0)
			{
				return new IntExprPlus(new IntExprConstant(iBase), new IntExprRandom(new IntExprConstant(iRandom)));
			}
			return new IntExprConstant(iBase);
		}
		return NULL;
	}

	// The grant channels an outcome hands over, as the engine's yield and commerce indices.
	int oc_keyPopulation()
	{
		static const int iKey = CvGrants::key("population");
		return iKey;
	}

	YieldTypes oc_channelYield(int iChannel)
	{
		static const int iFood       = CvGrants::key("food");
		static const int iProduction = CvGrants::key("production");
		static const int iCommerce   = CvGrants::key("commerce");
		if (iChannel == iFood)       return YIELD_FOOD;
		if (iChannel == iProduction) return YIELD_PRODUCTION;
		if (iChannel == iCommerce)   return YIELD_COMMERCE;
		return NO_YIELD;
	}

	CommerceTypes oc_channelCommerce(int iChannel)
	{
		static const int iGold      = CvGrants::key("gold");
		static const int iResearch  = CvGrants::key("research");
		static const int iCulture   = CvGrants::key("culture");
		static const int iEspionage = CvGrants::key("espionage");
		if (iChannel == iGold)      return COMMERCE_GOLD;
		if (iChannel == iResearch)  return COMMERCE_RESEARCH;
		if (iChannel == iCulture)   return COMMERCE_CULTURE;
		if (iChannel == iEspionage) return COMMERCE_ESPIONAGE;
		return NO_COMMERCE;
	}

	// The channels CvVerbs::handOver lands on the city.
	bool oc_landsOnCity(int iChannel)
	{
		const YieldTypes eYield = oc_channelYield(iChannel);
		return eYield == YIELD_FOOD || eYield == YIELD_PRODUCTION || eYield == YIELD_COMMERCE
			|| oc_channelCommerce(iChannel) == COMMERCE_CULTURE || iChannel == oc_keyPopulation();
	}

	// One amount in an outcome's message, with its channel's glyph: iLow alone, or the range iLow-iHigh.
	void oc_appendAmount(CvWStringBuffer& szBuffer, int iChannel, int iLow, int iHigh)
	{
		if (iChannel == oc_keyPopulation())
		{
			szBuffer.append(L" ");
			szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_TEMP_POPULATION_BOOST", iLow));
			return;
		}
		const CvWString szAmount = (iHigh != iLow) ? CvWString::format(L"%d-%d", iLow, iHigh) : CvWString::format(L"%d", iLow);
		const YieldTypes eYield = oc_channelYield(iChannel);
		const CommerceTypes eCommerce = oc_channelCommerce(iChannel);
		CvWString szTemp;
		if (eYield != NO_YIELD)
		{
			szTemp.Format(L" %s%c", szAmount.GetCString(), GC.getYieldInfo(eYield).getChar());
		}
		else if (eCommerce != NO_COMMERCE)
		{
			szTemp.Format(L" %s%c", szAmount.GetCString(), GC.getCommerceInfo(eCommerce).getChar());
		}
		else
		{
			szTemp.Format(L" %s", szAmount.GetCString());
		}
		szBuffer.append(szTemp);
	}
}

CvOutcome::CvOutcome(): m_eType(NO_OUTCOME),
						m_iChance(NULL),
						m_iChancePerPop(0),
						m_pPlotCondition(NULL),
						m_pUnitCondition(NULL)
{
}

CvOutcome::~CvOutcome()
{
	PROFILE_EXTRA_FUNC();
	GC.removeDelayedResolution((int*)&m_eType);
	SAFE_DELETE(m_iChance);
	SAFE_DELETE(m_pPlotCondition);
	SAFE_DELETE(m_pUnitCondition);
}

OutcomeTypes CvOutcome::getType() const
{
	return m_eType;
}

UnitTypes CvOutcome::getUnitType() const
{
	return spawn() != NULL ? (UnitTypes)spawn()->unit : NO_UNIT;
}

bool CvOutcome::getUnitToCity(const CvUnit& kUnit) const
{
	if (spawnToCity() != NULL)
	{
		return oc_gateHolds(spawnToCity(), kUnit, kUnit.plot());
	}
	return false;
}

PromotionTypes CvOutcome::getPromotionType() const
{
	return m_action.promotePromotions.empty() ? NO_PROMOTION : (PromotionTypes)m_action.promotePromotions[0]->promotionId;
}

BonusTypes CvOutcome::getBonusType() const
{
	for (size_t i = 0; i < m_action.places.size(); ++i)
	{
		if (m_action.places[i]->kind == TRIGGER_PLACE_BONUS)
		{
			return (BonusTypes)m_action.places[i]->id;
		}
	}
	return NO_BONUS;
}

const CvProperties* CvOutcome::getProperties() const
{
	return &m_Properties;
}

int CvOutcome::getReduceAnarchyLength(const CvUnit&) const
{
	return m_action.reduceOccupation;
}

int CvOutcome::getChancePerPop() const
{
	return m_iChancePerPop;
}

bool CvOutcome::isKill() const
{
	return m_action.consumes;
}

int CvOutcome::getChance(const CvUnit &kUnit, int iDefeatedCaptureResistance) const
{
	PROFILE_EXTRA_FUNC();
	int iChance = m_iChance->evaluate(kUnit.getGameObject());
	const CvOutcomeInfo& kInfo = GC.getOutcomeInfo(m_eType);

	const CvCity* pCity = kUnit.plot()->getPlotCity();

	if (pCity)
	{
		iChance += getChancePerPop() * pCity->getPopulation();
	}

	// The AI's subdue-animal handicap bonus re-homes onto the TRIGGER's own `chance` ([triggers.md]: a threshold
	// on a happening is a trigger, not a magnitude), so it carries no kind and no handicap getter; it reaches the
	// odds again when the curator attaches it there.

	const std::map<int, int>& kPromotionOdds = kInfo.getPromotionOdds();
	for (std::map<int, int>::const_iterator itOdds = kPromotionOdds.begin(); itOdds != kPromotionOdds.end(); ++itOdds)
	{
		if (kUnit.isHasPromotion((PromotionTypes)itOdds->first))
		{
			iChance += itOdds->second;
		}
	}

	if (kInfo.isCaptureContest())
	{
		iChance += kUnit.captureProbabilityTotal() - iDefeatedCaptureResistance;
	}
	return iChance > 0 ? iChance : 0;
}

bool CvOutcome::isPossible(const CvUnit& kUnit) const
{
	return isPossibleInPlot(kUnit, *kUnit.plot());
}

// Can return a false positive if an outcome requires a building combination
bool CvOutcome::isPossibleSomewhere(const CvUnit& kUnit) const
{
	PROFILE_EXTRA_FUNC();
	const CvTeam& kTeam = GET_TEAM(kUnit.getTeam());
	const CvOutcomeInfo& kInfo = GC.getOutcomeInfo(m_eType);

	if (!kTeam.isHasTech(kInfo.getPrereqTech()))
	{
		return false;
	}

	if (kInfo.getObsoleteTech() != NO_TECH)
	{
		if (kTeam.isHasTech(kInfo.getObsoleteTech()))
		{
			return false;
		}
	}

	if (kInfo.getPrereqCivic() != NO_CIVIC)
	{
		if (!GET_PLAYER(kUnit.getOwner()).isCivic(kInfo.getPrereqCivic()))
		{
			return false;
		}
	}

	//TeamTypes eOwnerTeam = GET_PLAYER(kUnit.getOwner()).getTeam();
	//CvTeam& kOwnerTeam = GET_TEAM(eOwnerTeam);

	foreach_(const BuildingTypes ePrereq, kInfo.getPrereqBuildings())
	{
		if (GET_PLAYER(kUnit.getOwner()).getBuildingCount(ePrereq) <= 0)
		{
			return false;
		}
	}

	const BonusTypes eBonus = getBonusType();
	if (eBonus != NO_BONUS)
	{
		const CvBonusInfo& kBonus = GC.getBonusInfo(eBonus);
		if (!kTeam.isHasTech((TechTypes)kBonus.getTechReveal()))
		{
			return false;
		}
		if ((TechTypes)kBonus.getTechObsolete() != NO_TECH)
		{
			if (kTeam.isHasTech((TechTypes)kBonus.getTechObsolete()))
			{
				return false;
			}
		}
	}

	if (!oc_gateHolds(m_pUnitCondition, kUnit, kUnit.plot()))
	{
		return false;
	}

	return getChance(kUnit) > 0;
}

bool CvOutcome::isPossibleInPlot(const CvUnit& kUnit, const CvPlot& kPlot, bool bForTrade) const
{
	PROFILE_EXTRA_FUNC();
	const CvTeam& kTeam = GET_TEAM(kUnit.getTeam());
	const CvOutcomeInfo& kInfo = GC.getOutcomeInfo(m_eType);

	if (!kTeam.isHasTech(kInfo.getPrereqTech()))
	{
		return false;
	}

	if (kInfo.getObsoleteTech() != NO_TECH)
	{
		if (kTeam.isHasTech(kInfo.getObsoleteTech()))
		{
			return false;
		}
	}

	if (kInfo.getPrereqCivic() != NO_CIVIC)
	{
		if (!GET_PLAYER(kUnit.getOwner()).isCivic(kInfo.getPrereqCivic()))
		{
			return false;
		}
	}

	if (kInfo.hasPlacement(OUTCOME_PLACEMENT_CITY))
	{
		if (!kPlot.isCity())
		{
			return false;
		}
	}

	if (kInfo.hasPlacement(OUTCOME_PLACEMENT_NOT_CITY))
	{
		if (kPlot.isCity())
		{
			return false;
		}
	}

	if (kInfo.isCapture())
	{
		if (kUnit.isNoCapture())
		{
			return false;
		}
	}

	//	A contested capture is taken by a land unit that is not an animal.
	if (kInfo.isCaptureContest() && (kUnit.isAnimal() || kUnit.getDomainType() != DOMAIN_LAND))
	{
		return false;
	}

	const TeamTypes eOwnerTeam = GET_PLAYER(kUnit.getOwner()).getTeam();
	const CvTeam& kOwnerTeam = GET_TEAM(eOwnerTeam);
	const PlayerTypes ePlotOwner = kPlot.getOwner();
	if (ePlotOwner == NO_PLAYER)
	{
		if (!kInfo.hasTerritory(OUTCOME_TERRITORY_NEUTRAL))
		{
			return false;
		}
	}
	else if (GET_PLAYER(ePlotOwner).isNPC())
	{
		if (!kInfo.hasTerritory(OUTCOME_TERRITORY_BARBARIAN))
		{
			return false;
		}
	}
	else
	{
		const TeamTypes ePlotOwnerTeam = GET_PLAYER(ePlotOwner).getTeam();
		const CvTeam& kPlotOwnerTeam = GET_TEAM(ePlotOwnerTeam);
		if (kOwnerTeam.isAtWar(ePlotOwnerTeam))
		{
			if (!kInfo.hasTerritory(OUTCOME_TERRITORY_HOSTILE))
			{
				return false;
			}
		}
		else if ((eOwnerTeam == ePlotOwnerTeam) || (kPlotOwnerTeam.isVassal(eOwnerTeam)))
		{
			if (!kInfo.hasTerritory(OUTCOME_TERRITORY_FRIENDLY))
			{
				return false;
			}
		}
		else
		{
			if (!kInfo.hasTerritory(OUTCOME_TERRITORY_NEUTRAL))
			{
				return false;
			}
		}
	}

	if (!kInfo.getPrereqBuildings().empty())
	{
		const CvCity* pCity = kPlot.getPlotCity();
		if (!pCity)
		{
			return false;
		}

		foreach_(const BuildingTypes ePrereq, kInfo.getPrereqBuildings())
		{
			if (!pCity->isActiveBuilding(ePrereq))
			{
				return false;
			}
		}
	}

	const BonusTypes eBonus = getBonusType();
	if (eBonus != NO_BONUS)
	{
		const CvBonusInfo& kBonus = GC.getBonusInfo(eBonus);
		if (!kTeam.isHasTech((TechTypes)kBonus.getTechReveal()))
		{
			return false;
		}
		if ((TechTypes)kBonus.getTechObsolete() != NO_TECH)
		{
			if (kTeam.isHasTech((TechTypes)kBonus.getTechObsolete()))
			{
				return false;
			}
		}
		if (kPlot.getBonusType() != NO_BONUS)
		{
			return false;
		}
		if (kPlot.getFeatureType() == NO_FEATURE)
		{
			if (!kBonus.isTerrain(kPlot.getTerrainType()))
			{
				return false;
			}
		}
		else
		{
			if (!kBonus.isFeature(kPlot.getFeatureType()))
			{
				return false;
			}
			if (!kBonus.isFeatureTerrain(kPlot.getTerrainType()))
			{
				return false;
			}
		}

		const int iCount = algo::count_if(kPlot.adjacent(), CvPlot::fn::getBonusType(NO_TEAM) == eBonus);

		if (!(iCount == 0 || (iCount == 1 && kPlot.isWater())))
		{
			return false;
		}
	}

	if (!oc_gateHolds(m_pPlotCondition, kUnit, &kPlot))
	{
		return false;
	}

	if (!oc_gateHolds(m_pUnitCondition, kUnit, &kPlot))
	{
		return false;
	}

	return getChance(kUnit) > 0;
}

bool CvOutcome::isPossible(const CvPlayerAI& kPlayer) const
{
	const CvTeam& kTeam = GET_TEAM(kPlayer.getTeam());
	const CvOutcomeInfo& kInfo = GC.getOutcomeInfo(m_eType);

	if (!kTeam.isHasTech(kInfo.getPrereqTech()))
	{
		return false;
	}

	if (kInfo.getObsoleteTech() != NO_TECH)
	{
		if (kTeam.isHasTech(kInfo.getObsoleteTech()))
		{
			return false;
		}
	}

	if (kInfo.getPrereqCivic() != NO_CIVIC)
	{
		if (!kPlayer.isCivic(kInfo.getPrereqCivic()))
		{
			return false;
		}
	}

	const BonusTypes eBonus = getBonusType();
	if (eBonus != NO_BONUS)
	{
		const CvBonusInfo& kBonus = GC.getBonusInfo(eBonus);
		if (!kTeam.isHasTech((TechTypes)kBonus.getTechReveal()))
		{
			return false;
		}
		if ((TechTypes)kBonus.getTechObsolete() != NO_TECH)
		{
			if (kTeam.isHasTech((TechTypes)kBonus.getTechObsolete()))
			{
				return false;
			}
		}
	}

	return true;
}

bool CvOutcome::execute(CvUnit &kUnit, PlayerTypes eDefeatedUnitPlayer, UnitTypes eDefeatedUnitType) const
{
	PROFILE_EXTRA_FUNC();
	if (!isPossible(kUnit))
	{
		return false;
	}
	CvWStringBuffer szBuffer;

	CvPlayer& kPlayer = GET_PLAYER(kUnit.getOwner());

	const bool bToCoastalCity = GC.getOutcomeInfo(getType()).hasPlacement(OUTCOME_PLACEMENT_COASTAL_CITY);

	const CvUnitInfo* pUnitInfo =
	(
		eDefeatedUnitType > NO_UNIT
		?
		pUnitInfo = &GC.getUnitInfo(eDefeatedUnitType)
		:
		pUnitInfo = &kUnit.getUnitInfo()
	);

	const CvWString& szMessage = GC.getOutcomeInfo(getType()).getMessageKey();
	bool bNothing = true;
	if (!szMessage.empty())
	{
		szBuffer.append(gDLL->getText(szMessage, kUnit.getNameKey(), pUnitInfo->getTextKeyWide()));
		szBuffer.append(L" ( ");
		bNothing = false;
	}

	bool bFirst = true;

	// The engine sends a subdued animal or an idea to the city when the teleport-awards option is on.
	const bool bForcedToCity =
	(
		getUnitType() > NO_UNIT
		&& GC.getGame().isOption(GAMEOPTION_ANIMAL_TELEPORT_AWARDS)
		&& (
			GC.getUnitInfo(getUnitType()).hasCombatClass(GC.getUNITCOMBAT_SUBDUED())
			||
			GC.getUnitInfo(getUnitType()).hasCombatClass(GC.getUNITCOMBAT_IDEA())
		)
	);
	const bool bUnitToCity = getUnitType() > NO_UNIT && (bForcedToCity || getUnitToCity(kUnit));

	// The city verbs land on the nearest own city (a coastal one where the outcome says so).
	CvCity* pCity = NULL;
	if (grantAmountCount() > 0 || bUnitToCity || m_action.durationTurns(TRIGGER_TIMER_HAPPY) != 0 || m_action.reduceOccupation > 0)
	{
		pCity = GC.getMap().findCity(kUnit.getX(), kUnit.getY(), kUnit.getOwner(), NO_TEAM, true, bToCoastalCity);
		if (!pCity)
			pCity = GC.getMap().findCity(kUnit.getX(), kUnit.getY(), kUnit.getOwner(), NO_TEAM, false, bToCoastalCity);
	}

	CvCascadeEvalCtx ctx;
	oc_fillCtx(kUnit, kUnit.plot(), ctx);
	CvActionContext context;
	context.player = &kPlayer;
	context.city = pCity;
	context.plot = kUnit.plot();
	context.unit = &kUnit;
	context.counterpartTeam = (eDefeatedUnitPlayer != NO_PLAYER) ? (int)GET_PLAYER(eDefeatedUnitPlayer).getTeam() : (int)NO_TEAM;
	context.counterpartPlayer = (int)eDefeatedUnitPlayer;
	context.evalCtx = &ctx;
	context.spawnToCity = bForcedToCity;
	CvActionReport report;
	CvVerbs::apply(m_action, context, report);

	for (size_t i = 0; i < report.promoted.size(); ++i)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else bFirst = false;
		szBuffer.append(GC.getPromotionInfo((PromotionTypes)report.promoted[i]).getDescription());
	}

	for (size_t i = 0; i < report.spawned.size(); ++i)
	{
		if (report.spawned[i].second)
		{
			continue;   // in the city -- reported with the city below
		}
		CvUnit* pUnit = report.spawned[i].first;
		if (pUnit->AI_getUnitAIType() == UNITAI_SUBDUED_ANIMAL && (kUnit.AI_getUnitAIType() == UNITAI_HUNTER || kUnit.getGroup()->getAutomateType() == AUTOMATE_HUNT))
		{
			pUnit->joinGroup(kUnit.getGroup());
		}
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else bFirst = false;
		szBuffer.append(pUnit->getUnitInfo().getDescription());
	}

	for (size_t i = 0; i < report.amounts.size(); ++i)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else bFirst = false;
		oc_appendAmount(szBuffer, report.amounts[i].first, report.amounts[i].second, report.amounts[i].second);
	}

	if (pCity != NULL)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else bFirst = false;

		if (!m_Properties.isEmpty())
		{
			pCity->getProperties()->addProperties(&m_Properties);
			m_Properties.buildCompactChangesString(szBuffer);
		}
		if (report.happinessTurns != 0)
		{
			szBuffer.append(L" ");
			szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_TEMP_HAPPY", report.happinessSize, report.happinessTurns));
		}
		if (report.occupationReduced)
		{
			szBuffer.append(L" ");
			szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_LESS_ANARCHY", report.occupationReduced));
		}
		for (size_t i = 0; i < report.spawned.size(); ++i)
		{
			if (report.spawned[i].second)
			{
				szBuffer.append(L" ");
				szBuffer.append(report.spawned[i].first->getUnitInfo().getDescription());
			}
		}
		szBuffer.append(L" ");
		szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_TO"));
		szBuffer.append(" ");
		szBuffer.append(pCity->getName());
	}

	for (size_t i = 0; i < report.placedBonuses.size(); ++i)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else bFirst = false;
		szBuffer.append(GC.getBonusInfo((BonusTypes)report.placedBonuses[i]).getDescription());
	}

	if (m_action.consumes)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else bFirst = false;

		szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_KILLS_UNIT"));
	}

	szBuffer.append(L" )");

	if (!bNothing)
	{

		AddDLLMessage(kUnit.getOwner(), true, GC.getEVENT_MESSAGE_TIME(), szBuffer.getCString(), NULL, MESSAGE_TYPE_INFO, pUnitInfo->getButton(), NO_COLOR, kUnit.getX(), kUnit.getY(), true, true);
	}

	if (!m_szPythonCallback.empty())
	{
		Cy::call("CvOutcomeInterface", m_szPythonCallback, Cy::Args() << &kUnit << eDefeatedUnitPlayer << eDefeatedUnitType);
	}

	// `consumes` is the caller's: the acting unit is spent only once everything else is done with it
	if (m_action.consumes)
	{
		kUnit.kill(true);
	}
	return true;
}

int CvOutcome::AI_getValueInPlot(const CvUnit &kUnit, const CvPlot &kPlot, bool bForTrade) const
{
	PROFILE_EXTRA_FUNC();
	if (!isPossibleInPlot(kUnit, kPlot, bForTrade))
	{
		return 0;
	}

	int iValue = 0;

	CvPlayerAI& kPlayer = GET_PLAYER(kUnit.getOwner());
	const bool bToCoastalCity = GC.getOutcomeInfo(getType()).hasPlacement(OUTCOME_PLACEMENT_COASTAL_CITY);
	//CvUnitInfo* pUnitInfo = &kUnit.getUnitInfo();

	for (size_t i = 0; i < m_action.promotePromotions.size(); ++i)
	{
		iValue += kPlayer.AI_promotionValue((PromotionTypes)m_action.promotePromotions[i]->promotionId, kUnit.getUnitType(), &kUnit, kUnit.AI_getUnitAIType());
	}

	for (size_t i = 0; i < m_action.spawns.size(); ++i)
	{
		const UnitTypes eSpawn = (UnitTypes)m_action.spawns[i]->unit;
		iValue += kPlayer.AI_unitValue(eSpawn, GC.getUnitInfo(eSpawn).getDefaultUnitAI(), kPlot.area());
	}

	// The amounts the outcome would hand over, expected (a range's middle -- a valuation never draws)
	int aiYield[NUM_YIELD_TYPES] = { 0 };
	int aiCommerce[NUM_COMMERCE_TYPES] = { 0 };
	int iPopulation = 0;
	if (m_action.grant != NULL)
	{
		CvCascadeEvalCtx ctx;
		oc_fillCtx(kUnit, &kPlot, ctx);
		const std::vector<CvModEntry*>& amounts = m_action.grant->amounts();
		for (size_t i = 0; i < amounts.size(); ++i)
		{
			const int iAmount = CvVerbs::expectedAmount(*amounts[i], ctx) / 100;
			const int iChannel = m_action.grant->amountChannel(i);
			if (oc_channelYield(iChannel) != NO_YIELD)
			{
				aiYield[oc_channelYield(iChannel)] += iAmount;
			}
			else if (oc_channelCommerce(iChannel) != NO_COMMERCE)
			{
				aiCommerce[oc_channelCommerce(iChannel)] += iAmount;
			}
			else if (iChannel == oc_keyPopulation())
			{
				iPopulation += iAmount;
			}
		}
	}

	// We go the easy way and use AI_yieldValue for all the yields and commerces despite that city multipliers do not apply for some
	if (aiYield[YIELD_PRODUCTION] || aiYield[YIELD_FOOD] || aiYield[YIELD_COMMERCE] || aiCommerce[COMMERCE_GOLD] || aiCommerce[COMMERCE_RESEARCH] || aiCommerce[COMMERCE_CULTURE] || aiCommerce[COMMERCE_ESPIONAGE])
	{
		// short circuit plot city as this method will be called for city plots most of the time
		CvCityAI* pCity = static_cast<CvCityAI*>(kPlot.getPlotCity());
		if (!pCity || (bToCoastalCity && (!pCity->isCoastal(GC.getWorldInfo(GC.getMap().getWorldSize()).getOceanMinAreaSize()))))
			pCity = (CvCityAI*) GC.getMap().findCity(kPlot.getX(), kPlot.getY(), kUnit.getOwner(), NO_TEAM, true, bToCoastalCity);
		if (!pCity)
			pCity = (CvCityAI*) GC.getMap().findCity(kPlot.getX(), kPlot.getY(), kUnit.getOwner(), NO_TEAM, false, bToCoastalCity);

		if (pCity)
		{
			if (aiYield[YIELD_PRODUCTION] || aiYield[YIELD_FOOD] || aiYield[YIELD_COMMERCE] || aiCommerce[COMMERCE_GOLD] || aiCommerce[COMMERCE_RESEARCH] || aiCommerce[COMMERCE_CULTURE] || aiCommerce[COMMERCE_ESPIONAGE])
			{
				// We need shorts and not ints
				short aiYields[NUM_YIELD_TYPES];
				short aiCommerces[NUM_COMMERCE_TYPES];
				for (int i=0; i<NUM_YIELD_TYPES; i++)
					aiYields[i] = (short)aiYield[i];
				for (int i=0; i<NUM_COMMERCE_TYPES; i++)
					aiCommerces[i] = (short)aiCommerce[i];
				iValue += pCity->AI_yieldValue(aiYields, aiCommerces, false, false);
			}

			if (m_action.durationTurns(TRIGGER_TIMER_HAPPY))
			{
				if (pCity->netHappiness(1) < 0)
				{
					iValue += m_action.durationTurns(TRIGGER_TIMER_HAPPY) * m_action.durationSize(TRIGGER_TIMER_HAPPY) * 10;
				}
			}

			if (iPopulation)
			{
				iValue += iPopulation * 50;
			}

			int iReduce = getReduceAnarchyLength(kUnit);
			if (iReduce)
			{
				const int iOccupation = pCity->getStatus(CITYSTATUS_UNREST);
				iReduce = std::min(iReduce, iOccupation);
				iValue += iReduce * 50; // pure guess, might be more or less valuable or some more complex code might be needed
			}
		}

	}

	return iValue;
}


//	ONE outcomes.kill[] / outcomes.actions[] entry -> this outcome: its TRIGGER half (which outcome, the odds, the
//	gates, the named callback) read here, and every other key a verb of its ACTION, read by the one verb parser every
//	plane shares (json §1). Idempotent by contract: every member is fully redefined, owned expressions freed first.
void CvOutcome::mapFrom(const picojson::value& v)
{
	SAFE_DELETE(m_iChance);
	SAFE_DELETE(m_pPlotCondition);
	SAFE_DELETE(m_pUnitCondition);
	m_action.clear();
	m_eType = NO_OUTCOME;
	m_iChancePerPop = 0;
	m_szPythonCallback.clear();

	if (!v.is<picojson::object>())
	{
		return;
	}
	const picojson::object& o = v.get<picojson::object>();

	//	`requires` is the GATE: the OUTCOME_* id (identity + replace tier) plus the plot/unit condition trees,
	//	which parse through the ONE human->data boundary into typed nodes.
	const picojson::object* pRequires = jsonChildObj(o, "requires");
	std::string szOutcome = "outcome";
	if (pRequires != NULL)
	{
		m_eType = static_cast<OutcomeTypes>(jsonIdFk(*pRequires, "outcome"));
		jsonIdStr(*pRequires, "outcome", szOutcome);

		picojson::object::const_iterator itGate = pRequires->find("plot");
		if (itGate != pRequires->end())
		{
			m_pPlotCondition = cascadeParseCondition(itGate->second);
		}
		itGate = pRequires->find("unit");
		if (itGate != pRequires->end())
		{
			m_pUnitCondition = cascadeParseCondition(itGate->second);
		}
	}

	for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
	{
		if (it->first == "requires" || it->first == "mission")
		{
			continue;   // `mission` is the carrier's, on an action whose lone outcome is inlined onto it
		}
		if (it->first == "chance")
		{
			m_iChance = oc_intExpr(o, "chance");
		}
		else if (it->first == "chancePerPop")
		{
			m_iChancePerPop = jsonIdInt(o, "chancePerPop");
		}
		else if (it->first == "python" && it->second.is<picojson::object>())
		{
			//	A named callback into CvOutcomeInterface. JSON carries no logic, so an inline `code` body is refused
			//	(mission-outcome-system.md) and surfaces on the load census rather than running.
			const picojson::object& kPython = it->second.get<picojson::object>();
			std::string szValue;
			if (jsonIdStr(kPython, "callback", szValue))
			{
				m_szPythonCallback = szValue.c_str();
			}
			if (kPython.find("code") != kPython.end())
			{
				jsonNoteUnconsumed(szOutcome, "python.code");
			}
		}
		else if (!triggersParseActionKey(&m_action, it->first, it->second))
		{
			jsonNoteUnconsumed(szOutcome, it->first);   // a key no verb owns -> the census, never silent
		}
	}
}

void CvOutcome::buildDisplayString(CvWStringBuffer &szBuffer, const CvUnit& kUnit) const
{
	//CvPlayer& kPlayer = GET_PLAYER(kUnit.getOwner());
	const bool bToCoastalCity = GC.getOutcomeInfo(getType()).hasPlacement(OUTCOME_PLACEMENT_COASTAL_CITY);
	//CvUnitInfo* pUnitInfo = &kUnit.getUnitInfo();

	szBuffer.append(GC.getOutcomeInfo(getType()).getText());
	szBuffer.append(L" ( ");

	bool bFirst = true;

	if (getPromotionType() > NO_PROMOTION)
	{
		szBuffer.append(GC.getPromotionInfo(getPromotionType()).getDescription());
		bFirst = false;
	}

	bool bUnitToCity = getUnitToCity(kUnit);
	if (GC.getGame().isOption(GAMEOPTION_ANIMAL_TELEPORT_AWARDS) &&
		getUnitType() > NO_UNIT &&
		(GC.getUnitInfo(getUnitType()).hasCombatClass(GC.getUNITCOMBAT_SUBDUED()) ||
		GC.getUnitInfo(getUnitType()).hasCombatClass(GC.getUNITCOMBAT_IDEA())))
	{
		bUnitToCity = true;
	}
	if (getUnitType() > NO_UNIT && !bUnitToCity)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else
		{
			bFirst = false;
		}
		szBuffer.append(GC.getUnitInfo(getUnitType()).getDescription());
	}

	// What the outcome hands over once: each amount with its channel's glyph, a range as min-max.
	bool bCityAmounts = false;
	const std::vector<CvModEntry*> noAmounts;
	const std::vector<CvModEntry*>& amounts = m_action.grant != NULL ? m_action.grant->amounts() : noAmounts;
	for (size_t i = 0; i < amounts.size(); ++i)
	{
		const CvModEntry& kAmount = *amounts[i];
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else
		{
			bFirst = false;
		}
		oc_appendAmount(szBuffer, m_action.grant->amountChannel(i), kAmount.value / 100,
			(kAmount.hasRange ? kAmount.rangeMax : kAmount.value) / 100);
		bCityAmounts = bCityAmounts || oc_landsOnCity(m_action.grant->amountChannel(i));
	}

	if (bCityAmounts || (bUnitToCity && getUnitType() > NO_UNIT) || m_action.durationTurns(TRIGGER_TIMER_HAPPY) != 0 || m_action.reduceOccupation > 0)
	{
		if (!m_Properties.isEmpty())
		{
			m_Properties.buildCompactChangesString(szBuffer);
		}

		if (m_action.durationTurns(TRIGGER_TIMER_HAPPY) != 0)
		{
			szBuffer.append(L" ");
			szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_TEMP_HAPPY", m_action.durationSize(TRIGGER_TIMER_HAPPY),
				m_action.durationTurns(TRIGGER_TIMER_HAPPY)));
		}

		if (m_action.reduceOccupation > 0)
		{
			CvWString szTemp;
			szTemp.Format(L" -%d", m_action.reduceOccupation);
			szBuffer.append(szTemp);
			szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_LESS_ANARCHY_DISPLAY"));
		}

		if (bUnitToCity && getUnitType() > NO_UNIT)
		{
			szBuffer.append(L" ");
			szBuffer.append(GC.getUnitInfo(getUnitType()).getDescription());
		}

		if (bToCoastalCity)
		{
			szBuffer.append(L" ");
			szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_NEAREST_COASTAL"));
		}
		else
		{
			szBuffer.append(L" ");
			szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_NEAREST_CITY"));
		}
	}

	if (getBonusType() != NO_BONUS)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else
		{
			bFirst = false;
		}
		szBuffer.append(GC.getBonusInfo(getBonusType()).getDescription());
	}

	if (m_action.consumes)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else
		{
			bFirst = false;
		}
		szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_KILLS_UNIT"));
	}

	if (terraformTerrain() != NO_TERRAIN)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else
		{
			bFirst = false;
		}
		szBuffer.append(GC.getTerrainInfo(terraformTerrain()).getDescription());
	}

	if (m_action.found)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else
		{
			bFirst = false;
		}
		szBuffer.append(gDLL->getText("TXT_KEY_MISSION_BUILD_CITY"));
	}

	szBuffer.append(L" )");
}

void CvOutcome::getCheckSum(uint32_t& iSum) const
{
	PROFILE_EXTRA_FUNC();
	CheckSum(iSum, m_eType);
	m_iChance->getCheckSum(iSum);
	CheckSum(iSum, m_iChancePerPop);
	CheckSum(iSum, getUnitType());
	CheckSum(iSum, getPromotionType());
	CheckSum(iSum, getBonusType());
	if (m_action.grant != NULL)
	{
		const std::vector<CvModEntry*>& amounts = m_action.grant->amounts();
		for (size_t i = 0; i < amounts.size(); ++i)
		{
			CheckSum(iSum, amounts[i]->value);
			CheckSum(iSum, amounts[i]->rangeMax);
		}
	}
	CheckSum(iSum, m_action.durationTurns(TRIGGER_TIMER_HAPPY));
	CheckSum(iSum, m_action.durationSize(TRIGGER_TIMER_HAPPY));
	CheckSum(iSum, m_action.reduceOccupation);
	m_Properties.getCheckSum(iSum);
	CheckSumC(iSum, m_szPythonCallback);
	CheckSum(iSum, m_action.consumes);
	CheckSum(iSum, m_action.found);
	CheckSum(iSum, spawnToCapital());
	CheckSum(iSum, terraformTerrain());
}
