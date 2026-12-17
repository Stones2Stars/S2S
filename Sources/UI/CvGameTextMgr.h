#pragma once

//  $Header:
//------------------------------------------------------------------------------------------------
//
//  FILE:    CvGameTextMgr.h
//
//  AUTHOR:  Jesse Smith  --  10/2004
//
//  PURPOSE: Group of functions to manage CIV Game Text
//
//------------------------------------------------------------------------------------------------
//  Copyright (c) 2004 Firaxis Games, Inc. All rights reserved.
//------------------------------------------------------------------------------------------------
#ifndef CIV4_GAME_TEXT_MGR_H
#define CIV4_GAME_TEXT_MGR_H

#pragma warning( disable: 4251 )	// needs to have dll-interface to be used by clients of class

#include "Infos/CvEdges.h"   // EnEdgeBucket -- the gate axis appendEntryLinesFiltered narrows on
#include "Engine/CvCityBreakdown.h"

#define ENABLE_ROLES_HOVER

///<summary>One line of a city breakdown as a table shows it: the line's role, its label and its value with the
/// icon, formatted by the same renderer as the hover.</summary>
struct CityBreakdownRow
{
	CityBreakdownRole role;
	CvWString label;
	CvWString value;
};

///<summary>A run of sources (CityBreakdownRun) in a breakdown's text lines: the first line it occupies, how many,
/// and the one line that stands for all of them ("+47.5 Buildings (98)") when a display cannot fit them.</summary>
struct CityBreakdownTextRun
{
	size_t firstLine;
	size_t lineCount;
	CvWString summary;
};

class CounterSet;
class CvCity;
class CvDeal;
class CvInfo;
class CvClassificationBlock;   // appendClassificationLines renders an entity's §8/§9 block keys
class CvCondition;             // buildRequiresClauses renders one requires tree, clause by clause
class CvGrants;                // appendGrantLines renders an action's grant as well as an entity's
class CvTriggerAction;         // appendEventActionLines renders an event's action
class CvPlot;
struct CvCascadeEvalCtx;
class CvPopupInfo;
class CvPlayer;

//
// Class:		CvGameTextMgr
// Purpose:		Manages Game Text...
class CvGameTextMgr
{
	friend class CvGlobals;
	CounterSet* inspectUnitCombatCounters;
public:
	// singleton accessor
	DllExport static CvGameTextMgr& GetInstance();

	CvGameTextMgr();
	virtual ~CvGameTextMgr();

	DllExport void Initialize();
	DllExport void DeInitialize();
	DllExport void Reset();

	int getCurrentLanguage() const;

	DllExport void setTimeStr(CvWString& szString, int iGameTurn, bool bSave);
	void setYearStrAC(CvWString& szString, int iyear, bool bSave);
	void setYearStr(CvWString& szString, int iGameTurn, bool bSave, CalendarTypes eCalendar, int iStartYear, GameSpeedTypes eSpeed);
	void setDateStr(CvWString& szString, int iGameTurn, bool bSave, CalendarTypes eCalendar, int iStartYear, GameSpeedTypes eSpeed);
	void setInterfaceTime(CvWString& szString, PlayerTypes ePlayer);
	void setOOSSeeds(CvWString& szString, PlayerTypes ePlayer);
	void setNetStats(CvWString& szString, PlayerTypes ePlayer);
	DllExport void setMinimizePopupHelp(CvWString& szString, const CvPopupInfo & info);

	void setUnitHelp(CvWStringBuffer &szString, const CvUnit* pUnit, bool bOneLine = false, bool bShort = false, bool bdarkColor = false);
	///<summary>The plot's unit list -- what stands here. A lone unit, and every unit when bOneLine asks for one line
	/// each (the off-screen indicator label), renders through the unit instance help. A stack shows the unit the plot
	/// draws through it and the rest as one line per owner and unit type.</summary>
	void setPlotListHelp(CvWStringBuffer &szString, CvPlot* pPlot, bool bOneLine, bool bShort);
	bool setCombatPlotHelp(CvWStringBuffer &szString, CvPlot* pPlot, bool bAssassinate = false);
	bool setMinimalCombatPlotHelp(CvWStringBuffer& szString, CvPlot* pPlot, bool bAssassinate = false);
	bool setAssassinatePlotHelp(CvWStringBuffer& szString, CvPlot* pPlot, CvUnit* pAttacker, CvUnit* pDefender);
	///<summary>The plot hover: the tile as the active player sees it -- what it is and yields, its resource,
	/// improvement and route, who works it, whose it is, and its build progress. bBreakdown also decomposes each
	/// yield into its stored segments; it is off by default because that census is a diagnostic read, and in an
	/// ordinary map hover it buries the number a player came for.</summary>
	void setPlotHelp(CvWStringBuffer &szString, CvPlot* pPlot, bool bBreakdown = false);
	// WHO holds a plot and who is taking it: the current owner, then every player's culture SHARE on it,
	// strongest first, then the cultural owner when it differs from the holder. Cultural ownership is a CONTEST,
	// so it is a per-player list and never one total ([culture-religion-research.md]).
	void appendPlotCultureLines(CvWStringBuffer& szString, const CvPlot* pPlot) const;
	void setCityBarHelp(CvWStringBuffer &szString, CvCity* pCity);
	///<summary>A new line with the city's chance to revolt this turn and its parts, when it can revolt this turn.</summary>
	void setCityRevoltHelp(CvWStringBuffer& szBuffer, const CvCity& city);
	void setScoreHelp(CvWStringBuffer &szString, PlayerTypes ePlayer);

