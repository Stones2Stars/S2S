#pragma once

#ifndef CvPlot_h__
#define CvPlot_h__

// CvPlot.h

#include "Infrastructure/LinkedList.h"
#include "Tools/copy_iterator.h"
#include "CvGameObject.h"
#include "CvProperties.h"
#include "UI/CvPlotPaging.h"
#include "Tools/idinfo_iterator_base.h"
#include "PlotContext.h"
#include "CvCascadePackage.h"   // the PLOT-scope cascade package (state-repositories.md)

#pragma warning( disable: 4251 )		// needs to have dll-interface to be used by clients of class

class CvArea;
class CvMap;
class CvPlotBuilder;
class CvRoute;
class CvRiver;
class CvCity;
class CvPlotGroup;
class CvFeature;
class CvSelectionGroup;
class CvUnit;
class CvSymbol;
class CvFlagEntity;
class CvPathGeneratorPlotInfo;
class CvPathPlotInfoStore;
enum UnitValueFlags;

typedef bool (*ConstPlotUnitFunc)( const CvUnit* pUnit, int iData1, int iData2, const CvUnit* eUnit);
typedef bool (*PlotUnitFunc)(CvUnit* pUnit, int iData1, int iData2, const CvUnit* eUnit);

// Flags to control defender scoring (getBestDefender etc)
struct EDefenderScore
{
	enum flags
	{
		None = 0,
		TestAtWar = 1 << 0,
		TestPotentialEnemy = 1 << 1,
		TestCanMove = 1 << 2,
		Assassinate = 1 << 3,
		ClearCache = 1 << 4
	};
};
DECLARE_FLAGS(EDefenderScore::flags);

// Flags for evaluating plot defender strength
struct StrengthFlags
{
	enum flags
	{
		None = 0,
		DefensiveBonuses = 1 << 0,
		TestAtWar = 1 << 1,
		TestPotentialEnemy = 1 << 2,
		CollatoralDamage = 1 << 3
	};
};
DECLARE_FLAGS(StrengthFlags::flags);


// Enum representing the graphical various components of a plot
struct ECvPlotGraphics
{
	enum type {
		// WHAT					MEM		SPEED
		// ==================================
		NONE = 0,
		// Yield icons			Low		Fast
		SYMBOLS = 1 << 0,
		// Improvements,
		// Resources,
		// Terrain features		High	Slow
		FEATURE = 1 << 1,
		// Rivers				Low		Fast
		RIVER = 1 << 2,
		// Roads, paths, rail	Low		Fast
		ROUTE = 1 << 3,
		// Units				High	Med
		// Depends a lot on line of sight
		UNIT = 1 << 4,
		// Cities				High	Med
		CITY = 1 << 5,
		ALL = SYMBOLS | FEATURE | RIVER | ROUTE | UNIT | CITY,
		NUM = 6
	};

	// Get enum flag by index, for use in for loops and the like
	static inline type fromIndex(int idx)
	{
		FAssertMsg(idx >= 0 && idx < type::NUM, "Enum index out of range");
		return static_cast<type>(1 << idx);
	}
};
DECLARE_FLAGS(ECvPlotGraphics::type);

