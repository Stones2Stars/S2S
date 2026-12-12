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

	///<summary>
	/// A uniformly random map plot on which the condition holds for this unit, or NULL when none does. One draw on
	/// the synchronized stream, taken only when there is a choice to make.
	///</summary>
	const CvPlot* oc_randomPlotWhere(const CvCondition* pCondition, const CvUnit& kUnit)
	{
		const CvMap& kMap = GC.getMap();
		int iMatching = 0;
		for (int iPlot = 0; iPlot < kMap.numPlots(); iPlot++)
		{
			if (oc_gateHolds(pCondition, kUnit, kMap.plotByIndex(iPlot)))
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
			const CvPlot* pPlot = kMap.plotByIndex(iPlot);
			if (oc_gateHolds(pCondition, kUnit, pPlot))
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

CvOutcome::CvOutcome(): m_eUnitType(NO_UNIT),
						m_iChance(NULL),
						m_eType(NO_OUTCOME),
						m_ePromotionType(NO_PROMOTION),
						m_iGPP(0),
						m_eGPUnitType(NO_UNIT),
						m_eBonusType(NO_BONUS),
						m_bUnitToCity(NULL),
						m_pPlotCondition(NULL),
						m_pUnitCondition(NULL),
						m_bKill(false),
						m_iChancePerPop(0),
						m_iHappinessTimer(0),
						m_iReduceAnarchyLength(NULL),
						m_pSpawnAnywhere(NULL),
						m_eTerraformTerrain(NO_TERRAIN),
						m_bUnitToCapital(false),
						m_bFound(false)
{
}

CvOutcome::~CvOutcome()
{
	PROFILE_EXTRA_FUNC();
	GC.removeDelayedResolution((int*)&m_eType);
	GC.removeDelayedResolution((int*)&m_eUnitType);
	GC.removeDelayedResolution((int*)&m_ePromotionType);
	GC.removeDelayedResolution((int*)&m_eBonusType);
	GC.removeDelayedResolution((int*)&m_eGPUnitType);
	SAFE_DELETE(m_iChance);
	SAFE_DELETE(m_bUnitToCity);
	SAFE_DELETE(m_iReduceAnarchyLength);
	SAFE_DELETE(m_pPlotCondition);
	SAFE_DELETE(m_pUnitCondition);
	SAFE_DELETE(m_pSpawnAnywhere);
}

OutcomeTypes CvOutcome::getType() const
{
	return m_eType;
}

UnitTypes CvOutcome::getUnitType() const
{
	return m_eUnitType;
}

bool CvOutcome::getUnitToCity(const CvUnit& kUnit) const
{
	if (m_bUnitToCity)
	{
		return oc_gateHolds(m_bUnitToCity, kUnit, kUnit.plot());
	}
	return false;
}

PromotionTypes CvOutcome::getPromotionType() const
{
	return m_ePromotionType;
}

BonusTypes CvOutcome::getBonusType() const
{
	return m_eBonusType;
}

UnitTypes CvOutcome::getGPUnitType() const
{
	return m_eGPUnitType;
}

int CvOutcome::getGPP() const
{
	return m_iGPP;
}

const CvProperties* CvOutcome::getProperties() const
{
	return &m_Properties;
}

int CvOutcome::getHappinessTimer() const
{
	return m_iHappinessTimer;
}

int CvOutcome::getReduceAnarchyLength(const CvUnit &kUnit) const
{
	if (m_iReduceAnarchyLength)
	{
		return m_iReduceAnarchyLength->evaluate(kUnit.getGameObject());
	}
	return 0;
}

int CvOutcome::getChancePerPop() const
{
	return m_iChancePerPop;
}

bool CvOutcome::isKill() const
{
	return m_bKill;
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

	// Removed because outcome has its own prereq and obsolete tech
	/*if (m_ePromotionType != NO_PROMOTION)
	{
		CvPromotionInfo& kPromotion = GC.getPromotionInfo(m_ePromotionType);
		if (!kTeam.isHasTech(kPromotion.getTechPrereq()))
		{
			return false;
		}
		if (kPromotion.getObsoleteTech() != NO_TECH)
		{
			if (kTeam.isHasTech(kPromotion.getObsoleteTech()))
			{
				return false;
			}
		}
	}*/

	if (m_eBonusType != NO_BONUS)
	{
		const CvBonusInfo& kBonus = GC.getBonusInfo(m_eBonusType);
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

	// Removed because outcome has its own prereq and obsolete tech
	/*if (m_ePromotionType != NO_PROMOTION)
	{
		CvPromotionInfo& kPromotion = GC.getPromotionInfo(m_ePromotionType);
		if (!kTeam.isHasTech(kPromotion.getTechPrereq()))
		{
			return false;
		}
		if (kPromotion.getObsoleteTech() != NO_TECH)
		{
			if (kTeam.isHasTech(kPromotion.getObsoleteTech()))
			{
				return false;
			}
		}
	}*/

	if (m_eBonusType != NO_BONUS)
	{
		const CvBonusInfo& kBonus = GC.getBonusInfo(m_eBonusType);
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

		const int iCount = algo::count_if(kPlot.adjacent(), CvPlot::fn::getBonusType(NO_TEAM) == m_eBonusType);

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

	// Removed because outcome has its own prereq and obsolete tech
	/*if (m_ePromotionType != NO_PROMOTION)
	{
		CvPromotionInfo& kPromotion = GC.getPromotionInfo(m_ePromotionType);
		if (!kTeam.isHasTech(kPromotion.getTechPrereq()))
		{
			return false;
		}
		if (kPromotion.getObsoleteTech() != NO_TECH)
		{
			if (kTeam.isHasTech(kPromotion.getObsoleteTech()))
			{
				return false;
			}
		}
	}*/

	if (m_eBonusType != NO_BONUS)
	{
		const CvBonusInfo& kBonus = GC.getBonusInfo(m_eBonusType);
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

	if (m_ePromotionType > NO_PROMOTION)
	{
		kUnit.setHasPromotion(m_ePromotionType, true);
		bFirst = false;
		szBuffer.append(GC.getPromotionInfo(m_ePromotionType).getDescription());
	}

	const bool bUnitToCity =
	(
		getUnitToCity(kUnit)
		||
		m_eUnitType > NO_UNIT
		&&
		GC.getGame().isOption(GAMEOPTION_ANIMAL_TELEPORT_AWARDS)
		&& (
			GC.getUnitInfo(m_eUnitType).hasCombatClass(GC.getUNITCOMBAT_SUBDUED())
			||
			GC.getUnitInfo(m_eUnitType).hasCombatClass(GC.getUNITCOMBAT_IDEA())
		)
	);

	const CvPlot* pSpawnPlot = kUnit.plot();
	if (m_bUnitToCapital && kPlayer.getCapitalCity() != NULL)
	{
		pSpawnPlot = kPlayer.getCapitalCity()->plot();
	}
	else if (m_pSpawnAnywhere != NULL)
	{
		pSpawnPlot = oc_randomPlotWhere(m_pSpawnAnywhere, kUnit);
	}
	if (m_eUnitType > NO_UNIT && !bUnitToCity && pSpawnPlot != NULL)
	{
		CvUnit* pUnit = CvVerbs::spawn(kPlayer, m_eUnitType, *pSpawnPlot);

		if (pUnit)
		{
			if (pUnit->AI_getUnitAIType() == UNITAI_SUBDUED_ANIMAL && (kUnit.AI_getUnitAIType() == UNITAI_HUNTER || kUnit.getGroup()->getAutomateType() == AUTOMATE_HUNT))
			{
				pUnit->joinGroup(kUnit.getGroup());
			}
		}
		else FErrorMsg("pUnit is expected to be assigned a valid unit object");

		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else bFirst = false;

		szBuffer.append(GC.getUnitInfo(m_eUnitType).getDescription());
	}

	// The one-shot amounts land through the one applier (json §5): a city channel on the nearest city, gold and
	// research on the player, espionage against the defeated unit's team.
	CvCity* pCity = NULL;
	if (m_grant.amountCount() > 0 || m_iGPP || (bUnitToCity && m_eUnitType > NO_UNIT) || m_iHappinessTimer || m_iReduceAnarchyLength)
	{
		pCity = GC.getMap().findCity(kUnit.getX(), kUnit.getY(), kUnit.getOwner(), NO_TEAM, true, bToCoastalCity);
		if (!pCity)
			pCity = GC.getMap().findCity(kUnit.getX(), kUnit.getY(), kUnit.getOwner(), NO_TEAM, false, bToCoastalCity);
	}
	if (m_grant.amountCount() > 0)
	{
		CvCascadeEvalCtx ctx;
		oc_fillCtx(kUnit, kUnit.plot(), ctx);
		const int eCounterpartTeam = (eDefeatedUnitPlayer != NO_PLAYER) ? (int)GET_PLAYER(eDefeatedUnitPlayer).getTeam() : (int)NO_TEAM;
		std::vector<std::pair<int, int> > applied;
		CvVerbs::handOver(m_grant, kPlayer, pCity, eCounterpartTeam, ctx, applied);
		for (size_t i = 0; i < applied.size(); ++i)
		{
			if (!bFirst)
			{
				szBuffer.append(L", ");
			}
			else bFirst = false;
			oc_appendAmount(szBuffer, applied[i].first, applied[i].second, applied[i].second);
		}
	}

	if (pCity != NULL && (m_iGPP || (bUnitToCity && m_eUnitType > NO_UNIT) || m_iHappinessTimer || m_iReduceAnarchyLength))
	{
		{
			if (!bFirst)
			{
				szBuffer.append(L", ");
			}
			else bFirst = false;

			if (m_iGPP)
			{
				CvVerbs::greatPeople(*pCity, m_iGPP, m_eGPUnitType);
				CvWString szTemp;
				szTemp.Format(L" %d%c", m_iGPP, gDLL->getSymbolID(GREAT_PEOPLE_CHAR));
				szBuffer.append(szTemp);
			}

			if (!m_Properties.isEmpty())
			{
				pCity->getProperties()->addProperties(&m_Properties);
				m_Properties.buildCompactChangesString(szBuffer);
			}

			if (m_iHappinessTimer)
			{
				pCity->changeHappinessTimer(m_iHappinessTimer);
				szBuffer.append(L" ");
				szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_TEMP_HAPPY", GC.getTEMP_HAPPY(), m_iHappinessTimer));
			}

			const int iReduce = CvVerbs::reduceOccupation(*pCity, getReduceAnarchyLength(kUnit));
			if (iReduce)
			{
				szBuffer.append(L" ");
				szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_LESS_ANARCHY", iReduce));
			}

			if (bUnitToCity && m_eUnitType > NO_UNIT)
			{
				if (CvVerbs::spawn(kPlayer, m_eUnitType, *pCity->plot()) == NULL)
				{
					FErrorMsg("pUnit is expected to be assigned a valid unit object");
				}

				szBuffer.append(L" ");
				szBuffer.append(GC.getUnitInfo(m_eUnitType).getDescription());
			}

			szBuffer.append(L" ");
			szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_TO"));
			szBuffer.append(" ");
			szBuffer.append(pCity->getName());
		}
	}

	if (m_eBonusType != NO_BONUS && CvVerbs::placeBonus(*kUnit.plot(), m_eBonusType))
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else bFirst = false;

		szBuffer.append(GC.getBonusInfo(m_eBonusType).getDescription());
	}

	if (m_bKill)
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

	if (m_eTerraformTerrain != NO_TERRAIN)
	{
		kUnit.plot()->setTerrainType(m_eTerraformTerrain, true, true);
	}

	if (m_bFound)
	{
		kPlayer.found(kUnit.getX(), kUnit.getY(), &kUnit);
	}

	if (m_bKill)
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

	if (m_ePromotionType > NO_PROMOTION)
	{
		iValue += kPlayer.AI_promotionValue(m_ePromotionType, kUnit.getUnitType(), &kUnit, kUnit.AI_getUnitAIType());
	}

	if (m_eUnitType > NO_UNIT)
	{
		iValue += kPlayer.AI_unitValue(m_eUnitType, GC.getUnitInfo(m_eUnitType).getDefaultUnitAI(), kPlot.area());
	}

	// The amounts the outcome would hand over, expected (a range's middle -- a valuation never draws)
	int aiYield[NUM_YIELD_TYPES] = { 0 };
	int aiCommerce[NUM_COMMERCE_TYPES] = { 0 };
	int iPopulation = 0;
	{
		CvCascadeEvalCtx ctx;
		oc_fillCtx(kUnit, &kPlot, ctx);
		const std::vector<CvModEntry*>& amounts = m_grant.amounts();
		for (size_t i = 0; i < amounts.size(); ++i)
		{
			const int iAmount = CvVerbs::expectedAmount(*amounts[i], ctx) / 100;
			const int iChannel = m_grant.amountChannel(i);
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
	if (aiYield[YIELD_PRODUCTION] || aiYield[YIELD_FOOD] || aiYield[YIELD_COMMERCE] || aiCommerce[COMMERCE_GOLD] || aiCommerce[COMMERCE_RESEARCH] || aiCommerce[COMMERCE_CULTURE] || aiCommerce[COMMERCE_ESPIONAGE] || m_iGPP)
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

			if (m_iGPP)
			{
				// Currently there is no use of that feature so go the easy way. If it is used more, code similar to AI_specialistValue should be used
				iValue += m_iGPP * 4;
			}

			if (m_iHappinessTimer)
			{
				if (pCity->netHappiness(1) < 0)
				{
					iValue += m_iHappinessTimer * 10;
				}
			}

			if (iPopulation)
			{
				iValue += iPopulation * 50;
			}

			int iReduce = getReduceAnarchyLength(kUnit);
			if (iReduce)
			{
				const int iOccupation = pCity->getOccupationTimer();
				iReduce = std::min(iReduce, iOccupation);
				iValue += iReduce * 50; // pure guess, might be more or less valuable or some more complex code might be needed
			}
		}

	}

	return iValue;
}


//	ONE outcomes.kill[] / outcomes.actions[] entry -> this outcome. The verb-per-payload vocabulary of
//	[json.md] par.8 (mission-outcome-system.md). Idempotent by contract: every member is fully redefined, owned
//	expressions freed first.
void CvOutcome::mapFrom(const picojson::value& v)
{
	SAFE_DELETE(m_iChance);
	SAFE_DELETE(m_bUnitToCity);
	SAFE_DELETE(m_iReduceAnarchyLength);
	SAFE_DELETE(m_pPlotCondition);
	SAFE_DELETE(m_pUnitCondition);
	SAFE_DELETE(m_pSpawnAnywhere);
	m_grant.clearParsed();
	m_eType = NO_OUTCOME;
	m_eTerraformTerrain = NO_TERRAIN;
	m_bUnitToCapital = false;
	m_bFound = false;
	m_eUnitType = NO_UNIT;
	m_ePromotionType = NO_PROMOTION;
	m_eBonusType = NO_BONUS;
	m_eGPUnitType = NO_UNIT;
	m_iGPP = 0;
	m_iChancePerPop = 0;
	m_iHappinessTimer = 0;
	m_bKill = false;
	m_szPythonCallback.clear();

	if (!v.is<picojson::object>())
	{
		return;
	}
	const picojson::object& o = v.get<picojson::object>();

	//	`requires` is the GATE: the OUTCOME_* id (identity + replace tier) plus the plot/unit condition trees,
	//	which parse through the ONE human->data boundary into typed nodes.
	const picojson::object* pRequires = jsonChildObj(o, "requires");
	if (pRequires != NULL)
	{
		m_eType = static_cast<OutcomeTypes>(jsonIdFk(*pRequires, "outcome"));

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

	m_iChance = oc_intExpr(o, "chance");
	m_iChancePerPop = jsonIdInt(o, "chancePerPop");
	m_bKill = jsonIdBool(o, "consumes");
	m_iReduceAnarchyLength = oc_intExpr(o, "revolution");
	m_ePromotionType = static_cast<PromotionTypes>(jsonIdFk(o, "promotes"));
	m_eBonusType = static_cast<BonusTypes>(jsonIdFk(o, "places"));
	m_bFound = jsonIdBool(o, "found");

	const picojson::object* pTerraform = jsonChildObj(o, "terraform");
	if (pTerraform != NULL)
	{
		m_eTerraformTerrain = static_cast<TerrainTypes>(jsonIdFk(*pTerraform, "terrain"));
	}

	//	`spawns` -- the unit, and WHERE it arrives: on the acting unit's plot by default; in a CITY (`toCity`,
	//	a bare true or a condition such as a tech requirement); in the CAPITAL (`toCapital`); or on a random
	//	map plot where a condition holds (`anywhere`).
	const picojson::object* pSpawns = jsonChildObj(o, "spawns");
	if (pSpawns != NULL)
	{
		m_eUnitType = static_cast<UnitTypes>(jsonIdFk(*pSpawns, "unit"));
		m_bUnitToCapital = jsonIdBool(*pSpawns, "toCapital");

		picojson::object::const_iterator itAnywhere = pSpawns->find("anywhere");
		if (itAnywhere != pSpawns->end())
		{
			m_pSpawnAnywhere = cascadeParseCondition(itAnywhere->second);
		}

		picojson::object::const_iterator itToCity = pSpawns->find("toCity");
		if (itToCity != pSpawns->end())
		{
			if (itToCity->second.is<bool>())
			{
				// an UNCONDITIONAL to-city: the empty AND group, which holds by construction
				m_bUnitToCity = itToCity->second.get<bool>() ? new CvCondition() : NULL;
			}
			else
			{
				m_bUnitToCity = cascadeParseCondition(itToCity->second);
			}
		}
	}

	const picojson::object* pGreatPeople = jsonChildObj(o, "greatPeople");
	if (pGreatPeople != NULL)
	{
		m_iGPP = jsonIdInt(*pGreatPeople, "points");
		m_eGPUnitType = static_cast<UnitTypes>(jsonIdFk(*pGreatPeople, "unit"));
	}

	//	a TIMED happiness pulse on the city -- `duration` is the turns it lasts, not a magnitude.
	const picojson::object* pHappiness = jsonChildObj(o, "happiness");
	const picojson::object* pHappinessCity = (pHappiness != NULL) ? jsonChildObj(*pHappiness, "city") : NULL;
	if (pHappinessCity != NULL)
	{
		m_iHappinessTimer = jsonIdInt(*pHappinessCity, "duration");
	}

	//	What the outcome hands over once -- the one grant payload (json §5), parsed as every grant is.
	picojson::object::const_iterator itGrant = o.find("grant");
	if (itGrant != o.end())
	{
		m_grant.parse(itGrant->second);
	}

	//	A named callback into CvOutcomeInterface. JSON carries no logic, so an inline `code` body is refused
	//	(mission-outcome-system.md) and surfaces on the load census rather than running.
	const picojson::object* pPython = jsonChildObj(o, "python");
	if (pPython != NULL)
	{
		std::string szValue;
		if (jsonIdStr(*pPython, "callback", szValue))
		{
			m_szPythonCallback = szValue.c_str();
		}
		if (pPython->find("code") != pPython->end())
		{
			std::string szOutcome;
			if (pRequires == NULL || !jsonIdStr(*pRequires, "outcome", szOutcome))
			{
				szOutcome = "outcome";
			}
			jsonNoteUnconsumed(szOutcome, "python.code");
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

	if (m_ePromotionType > NO_PROMOTION)
	{
		szBuffer.append(GC.getPromotionInfo(m_ePromotionType).getDescription());
		bFirst = false;
	}

	bool bUnitToCity = getUnitToCity(kUnit);
	if (GC.getGame().isOption(GAMEOPTION_ANIMAL_TELEPORT_AWARDS) &&
		m_eUnitType > NO_UNIT &&
		(GC.getUnitInfo(m_eUnitType).hasCombatClass(GC.getUNITCOMBAT_SUBDUED()) ||
		GC.getUnitInfo(m_eUnitType).hasCombatClass(GC.getUNITCOMBAT_IDEA())))
	{
		bUnitToCity = true;
	}
	if (m_eUnitType > NO_UNIT && !bUnitToCity)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else
		{
			bFirst = false;
		}
		szBuffer.append(GC.getUnitInfo(m_eUnitType).getDescription());
	}

	// What the outcome hands over once: each amount with its channel's glyph, a range as min-max.
	bool bCityAmounts = false;
	const std::vector<CvModEntry*>& amounts = m_grant.amounts();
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
		oc_appendAmount(szBuffer, m_grant.amountChannel(i), kAmount.value / 100,
			(kAmount.hasRange ? kAmount.rangeMax : kAmount.value) / 100);
		bCityAmounts = bCityAmounts || oc_landsOnCity(m_grant.amountChannel(i));
	}

	if (bCityAmounts || m_iGPP || (bUnitToCity && m_eUnitType > NO_UNIT))
	{
		if (m_iGPP)
		{
			CvWString szTemp;
			szTemp.Format(L" %d%c", m_iGPP, gDLL->getSymbolID(GREAT_PEOPLE_CHAR));
			szBuffer.append(szTemp);
		}

		if (!m_Properties.isEmpty())
		{
			m_Properties.buildCompactChangesString(szBuffer);
		}

		if (m_iHappinessTimer)
		{
			const int iHappy = GC.getTEMP_HAPPY();
			szBuffer.append(L" ");
			szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_TEMP_HAPPY", iHappy, m_iHappinessTimer));
		}

		if (m_iReduceAnarchyLength)
		{
			szBuffer.append(L" -");
			m_iReduceAnarchyLength->buildDisplayString(szBuffer);
			szBuffer.append(gDLL->getText("TXT_KEY_OUTCOME_LESS_ANARCHY_DISPLAY"));
		}

		if (bUnitToCity && m_eUnitType > NO_UNIT)
		{
			szBuffer.append(L" ");
			szBuffer.append(GC.getUnitInfo(m_eUnitType).getDescription());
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

	if (m_eBonusType != NO_BONUS)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else
		{
			bFirst = false;
		}
		szBuffer.append(GC.getBonusInfo(m_eBonusType).getDescription());
	}

	if (m_bKill)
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

	if (m_eTerraformTerrain != NO_TERRAIN)
	{
		if (!bFirst)
		{
			szBuffer.append(L", ");
		}
		else
		{
			bFirst = false;
		}
		szBuffer.append(GC.getTerrainInfo(m_eTerraformTerrain).getDescription());
	}

	if (m_bFound)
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
	CheckSum(iSum, m_eUnitType);
	CheckSum(iSum, m_ePromotionType);
	CheckSum(iSum, m_eBonusType);
	CheckSum(iSum, m_iGPP);
	CheckSum(iSum, m_eGPUnitType);
	const std::vector<CvModEntry*>& amounts = m_grant.amounts();
	for (size_t i = 0; i < amounts.size(); ++i)
	{
		CheckSum(iSum, amounts[i]->value);
		CheckSum(iSum, amounts[i]->rangeMax);
	}
	CheckSum(iSum, m_iHappinessTimer);
	if (m_iReduceAnarchyLength)
		m_iReduceAnarchyLength->getCheckSum(iSum);
	m_Properties.getCheckSum(iSum);
	CheckSumC(iSum, m_szPythonCallback);
	CheckSum(iSum, m_bKill);
	CheckSum(iSum, m_bFound);
	CheckSum(iSum, m_bUnitToCapital);
	CheckSum(iSum, m_eTerraformTerrain);
}
