#pragma once

#ifndef CyPlayer_h
#define CyPlayer_h

//
// Python wrapper class for CvPlayer
//

#include "CyUnit.h"
#include "CyCity.h"
#include "CyArea.h"
#include "CySelectionGroup.h"
#include "CyPlot.h"
#include "Engine/CvPlayer.h"

class CyPlayer
{
public:
	CyPlayer();
	explicit CyPlayer(CvPlayer* pPlayer); // Call from C++

	//const CvPlayer* getPlayer() const { return m_pPlayer; } // Call from C++

	void changeLeader(int /*LeaderHeadTypes*/ eNewLeader);
	void changeCiv(int /*CivilizationTypes*/ eNewCiv);
	void setIsRebel(bool bNewValue);
	bool isRebel() const;

	int getStabilityIndex() const;
	void changeStabilityIndex(int iChange);
	int getStabilityIndexAverage() const;
	void updateStabilityIndexAverage();

	bool isDoNotBotherStatus(int /*PlayerTypes*/ playerID) const;

	int startingPlotRange() const;
	bool startingPlotWithinRange(const CyPlot* pPlot, int /*PlayerTypes*/ ePlayer, int iRange, int iPass);

	CyCity* initCity(int x, int y);
	void acquireCity(CyCity* pCity, bool bConquest, bool bTrade);
	void killCities();

	std::wstring getNewCityName() const;

	CyUnit* createUnit(int /*UnitTypes*/ iIndex, int iX, int iY, UnitAITypes eUnitAI, DirectionTypes eFacingDirection);

	void killUnits();
	bool hasTrait(int /*TraitTypes*/ iIndex) const;
	bool isHuman() const;
	bool isHumanDisabled() const;
	bool isNPC() const;
	std::wstring getName() const;

	void setName(std::wstring szNewValue);

	std::wstring getNameKey() const;
	std::wstring getCivilizationDescription(int iForm) const;

	void setCivName(const std::wstring szNewDesc, const std::wstring szNewShort, const std::wstring szNewAdj);

	std::wstring getCivilizationDescriptionKey() const;
	std::wstring getCivilizationShortDescription(int iForm) const;
	std::wstring getCivilizationShortDescriptionKey() const;
	std::wstring getCivilizationAdjective(int iForm) const;
	std::wstring getCivilizationAdjectiveKey() const;
	std::wstring getFlagDecal() const;
	bool isWhiteFlag() const;
	std::wstring getStateReligionKey() const;
	int /*ArtStyleTypes*/ getArtStyleType() const;

	int countNumCoastalCities() const;

	int countNumBuildings(int /*BuildingTypes*/ eBuilding) const;
	bool hasBuilding(int /*BuildingTypes*/ eBuilding) const;

	bool canContact(int /*PlayerTypes*/ ePlayer) const;
	void contact(int /*PlayerTypes*/ ePlayer);
	bool canTradeWith(int /*PlayerTypes*/ eWhoTo) const;
	bool canTradeItem(int /*PlayerTypes*/ eWhoTo, TradeData item, bool bTestDenial) const;
	DenialTypes getTradeDenial(int /*PlayerTypes*/ eWhoTo, TradeData item) const;
	bool canTradeNetworkWith(int /*PlayerTypes*/ iPlayer) const;
	int getNumAvailableBonuses(int /*BonusTypes*/ eBonus) const;
	int getNumTradeableBonuses(int /*BonusTypes*/ eBonus) const;
	bool hasBonus(int /*BonusTypes*/ eBonus) const;

	bool hasHeritage(int iType) const;

	bool isTurnActive() const;

	void receiveGoody(const CyPlot* pPlot, int /*GoodyTypes*/ eGoody, const CyUnit* pUnit);
	bool canFound(int iX, int iY) const;
	void found(int iX, int iY);

