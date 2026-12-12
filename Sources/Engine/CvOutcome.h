#pragma once

//  $Header:
//------------------------------------------------------------------------------------------------
//
//  FILE:    CvOutcome.h
//
//  PURPOSE: A single outcome from an outcome list
//
//------------------------------------------------------------------------------------------------
#ifndef CV_OUTCOME_H
#define CV_OUTCOME_H

#include "CvGrants.h"   // the outcome's one-shot amounts -- the one grant payload (json §5)

class CvPlayerAI;
class CvPlot;
class CvProperties;
class CvUnit;
class CvXMLLoadUtility;
class BoolExpr;
class IntExpr;
class CvCondition;
namespace picojson { class value; }

class CvOutcome
{
public:
	CvOutcome();
	virtual ~CvOutcome();
	int getChance(const CvUnit& kUnit, int iDefeatedCaptureResistance = 0) const;
	OutcomeTypes getType() const;
	UnitTypes getUnitType() const;
	bool getUnitToCity(const CvUnit& kUnit) const;
	PromotionTypes getPromotionType() const;
	int getGPP() const;
	UnitTypes getGPUnitType() const;
	BonusTypes getBonusType() const;
	const CvProperties* getProperties() const;
	int getHappinessTimer() const;
	int getReduceAnarchyLength(const CvUnit& kUnit) const;
	int getChancePerPop() const;
	bool isKill() const;

	bool isPossible(const CvUnit& kUnit) const;
	bool isPossibleSomewhere(const CvUnit& kUnit) const;
	bool isPossibleInPlot(const CvUnit& kUnit, const CvPlot& kPlot, bool bForTrade = false) const;
	bool isPossible(const CvPlayerAI& kPlayer) const;
	bool execute(CvUnit& kUnit, PlayerTypes eDefeatedUnitPlayer = NO_PLAYER, UnitTypes eDefeatedUnitType = NO_UNIT) const;

	int AI_getValueInPlot(const CvUnit& kUnit, const CvPlot& kPlot, bool bForTrade = false) const;

	void buildDisplayString(CvWStringBuffer& szBuffer, const CvUnit& kUnit) const;

	// The JSON intake -- ONE outcomes.kill[] / outcomes.actions[] entry (mission-outcome-system.md). Idempotent:
	// fully redefines every member.
	void mapFrom(const picojson::value& v);

	void getCheckSum(uint32_t& iSum) const;

protected:
	OutcomeTypes m_eType;
	const IntExpr* m_iChance;
	int m_iChancePerPop;
	CvGrants m_grant;   // what the outcome hands over once: gold, food, culture, population, ...
	UnitTypes m_eUnitType;
	// The gates are typed CONDITION trees evaluated by the ONE evaluator (cascadeEvalCondition) -- never a
	// BoolExpr round-trip (docs/architecture/patterns.md §DRY (single implementation), mission-outcome-system.md).
	const CvCondition* m_bUnitToCity;
	PromotionTypes m_ePromotionType;
	BonusTypes m_eBonusType;
	int m_iGPP;
	UnitTypes m_eGPUnitType;
	CvProperties m_Properties;
	int m_iHappinessTimer;
	const IntExpr* m_iReduceAnarchyLength;
	const CvCondition* m_pPlotCondition;
	const CvCondition* m_pUnitCondition;
	CvString m_szPythonCallback;
	bool m_bKill;
	const CvCondition* m_pSpawnAnywhere;
	TerrainTypes m_eTerraformTerrain;
	bool m_bUnitToCapital;
	bool m_bFound;
};

#endif