	void parseBuildUp(CvWStringBuffer &szHelpString, PromotionLineTypes eTrait, CivilizationTypes eCivilization = NO_CIVILIZATION);
	void parseTraits(CvWStringBuffer &szHelpString, TraitTypes eTrait, bool bDawnOfMan = false, bool bEffectsOnly = false);

	DllExport void parseLeaderTraits(CvWStringBuffer &szInfoText, LeaderHeadTypes eLeader = NO_LEADER, CivilizationTypes eCivilization = NO_CIVILIZATION, bool bDawnOfMan = false, bool bCivilopediaText = false);
	DllExport void parseLeaderShortTraits(CvWStringBuffer &szInfoText, LeaderHeadTypes eLeader);
	DllExport void parseCivInfos(CvWStringBuffer &szHelpString, CivilizationTypes eCivilization, bool bDawnOfMan = false, bool bLinks = true);

	void parseSpecialistHelp(CvWStringBuffer &szHelpString, SpecialistTypes eSpecialist, CvCity* pCity, bool bCivilopediaText = false);
	void parseSpecialistHelpActual(CvWStringBuffer &szHelpString, SpecialistTypes eSpecialist, CvCity* pCity, bool bCivilopediaText = false, int iChange = 0);
	void parseFreeSpecialistHelp(CvWStringBuffer &szHelpString, const CvCity& kCity);
	void parsePromotionHelp(CvWStringBuffer &szBuffer, PromotionTypes ePromotion, const wchar_t* pcNewline = NEWLINE);
	void parsePromotionHelpInternal(CvWStringBuffer &szBuffer, PromotionTypes ePromotion, const wchar_t* pcNewline, bool bAccrueLines);
	void parseCivicInfo(CvWStringBuffer &szBuffer, CivicTypes eCivic, bool bCivilopediaText = false, bool bPlayerContext = false, bool bSkipName = false);
	void parsePlayerTraits(CvWStringBuffer &szBuffer, PlayerTypes ePlayer);
	void parsePlayerHasFixedBorders(CvWStringBuffer &szBuffer, PlayerTypes eThisPlayer);
	void parseLeaderHeadHelp(CvWStringBuffer &szBuffer, PlayerTypes eThisPlayer, PlayerTypes eOtherPlayer);
	void parseGreatGeneralHelp(CvWStringBuffer &szBuffer, CvPlayer& kPlayer);
	void appendTechResearchProgress(CvWStringBuffer& szBuffer, TechTypes eTech);
	void setTechHelp(CvWStringBuffer &szBuffer, TechTypes eTech, bool bCivilopediaText = false, bool bPlayerContext = false, bool bStrategyText = false, bool bTreeInfo = true, TechTypes eFromTech = NO_TECH);
	void setBasicUnitHelp(CvWStringBuffer &szBuffer, UnitTypes eUnit, bool bCivilopediaText = false);
	void setBasicUnitHelpWithCity(CvWStringBuffer &szBuffer, UnitTypes eUnit, bool bCivilopediaText = false, CvCity* pCity = NULL, bool bConscript = false, bool bTBUnitView1 = false, bool bTBUnitView2 = false, bool bTBUnitView3 = false);
	void setUnitExperienceHelp(CvWStringBuffer &szBuffer, CvWString szStart, UnitTypes eUnit, CvCity* pCity, bool bConscript = false);
	void setUnitHelp(CvWStringBuffer &szBuffer, UnitTypes eUnit, bool bCivilopediaText = false, bool bStrategyText = false, bool bTechChooserText = false, CvCity* pCity = NULL);
	void appendBuildingOperatingState(CvWStringBuffer& szBuffer, const BuildingTypes eBuilding, const CvCity* pCity);
	void setBuildingHelp(
		CvWStringBuffer &szBuffer, const BuildingTypes eBuilding, const bool bActual, CvCity* pCity = NULL,
		const bool bCivilopediaText = false, const bool bStrategyText = false, const bool bTechChooserText = false
	);
	void setHeritageHelp(CvWStringBuffer &szBuffer, const HeritageTypes eType, CvCity* pCity = NULL, const bool bCivilopediaText = false, const bool bStrategyText = false, const bool bTechChooserText = false);
	void setBuildingActualEffects(CvWStringBuffer &szBuffer, const CvWString& szStart, BuildingTypes eBuilding, const CvCity* pCity, bool bNewLine = true);