	bool canCreate(int /*ProjectTypes*/ eProject, bool bContinue, bool bTestVisible) const;
	int getUnitProductionNeeded(int /*UnitTypes*/ iIndex) const;
	int getBuildingProductionNeeded(int /*BuildingTypes*/ iIndex) const;
	int getProjectProductionNeeded(int /*ProjectTypes*/ iIndex) const;

	int /*RouteTypes*/ getBestRoute(const CyPlot* pPlot) const;

	///<summary>The empire's yield eYield (CvPlayer::calculateTotalYield).</summary>
	int64_t calculateTotalYield(int /*YieldTypes*/ eYield) const;

	int calculateTotalCityHappiness() const;
	int calculateTotalCityUnhappiness() const;

	int64_t getFinalUnitUpkeep() const;
	int calculateUnitSupply() const;
	int64_t calculatePreInflatedCosts() const;
	int64_t getFinalExpense() const;

	int calculateGoldRate() const;
	int calculateResearchRate(int /*TechTypes*/ eTech) const;
	int calculateResearchModifier(int /*TechTypes*/ eTech) const;
	int calculateBaseNetResearch() const;
	int /* TechTypes */ getCurrentResearch() const;
	bool isCurrentResearchRepeat() const;
	int getResearchTurnsLeft(int /*TechTypes*/ eTech, bool bOverflow) const;

	bool isCivic(int /*CivicTypes*/ eCivic) const;
	bool canDoCivics(int /*CivicTypes*/ eCivic) const;
	bool canRevolution() const;

	bool canConvert(int /*ReligionTypes*/ iIndex) const;
	void convert(int /*ReligionTypes*/ iIndex);
	bool hasHolyCity(int /*ReligionTypes*/ eReligion) const;
	int countHolyCities() const;

	int getCivicAnarchyLength(const python::list& /*CivicTypes*/ lNewCivics) const;
	int getReligionAnarchyLength() const;


	int unitsRequiredForGoldenAge() const;
	int greatPeopleThresholdMilitary() const;
	int greatPeopleThresholdNonMilitary() const;
	int getGreatGeneralsThresholdModifier() const;

	CyPlot* getStartingPlot() const;
	void setStartingPlot(const CyPlot* pPlot, bool bUpdateStartDist);
	int getTotalPopulation() const;
	int64_t getRealPopulation() const;

	int getTotalLand() const;

	int64_t getGold() const;
	void setGold(int64_t iNewValue);
	void changeGold(int64_t iChange);
	int getGoldPerTurn() const;

	int getAdvancedStartPoints() const;
	int getAdvancedStartUnitCost(int /*UnitTypes*/ eUnit, bool bAdd, const CyPlot* pPlot) const;
	int getAdvancedStartCityCost(bool bAdd, const CyPlot* pPlot) const;
	int getAdvancedStartPopCost(bool bAdd, const CyCity* pCity) const;
	int getAdvancedStartCultureCost(bool bAdd, const CyCity* pCity) const;
	int getAdvancedStartBuildingCost(int /*BuildingTypes*/ eBuilding, bool bAdd, const CyCity* pCity) const;
	int getAdvancedStartImprovementCost(int /*ImprovementTypes*/ eImprovement, bool bAdd, const CyPlot* pPlot) const;
	int getAdvancedStartRouteCost(int /*RouteTypes*/ eRoute, bool bAdd, const CyPlot* pPlot) const;
	int getAdvancedStartTechCost(int /*TechTypes*/ eTech, bool bAdd) const;
	int getAdvancedStartVisibilityCost(const CyPlot* pPlot) const;

