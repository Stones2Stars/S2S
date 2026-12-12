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

#include "CvTriggers.h"   // CvTriggerAction -- the ONE action object every plane holds (json §1)
#include "CvGrants.h"     // the action's grant payload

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
	// The outcome's own spawn, read off its action (an outcome authors one).
	const CvTriggerSpawn* spawn() const { return m_action.spawns.empty() ? NULL : m_action.spawns[0]; }
	const CvCondition* spawnToCity() const { return spawn() != NULL ? spawn()->toCity : NULL; }
	bool spawnToCapital() const { return spawn() != NULL && spawn()->toCapital; }
	TerrainTypes terraformTerrain() const { return m_action.terraforms.empty() ? NO_TERRAIN : (TerrainTypes)m_action.terraforms[0]->id; }
	int grantAmountCount() const { return m_action.grant != NULL ? m_action.grant->amountCount() : 0; }

	// The TRIGGER half -- which outcome, its odds, its gates. Typed CONDITION trees evaluated by the ONE evaluator
	// (cascadeEvalCondition), never a BoolExpr round-trip (mission-outcome-system.md).
	OutcomeTypes m_eType;
	const IntExpr* m_iChance;
	int m_iChancePerPop;
	const CvCondition* m_pPlotCondition;
	const CvCondition* m_pUnitCondition;
	CvProperties m_Properties;
	CvString m_szPythonCallback;
	// The ACTION half -- the one action object every plane holds, parsed by the one verb parser (json §1).
	CvTriggerAction m_action;
};

#endif