	void setProjectHelp(CvWStringBuffer &szBuffer, ProjectTypes eProject, bool bCivilopediaText = false, CvCity* pCity = NULL);
	void setProcessHelp(CvWStringBuffer &szBuffer, ProcessTypes eProcess);
	void setYieldChangeHelp(CvWStringBuffer &szBuffer, const CvWString& szStart, const CvWString& szSpace, const CvWString& szEnd, const int* piYieldChange, bool bPercent = false, bool bNewLine = true);
	void listCommerceChange(CvWStringBuffer &szBuffer, const CvWString& szStart, const CvWString& szEnd, const int* aList, bool bPercent = false);
	void setYieldPerPopChangeHelp(CvWStringBuffer &szBuffer, const CvWString& szStart, const CvWString& szSpace, const CvWString& szEnd, const int* piYieldChange, bool bPercent = false, bool bNewLine = true);
	void setCommerceTimes100ChangeHelp(CvWStringBuffer &szBuffer, const CvWString& szStart, const CvWString& szSpace, const CvWString& szEnd, const int* piCommerceChange, bool bNewLine = false, bool bStarted = false);
	bool setResumableYieldChangeHelp(CvWStringBuffer &szBuffer, const CvWString& szStart, const CvWString& szSpace, const CvWString& szEnd, const int* piYieldChange, bool bPercent = false, bool bNewLine = true, bool bStarted = false, bool bPerPop = false);
	bool setResumableCommerceTimes100ChangeHelp(CvWStringBuffer &szBuffer, const CvWString& szStart, const CvWString& szSpace, const CvWString& szEnd, const int* piCommerceChange, bool bNewLine, bool bStarted = false);
	bool setResumableGoodBadChangeHelp(CvWStringBuffer &szBuffer, const CvWString& szStart, const CvWString& szSpace, const CvWString& szEnd, int iGood, int iGoodSymbol, int iBad, int iBadSymbol, bool bPercent = false, bool bNewLine = false, bool bStarted = false);
	bool setResumableValueChangeHelp(CvWStringBuffer &szBuffer, const CvWString& szStart, const CvWString& szSpace, const CvWString& szEnd, int iValue, int iSymbol, bool bPercent = false, bool bNewLine = false, bool bStarted = false);
	bool setResumableValueTimes100ChangeHelp(CvWStringBuffer &szBuffer, const CvWString& szStart, const CvWString& szSpace, const CvWString& szEnd, int iValue, int iSymbol, bool bNewLine = false, bool bStarted = false);
	void setBonusHelp(CvWStringBuffer &szBuffer, BonusTypes eBonus, bool bCivilopediaText = false);
	void setBonusTradeHelp(CvWStringBuffer &szBuffer, BonusTypes eBonus, bool bCivilopediaText, PlayerTypes eTradePlayer);
	void setReligionHelp(CvWStringBuffer &szBuffer, ReligionTypes eReligion, bool bCivilopedia = false);
	void setReligionHelpCity(CvWStringBuffer &szBuffer, ReligionTypes eReligion, CvCity *pCity, bool bCityScreen = false, bool bForceReligion = false, bool bForceState = false, bool bNoStateReligion = false);
	void setCorporationHelp(CvWStringBuffer &szBuffer, CorporationTypes eCorporation, bool bCivilopedia = false);
	void setCorporationHelpCity(CvWStringBuffer &szBuffer, CorporationTypes eCorporation, CvCity *pCity, bool bCityScreen = false, bool bForceCorporation = false);
	void setPromotionHelp(CvWStringBuffer &szBuffer, PromotionTypes ePromotion, bool bCivilopediaText = false);
	void setBuildUpHelp(CvWStringBuffer &szBuffer, PromotionLineTypes ePromotionLine);
	void setTraitHelp(CvWStringBuffer &szBuffer, TraitTypes eTrait);
	void setUnitCombatHelp(CvWStringBuffer& szBuffer, UnitCombatTypes eUnitCombat, bool bCivilopediaText = false) const;
	// COMPOSERS CONSUME RENDERED LINES, they never hand-assemble from getters (patterns.md § THE GETTER
	// SETUP category 5, the CvCombatModel::computeCombatPreview detailLines pattern). Appends one localized
	// line per compiled entry of a family -- magnitude, unit, target, scope, per-scaler and conditions all
	// rendered by the ONE renderer, so a new channel needs no composer edit at all.
	void appendEntryLines(CvWStringBuffer& szBuffer, const CvInfo& info, ModifierFamily eFamily) const;
	// The same walk, NARROWED -- because a widget often represents one slice of a family rather than the whole
	// of it, and the two ways a slice is expressed are the two filters here. TARGET: the entry's keyed
	// named-entity (domainMoves keyed by DOMAIN_*, so the per-domain widget shows only its own domain).
	// GATE: what the entry's condition NAMES, which is how a CROSS-ENTITY question is asked -- a tech carries no
	// movement family, so "which routes does this tech speed up" is the ROUTE's movement entry gated on the tech
	// ([modifier.md] par.6). Pass -1 / NO_EDGEB to disable a filter; appendEntryLines is this with both off.
	// MODFAM_NONE as the family takes every family, in compiled order.
	// bSkipPlainFlats leaves out the entries the FLAT LINE below already gathered, so the two passes partition
	// the family rather than both rendering the same deposit.
	void appendEntryLinesFiltered(CvWStringBuffer& szBuffer, const CvInfo& info, ModifierFamily eFamily,
		int iTargetFk, EnEdgeBucket eGateBucket, int iGateId, bool bSkipPlainFlats = false) const;
	///<summary>What an entity DOES over the given families: the plain flats on one line, then every other entry
	/// on its own line. The first part of appendEntityBlocks, for a composer that adds its own lines between an
	/// entity's effects and its edges and requires.</summary>
	void appendEntityEffectLines(CvWStringBuffer& szBuffer, const CvInfo& info, const ModifierFamily* aeFamilies,
		int iFamilyCount) const;
	// The PLAIN FLAT channel amounts across the given families, on ONE line ("+2<food> +1<hammer>"). Spans
	// families by design -- food, production and commerce are three families and one line -- which is why it
	// cannot live inside the per-family walk above.
	void appendFlatChannelLine(CvWStringBuffer& szBuffer, const CvInfo& info,
		const ModifierFamily* aeFamilies, int iFamilyCount) const;
	///<summary>The shared entity help: the given families' entry lines, the edge and improves lists, then the
	/// requires block. bShowAll lists every edge and improved target, as ALT does on a hover; the pedia and the
	/// tech discovery popup pass it because a page built once cannot react to a held key. pRequiresCity gives each
	/// requires clause its own met / unmet colour; without one the clauses render plain.</summary>
	void appendEntityBlocks(CvWStringBuffer& szBuffer, const CvInfo& info, const ModifierFamily* aeFamilies, int iFamilyCount,
		bool bShowAll = false, const CvCity* pRequiresCity = NULL) const;
	///<summary>One `enables`-family edge list under its heading, read forward from the info's load-built edge
	/// lists. Capped at a handful with the remainder shown as "+N more"; bShowAll lists every name.</summary>
	void appendEdgeLines(CvWStringBuffer& szBuffer, const CvInfo& info,
		EnEdgeFamily eFamily, const char* szHeadingKey, bool bShowAll) const;
	///<summary>One target's name followed by its entries whose condition mentions the gate entity. Appends
	/// nothing and answers false when the target holds no such entry.</summary>
	bool appendGatedTargetLines(CvWStringBuffer& szBuffer, const CvInfo& target, EnEdgeBucket eGateBucket, int iGateId) const;
	///<summary>What an entity changes on things that already exist: every other entity holding an entry whose
	/// condition mentions it. The candidates are its load-built related lists; bShowAll lifts the resting cap.</summary>
	void appendImprovesLines(CvWStringBuffer& szBuffer, const CvInfo& info, bool bShowAll) const;
	// The §8/§9 CLASSIFICATION renderer: an entity's authored block keys, rendered one per line through the ONE
	// name renderer. What a capability/canTrade/canWorkOn block GRANTS is not a magnitude, so it
	// has no compiled entry to hand appendEntryLines -- which is why the widget cases that ask about one were the
	// only ones with nothing to call (docs/architecture/patterns.md §DRY (single implementation): one renderer, not a builder per key).
	void appendClassificationLines(CvWStringBuffer& szBuffer, const CvClassificationBlock* pBlock) const;
	// ONE key of a block, for a widget that represents a single granted ability rather than the whole set.
	void appendClassificationKey(CvWStringBuffer& szBuffer, const CvClassificationBlock* pBlock, const char* szKey) const;
	// The §5 PROVISIONS twin of the two renderers above: what the entity's CONSIDERED ACTION hands over. A grant
	// is neither a magnitude nor a block key -- it is an entity handed to the player -- so it gets its own
	// renderer rather than being hand-listed per composer (docs/architecture/patterns.md §DRY (single implementation)). A conditioned entry
	// carries its condition, because rendering one unconditionally claims something the data does not say.
	void appendGrantLines(CvWStringBuffer& szBuffer, const CvInfo& info) const;
	///<summary>The same lists for a grant an action carries, such as an event choice's `grant`.</summary>
	void appendGrantLines(CvWStringBuffer& szBuffer, const CvGrants& grants) const;
	///<summary>A fired event's choice, as its hover shows it (WIDGET_CHOOSE_EVENT): what its action does, one line
	/// each, in the context the event fired in.</summary>
	void setEventChoiceHelp(CvWStringBuffer& szBuffer, int iRecord, int iChoice);
	///<summary>What one action does, one line per verb and value, read in the context it lands in; an event it
	/// fires follows under its own heading, to iDepth levels.</summary>
	void appendEventActionLines(CvWStringBuffer& szBuffer, const CvTriggerAction& action, const CvPlayer& player,
		const CvCity* pCity, const CvPlot* pPlot, const CvCascadeEvalCtx& ec, int iDepth) const;
	///<summary>A unit's blocks after its name. Without a live unit, the TYPE's: the price, its own strength, moves
	/// and sight on one stat line, its upkeep, its modifier lines, skills and hideAndSeek rows, the promotions it is
	/// created with, and the edge and requires blocks. With pLiveUnit, that unit's: its upkeep, then the modifier
	/// lines its type, held promotions and held combat classes author, each read off the unit, and its skills and
	/// hideAndSeek rows -- the condition line above it already states strength, moves and sight.</summary>
	void appendUnitBlocks(CvWStringBuffer& szBuffer, UnitTypes eUnit, const CvCity* pCity, const CvUnit* pLiveUnit) const;
	// WHY the enabler refuses a candidate, in one line ([enabler.md] par.6). The gate STORED the reason, so this
	// reads it rather than re-deriving it -- a second evaluation here could disagree with the verdict it claims
	// to explain (docs/architecture/patterns.md §DRY (single implementation)). Without it a greyed row says only "unavailable", which leaves the
	// player, and the AI reading the same tri-state, to guess what would unblock it.
	void appendGateReason(CvWStringBuffer& szBuffer, unsigned char eReason) const;
	// The derived PRICE, and the hammers this city has already banked into it (rendered only when non-zero).
	void appendBuildingProductionCost(CvWStringBuffer& szBuffer, BuildingTypes eBuilding, const CvCity* pCity) const;
	// The unit twin of the above -- same plane, same fallbacks, so the two entity tooltips state their price alike.
	void appendUnitProductionCost(CvWStringBuffer& szBuffer, UnitTypes eUnit, const CvCity* pCity) const;
	void setImprovementHelp(CvWStringBuffer &szBuffer, ImprovementTypes eImprovement, FeatureTypes eFeature = NO_FEATURE, bool bCivilopediaText = false);
	void setRouteHelp(CvWStringBuffer &szBuffer, RouteTypes eRoute, bool bCivilopediaText = false);
	void setTerrainHelp(CvWStringBuffer &szBuffer, TerrainTypes eTerrain, bool bCivilopediaText = false);
	void setFeatureHelp(CvWStringBuffer &szBuffer, FeatureTypes eFeature, bool bCivilopediaText = false);
	///<summary>The hover of one city number as text lines and runs (CityBreakdownTextRun), for the one hover box
	/// (docs/reference/tooltip-look.md § THE CITY NUMBERS): food, production, commerce and its channels,
	/// maintenance, happiness, health, culture, defense and great people. Culture opens with the owner's culture
	/// against the next level and the turns to reach it; a subject with no single city number shows
	/// nothing.</summary>
	void getCityHoverLines(CvCity& city, CityBreakdownSubject eSubject, std::vector<CvWString>& kTextLines,
		std::vector<CityBreakdownTextRun>& kTextRuns) const;
	///<summary>getCityHoverLines as one text, for the game's widget help.</summary>
	void setCityHoverHelp(CvWStringBuffer &szBuffer, CvCity& city, CityBreakdownSubject eSubject) const;
	///<summary>The owner's culture in the city against the next level, with the turns to reach it.</summary>
	CvWString cityCultureStandingLine(const CvCity& city) const;
	///<summary>The shared city hover: a breakdown the engine filled, laid out as heading, parts, subtotal,
	/// percents and total (docs/reference/tooltip-look.md § THE CITY NUMBERS). It formats and adds nothing.</summary>
	void appendCityBreakdown(CvWStringBuffer& szBuffer, const CvCityBreakdown& kBreakdown) const;
	///<summary>The same breakdown as table rows, one per line, for a screen that lays it out itself (the Raw
	/// Yields panel).</summary>
	void getCityBreakdownRows(const CvCityBreakdown& kBreakdown, std::vector<CityBreakdownRow>& kRows) const;
	///<summary>The same breakdown as the hover's text lines, one per line, with its runs of sources mapped onto
	/// them.</summary>
	void getCityBreakdownLines(const CvCityBreakdown& kBreakdown, std::vector<CvWString>& kTextLines,
		std::vector<CityBreakdownTextRun>& kTextRuns) const;
	void setConvertHelp(CvWStringBuffer& szBuffer, PlayerTypes ePlayer, ReligionTypes eReligion);
	void setRevolutionHelp(CvWStringBuffer& szBuffer, PlayerTypes ePlayer);
	void setVassalRevoltHelp(CvWStringBuffer& szBuffer, TeamTypes eMaster, TeamTypes eVassal);
	void setTradeRouteHelp(CvWStringBuffer &szBuffer, int iRoute, CvCity* pCity);
	void setEspionageCostHelp(CvWStringBuffer &szBuffer, EspionageMissionTypes eMission, PlayerTypes eTargetPlayer, const CvPlot* pPlot, int iExtraData, const CvUnit* pSpyUnit);
	// WHAT the mission does to its target, beside what it costs. Hand-composed by design: a mission's effect is
	// not a deposit into a channel, so no compiled entry exists for the ONE renderer to turn into a line -- this
	// is a BLOCK, which is the composer's own job ([patterns.md] THE DIVISION OF LABOUR).
	void appendEspionageMissionEffect(CvWStringBuffer& szBuffer, EspionageMissionTypes eMission,
		PlayerTypes eTargetPlayer, const CvPlot* pPlot, int iExtraData) const;
	void setEspionageMissionHelp(CvWStringBuffer &szBuffer, const CvUnit* pUnit);