	int getEspionageSpending(int /*PlayerTypes*/ ePlayer) const;
	///<summary>The espionage points this player puts against all the teams it has met in a turn
	/// (CvPlayer::getTotalEspionageSpending).</summary>
	int getTotalEspionageSpending() const;
	///<summary>Whether this player can field eMission at all (CvPlayer::isEspionageMissionAvailable).</summary>
	bool isEspionageMissionAvailable(int /*EspionageMissionTypes*/ eMission) const;
	///<summary>Whether iObserver may see this player's espionage (CvPlayer::isEspionageVisibleTo).</summary>
	bool isEspionageVisibleTo(int /*PlayerTypes*/ iObserver) const;
	bool canDoEspionageMission(int /*EspionageMissionTypes*/ eMission, int /*PlayerTypes*/ eTargetPlayer, const CyPlot* pPlot, int iExtraData) const;
	int getEspionageMissionCost(int /*EspionageMissionTypes*/ eMission, int /*PlayerTypes*/ eTargetPlayer, const CyPlot* pPlot, int iExtraData) const;

	int getEspionageSpendingWeightAgainstTeam(int /*TeamTypes*/ eIndex) const;
	void setEspionageSpendingWeightAgainstTeam(int /*TeamTypes*/ eIndex, int iValue);
	void changeEspionageSpendingWeightAgainstTeam(int /*TeamTypes*/ eIndex, int iChange);

	///<summary>The turns a player status (PlayerStatus) has left; 0 when it is not held.</summary>
	int getStatus(int /*PlayerStatus*/ eStatus) const;
	///<summary>Whether a player status (PlayerStatus) is held.</summary>
	bool hasStatus(int /*PlayerStatus*/ eStatus) const;
	///<summary>Changes a player status's turns through the store's write path (a cooldown; golden age and anarchy
	/// change through their own verbs, which run their start and end effects).</summary>
	void changeStatus(int /*PlayerStatus*/ eStatus, int iChange);
	int getGoldenAgeLength() const;
	void changeGoldenAgeTurns(int iChange);
	void changeNumUnitGoldenAges(int iChange);
	void changeAnarchyTurns(int iChange);
	void changeGreatGeneralsThresholdModifier(int iChange);


	int getBestUnitType(int /*UnitAITypes*/ eUnitAI) const;

	bool isNonStateReligionCommerce() const;

	int getRevIdxDistanceModifier() const;

	bool canFoundReligion() const;

	bool hasIdleCity() const;

	void setForcedCityCycle(const bool bNewValue);

	int getNumMilitaryUnits() const;

	int getOverflowResearch() const;

	int64_t getTreasuryUpkeep() const;
	int64_t getCorporateMaintenance() const;
	int getTotalMaintenance() const;

	int getExtraHealth() const;
	void changeExtraHealth(int iChange);

	int getExtraHappiness() const;
	void changeExtraHappiness(int iChange);

	int getWarWearinessPercentAnger() const;
	int getTradeRoutes() const;

	bool isStateReligion() const;
	int getStateReligionUnitProductionModifier() const;
	void changeStateReligionUnitProductionModifier(int iChange);
	int getStateReligionBuildingProductionModifier() const;
	void changeStateReligionBuildingProductionModifier(int iChange);
	CyCity* getCapitalCity() const;
	int getCitiesLost() const;