class CvPlot
	: private bst::noncopyable
{
friend CvPathPlotInfoStore;
public:
	CvPlot();
	virtual ~CvPlot();

	CvGameObjectPlot* getGameObject() { return &m_GameObject; };
	const CvGameObjectPlot* getGameObject() const { return &m_GameObject; };

	// Comparison operators
	// Use address identity for now (more than one map means x/y compare wouldn't work)
	friend bool operator==(const CvPlot& lhs, const CvPlot& rhs) { return &lhs == &rhs; }
	friend bool operator!=(const CvPlot& lhs, const CvPlot& rhs) { return &lhs != &rhs; }

	void init(int iX, int iY);
	void uninit();
	void reset(int iX = 0, int iY = 0, bool bConstructorCall=false);
	void setupGraphical();
	void updateGraphicEra();

	void erase();


	// The per-plot ISOLATED live-state read surface -- the plot-scope sibling of CvCity::getCityContext /
	// CvPlayer::getEmpireContext (plot state here; city state on CityContext; empire state on EmpireContext). Forwards
	// the HAS_/IS_ plot facts to this plot; stores no aggregate yet (a plot has no state lacking a CvPlot home today).
	const PlotContext& getPlotContext() const { return m_plotContext; }

	// The PLOT-scope cascade package -- this plot's ISOLATED base-value cache (modifier.md §2: one base
	// package per plot, resolved in isolation; the origin rule's yield side). The uniform CvCascadePackage
	// on every scoped item (docs/cascade.md §EVERY DERIVED STORE IS ONE SHAPE), a MAINTAINED SUM: the fact that names a source applies
	// that source's compiled deposits, and nothing is marked or rebuilt (docs/cascade.md §THE MAINTAINED SUM).
	const CvCascadePackage<CvPlot>& getCascadePackage() const { return m_cascadePackage; }

	// THE PLOT'S GROUP READ SURFACE -- the GAME-OBJECT read role's answer to "what do I HAVE, right now?"
	// (patterns.md § THE TWO READ ROLES), one getter per modifier FAMILY the PLOT scope carries channels of
	// (the set is the data's -- CvInfoKinds.h's census scope masks). The call carries NO channel argument and NO
	// scope argument (the object IS the scope); the group's enum indexes the RESULT; there is no scalar getter
	// per channel. ×100 NATIVE (docs/specs/curators/fixed-point-and-scales.md §1 (the x100 fixed-point model)). A BARE FETCH per channel, unconditionally.
	// ⚑ A PLOT IS RESOLVED IN ISOLATION (modifier.md §2 plot-as-base): these answer this plot's OWN package and
	// take NO upper-scope percent -- the city stack scales the already-summed base later, once. That is also why
	// the yield group here is the plot's flat base and never a rate.
	void getYields(int (&yields)[NUM_YIELD_TYPES]) const;
	// The SUBSTRATE segment of the same package: what the GROUND yields -- terrain + feature + bonus -- before
	// the route, the improvement or the owner's sources. The value an improvement's placement gate tests
	// against, and the plot's nature yield ([contexts.md]: a slot of this package, never a per-call walk).
	// ⚠ Carries NO team: a plot is resolved in ISOLATION (modifier.md §2), so its substrate has ONE value, and
	// the legacy per-asking-team bonus-visibility nuance is not reproduced.
	void getNatureYields(int (&yields)[NUM_YIELD_TYPES]) const;
	void getCommerces(int (&commerces)[NUM_COMMERCE_TYPES]) const;
	// The four wellbeing channels (modifier.md §2b). At plot scope the census authors HEALTH only (the feature
	// fallout class); the other three answer 0 with no storage anywhere.
	void getWellbeing(int (&wellbeing)[NUM_WELLBEING_CHANNELS]) const;
	void getDefenseKinds(int (&defenses)[NUM_DEFENSE_KINDS]) const;
	// The straggler-scalar group answered at THIS scope (cultureDistance is the plot-scope entry).
	void getScalars(int (&scalars)[NUM_INFO_SCALARS]) const;

/*********************************/
/***** Parallel Maps - Begin *****/
/*********************************/
	void destroyGraphics();
	bool isNull() const;
	void setNull(bool bNull);
/*******************************/
/***** Parallel Maps - End *****/
/*******************************/

	DllExport float getPointX() const;
	DllExport float getPointY() const;
	DllExport NiPoint3 getPoint() const;

	float getSymbolSize() const;
	DllExport float getSymbolOffsetX(int iID) const;
	DllExport float getSymbolOffsetY(int iID) const;

	TeamTypes getTeam() const;

	void doTurn();

	bool doBonusDiscovery();
	void doBonusDepletion();

	void updateCulture(bool bBumpUnits, bool bUpdatePlotGroups);
	void checkCityRevolt();
	///<summary>The player this plot's city can revolt to this turn: its cultural owner, when the city is not
	/// occupied, that player is on another team and adds more culture here this turn than the owner. NO_PLAYER when
	/// no revolt can happen this turn.</summary>
	PlayerTypes getCityRevoltAttacker() const;
	///<summary>The percent chance the revolt test runs in a turn: REVOLT_TEST_PROB for the game speed, at least 1.</summary>
	static int getCityRevoltTestPercent();
	///<summary>The chance, in hundredths of a percent, that this plot's city revolts this turn: the test chance
	/// times the city's revolt risk against the attacker, or the test chance alone for an NPC's city. 0 when no
	/// revolt can happen this turn.</summary>
	int getCityRevoltChance() const;
	void checkFortRevolt();

	void updateFog(const bool bApplyDecay = false);
	void updateVisibility();
#ifdef ENABLE_FOGWAR_DECAY
	void InitFogDecay(const bool pWithRandom = false);
	short getVisibilityDecayBonus(const bool pSeaPlot = false);
#endif

	void updateSymbolDisplay();
	void updateSymbolVisibility();
	void updateSymbols();

	void updateMinimapColor();

	bool unitHere(const CvUnit* pUnit) const;
	CvUnit* getPreferredCenterUnit() const;
	void updateCenterUnit();
	void enableCenterUnitRecalc(bool bEnable);

	void verifyUnitValidPlot();

	void nukeExplosion(int iRange, CvUnit* pNukeUnit = NULL);

	bool isConnectedTo( const CvCity* pCity) const;
	bool isConnectedToCapital(PlayerTypes ePlayer = NO_PLAYER) const;
	int getPlotGroupConnectedBonus(PlayerTypes ePlayer, BonusTypes eBonus) const;
	bool isPlotGroupConnectedBonus(PlayerTypes ePlayer, BonusTypes eBonus) const;
	bool isAdjacentPlotGroupConnectedBonus(PlayerTypes ePlayer, BonusTypes eBonus) const;
	void updatePlotGroupBonus(bool bAdd);
	bool isBonusExtracted(const TeamTypes eTeamPerspective = NO_TEAM) const;

	bool isAdjacentToArea(int iAreaID) const;
	bool isAdjacentToArea(const CvArea* pArea) const;
	bool shareAdjacentArea( const CvPlot* pPlot) const;
	bool isAdjacentToLand() const;
	bool isCoastalLand(int iMinWaterSize = -1) const;
	bool isCoastal(int iMinWaterSize = -1) const;

	bool isVisibleWorked() const;
	bool isWithinTeamCityRadius(TeamTypes eTeam, PlayerTypes eIgnorePlayer = NO_PLAYER) const;

	DllExport bool isLake() const;

	bool isFreshWater() const;
	bool isWaterAndIsFresh() const;

	bool isPotentialIrrigation() const;
	bool canHavePotentialIrrigation() const;
	DllExport bool isIrrigationAvailable(bool bIgnoreSelf = false) const;

	bool isRiverMask() const;
	DllExport bool isRiverCrossingFlowClockwise(DirectionTypes eDirection) const;
	bool isRiverSide() const;
	bool isRiver() const;
	bool isRiverConnection(DirectionTypes eDirection) const;

	int isLandWater(const bool bLand) const;
	int getDistanceToLandOrCoast(const int iMaxReturn = MAX_INT) const;
	int setClimateAppropriateWaterTerrain(const int iDistance, ClimateZoneTypes eClimate = NO_CLIMATE_ZONE);
	bool correctWaterTerrain(int &iLastDistance);
	void correctWaterTerrains(int iLastDistance, const DirectionTypes dir, const bool bContinue = false);

	// VISION (vision.md) -- a sight budget spent walking outward, exactly as movement is spent.
	void getVisionKinds(int (&visions)[NUM_VISION_KINDS]) const;
	int visionCost() const;        // what a seer spends to see THROUGH this plot (open ground = one plot)
	int visionElevation() const;   // how high this ground is; grants sight to whoever stands here, POSITIONALLY
	void changeAdjacentSight(TeamTypes eTeam, int iSight, bool bIncrement, CvUnit* pUnit, bool bUpdatePlotGroups);
	bool canSeePlot(const CvPlot* pPlot, int iSight) const;
	void updateSight(bool bIncrement, bool bUpdatePlotGroups);
	void updateSeeFromSight(bool bIncrement, bool bUpdatePlotGroups);

	///<summary>Whether the bonus can stand here -- or, with the as-if arguments, on this plot as a change about to land
	///leaves it: terraformed to that terrain, that feature or its feature destroyed, no bonus.</summary>
	bool canHaveBonus(BonusTypes eBonus, bool bIgnoreLatitude = false, TerrainTypes eAsTerrain = NO_TERRAIN,
		FeatureTypes eAsFeature = NO_FEATURE, bool bAsNoBonus = false, bool bAsNoFeature = false) const;

	bool canBuildImprovement(ImprovementTypes eImprovement, TeamTypes eTeam) const;
	bool canHaveImprovement(ImprovementTypes eImprovement, TeamTypes eTeam = NO_TEAM, bool bPotential = false, bool bUpgradeCheck = false) const;

	bool canBuild(BuildTypes eBuild, PlayerTypes ePlayer = NO_PLAYER, bool bTestVisible = false, bool bIncludePythonOverrides = true) const;
	long canBuildFromPython(BuildTypes eBuild, PlayerTypes ePlayer) const;
	int getBuildTime(BuildTypes eBuild) const;
	int getBuildTurnsLeft(BuildTypes eBuild, PlayerTypes ePlayer) const;
	int getBuildTurnsLeft(BuildTypes eBuild, int iNowExtra, int iThenExtra, bool bIncludeUnits = true) const;

	int getFeatureProduction(BuildTypes eBuild, TeamTypes eTeam, CvCity** ppCity) const;

	// Don't call this at all
	DllExport CvUnit* getBestDefenderExternal(PlayerTypes eOwner, PlayerTypes eAttackingPlayer = NO_PLAYER, const CvUnit* pAttacker = NULL, bool bTestAtWar = false, bool bTestPotentialEnemy = false, bool bTestCanMove = false) const;
	CvUnit* getBestDefender(EDefenderScore::flags flags, PlayerTypes eOwner, PlayerTypes eAttackingPlayer = NO_PLAYER, const CvUnit* pAttacker = NULL) const;
	CvUnit* getFirstDefender(EDefenderScore::flags flags, PlayerTypes eOwner, PlayerTypes eAttackingPlayer, const CvUnit* pAttacker) const;

	CvUnit* getBestDefender(PlayerTypes eOwner, PlayerTypes eAttackingPlayer = NO_PLAYER, const CvUnit* pAttacker = NULL, bool bTestAtWar = false, bool bTestPotentialEnemy = false, bool bTestCanMove = false, bool bAssassinate = false, bool bClearCache = false) const;
	// Deprecated, use the function above
	CvUnit* getFirstDefender(PlayerTypes eOwner, PlayerTypes eAttackingPlayer, const CvUnit* pAttacker, bool bTestAtWar = false, bool bTestPotentialEnemy = false, bool bTestCanMove = false) const;

	int AI_sumStrength(PlayerTypes eOwner, PlayerTypes eAttackingPlayer = NO_PLAYER, DomainTypes eDomainType = NO_DOMAIN, StrengthFlags::flags flags = StrengthFlags::DefensiveBonuses, int iRange = 0) const;
	CvUnit* getSelectedUnit() const;

	// Super Forts *bombard*
	bool isBombardable(const CvUnit* pUnit) const;
	bool isBombarded() const;
	void setBombarded(bool bNewValue);
	int getDefenseDamage() const;
	void changeDefenseDamage(int iChange);

	// Super Forts *culture*
	void pushCultureFromImprovement(PlayerTypes ePlayer, int iChange, int iRange, bool bUpdate);
	void doImprovementCulture(PlayerTypes ePlayer, const CvImprovementInfo& imp);

	// Super Forts *canal* *choke*
	int countRegionPlots(const CvPlot* pInvalidPlot = NULL) const;
	int countAdjacentPassableSections(bool bWater) const;
	int countImpassableCardinalDirections() const;
	int getCanalValue() const;
	void setCanalValue(int iNewValue);
	void calculateCanalValue();
	int getChokeValue() const;
	void setChokeValue(int iNewValue);
	void calculateChokeValue();
	// ! Super Forts

	int defenseModifier(TeamTypes eDefender, bool bIgnoreBuilding, bool bHelp = false) const;
	int movementCost(const CvUnit* pUnit, const CvPlot* pFromPlot) const;
	///<summary>The moves this plot's terrain, feature, hills and peak cost a unit of ePlayer to enter, before a
	/// river crossing and the unit's own discounts. NO_PLAYER is charged the full peak cost.</summary>
	int getTerrainMovementCost(PlayerTypes ePlayer) const;
	static void flushMovementCostCache();

	//	Koshling - count of mountain leaders present per team maintained for efficiency of movement calculations
	// TB: This was not working properly so has been changed to a plotcount method.
	int getHasMountainLeader(TeamTypes eTeam) const;

	bool isAdjacentOwned() const;
	bool isAdjacentPlayer(PlayerTypes ePlayer, bool bLandOnly = false) const;
	bool isAdjacentTeam(TeamTypes eTeam, bool bLandOnly = false) const;

	bool isHasPathToEnemyCity( TeamTypes eAttackerTeam, bool bIgnoreBarb = true ) const;
	bool isHasPathToPlayerCity( TeamTypes eMoveTeam, PlayerTypes eOtherPlayer = NO_PLAYER ) const;
	int calculatePathDistanceToPlot( TeamTypes eTeam, CvPlot* pTargetPlot ) const;

	// Plot danger cache
	inline int getActivePlayerSafeRangeCache(const bool bTestMoves) const
	{
		if (bTestMoves)
		{
			return m_iActivePlayerSafeRangeCacheTestMoves;
		}
		return m_iActivePlayerSafeRangeCache;
	}
	inline void setActivePlayerSafeRangeCache(const int iRange, const bool bTestMoves) const 
	{
		if (bTestMoves)
		{
			m_iActivePlayerSafeRangeCacheTestMoves = iRange;
		}
		else m_iActivePlayerSafeRangeCache = iRange;
	}
	inline bool getActivePlayerHasDangerCache(const bool bTestMoves) const
	{
		if (bTestMoves)
		{
			return m_bActivePlayerHasDangerCacheTestMoves;
		}
		return m_bActivePlayerHasDangerCache;
	}
	inline void setActivePlayerHasDangerCache(const bool bNewValue, const bool bTestMoves) const
	{
		if (bTestMoves)
		{
			m_bActivePlayerHasDangerCacheTestMoves = bNewValue;
		}
		else m_bActivePlayerHasDangerCache = bNewValue;
	}
	inline bool getBorderDangerCache(const TeamTypes eTeam) const { return m_borderDangerCache[eTeam]; }
	inline void setBorderDangerCache(const TeamTypes eTeam, const bool bNewValue) const { m_borderDangerCache[eTeam] = bNewValue; }
	void invalidateBorderDangerCache() const;
	void invalidateActivePlayerPlotCache();

	CvCity* getAdjacentCity(PlayerTypes ePlayer = NO_PLAYER) const;
	bool changeBuildProgress(BuildTypes eBuild, int iChange, PlayerTypes ePlayer = NO_PLAYER);
	bool isHasValidBonus() const;
	PlayerTypes getClaimingOwner() const;
	void setClaimingOwner(PlayerTypes eNewValue);

	bool isActsAsCity() const;
	bool isCanMoveSeaUnits() const;
	bool isSeaTunnel() const;
	int getRevoltProtection() const;
	LandmarkTypes getLandmarkType() const;
	void setLandmarkType(LandmarkTypes eLandmark);
	CvWString getLandmarkName() const;
	void setLandmarkName(CvWString szName);
	CvWString getLandmarkMessage() const;
	void setLandmarkMessage(CvWString szName);
	bool isCountedPlot() const;
	void setCountedPlot(bool bNewVal);
	const CvPlot* isInFortControl(bool bIgnoreObstructions, PlayerTypes eDefendingPlayer, PlayerTypes eAttackingPlayer, const CvPlot* pFort = NULL) const;
	PlayerTypes controlsAdjacentZOCSource(TeamTypes eAttackingTeam) const;
	bool isInCityZoneOfControl(PlayerTypes ePlayer) const;
	bool isInUnitZoneOfControl(PlayerTypes ePlayer) const;
	CvUnit* getWorstDefender(PlayerTypes eOwner, PlayerTypes eAttackingPlayer = NO_PLAYER, const CvUnit* pAttacker = NULL, bool bTestAtWar = false, bool bTestPotentialEnemy = false, bool bTestCanMove = false, bool bAssassinate = false) const;
	bool isBorder(bool bIgnoreWater = false) const;

	int getNumVisibleAdjacentEnemyDefenders(const CvUnit* pUnit) const;

	void addSign(PlayerTypes ePlayer, CvWString szMessage);
	void removeSign(PlayerTypes ePlayer);
	void removeSignForAllPlayers();

	int getNumVisibleEnemyUnits(const CvUnit* pUnit) const;
	int getNumVisibleEnemyTargetUnits(const CvUnit* pUnit) const;
	int getNumVisibleEnemyUnits(PlayerTypes ePlayer) const;
	int getBorderPlotCount() const;
	int getEnemyBorderPlotCount(PlayerTypes ePlayer) const;
	int getVisibleEnemyStrength(PlayerTypes ePlayer, int iRange = 0) const;
	int getVisibleNonAllyStrength(PlayerTypes ePlayer) const;

	int getCultureRateThisTurn(const PlayerTypes ePlayer) const;
	int getCultureRateLastTurn(const PlayerTypes ePlayer) const;

	void setInCultureRangeOfCityByPlayer(const PlayerTypes ePlayer);
	bool isInCultureRangeOfCityByPlayer(const PlayerTypes ePlayer) const;

protected:
	CvGameObjectPlot m_GameObject;

	char /*PlayerTypes*/ m_eClaimingOwner;
	void doTerritoryClaiming();
	CvWString m_szLandmarkMessage;
	CvWString m_szLandmarkName;
	LandmarkTypes m_eLandmarkType;
	bool m_bCounted;
	static stdext::hash_map<int,int>* m_resultHashMap;

	std::vector<std::pair<PlayerTypes, int> > m_cultureRatesThisTurn;
	std::vector<std::pair<PlayerTypes, int> > m_cultureRatesLastTurn;
	std::vector<PlayerTypes> m_influencedByCityByPlayerLastTurn;
	std::vector<PlayerTypes> m_influencedByCityByPlayer;

public:
	PlayerTypes calculateCulturalOwner(bool bCountLastTurn = true) const;
	//PlayerTypes getPlayerWithTerritorySurroundingThisPlotCardinally() const;

	void plotAction(PlotUnitFunc func, int iData1 = -1, int iData2 = -1, PlayerTypes eOwner = NO_PLAYER, TeamTypes eTeam = NO_TEAM);
	int plotCount(ConstPlotUnitFunc funcA, int iData1A = -1, int iData2A = -1, const CvUnit* pUnit = NULL, PlayerTypes eOwner = NO_PLAYER, TeamTypes eTeam = NO_TEAM, ConstPlotUnitFunc funcB = NULL, int iData1B = -1, int iData2B = -1, int iRange = 0) const;
	int plotCountSM(ConstPlotUnitFunc funcA, int iData1A = -1, int iData2A = -1, const CvUnit* pUnit = NULL, PlayerTypes eOwner = NO_PLAYER, TeamTypes eTeam = NO_TEAM, ConstPlotUnitFunc funcB = NULL, int iData1B = -1, int iData2B = -1, int iRange = 0) const;
	int plotCountSMTimes100(ConstPlotUnitFunc funcA, int iData1A = -1, int iData2A = -1, const CvUnit* pUnit = NULL, PlayerTypes eOwner = NO_PLAYER, TeamTypes eTeam = NO_TEAM, ConstPlotUnitFunc funcB = NULL, int iData1B = -1, int iData2B = -1, int iRange = 0) const;
	CvUnit* plotCheck(ConstPlotUnitFunc funcA, int iData1A = -1, int iData2A = -1, const CvUnit* pUnit = NULL, PlayerTypes eOwner = NO_PLAYER, TeamTypes eTeam = NO_TEAM, ConstPlotUnitFunc funcB = NULL, int iData1B = -1, int iData2B = -1) const;
	int plotStrength(UnitValueFlags eFlags, ConstPlotUnitFunc funcA, int iData1A = -1, int iData2A = -1, PlayerTypes eOwner = NO_PLAYER, TeamTypes eTeam = NO_TEAM, ConstPlotUnitFunc funcB = NULL, int iData1B = -1, int iData2B = -1, int iRange = 0) const;
	int plotStrengthTimes100(UnitValueFlags eFlags, ConstPlotUnitFunc funcA, int iData1A = -1, int iData2A = -1, PlayerTypes eOwner = NO_PLAYER, TeamTypes eTeam = NO_TEAM, ConstPlotUnitFunc funcB = NULL, int iData1B = -1, int iData2B = -1, int iRange = 0) const;

	bool isOwned() const;
	bool isNPC() const;
	bool isHominid() const;

	DllExport bool isActiveVisible(bool bDebug) const;

	bool isVisible(TeamTypes eTeam, bool bDebug) const;
	bool isVisibleToCivTeam() const;
	bool isVisibleToWatchingHuman() const;

	DllExport bool isGoody(TeamTypes eTeam = NO_TEAM) const;

	bool isRevealedGoody(TeamTypes eTeam = NO_TEAM) const;
	void removeGoody();

	DllExport bool isCity(bool bCheckImprovement = false, TeamTypes eForTeam = NO_TEAM) const;
	/// <summary>The plot carries a CITY DESIGNATION -- the raw IDInfo test, valid mid-load before the cities
	/// stream (the isHeadquartersByOwnerId precedent). isCity() resolves the city OBJECT through the owner's
	/// list and answers false for the whole map read; a reader needing only "is there a city here" asks
	/// this.</summary>
	bool isCityDesignated() const { return m_plotCity.eOwner != NO_PLAYER && m_plotCity.iID != FFreeList::INVALID_INDEX; }

	bool isFriendlyCity(const CvUnit& kUnit, bool bCheckImprovement) const;
	bool isEnemyCity(const CvUnit& kUnit, bool bOnlyRealCities = false) const;

	bool isBeingWorked() const;

	bool isUnit() const;
	bool isInvestigate(TeamTypes eTeam) const;
	bool isVisibleEnemyDefender(const CvUnit* pUnit) const;
	CvUnit *getVisibleEnemyDefender(PlayerTypes ePlayer) const;
	int getNumDefenders(PlayerTypes ePlayer) const;
	int getNumAttackers(PlayerTypes ePlayer) const;
	int getNumVisibleEnemyDefenders(const CvUnit* pUnit) const;
	int getNumCriminals() const;
	int getNumPlayerUnitAI(UnitAITypes eUnitAI, PlayerTypes ePlayer) const;
	int getNumVisibleWantedCriminals(PlayerTypes ePlayer) const;
	int getNumVisiblePotentialEnemyDefenders(const CvUnit* pUnit) const;
	int getNumVisiblePotentialEnemyDefenderless(const CvUnit* pUnit) const;
	bool isVisiblePotentialEnemyDefender(const CvUnit* pUnit) const;
	bool isVisiblePotentialEnemyDefenderless(const CvUnit* pUnit) const;

	DllExport bool isFighting() const;
	DllExport bool isVisibleEnemyUnit(PlayerTypes ePlayer) const;
	DllExport int getNumVisibleUnits(PlayerTypes ePlayer) const;

	bool isBattle() const;

	bool isVisibleEnemyUnit(const CvUnit* pUnit) const;
	bool isVisibleOtherUnit(PlayerTypes ePlayer) const;

	///<summary>Can the plot hold the feature? The optional inputs ask it of the plot as an action will leave it before
	/// placing the feature: terraformed to eAsTerrain, and its bonus or improvement destroyed.</summary>
	bool canHaveFeature(FeatureTypes eFeature, bool bOverExistingFeature = false, TerrainTypes eAsTerrain = NO_TERRAIN,
		bool bAsNoBonus = false, bool bAsNoImprovement = false) const;

	DllExport bool isRoute() const;

	bool isValidRoute(const CvUnit* pUnit) const;
	bool isTradeNetworkImpassable(TeamTypes eTeam) const;
	bool isNetworkTerrain(TeamTypes eTeam) const;
	bool isBonusNetwork(TeamTypes eTeam) const;
	bool isTradeNetwork(TeamTypes eTeam) const;
	bool isTradeNetworkConnected(const CvPlot * pPlot, TeamTypes eTeam) const;
	bool isRiverNetwork(TeamTypes eTeam) const;

	bool isValidDomainForLocation(const CvUnit& unit) const;
	bool isValidDomainForAction(const CvUnit& unit) const;

	bool isImpassable(TeamTypes eTeam = NO_TEAM) const;

	DllExport int getViewportX() const;
	inline int getX() const { return m_iX; }
	DllExport int getViewportY() const;
	inline int getY() const { return m_iY; }
	bool isInViewport(int comfortBorderSize = 0) const;

	// Base iterator type for iterating over adjacent valid plots
	struct adjacent_iterator :
		public bst::iterator_facade<adjacent_iterator, CvPlot*, bst::forward_traversal_tag, CvPlot*>
	{
		adjacent_iterator();
		adjacent_iterator(int centerX, int centerY, int numPlots, const int* plotDirectionX, const int* plotDirectionY);

	private:
		friend class bst::iterator_core_access;
		void increment();
		bool equal(adjacent_iterator const& other) const;
		CvPlot* dereference() const { return m_curr; }

		const int m_centerX;
		const int m_centerY;
		const int m_numPlots;
		const int* m_plotDirectionX;
		const int* m_plotDirectionY;
		const CvMap* m_map;
		CvPlot* m_curr;
		int m_idx;
	};

	adjacent_iterator beginAdjacent(int numPlots, const int* plotDirectionX, const int* plotDirectionY) const;
	adjacent_iterator endAdjacent() const;

	typedef bst::iterator_range<adjacent_iterator> adjacent_range;

	adjacent_range adjacent() const;
	adjacent_range cardinalDirectionAdjacent() const;

	// Base iterator type for iterating over a rectangle of plots
	template < class Value_ >
	struct rect_iterator_base :
		public bst::iterator_facade<rect_iterator_base<Value_>, Value_*, bst::forward_traversal_tag, Value_*>
	{
		rect_iterator_base() : m_centerX(-1), m_centerY(-1), m_wid(-1), m_hgt(-1), m_curr(nullptr), m_x(0), m_y(0){}
		rect_iterator_base(int centerX, int centerY, int halfwid, int halfhgt) : m_centerX(centerX), m_centerY(centerY), m_wid(halfwid), m_hgt(halfhgt), m_curr(nullptr), m_x(-halfwid), m_y(-halfhgt)
		{
			increment();
		}

	private:
		friend class bst::iterator_core_access;
		void increment()
		{
			m_curr = nullptr;
			while (m_curr == nullptr && m_x <= m_wid)
			{
				m_curr = plotXY(m_centerX, m_centerY, m_x, m_y);
				++m_y;
				if(m_y > m_hgt)
				{
					m_y = -m_hgt;
					++m_x;
				}
			}
		}

		bool equal(rect_iterator_base const& other) const
		{
			return this->m_curr == other.m_curr;
			//(this->m_centerX == other.m_centerX
			//&& this->m_centerY == other.m_centerY
			//&& this->m_x == other.m_x
			//&& this->m_y == other.m_y)
			//|| (this->m_curr == NULL && other.m_curr == NULL);
		}

		Value_* dereference() const { return m_curr; }

		const int m_centerX;
		const int m_centerY;
		const int m_wid;
		const int m_hgt;
		Value_* m_curr;
		int m_x;
		int m_y;
	};
	typedef rect_iterator_base<CvPlot> rect_iterator;

	static rect_iterator beginRect(int centerX, int centerY, int halfWid, int halfHgt) { return rect_iterator(centerX, centerY, halfWid, halfHgt); }
	static rect_iterator endRect() { return rect_iterator(); }

	typedef bst::iterator_range<rect_iterator> rect_range;
	//static rect_range rect(int centerX, int centerY, int halfWid, int halfHgt) { return rect_range(beginRect(centerX, centerY, halfWid, halfHgt), endRect()); }
	rect_range rect(int halfWid, int halfHgt) const { return rect_range(beginRect(m_iX, m_iY, halfWid, halfHgt), endRect()); }

	// ==========================================================================================
	// PAGING SYSTEM
	//
	// Set what graphics we require to be visible (probably based on camera position)
	void setRequireGraphicsVisible(ECvPlotGraphics::type graphics, bool visible);
	bool isGraphicsVisible(ECvPlotGraphics::type graphics) const;
	bool isGraphicPagingEnabled() const;

	// Show all required but not visible graphics
	void showRequiredGraphics();
	void updateGraphics(ECvPlotGraphics::type toShow = ECvPlotGraphics::ALL);

	// Hide all non required but visible graphics
	void hideNonRequiredGraphics();
	void hideGraphics(ECvPlotGraphics::type toHide = ECvPlotGraphics::ALL);

	// Get mask of all graphics components that aren't required to be visible but currently are
	ECvPlotGraphics::type getNonRequiredGraphicsMask() const;
	void enableGraphicsPaging();
	void disableGraphicsPaging();
	// ==========================================================================================

	bool shouldHaveGraphics() const;

	bool at(int iX, int iY) const;
	// BUG - Lat/Long Coordinates
	int calculateMinutes(int iPlotIndex, int iPlotCount, bool bWrap, int iDegreeMin, int iDegreeMax) const;
	int getLongitudeMinutes() const;
	int getLatitudeMinutes() const;
	// ! BUG
	int getLatitude() const;
	int getLatitudeRaw() const;
	int getLongitude() const;
	int getFOWIndex() const;

	CvArea* area() const;
	CvArea* waterArea(bool bNoImpassable = false) const;
	CvArea* secondWaterArea() const;
	int getArea() const;
	void setArea(int iNewValue);

	DllExport int getFeatureVariety() const;

	int getOwnershipDuration() const;
	bool isOwnershipScore() const;
	void setOwnershipDuration(int iNewValue);

	int getImprovementUpgradeProgress() const;
	int getUpgradeTimeLeft(ImprovementTypes eImprovement, PlayerTypes ePlayer) const;
	void setImprovementUpgradeProgress(int iNewValue);
	void changeImprovementUpgradeProgress(int iChange);
	///<summary>The improvements eImprovement may upgrade into on this plot for eTeam right now: its main upgrade,
	/// then its alternatives, each only if the plot can hold it.</summary>
	void getValidImprovementUpgrades(ImprovementTypes eImprovement, TeamTypes eTeam, std::vector<ImprovementTypes>& upgrades) const;
	///<summary>Does upgrade progress on eImprovement advance this turn: a fortified defender of eTeam on the plot
	/// when the improvement requires one, otherwise a worked plot.</summary>
	bool isImprovementUpgradeAdvancing(ImprovementTypes eImprovement, TeamTypes eTeam) const;
	///<summary>Has upgrade progress reached eImprovement's upgrade time?</summary>
	bool isImprovementUpgradeComplete(ImprovementTypes eImprovement) const;

	// ⚖ WHICH CITIES MAY WORK THIS PLOT -- the membership the CITY defines and the plot holds. DERIVED (city
	// positions × their radii), so it is never serialized and the reseed rebuilds it.
	// ⚑ It is the IDENTITY beside `m_iCityRadiusCount`'s bare COUNT: a count can say how many radii cover the
	// tile but not WHOSE, so every consumer that needed the set had to re-derive it by walking a radius inverse.
	// ⛔ The ONE write point is setWorkableBy, which announces the membership fact -- no other path mutates it.
	bool isWorkableBy(const CvCity* pCity) const;
	void setWorkableBy(const CvCity* pCity, bool bWorkable);
	const std::vector<IDInfo>& workableByCities() const { return m_workableByCities; }

	int getCityRadiusCount() const;
	int isCityRadius() const;
	void changeCityRadiusCount(int iChange);

	bool isStartingPlot() const;
	void setStartingPlot(bool bNewValue);

	DllExport bool isNOfRiver() const;
	void setNOfRiver(bool bNewValue, CardinalDirectionTypes eRiverDir);

	DllExport bool isWOfRiver() const;
	void setWOfRiver(bool bNewValue, CardinalDirectionTypes eRiverDir);

	DllExport CardinalDirectionTypes getRiverNSDirection() const;
	DllExport CardinalDirectionTypes getRiverWEDirection() const;

	CvPlot* getInlandCorner() const;
	bool hasCoastAtSECorner() const;

	bool isIrrigated() const;
	void setIrrigated(bool bNewValue);
	void updateIrrigated();

	bool isPotentialCityWork() const;
	bool isPotentialCityWorkForArea(const CvArea* pArea) const;
	void updatePotentialCityWork();

	bool isShowCitySymbols() const;
	void updateShowCitySymbols();

	bool isFlagDirty() const;
	void setFlagDirty(bool bNewValue);

	DllExport inline PlayerTypes getOwner() const { return (PlayerTypes)m_eOwner; }
	void setOwner(PlayerTypes eNewValue, bool bCheckUnits, bool bUpdatePlotGroup);
	static void	setDeferredPlotGroupRecalculationMode(bool bDefer);

	PlotTypes getPlotType() const;
	bool isWater() const;
	DllExport bool isWaterExternal() const;
	// ── THE INTERNAL SUBSTRATE SETTERS (#430) ────────────────────────────────────────────────────
	// COMMIT the member, MAINTAIN the plot's own derived movement hash, ANNOUNCE the fact -- and
	// NOTHING else. A public setter is its own guard, then one of these, then its EFFECTS (plot
	// groups, areas, sight, graphics, the land/water cascade); CvPlot::read calls these DIRECTLY.
	//
	// ⛔ WHY read() MUST NOT GO THROUGH THE PUBLIC SETTER. The save stream is authoritative for base
	// state, and a public setter carries effects that would DECIDE parts of that state themselves --
	// resettling areas, recolouring plot groups, cascading a terrain change into a plot-type change.
	// An effect may not mutate base state, so the load takes the commit and leaves the effects out.
	// ⛔ AND WHY read() MUST NOT WRITE THE MEMBERS DIRECTLY EITHER, which is what it used to do: the
	// emit and the movement-hash maintenance then live in a SECOND place that has to be kept in step
	// by hand, and it was not -- five slots deserialized silently and the hash needed a whole
	// rebuild pass at the end of the read to paper over it. One body per slot knows how to land it.
	void setPlotTypeInternal(PlotTypes eNewValue);
	void setTerrainTypeInternal(TerrainTypes eNewValue);
	void setFeatureTypeInternal(FeatureTypes eNewValue, int iVariety);
	void setRouteTypeInternal(RouteTypes eNewValue);
	void setRiverWEDirectionInternal(CardinalDirectionTypes eRiverDir);
	void setRiverNSDirectionInternal(CardinalDirectionTypes eRiverDir);
	void setRiverCrossingCountInternal(int iNewCount);
	void setIrrigatedInternal(bool bNewValue);

	bool isFlatlands() const;
	DllExport bool isHills() const;
	DllExport bool isPeak() const;
	bool isAsPeak() const;
	void setPlotType(PlotTypes eNewValue, bool bRecalculate = true, bool bRebuildGraphics = true);

	DllExport TerrainTypes getTerrainTypeExternal() const;
	TerrainTypes getTerrainType() const;
	void setTerrainType(TerrainTypes eNewValue, bool bRecalculate = true, bool bRebuildGraphics = true);
	///<summary>Terraforms the plot (json §8): TERRAIN_HILL or TERRAIN_PEAK sets its relief and keeps the terrain under
	/// it, any other terrain is laid under its relief, and a water terrain makes it water.</summary>
	void terraform(TerrainTypes eTerrain);
	///<summary>The plot type terraform(eTerrain) leaves the plot with; its own for NO_TERRAIN.</summary>
	PlotTypes plotTypeAfterTerraform(TerrainTypes eTerrain) const;
	///<summary>The terrain terraform(eTerrain) leaves under the plot's relief; its own for NO_TERRAIN.</summary>
	TerrainTypes terrainAfterTerraform(TerrainTypes eTerrain) const;

	DllExport FeatureTypes getFeatureTypeExternal() const;
	FeatureTypes getFeatureType() const;
	void setFeatureType(FeatureTypes eNewValue, int iVariety = -1, bool bImprovementSet = false);
	void setFeatureDummyVisibility(const char *dummyTag, bool show);
	void addFeatureDummyModel(const char *dummyTag, const char *modelTag);
	void setFeatureDummyTexture(const char *dummyTag, const char *textureTag);
	CvString pickFeatureDummyTag(int mouseX, int mouseY);
	void resetFeatureModel();

	DllExport BonusTypes getBonusType(TeamTypes eTeam = NO_TEAM) const;
	BonusTypes getNonObsoleteBonusType(TeamTypes eTeam = NO_TEAM) const;
	void setBonusType(BonusTypes eNewValue);

	void setImprovementCurrentValue();
	int getImprovementCurrentValue() const;

	DllExport ImprovementTypes getImprovementType() const;
	void setImprovementType(ImprovementTypes eNewValue);

	bool isImprovementDestructible() const;

	RouteTypes getRouteType() const;
	void setRouteType(RouteTypes eNewValue, bool bUpdatePlotGroup);
	void updateCityRoute(bool bUpdatePlotGroup);

	DllExport CvCity* getPlotCity() const;
	void setPlotCity(CvCity* pNewValue);

	CvCity* getWorkingCity() const;
	void updateWorkingCity();

	CvCity* getWorkingCityOverride() const;
	void setWorkingCityOverride( const CvCity* pNewValue);

	int getRiverID() const;
	void setRiverID(int iNewValue);

	int getMinOriginalStartDist() const;
	void setMinOriginalStartDist(int iNewValue);

	int getReconCount() const;
	void changeReconCount(int iChange);

	int getRiverCrossingCount() const;
	void changeRiverCrossingCount(int iChange);


	void setExtraYield(YieldTypes eYield, short iExtraYield);

	///<summary>
	/// The plot's EVENT-GRANTED yield, in whole yields. A random event's plot bonus has no live source to
	/// re-derive it from, so it is a persisted store beside the cascade rather than a deposit in it, and every
	/// reader of the tile's yield sums the two ([three-planes.md] § WHY DELTA-DERIVING FAILED BEFORE).
	///</summary>
	int getEventYield(YieldTypes eYield) const;
	DllExport int getYield(YieldTypes eIndex) const;
	/// <summary>The bonus this plot shows to an observing PLAYER — NO_BONUS while that player has not revealed it,
	/// and NO_BONUS for NO_PLAYER, because nobody sees nothing. Reveal is tech, so the team is hopped exactly here
	/// and nowhere else (docs/cascade/14-context-scope-set.md).</summary>
	/// <remarks>⛔ NOT interchangeable with getBonusType(NO_TEAM), which answers the RAW bonus. This one is the
	/// observer-keyed read and fails CLOSED; that one is the omniscient read and fails OPEN.</remarks>
	BonusTypes getBonusRevealedTo(PlayerTypes eObserver) const;
	/// <summary>The owner this plot shows to an observing player, as last revealed to that player's team;
	/// NO_PLAYER for NO_PLAYER.</summary>
	PlayerTypes getOwnerRevealedTo(PlayerTypes eObserver) const;
	/// <summary>The improvement this plot shows to an observing player, as last revealed to that player's team;
	/// NO_IMPROVEMENT for NO_PLAYER.</summary>
	ImprovementTypes getImprovementRevealedTo(PlayerTypes eObserver) const;
	/// <summary>The route this plot shows to an observing player, as last revealed to that player's team;
	/// NO_ROUTE for NO_PLAYER.</summary>
	RouteTypes getRouteRevealedTo(PlayerTypes eObserver) const;
	/// <summary>Does an observing player see this plot right now (not debug); false for NO_PLAYER.</summary>
	bool isVisibleFor(PlayerTypes eObserver) const;
	/// <summary>Is this plot impassable to an observing player's team; false for NO_PLAYER.</summary>
	bool isImpassableFor(PlayerTypes eObserver) const;
	/// <summary>Does this plot connect its resource to an observing player's trade network; false for
	/// NO_PLAYER.</summary>
	bool isBonusNetworkFor(PlayerTypes eObserver) const;
	/// <summary>Is this plot blockaded against an observing player's team; false for NO_PLAYER.</summary>
	bool isBlockadedFor(PlayerTypes eObserver) const;
	/// <summary>Has an observing player's team a spotter for eInvisible within sight of this plot; false for
	/// NO_PLAYER.</summary>
	bool isSpotterInSightFor(PlayerTypes eObserver, InvisibleTypes eInvisible) const;
	/// <summary>The strongest detection an observing player's team holds on this plot against eInvisible; 0 for
	/// NO_PLAYER.</summary>
	int getSpotIntensityFor(PlayerTypes eObserver, InvisibleTypes eInvisible) const;
	int calculateNatureYield(YieldTypes eIndex, bool bIgnoreFeature = false) const;
	/// <summary>This plot's ground yield as an observing player sees it — the tile's bonus counted only once that
	/// player has revealed it.</summary>
	int calculateNatureYieldFor(PlayerTypes eObserver, YieldTypes eIndex, bool bIgnoreFeature = false) const;
	/// <summary>What to add to this plot's stored yield package so it reads as eObserver sees the tile — signed,
	/// and zero unless that player's view of the tile's bonus differs from the owner's.</summary>
	void getObserverBonusYieldDelta(PlayerTypes eObserver, int (&aiDelta)[NUM_YIELD_TYPES]) const;
	int calculateBestNatureYield(YieldTypes eIndex, PlayerTypes eObserver) const;
	int calculateTotalBestNatureYield(PlayerTypes eObserver) const;
	int calculateImprovementYieldChange(ImprovementTypes eImprovement, YieldTypes eYield) const;
	// What laying this BUILD here would change this plot's yield by -- the improvement it creates, the one it
	// replaces, and any feature or terrain it changes, composed into one answer.
	int calculateBuildYieldChange(BuildTypes eBuild, YieldTypes eYield) const;
	bool hasYield() const;
	int getYieldWithBuild(BuildTypes eBuild, YieldTypes eYield, bool bWithUpgrade) const;

	int64_t getCulture(PlayerTypes eIndex) const;
	int64_t countTotalCulture() const;
	int64_t countFriendlyCulture(TeamTypes eTeam) const;
	PlayerTypes findHighestCulturePlayer(const bool bCountLegacyCulture = true, const bool bCountLastTurn = true) const;
	int calculateCulturePercent(PlayerTypes eIndex, int iExtraDigits = 0) const;
	int calculateTeamCulturePercent(TeamTypes eIndex) const;
	void setCulture(PlayerTypes eIndex, int64_t iNewValue, bool bUpdate, bool bUpdatePlotGroups, const bool bDecay = false);
	void changeCulture(PlayerTypes eIndex, int64_t iChange, bool bUpdate);
	int countNumAirUnits(TeamTypes eTeam) const;
	int countNumAirUnitCargoVolume(TeamTypes eTeam) const;
	int airUnitSpaceAvailable(TeamTypes eTeam) const;
	int countAirInterceptorsActive(TeamTypes eTeam) const;

	int getFoundValue(PlayerTypes eIndex);
	bool isBestAdjacentFound(PlayerTypes eIndex);
	void clearFoundValue(PlayerTypes eIndex);
	void setFoundValue(PlayerTypes eIndex, int iNewValue);

	int getPlayerCityRadiusCount(PlayerTypes eIndex) const;
	bool isPlayerCityRadius(PlayerTypes eIndex) const;
	void changePlayerCityRadiusCount(PlayerTypes eIndex, int iChange);

	int getPlotGroupId(PlayerTypes ePlayer) const;
	CvPlotGroup* getPlotGroup(PlayerTypes ePlayer) const;
	CvPlotGroup* getOwnerPlotGroup() const;
	void setPlotGroup(PlayerTypes ePlayer, CvPlotGroup* pNewValue, bool bRecalculateBonuses = true);
	void updatePlotGroup();
	void updatePlotGroup(PlayerTypes ePlayer, bool bRecalculate = true, bool bRecalculateBonuses = true);

	void clearVisibilityCounts();
	int getVisibilityCount(TeamTypes eTeam) const;
	void changeVisibilityCount(TeamTypes eTeam, int iChange, InvisibleTypes eSeeInvisible, bool bUpdatePlotGroups, int iIntensity = 0, int iUnitID = 0);

	int getDangerCount(int /*PlayerTypes*/ ePlayer) const;
	void setDangerCount(int /*PlayerTypes*/ ePlayer, int iNewCount);

	int getStolenVisibilityCount(TeamTypes eTeam) const;
	void changeStolenVisibilityCount(TeamTypes eTeam, int iChange);

	int getLastVisibleTurn(TeamTypes eTeam) const;
	void setLastVisibleTurn(TeamTypes eTeam, short turn);

	int getBlockadedCount(TeamTypes eTeam) const;
	void changeBlockadedCount(TeamTypes eTeam, int iChange);
	void resetBlockadedCounts();

	DllExport PlayerTypes getRevealedOwner(TeamTypes eTeam, bool bDebug) const;
	TeamTypes getRevealedTeam(TeamTypes eTeam, bool bDebug) const;
	void setRevealedOwner(TeamTypes eTeam, PlayerTypes eNewValue);
	void updateRevealedOwner(TeamTypes eTeam);

	DllExport bool isRiverCrossing(DirectionTypes eIndex) const;
	void updateRiverCrossing(DirectionTypes eIndex);
	void updateRiverCrossing();

	DllExport bool isRevealed(TeamTypes eTeam, bool bDebug) const;
	void setRevealed(const TeamTypes eTeam, const bool bNewValue, const bool bTerrainOnly, const TeamTypes eFromTeam, const bool bUpdatePlotGroup, const bool bUpdateFog = true);
	bool isAdjacentRevealed(TeamTypes eTeam, bool bDebug = false) const;
	bool isAdjacentNonrevealed(TeamTypes eTeam) const;

	ImprovementTypes getRevealedImprovementType(TeamTypes eTeam, bool bDebug = false) const;
	void setRevealedImprovementType(TeamTypes eTeam, ImprovementTypes eNewValue);

	RouteTypes getRevealedRouteType(TeamTypes eTeam, bool bDebug) const;
	void setRevealedRouteType(TeamTypes eTeam, RouteTypes eNewValue);

	int getBuildProgress(BuildTypes eBuild) const;
	bool changeBuildProgress(BuildTypes eBuild, int iChange, TeamTypes eTeam = NO_TEAM);

	void updateFeatureSymbolVisibility();
	void updateFeatureSymbol(bool bForce = false);

	DllExport bool isLayoutDirty() const; // The plot layout contains bonuses and improvements --- it's, like the city layout, passively computed by LSystems
	DllExport void setLayoutDirty(bool bDirty);
	DllExport bool isLayoutStateDifferent() const;
	DllExport void setLayoutStateToCurrent();
	bool updatePlotBuilder();

	DllExport void getVisibleImprovementState(ImprovementTypes& eType, bool& bWorked) const; // determines how the improvement state is shown in the engine
	DllExport void getVisibleBonusState(BonusTypes& eType, bool& bImproved, bool& bWorked) const; // determines how the bonus state is shown in the engine

	bool shouldUsePlotBuilder() const;
	//CvPlotBuilder* getPlotBuilder() const { return m_pPlotBuilder; }

	DllExport CvRoute* getRouteSymbol() const;
	void updateRouteSymbol(bool bForce = false, bool bAdjacent = false);

	DllExport CvRiver* getRiverSymbol() const;
	void updateRiverSymbol(bool bForce = false, bool bAdjacent = false);
	void updateRiverSymbolArt(bool bAdjacent = true);


	DllExport CvFlagEntity* getFlagSymbol() const;
	DllExport void updateFlagSymbol();
	//	The same repaint, reporting whether it actually happened. The EXE-bound signature above cannot say,
	//	so a caller holding a repaint MARK has no way to know the request was declined.
	bool updateFlagSymbolIfVisible();

	DllExport CvUnit* getCenterUnit() const;
	DllExport CvUnit* getDebugCenterUnit() const;

	CvUnit* getCenterUnit(const bool bForced) const;

	int getInvisibleVisibilityCount(TeamTypes eTeam, InvisibleTypes eInvisible) const;
	bool isSpotterInSight(TeamTypes eTeam, InvisibleTypes eInvisible) const;
	void changeInvisibleVisibilityCount(TeamTypes eTeam, InvisibleTypes eInvisible, int iChange);
	void setSpotIntensity(TeamTypes eTeam, InvisibleTypes eInvisible, int iUnitID, int iIntensity);

	int getNumPlotTeamVisibilityIntensity() const;
	PlotTeamVisibilityIntensity& getPlotTeamVisibilityIntensity(int iIndex);
	int getHighestPlotTeamVisibilityIntensity(InvisibleTypes eInvisibility, TeamTypes eTeam) const;

	static void	NextCachePathEpoch();
	bool HaveCachedPathValidityResult(void* entity, bool bIsAlternateResult, bool& cachedResult) const;
	void CachePathValidityResult(void* entity, bool bIsAlternateResult, bool cachedResult);

	int getNumUnits() const;
	CvUnit* getUnitByIndex(int iIndex) const;
	void addUnit(CvUnit* pUnit, bool bUpdate = true);
	void removeUnit(CvUnit* pUnit, bool bUpdate = true);
	DllExport CLLNode<IDInfo>* nextUnitNode(CLLNode<IDInfo>* pNode) const;
	CLLNode<IDInfo>* prevUnitNode(CLLNode<IDInfo>* pNode) const;
	DllExport CLLNode<IDInfo>* headUnitNode() const;
	CLLNode<IDInfo>* tailUnitNode() const;

	// For iterating over units on a plot
	DECLARE_IDINFO_ITERATOR(CvUnit, unit_iterator)

	unit_iterator beginUnits() const { return unit_iterator(&m_units); }
	unit_iterator endUnits() const { return unit_iterator(); }
	typedef bst::iterator_range<unit_iterator> unit_range;
	unit_range units() const { return unit_range(beginUnits(), endUnits()); }

	safe_unit_iterator beginUnitsSafe() const { return safe_unit_iterator(beginUnits(), endUnits()); }
	safe_unit_iterator endUnitsSafe() const { return safe_unit_iterator(); }
	typedef bst::iterator_range<safe_unit_iterator> safe_unit_range;
	safe_unit_range units_safe() const { return safe_unit_range(beginUnitsSafe(), endUnitsSafe()); }

	// As the plot doesn't own the units they aren't const even if the plot is, so no point in a const unit iterator
	//DECLARE_IDINFO_ITERATOR(const CvUnit, const_unit_iterator)

	//const_unit_iterator beginUnits() const { return const_unit_iterator(&m_units); }
	//const_unit_iterator endUnits() const { return const_unit_iterator(); }
	//typedef bst::iterator_range<const_unit_iterator> const_unit_range;
	//const_unit_range units() const { return const_unit_range(beginUnits(), endUnits()); }

	int getNumSymbols() const;
	CvSymbol* getSymbol(int iID) const;
	CvSymbol* addSymbol();

	void deleteSymbol(int iID);
	void deleteAllSymbols();

	// Script data needs to be a narrow string for pickling in Python
	CvString getScriptData() const;
	void setScriptData(const char* szNewValue);


	bool canTrain(UnitTypes eUnit, bool bTestVisible) const;

	bool isEspionageCounterSpy(TeamTypes eTeam) const;

	DllExport int getAreaIdForGreatWall() const;
	DllExport int getSoundScriptId() const;
	DllExport int get3DAudioScriptFootstepIndex(int iFootstepTag) const;
	DllExport float getAqueductSourceWeight() const;  // used to place aqueducts on the map
	DllExport bool shouldDisplayBridge(CvPlot* pToPlot, PlayerTypes ePlayer) const;
	DllExport bool checkLateEra() const;

	void read(FDataStreamBase* pStream);
	void write(FDataStreamBase* pStream);

protected:
	/// <summary>This plot's ground yields with a named bonus standing on it — the one body the plot's own nature
	/// yield and an observer's view of it both resolve through.</summary>
	void natureYieldsWithBonus(BonusTypes eBonus, bool bIgnoreFeature, int (&aiYields)[NUM_YIELD_TYPES]) const;

/*********************************/
/***** Parallel Maps - Begin *****/
/*********************************/
	bool m_bNull;
/*******************************/
/***** Parallel Maps - End *****/
/*******************************/
	short m_iX;
	short m_iY;
	int m_iArea;
	mutable CvArea *m_pPlotArea;
	short m_iFeatureVariety;
	short m_iOwnershipDuration;
	short m_iUpgradeProgress;
	short m_iCityRadiusCount;
	// The cities whose CURRENT work area covers this plot. Derived, never serialized; typically 0-2 entries, so a
	// plain vector beats any keyed structure at ~9,600 plots under the 32-bit ceiling.
	std::vector<IDInfo> m_workableByCities;
	int m_iRiverID;
	short m_iMinOriginalStartDist;
	short m_iReconCount;
	short m_iRiverCrossingCount;
	mutable int m_iImprovementUpgradeHash;
	mutable int m_iCurrentRoundofUpgradeCache;
	int m_iImprovementCurrentValue;

	// Super Forts *canal* *choke*
	int m_iCanalValue;
	int m_iChokeValue;
	// Super Forts *bombard*
	int m_iDefenseDamage;
	bool m_bBombarded;
	// ! Super Forts

	bool m_bStartingPlot:1;
	bool m_bHills:1;
	bool m_bNOfRiver:1;
	bool m_bWOfRiver:1;
	bool m_bIrrigated:1;
	bool m_bPotentialCityWork:1;
	bool m_bShowCitySymbols:1;
	bool m_bFlagDirty:1;
	bool m_bPlotLayoutDirty:1;
	bool m_bLayoutStateWorked:1;

	char /*PlayerTypes*/ m_eOwner;
	short /*PlotTypes*/ m_ePlotType;
	short /*TerrainTypes*/ m_eTerrainType;
	short /*FeatureTypes*/ m_eFeatureType;
	short /*BonusTypes*/ m_eBonusType;
	short /*ImprovementTypes*/ m_eImprovementType;
	short /*RouteTypes*/ m_eRouteType;
	char /*CardinalDirectionTypes*/ m_eRiverNSDirection;
	char /*CardinalDirectionTypes*/ m_eRiverWEDirection;

	IDInfo m_plotCity;
	IDInfo m_workingCity;
	IDInfo m_workingCityOverride;

	// Plot danger cache
	mutable int m_iActivePlayerSafeRangeCache;
	mutable int m_iActivePlayerSafeRangeCacheTestMoves;
	mutable bool m_bActivePlayerHasDangerCache;
	mutable bool m_bActivePlayerHasDangerCacheTestMoves;
	mutable bool* m_borderDangerCache;

	static	int m_iGlobalCachePathEpoch;
	mutable int		m_iCachePathEpoch;
	mutable void*	m_cachedPathValidityEntity;
	mutable void*	m_cachedPathAlternateValidityEntity;
	mutable bool	m_cachedPathAlternateValidity;
	mutable bool	m_cachedPathValidity;

	// Super Forts begin *culture*
	//	Koshling - not needed in the C2C implemenattion due to AND's existing
	//	ellision of fort and city culture
	//short* m_aiCultureRangeForts;
	// Super Forts end

	bst::array<short, NUM_YIELD_TYPES> m_aExtraYield;
	// Plot culture accumulates the spread from city culture at ×100 and only DECAYS proportionally, so it is
	// the same accumulating AMOUNT its city-scope source is -- 64-bit for the same reason.
	std::vector<std::pair<PlayerTypes,int64_t> > m_aiCulture;
	std::vector<PlotTeamVisibilityIntensity> m_aPlotTeamVisibilityIntensity;
	unsigned int* m_aiFoundValue;
	char* m_aiPlayerCityRadiusCount;
	int* m_aiPlotGroup; // IDs - keep as int
	short* m_aiVisibilityCount;
	short* m_aiStolenVisibilityCount;
	short* m_aiBlockadedCount;
	char* m_aiRevealedOwner;

	bool* m_abRiverCrossing; // bit vector
	bool* m_abRevealed;

	short* /*ImprovementTypes*/ m_aeRevealedImprovementType;
	short* /*RouteTypes*/ m_aeRevealedRouteType;

	char* m_szScriptData;

	int* m_paiBuildProgress;

	short* m_aiLastSeenTurn;

#ifdef ENABLE_FOGWAR_DECAY
	short m_iVisibilityDecay;
#endif

	//	This array will be sparsely populated on most plots so not worth
	//	an indirection, but look to find a way to use the sparseness to reduce memory usage
	//	at some point
	short* m_aiDangerCount;

	CvFeature* m_pFeatureSymbol;
	CvRoute* m_pRouteSymbol;
	CvRiver* m_pRiverSymbol;
	CvFlagEntity* m_pFlagSymbol;
	CvFlagEntity* m_pFlagSymbolOffset;
	CvUnit* m_pCenterUnit;
	///<summary>The unit this plot last presented as its centre unit; survives a suspended recalculation.</summary>
	IDInfo m_lastPresentedCenterUnit;

	CvPlotBuilder* m_pPlotBuilder; // builds bonuses and improvements

	short** m_apaiInvisibleVisibilityCount;

	/* Koshling - need to cache presence of mountain leaders in mountain plots so that CanMoveThrough calculations don't get bogged down searching unit stacks.
	This is a count of mountain leader units in the plot for each team.
	The array is only created if the plot is a mountain plot and at least one team has a mountain leader present.
	The array is cleared when the last leader leaves, so the memory overhead is low */
	short*	m_aiMountainLeaderCount;
	// ! Koshling

	CLinkList<IDInfo> m_units;

	std::vector<CvSymbol*> m_symbols;

	void doFeature();
	void doCulture();

	void processArea(CvArea* pArea, int iChange);
	void doImprovementUpgrade(const ImprovementTypes eType);

	ColorTypes plotMinimapColor() const;

	// added so under cheat mode we can access protected stuff
	friend class CvGameTextMgr;

// From Lead From Behind by UncutDragon
public:
	bool hasDefender(
		bool bCheckCanAttack,
		PlayerTypes eOwner,
		PlayerTypes eAttackingPlayer = NO_PLAYER,
		const CvUnit* pAttacker = NULL,
		bool bTestAtWar = false,
		bool bTestPotentialEnemy = false,
		bool bTestCanMove = false,
		bool bTestCanFight = false
	) const;
	bool hasStealthDefender(const CvUnit* victim, const bool bReveal = false);


	void countCommander(bool bNewVal, const CvUnit* pUnit);
	void countCommodore(bool bNewVal, const CvUnit* pUnit);
	bool inCommandField(const PlayerTypes ePlayer) const;
	bool inCommandCommodoreField(const PlayerTypes ePlayer) const;


	//	Koshling - add Zobrist hashing of plotGroups to reduce recalculation.
	//	Each plot has a contribution value to any hash it is included in
private:
	// per-plot ISOLATED live-state read surface (see getPlotContext): STORES the plot's CASC_PRED_* verdict bitset,
	// maintained by the spine's plot DOMAIN facts; forwards only the raw substrate ids a read keys on
	PlotContext m_plotContext;
	// the PLOT-scope cascade package (see getCascadePackage); recompute-only, never serialized
	CvCascadePackage<CvPlot> m_cascadePackage;
	int	m_zobristContribution;
	int m_movementCharacteristicsHash;
	bool m_bPlotGroupsDirty;

	std::map<uint8_t, uint16_t> m_commanderCount; // PlayerType : CommanderCount
	std::map<uint8_t, uint16_t> m_commodoreCount; // PlayerType : CommodoreCount
	void changeCommanderCount(const PlayerTypes ePlayer, const bool bAdd);
	void changeCommodoreCount(const PlayerTypes ePlayer, const bool bAdd);

	static bool bDeferPlotGroupRecalculation;

	bool updateSymbolsInternal();

protected:
	//	Directly accessed cached pathing info per plot for performance reasons
	volatile mutable int m_pathGenerationSeq;
	mutable CvPathGeneratorPlotInfo* m_currentPathInfo;

public:
	int m_groupGenerationNumber;
	//	Toggle plot in/out of contribution
	void ToggleInPlotGroupsZobristContributors();

	inline int getZobristContribution() const { return m_zobristContribution; }

	inline int getMovementCharacteristicsHash() const { return m_movementCharacteristicsHash; }

	//TB Combat Mod AI
	bool isImprovementUpgradable() const;
	void setImprovementUpgradeCache(const int iNewValue);

	int getInjuredUnitCombatsUnsupportedByHealer(PlayerTypes ePlayer, UnitCombatTypes eUnitCombat, DomainTypes eDomain = NO_DOMAIN) const;
	int getUnitCombatsUnsupportedByHealer(PlayerTypes ePlayer, UnitCombatTypes eUnitCombat, DomainTypes eDomain = NO_DOMAIN) const;
	int getOverloadedUnitCombatsSupportedByHealer(PlayerTypes ePlayer, UnitCombatTypes eUnitCombat, DomainTypes eDomain = NO_DOMAIN) const;

	void unitGameStateCorrections();

	bool isMapCategoryType(MapCategoryTypes eMapCategory) const;
	const std::vector<MapCategoryTypes>& getMapCategories() const;

	int countSeeInvisibleActive(PlayerTypes ePlayer, InvisibleTypes eVisible) const;


protected:
	// AIAndy: Properties
	CvProperties m_Properties;
public:
	CvProperties* getProperties();
	const CvProperties* getPropertiesConst() const;

private:
	void pageGraphicsOut();

protected:
	bool m_bInhibitCenterUnitCalculation;
	bool m_bImprovementUpgradable;

	ECvPlotGraphics::type m_requiredVisibleGraphics;
	ECvPlotGraphics::type m_visibleGraphics;
	CvPlotPaging::paging_handle m_pagingHandle;

public:
	//
	// Algorithm/range helpers
	//
	struct fn {
		DECLARE_MAP_FUNCTOR_1(CvPlot, void, updateRevealedOwner, TeamTypes);
		DECLARE_MAP_FUNCTOR_1(CvPlot, void, setWorkingCityOverride, const CvCity*);

		DECLARE_MAP_FUNCTOR_2(CvPlot, void, updateCulture, bool, bool);
		DECLARE_MAP_FUNCTOR_2(CvPlot, void, updateRouteSymbol, bool, bool);
		DECLARE_MAP_FUNCTOR_2(CvPlot, void, updateRiverSymbol, bool, bool);

		DECLARE_MAP_FUNCTOR_CONST(CvPlot, ImprovementTypes, getImprovementType);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, TerrainTypes, getTerrainType);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, FeatureTypes, getFeatureType);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, TeamTypes, getTeam);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, PlayerTypes, getOwner);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, bool, isOwned);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, bool, isImpassable);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, bool, isIrrigated);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, bool, isFreshWater);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, bool, isLake);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, bool, isWater);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, bool, isInViewport);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, int, getArea);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, const CvArea*, area);
		DECLARE_MAP_FUNCTOR_CONST(CvPlot, const CvCity*, getWorkingCityOverride);

		DECLARE_MAP_FUNCTOR_CONST_1(CvPlot, bool, isConnectedToCapital, PlayerTypes);
		DECLARE_MAP_FUNCTOR_CONST_1(CvPlot, BonusTypes, getBonusType, TeamTypes);
		DECLARE_MAP_FUNCTOR_CONST_1(CvPlot, int, getBlockadedCount, TeamTypes);
		DECLARE_MAP_FUNCTOR_CONST_1(CvPlot, bool, isBombardable, const CvUnit*);

		DECLARE_MAP_FUNCTOR_CONST_2(CvPlot, bool, isCity, bool, TeamTypes);
		DECLARE_MAP_FUNCTOR_CONST_2(CvPlot, bool, isRevealed, TeamTypes, bool);
		DECLARE_MAP_FUNCTOR_CONST_2(CvPlot, bool, isVisible, TeamTypes, bool);

		DECLARE_MAP_FUNCTOR_CONST_2(CvPlot, bool, isPlotGroupConnectedBonus, PlayerTypes, BonusTypes);
	};
};

#endif // CvPlot_h__