	void buildObsoleteString( CvWStringBuffer& szBuffer, int iItem, bool bList = false, bool bPlayerContext = false );
	void buildObsoleteBonusString( CvWStringBuffer& szBuffer, int iItem, bool bList = false, bool bPlayerContext = false);
	void buildObsoleteBuildingGroupString( CvWStringBuffer& szBuffer, int iItem, bool bList = false, bool bPlayerContext = false );
	void buildMoveString( CvWStringBuffer& szBuffer, TechTypes eTech, bool bList = false, bool bPlayerContext = false );
	void buildFreeUnitString( CvWStringBuffer& szBuffer, TechTypes eTech, bool bList = false, bool bPlayerContext = false );
	void buildFeatureProductionString( CvWStringBuffer& szBuffer, TechTypes eTech, bool bList = false, bool bPlayerContext = false );
	void buildWorkerRateString( CvWStringBuffer& szBuffer, TechTypes eTech, bool bList = false, bool bPlayerContext = false );
	void buildTradeRouteString( CvWStringBuffer& szBuffer, TechTypes eTech, bool bList = false, bool bPlayerContext = false );
	void buildHealthRateString( CvWStringBuffer& szBuffer, TechTypes eTech, bool bList = false, bool bPlayerContext = false );
	void buildHappinessRateString( CvWStringBuffer& szBuffer, TechTypes eTech, bool bList = false, bool bPlayerContext = false );
	void buildFreeTechString( CvWStringBuffer& szBuffer, TechTypes eTech, bool bList = false, bool bPlayerContext = false );
	void buildImprovementString(CvWStringBuffer& szBuffer, TechTypes eTech, BuildTypes eBuild, bool bList = false, bool bPlayerContext = false);
	void buildDomainExtraMovesString( CvWStringBuffer& szBuffer, TechTypes eTech, int iCommerceType, bool bList = false, bool bPlayerContext = false );
	void buildAdjustString( CvWStringBuffer& szBuffer, TechTypes eTech, int iCommerceType, bool bList = false, bool bPlayerContext = false );
	void buildTerrainTradeString( CvWStringBuffer& szBuffer, TechTypes eTech, int iTerrainType, bool bList = false, bool bPlayerContext = false );
	void buildBuildingGroupString( CvWStringBuffer& szBuffer, TechTypes eTech, int iBuildingType, bool bList = false, bool bPlayerContext = false );
	// The int is an IMPROVEMENT id, not a yield -- the widget asks what this tech does to that improvement's output.
	void buildYieldChangeString( CvWStringBuffer& szBuffer, TechTypes eTech, int iImprovement, bool bList = false, bool bPlayerContext = false );
	void setEmploymentHelp(CvWStringBuffer &szBuffer, CvCity& city);