	///<summary>The empire's worth (CvPlayer::getAssets).</summary>
	int64_t getAssets() const;
	///<summary>The empire's military might (CvPlayer::getPower).</summary>
	int64_t getPower() const;
	///<summary>This player's power against iOther's as text with iDecimals decimals; empty when iOther has none.</summary>
	std::wstring getPowerRatioText(int /*PlayerTypes*/ iOther, int iDecimals) const;
	///<summary>This player's power against iObserver's (PowerStanding), judged by the observer's two ratios.</summary>
	int getPowerStanding(int /*PlayerTypes*/ iObserver, float fStrongerRatio, float fWeakerRatio) const;
	///<summary>Whether iObserver may see this player's demographics (CvPlayer::isDemographicsVisibleTo).</summary>
	bool isDemographicsVisibleTo(int /*PlayerTypes*/ iObserver) const;
	///<summary>Whether iObserver may see what this player researches (CvPlayer::isResearchVisibleTo).</summary>
	bool isResearchVisibleTo(int /*PlayerTypes*/ iObserver) const;
	///<summary>How many of this player's cities iObserver knows of (CvPlayer::getCitiesKnownTo).</summary>
	int getCitiesKnownTo(int /*PlayerTypes*/ iObserver) const;
	///<summary>Whether iObserver knows this player's city count exactly (CvPlayer::isCityCountExactFor).</summary>
	bool isCityCountExactFor(int /*PlayerTypes*/ iObserver) const;
	///<summary>Whether this AI would refuse iAsker a war for having its hands full with war already.</summary>
	bool isTooBusyForWarRequestFrom(int /*PlayerTypes*/ iAsker) const;
	///<summary>How much this player's score moved (CvPlayer::getScoreChange).</summary>
	int64_t getScoreChange(bool bIncludeCurrentTurn) const;
	///<summary>The demographics table as rows of (DemographicKind, value, best rival, rival average, worst rival,
	/// rank), the measures as display text.</summary>
	python::list getDemographicsRows() const;
	///<summary>Whether iObserver knows of this player (CvPlayer::isKnownTo).</summary>
	bool isKnownTo(int /*PlayerTypes*/ iObserver) const;
	///<summary>The wonders list iKind (WonderListKind) as this player may see it (getWonderRows), as rows of (type,
	/// under construction, has a year, year, builder or -1, city owner, city id or -1, can zoom to the city).</summary>
	python::list getWonderRows(int /*WonderListKind*/ iKind) const;
	///<summary>The Statistics tab's unit rows (getUnitStatistics), as (unit, current, built, killed, lost).</summary>
	python::list getUnitStatistics() const;
	///<summary>The Statistics tab's building rows (getBuildingStatistics), as (building, times built).</summary>
	python::list getBuildingStatistics() const;
	///<summary>The Statistics tab's improvement rows (getImprovementCounts), as (improvement, count).</summary>
	python::list getImprovementCounts() const;
	///<summary>How many religions this player founded.</summary>
	int getNumReligionsFounded() const;
	int getPopScore() const;
	int getLandScore() const;

	int getSevoWondersScore(int mode) const;
	int getWondersScore() const;
	int getTechScore() const;
	bool isMinorCiv() const;
	bool isAlive() const;
	bool isEverAlive() const;
	bool isFoundedFirstCity() const;

	void setFoundedFirstCity(bool bNewValue);
	void setAlive(bool bNewValue, bool bActivateTurn);

	bool isStrike() const;

	int getID() const;
	int /* HandicapTypes */ getHandicapType() const;
	int /* CivilizationTypes */ getCivilizationType() const;
	int /*LeaderHeadTypes*/ getLeaderType() const;
	int /*LeaderHeadTypes*/ getPersonalityType() const;
	void setPersonalityType(int /*LeaderHeadTypes*/ eNewValue);
	int /*ErasTypes*/ getCurrentEra() const;
	void setCurrentEra(int /*EraTypes*/ iNewValue);

	int /*ReligonTypes*/ getStateReligion() const;
	void setLastStateReligion(int /*ReligionTypes*/ iNewReligion);

	int getTeam() const;

	int /*PlayerColorTypes*/ getPlayerColor() const;
	int getPlayerTextColorR() const;
	int getPlayerTextColorG() const;
	int getPlayerTextColorB() const;
	int getPlayerTextColorA() const;

	int getCommercePercent(int /*CommerceTypes*/ eIndex) const;
	void changeCommercePercent(CommerceTypes eIndex, int iChange);

	bool isCommerceFlexible(int /*CommerceTypes*/ eIndex) const;