	bool buildBonusRevealString( CvWStringBuffer& szBuffer, TechTypes eTech, int iBonusType, bool bFirst, bool bList = false, bool bPlayerContext = false );
	bool buildCivicRevealString( CvWStringBuffer& szBuffer, TechTypes eTech, int iCivicType, bool bFirst, bool bList = false, bool bPlayerContext = false );
	bool buildProcessInfoString( CvWStringBuffer& szBuffer, TechTypes eTech, int iProcessType, bool bFirst, bool bList = false, bool bPlayerContext = false );
	bool buildFoundReligionString( CvWStringBuffer& szBuffer, TechTypes eTech, int iReligionType, bool bFirst, bool bList = false, bool bPlayerContext = false );
	bool buildFoundCorporationString( CvWStringBuffer& szBuffer, TechTypes eTech, int iCorporationType, bool bFirst, bool bList = false, bool bPlayerContext = false );
	void buildHintsList(CvWStringBuffer& szBuffer);
	void buildBuildingRequiresString(CvWStringBuffer& szBuffer, BuildingTypes eBuilding, bool bCivilopediaText, bool bTechChooserText, const CvCity* pCity);
	// A requires tree rendered CLAUSE BY CLAUSE, each coloured by its own verdict against the city -- so the
	// tooltip says which requirement is MISSING rather than restating the whole list. NULL city = no verdict.
	void buildRequiresClauses(CvWStringBuffer& szBuffer, const CvCondition* pRoot, const CvCity* pCity) const;
	// #195 Phase 2: render a single "in-city-vicinity" requirement (terrain / feature /
	// improvement) from the unified prerequisite model, replacing the per-type hand-rolled
	// loops in buildBuildingRequiresString.
	// #195 Phase 2: status-aware renderer for a model requirement. Filters by what the city
	// already has (via CvGameObject::hasGOM, the same read the construct-condition uses) and
	// renders the unmet items as a "Requires: <links>" list (AND for REQUIRE_ALL, OR otherwise).
	// szRequiresKey selects the leading label so callers can distinguish build-time gates from
	// operating gates (e.g. TXT_KEY_REQUIRES_TO_OPERATE for prereq bonuses -- see #325).
	// #195 Phase 2: format one GOM (type,id) as a clickable <link>description</link>.
	bool buildRequirementItemLink(GOMTypes eGOM, int iId, CvWString& szOut) const;
	// #195 Phase 2: civic requirements use a different UX -- show ALL prereq civics coloured
	// by have (green) / need (red), not just the unmet ones. Returns whether this requirement
	// is satisfied (all for REQUIRE_ALL; any-or-empty for REQUIRE_ANY) for the active-civics note.

	DllExport void buildCityBillboardIconString( CvWStringBuffer& szBuffer, CvCity* pCity);
	DllExport void buildCityBillboardCityNameString( CvWStringBuffer& szBuffer, CvCity* pCity);
	DllExport void buildCityBillboardProductionString( CvWStringBuffer& szBuffer, CvCity* pCity);
	DllExport void buildCityBillboardCitySizeString( CvWStringBuffer& szBuffer, CvCity* pCity, const NiColorA& kColor);
	DllExport void getCityBillboardFoodbarColors(CvCity* pCity, std::vector<NiColorA>& aColors);
	DllExport void getCityBillboardProductionbarColors(CvCity* pCity, std::vector<NiColorA>& aColors);


	void getWarplanString(CvWStringBuffer& szString, WarPlanTypes eWarPlan);
	void getAttitudeString(CvWStringBuffer& szBuffer, PlayerTypes ePlayer, PlayerTypes eTargetPlayer);
	void getEspionageString(CvWStringBuffer& szBuffer, PlayerTypes ePlayer, PlayerTypes eTargetPlayer);
	void getTradeString(CvWStringBuffer& szBuffer, const TradeData& tradeData, PlayerTypes ePlayer1, PlayerTypes ePlayer2);
	void getDealString(CvWStringBuffer& szString, CvDeal& deal, PlayerTypes ePlayerPerspective = NO_PLAYER);
	void getDealString(CvWStringBuffer& szBuffer, PlayerTypes ePlayer1, PlayerTypes ePlayer2, const CLinkList<TradeData>* pListPlayer1, const CLinkList<TradeData>* pListPlayer2, PlayerTypes ePlayerPerspective = NO_PLAYER);
	void getActiveDealsString(CvWStringBuffer& szString, PlayerTypes eThisPlayer, PlayerTypes eOtherPlayer);
	void getOtherRelationsString(CvWStringBuffer& szString, PlayerTypes eThisPlayer, PlayerTypes eOtherPlayer);
	void getAllRelationsString(CvWStringBuffer& szString, TeamTypes eThisTeam);
	void getActiveTeamRelationsString(CvWStringBuffer& szString, TeamTypes eThisTeam);
	void getOtherRelationsString(CvWStringBuffer& szString, TeamTypes eThisTeam, TeamTypes eOtherTeam, TeamTypes eSkipTeam);