	bool isFeatAccomplished(int /*FeatTypes*/ eIndex) const;
	void setFeatAccomplished(int /*FeatTypes*/ eIndex, bool bNewValue);
	bool isOption(int /*PlayerOptionTypes*/ eIndex) const;
	void setOption(int /*PlayerOptionTypes*/ eIndex, bool bNewValue);
	int getVotes(int /*VoteTypes*/ eVote, int /*VoteSourceTypes*/ eVoteSource) const;
	///<summary>The team this player is forecast to vote for in iVote at iVoteSource, or -1 when it is counted for
	/// no one (CvPlayerAI::AI_forecastTeamVote).</summary>
	int getForecastTeamVote(int /*VoteTypes*/ iVote, int /*VoteSourceTypes*/ iVoteSource) const;
	bool isFullMember(int /*VoteSourceTypes*/ eVoteSource) const;
	bool isVotingMember(int /*VoteSourceTypes*/ eVoteSource) const;
	bool isPlayable() const;
	int getBonusExport(int /*BonusTypes*/ iIndex) const;
	int getBonusImport(int /*BonusTypes*/ iIndex) const;

	int getImprovementCount(int /*ImprovementTypes*/ iIndex) const;

	int getExtraBuildingHappiness(int /*BuildingTypes*/ iIndex) const;
	int getExtraBuildingHealth(int /*BuildingTypes*/ iIndex) const;

	int getUnitCount(int /*UnitTypes*/ eIndex) const;
	///<summary>How many times the event has happened to the player (CvPlayer::getEventOccurrences).</summary>
	int getEventOccurrences(int /*EventTypes*/ eEvent) const;
	bool isUnitMaxedOut(int /*UnitTypes*/ eIndex, int iExtra) const;
	int getUnitMaking(int /*UnitTypes*/ eIndex) const;
	int getUnitCountPlusMaking(int /*UnitTypes*/ eIndex) const;

	int getBuildingCount(int /*BuildingTypes*/ iIndex) const;
	bool isBuildingMaxedOut(int /*BuildingTypes*/ iIndex, int iExtra) const;
	int getBuildingCountPlusMaking(int /*BuildingTypes*/ iIndex) const;
	bool canHurry(int /*HurryTypes*/ eIndex) const;

	int getHasReligionCount(int /*ReligionTypes*/ eIndex) const;
	int getHasCorporationCount(int /*CorporationTypes*/ eIndex) const;

	bool isResearchingTech(int /*TechTypes*/ iIndex) const;
	int /*CivicTypes*/ getCivics(int /*CivicOptionTypes*/ iIndex) const;
	int getSingleCivicUpkeep(int /*CivicTypes*/ eCivic, bool bIgnoreAnarchy) const;
	int getCivicUpkeep(bool bIgnoreAnarchy) const;
	void setCivics(int /*CivicOptionTypes*/ eIndex, int /*CivicTypes*/ eNewValue);

	int getCombatExperience() const;
	void changeCombatExperience(int iChange);
	void setCombatExperience(int iExperience);

	int getQueuePosition(int /*TechTypes*/ eTech) const;
	void clearResearchQueue();
	bool pushResearch(int /*TechTypes*/ iIndex, bool bClear);
	int getLengthResearchQueue() const;

	void addCityName(const std::wstring szName);
	int getNumCityNames() const;
	std::wstring getCityName(int iIndex) const;

	python::list cities() const;
	python::tuple firstCity(bool bRev) const; // returns tuple of (CyCity, iterOut)
	python::tuple nextCity(int iterIn, bool bRev) const; // returns tuple of (CyCity, iterOut)
	int getNumCities() const;
	CyCity* getCity(int iID) const;

	///<summary>The ids of the cities this empire holds, for a caller that walks them by id.</summary>
	// A sibling of cities() rather than a replacement: that one hands back HANDLES, which is what a caller
	// wanting to ask a city something should take. This answers the callers that only ever needed the id --
	// an address to key their own table on, or to compare against an id an event payload handed them.
	python::list getCityIds() const;

	// The EMPIRE-LEVEL buildings this player HOLDS -- the identity.empireLevel class, held once by the player
	// and never present in any city (docs/specs/enabler.md §2 (empire-level buildings)). That is precisely why no city screen can
	// show them: there is no city holding one to list it, so a player otherwise has no way to see what they own.
	// ⚑ It hands back the LIST, not a per-id test, so a consumer never sweeps the building registry to find the
	// handful held ([patterns.md]: a whole-registry loop is the defect, never a faster per-id getter).
	// ⚠ HELD is not ACTIVE: the class dorms on its own requires.operate like any other building, so the
	// companion answers whether a held one is actually doing anything. A list without it would say you own a
	// thing while saying nothing about whether it works.
	python::list getEmpireBuildings() const;
	bool isEmpireBuildingActive(int iBuilding) const;

	// ---- THE EMPIRE-SCOPE GROUP READS ----
	// The empire half of the game-object read role ([patterns.md] § THE TWO READ ROLES): what this player HAS
	// right now, per channel, rolled up over the scope chain the empire sits under.
	// ⛔ SCOPE IS THE RECEIVER, NEVER AN ARGUMENT (docs/architecture/patterns.md §THE PYTHON READ BOUNDARY (accessor homing)). The city half of each group below is
	// the identically-named read on CyCity; which one a call site means is decided by WHAT IT ASKED, so neither
	// carries a scope selector and neither can be handed the wrong one.
	// The grammar is the surface's, unchanged: one read per GROUP, the group's own enum indexes the RESULT, the
	// whole group crosses in one call, and every AMOUNT is x100 native while a PERCENT is not scaled
	// (docs/specs/curators/fixed-point-and-scales.md §1 (the x100 fixed-point model)) -- so a reader divides at its own point of use and no read here reduces.
	///<summary>One finance advisor panel (FinancePart) as rows of (role, term, label, value): the engine's
	/// breakdown of the empire's commerce, gold income or expenses.</summary>
	python::list getFinanceRows(int iPart) const;
	python::list getYields() const;
	python::list getCommerces() const;
	python::list getWellbeing() const;
	python::list getDefenseKinds() const;
	python::list getMaintenanceKinds() const;
	python::list getBuildRateKinds() const;
	python::list getCombatKinds() const;
	python::list getExperienceKinds() const;
	python::list getRevolutionKinds() const;
	python::list getTradeRouteKinds() const;
	python::list getScalars() const;
	// The groups only the EMPIRE carries -- no city half exists, so there is no CyCity twin to confuse them with.
	python::list getUpkeepKinds() const;
	python::list getCostKinds() const;
	python::list getStateReligionKinds() const;
	python::list getDiplomacyKinds() const;
	python::list getDurationKinds() const;
	python::list getAirKinds() const;
	python::list getCaptureKinds() const;
	python::list getCargoKinds() const;

	python::list units() const;
	python::tuple firstUnit(bool bRev) const; // returns tuple of (CyUnit, iterOut)
	python::tuple nextUnit(int iterIn, bool bRev) const; // returns tuple of (CyUnit, iterOut)
	int getNumUnits() const;
	CyUnit* getUnit(int iID) const;

	python::list groups() const;
	int getNumSelectionGroups() const;


	void AI_updateFoundValues(bool bStartingLoc);
	bool AI_isFinancialTrouble() const;
	bool AI_demandRebukedWar(int /*PlayerTypes*/ ePlayer);
	AttitudeTypes AI_getAttitude(int /*PlayerTypes*/ ePlayer) const;
	int AI_unitValue(int /*UnitTypes*/ eUnit, int /*UnitAITypes*/ eUnitAI, const CyArea* pArea) const;
	int AI_civicValue(int /*CivicTypes*/ eCivic) const;
	int AI_totalUnitAIs(int /*UnitAITypes*/ eUnitAI) const;
	int AI_totalAreaUnitAIs(const CyArea* pArea, int /*UnitAITypes*/ eUnitAI) const;
	int AI_getNumAIUnits(int /*UnitAITypes*/ eIndex) const;
	int AI_getAttitudeExtra(int /*PlayerTypes*/ eIndex) const;
	void AI_setAttitudeExtra(int /*PlayerTypes*/ eIndex, int iNewValue);
	void AI_changeAttitudeExtra(int /*PlayerTypes*/ eIndex, int iChange);
	int AI_getMemoryCount(int /*PlayerTypes*/ eIndex1, int /*MemoryTypes*/ eIndex2) const;
	void AI_changeMemoryCount(int /*PlayerTypes*/ eIndex1, int /*MemoryTypes*/ eIndex2, int iChange);