	void buildFinanceInflationString(CvWStringBuffer& szDetails, PlayerTypes ePlayer) const;
	void buildFinanceUnitUpkeepString(CvWStringBuffer& szDetails, PlayerTypes ePlayer) const;
	void buildFinanceAwaySupplyString(CvWStringBuffer& szDetails, PlayerTypes ePlayer) const;
	void buildFinanceCityMaintString(CvWStringBuffer& szDetails, PlayerTypes ePlayer) const;
	void buildFinanceCivicUpkeepString(CvWStringBuffer& szDetails, PlayerTypes ePlayer) const;
	void buildFinanceForeignIncomeString(CvWStringBuffer& szDetails, PlayerTypes ePlayer) const;

	DllExport void getTradeScreenTitleIcon(CvString& szButton, CvWidgetDataStruct& widgetData, PlayerTypes ePlayer);
	DllExport void getTradeScreenIcons(std::vector< std::pair<CvString, CvWidgetDataStruct> >& aIconInfos, PlayerTypes ePlayer);
	DllExport void getTradeScreenHeader(CvWString& szHeader, PlayerTypes ePlayer, PlayerTypes eOtherPlayer, bool bAttitude);

	void buildTradeString(CvWStringBuffer& szBuffer, PlayerTypes ePlayer, PlayerTypes eWithPlayer=NO_PLAYER, bool bDomestic=true, bool bForeign=true, bool bHeading=true) const;