	bool AI_isWillingToTalk(int /*PlayerTypes*/ ePlayer) const;

	///<summary>The measure iKind (PlayerHistoryKind) recorded for each turn from iFirstTurn to iLastTurn, in turn
	/// order (CvPlayer::getHistory); empty for an unknown kind.</summary>
	python::list getHistory(int /*PlayerHistoryKind*/ iKind, int iFirstTurn, int iLastTurn) const;

	std::string getScriptData() const;
	void setScriptData(std::string szNewValue);

	int AI_maxGoldTrade(int iPlayer) const;
	int AI_maxGoldPerTurnTrade(int iPlayer) const;

	bool canSplitEmpire() const;
	bool canSplitArea(int iAreaId) const;
	bool assimilatePlayer(int iPlayer);

	bool canHaveTradeRoutesWith(int iPlayer) const;

	void forcePeace(int iPlayer);

	void addReminder(int iGameTurn, std::wstring szMessage) const;

	void setColor(int /*PlayerColorTypes*/ iColor);
	void setHandicap(int iNewVal, bool bAverageGameHandicap);

	void setModderOption(int /*ModderOptionTypes*/ eIndex, int iNewValue);

	void doRevolution(const python::list& /*CivicTypes*/ lNewCivics, bool bForce);

	bool isAutomatedCanBuild(int /*BuildTypes*/ eIndex) const;
	void setAutomatedCanBuild(int /*BuildTypes*/ eIndex, bool bNewValue);

	///<summary>The player's national culture (CvPlayer::getCulture).</summary>
	int64_t getCulture() const;

	bool getBuildingListFilterActive(int /*BuildingFilterTypes*/ eFilter);
	void setBuildingListFilterActive(int /*BuildingFilterTypes*/ eFilter, bool bActive);
	int /*BuildingGroupingTypes*/ getBuildingListGrouping();
	void setBuildingListGrouping(int /*BuildingGroupingTypes*/ eGrouping);
	int /*BuildingSortTypes*/ getBuildingListSorting();
	void setBuildingListSorting(int /*BuildingSortTypes*/ eSorting);
	int getBuildingListGroupNum();
	int getBuildingListNumInGroup(int iGroup);
	int /*BuildingTypes*/ getBuildingListType(int iGroup, int iPos);

	bool getUnitListFilterActive(int /*UnitFilterTypes*/ eFilter);
	void setUnitListFilterActive(int /*UnitFilterTypes*/ eFilter, bool bActive);
	int /*UnitGroupingTypes*/ getUnitListGrouping();
	void setUnitListGrouping(int /*UnitGroupingTypes*/ eGrouping);
	int /*UnitSortTypes*/ getUnitListSorting();
	void setUnitListSorting(int /*UnitSortTypes*/ eSorting);
	int getUnitListGroupNum();
	int getUnitListNumInGroup(int iGroup);
	int /*UnitTypes*/ getUnitListType(int iGroup, int iPos);
	void makeNukesValid(bool bValid);

	// AIAndy: Build Lists
	int getBLNumLists();
	int getBLIndexByID(int iID);
	int getBLID(int index);
	std::wstring getBLListName(int index);
	int getBLListLength(int index);
	const OrderData* getBLOrder(int index, int iQIndex) const;
	void writeBLToFile();
	int getBLCurrentList();
	void addBLList();
	void renameBLList(int iID);
	void removeBLList(int iID);

	//	==== moved off the flat state class: these are the PLAYER's own data ====
	int getGreatPeopleThresholdNonMilitary() const;
	int getColorPrimary() const;

private:
	CvPlayer* m_pPlayer;
};

#endif	// CyPlayer_h