	DllExport void getGlobeLayerName(GlobeLayerTypes eType, int iOption, CvWString& strName);

	DllExport void getPlotHelp(CvPlot* pMouseOverPlot, CvCity* pCity, CvPlot* pFlagPlot, bool bAlt, CvWStringBuffer& strHelp);
	void getRebasePlotHelp(const CvPlot* pPlot, CvWString& strHelp) const;
	DllExport void getInterfaceCenterText(CvWString& strText);
	DllExport void getTurnTimerText(CvWString& strText);
	DllExport void getFontSymbols(std::vector< std::vector<wchar_t> >& aacSymbols, std::vector<int>& aiMaxNumRows);
	DllExport void assignFontIds(int iFirstSymbolCode, int iPadAmount);

	DllExport void getCityDataForAS(std::vector<CvWBData>& mapCityList, std::vector<CvWBData>& mapBuildingList, std::vector<CvWBData>& mapAutomateList);
	DllExport void getImprovementDataForAS(std::vector<CvWBData>& mapImprovementList, std::vector<CvWBData>& mapRouteList);
	DllExport void getVisibilityDataForAS(std::vector<CvWBData>& mapVisibilityList);
	DllExport void getTechDataForAS(std::vector<CvWBData>& mapTechList);

	DllExport void getUnitDataForWB(std::vector<CvWBData>& mapUnitData);
	DllExport void getBuildingDataForWB(bool bStickyButton, std::vector<CvWBData>& mapBuildingData);
	DllExport void getTerrainDataForWB(std::vector<CvWBData>& mapTerrainData, std::vector<CvWBData>& mapFeatureData, std::vector<CvWBData>& mapPlotData, std::vector<CvWBData>& mapRouteData);
	DllExport void getTerritoryDataForWB(std::vector<CvWBData>& mapTerritoryData);
	DllExport void getTechDataForWB(std::vector<CvWBData>& mapTechData);
	DllExport void getPromotionDataForWB(std::vector<CvWBData>& mapPromotionData);
	//void getTraitDataForWB(std::vector<CvWBData>& mapTraitData) const;
	DllExport void getBonusDataForWB(std::vector<CvWBData>& mapBonusData);
	DllExport void getImprovementDataForWB(std::vector<CvWBData>& mapImprovementData);
	//void getRouteDataForWB(std::vector<CvWBData>& mapRouteData) const;
	DllExport void getReligionDataForWB(bool bHolyCity, std::vector<CvWBData>& mapReligionData);
	DllExport void getCorporationDataForWB(bool bHeadquarters, std::vector<CvWBData>& mapCorporationData);

	void setFlagHelp(CvWStringBuffer& szBuffer);

	// AIAndy: Game object relation texts
	void getGameObjectName(CvWString& szString, GameObjectTypes eObject) const;
	void buildGameObjectRelationString(CvWStringBuffer& szBuffer, GameObjectTypes eObject, RelationTypes eRelation, int iData) const;

private:

	void setCityPlotYieldValueString(CvWStringBuffer& szString, CvCity* pCity, int iIndex, bool bAvoidGrowth, bool bIgnoreGrowth, bool bIgnoreFood = false) const;
	void setYieldValueString(CvWStringBuffer& szString, int iValue, bool bActive = false, bool bMakeWhitespace = false) const;
};

// Singleton Accessor
#define GAMETEXT CvGameTextMgr::GetInstance()

#endif
