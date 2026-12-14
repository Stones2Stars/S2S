//
//	CityContext -- the ONE derivation of the city's stored blocks (see the header for what each block is and the
//	vicinity split against the enabler), plus the forwards for the raw data CvCity already holds O(1).
//
//	docs/architecture/patterns.md §DRY (single implementation): each stored fact is derived by calling the SAME engine accessor a read used to call --
//	once, at maintenance time, instead of once per read. No predicate's logic is re-implemented here.
//
//	CONSTRAINT: refreshAreaFacts reads the CENTRE plot's neighbours' CvArea, so it is valid only once the map is
//	settled -- CvPlot::area() is NULL for a plot whose area has not been assigned. ⚑ The guarantee is STRUCTURAL
//	rather than a guard: every route that reaches it needs a CITY to exist, and a city cannot exist before the map
//	has settled. World generation and the save read announce their plot facts while no city stands, so the radius
//	sweep finds nobody and the derivation is never entered; the area-recalculated fact re-runs it after a
//	wholesale reassignment. There is deliberately NO staleness check on the read side: a fact that fails to fire leaves the
//	value visibly wrong rather than being silently rebuilt (docs/cascade.md §A SELF-HEAL IS THE FOSSIL OF A MISSING EMIT).
//

#include "CvGameCoreDLL.h"
#include "CityContext.h"
#include "CvPlot.h"
#include "CvCity.h"
#include "CvArea.h"             // refreshAreaFacts -- the area tile count the AREA_SIZE read is served from
#include "CvProperties.h"       // propertyValue -- the PROPERTY_ band read forward
#include "CvGameCoreUtils.h"    // plotDirection / plotCity -- the centre plot's neighbours + the radius-city inverse
#include "CvMap.h"              // plotByIndex -- a fact's iSrcLoc resolution
#include <vector>
#include "AI/CvPlayerAI.h"      // GET_PLAYER (the owner forward: state religion / policies)
#include "EmpireContext.h"      // the owner's empire aggregate (policies)
#include "CvCondition.h"    // CASC_PRED_* -- the shared HAS_/IS_ plot predicate ids plotAttrs keys on
#include "CvPlotGroup.h"    // the network's own held-resource list -- the census's other half
#include "Cascade/CvCascadeChannelRegistry.h"   // reportBonusStores -- the bonus-store census
#include "Defines/CvGlobals.h"            // GC -- the bonus / religion domain sizes the derivations walk
#include "Conditions/CvConditionEval.h"   // CvCascadeEvalCtx -- fillEvalCtx
#include "Infos/CvClassificationIds.h"    // CLS_AMENITY_* -- the generated amenity ids
#include "Spine/CvEventSpine.h"           // the amenity CROSSING facts consumers route on
#include "Infos/CvBuildingInfo.h"         // the grantor's `amenities` block (the city-local grantor)
#include "Infos/CvCivicInfo.h"            // the EMPIRE-scope grantor's `amenities` block
#include "Infos/CvClassificationRegistry.h"   // cachedKeyId -- the by-key amenity read's memoized id resolve
#include "Enabler/CvEnablerKernel.h"          // infoFor / addEdge -- the tech's own obsoletes edge (the corp-active tech leg)
#include <set>

void CityContext::onPlotChanged(const CvPlot* plot, int sign)
{
	if (plot == NULL)
		return;
	// Fold the plot's STORED CASC_PRED_* verdict bitset into plotAttrs (+1 on enter, -1 on leave). COUNTS only --
	// the plot itself is never stored. The bitset IS the fold's only source, so plotAttrs is literally the sum of
	// the member plots' bits: one vocabulary at two granularities, which therefore cannot drift and needs no second
	// derivation here (PlotContext keeps the bits current off its own consumer).
	const unsigned int attributeBits = plot->getPlotContext().attributeBits();
	for (int predicateId = 0; predicateId < 32; ++predicateId)
	{
		if ((attributeBits & (1u << predicateId)) != 0)
		{
			plotAttrs.add(predicateId, sign);
		}
	}
}

// A member plot's OWN bit crossed. One ±1, on the bit the fact named -- nothing is re-derived and nothing is
// re-read from the plot ([contexts.md]: the fact SETS the count it names).
void CityContext::onPlotPredicateChanged(int iPredicateId, int iSign) const
{
	plotAttrs.add(iPredicateId, iSign);
}

void CityContext::clear() const
{
	plotAttrs.clear();
	m_vicinityAll.clear();
	m_vicinityOwned.clear();
	m_vicinityForeign.clear();
	m_vicinityWorked.clear();
	m_onSite.clear();
	m_areaId = -1;
	m_areaTileCount = 0;
	m_governmentCenterDistance = 0;
	m_maxAdjacentWaterTiles = 0;
	m_holyCityCount = 0;
	m_headquartersCount = 0;
	m_activeCorporations.clear();   // a recycled city must not remember another city's verdicts
	// ⚠ The AMENITY state is NOT cleared here -- it is not this context's to clear. `CvCity::reset` zeroes its own
	// amenity context, the same way it resets its enabler and its operating set, because a city is recycled out of
	// an FFreeListTrashArray and a delta store is correct only from a known zero.
}

// ---- the ONE derivation per stored block ------------------------------------------------------------------------


namespace
{
	///<summary>Announce one of the city's stored counts moving from iOldCount to iNewCount, once the store holds
	/// it: emitAdded with the rise, or emitRemoved with the fall.</summary>
	void cc_announceCountMove(const CvCity& city, int iOldCount, int iNewCount,
		void (*emitAdded)(int, int, int), void (*emitRemoved)(int, int, int))
	{
		if (iNewCount > iOldCount)
		{
			emitAdded(city.getID(), city.getOwner(), iNewCount - iOldCount);
		}
		else if (iNewCount < iOldCount)
		{
			emitRemoved(city.getID(), city.getOwner(), iOldCount - iNewCount);
		}
	}
}

// Re-derive the area facts: the city's area ID, that area's tile count, and the largest ADJACENT water body. The
// area id replaces a per-read plot()->area() chase; the water-body size replaces CvPlot::isCoastalLand's 8-neighbour
// scan, which dereferenced an adjacent water plot's CvArea on EVERY coastal check.
void CityContext::refreshAreaFacts() const
{
	const int iOldAreaTileCount = m_areaTileCount;
	m_areaId = -1;
	m_areaTileCount = 0;
	m_maxAdjacentWaterTiles = 0;
	if (m_city == NULL)
	{
		return;
	}
	const CvPlot* pCentrePlot = m_city->plot();
	if (pCentrePlot != NULL)
	{
		m_areaId = pCentrePlot->getArea();
		const CvArea* pArea = pCentrePlot->area();
		if (pArea != NULL)
		{
			m_areaTileCount = pArea->getNumTiles();
		}
		// A water city plot is never coastal LAND, matching CvPlot::isCoastalLand's own first test.
		if (!pCentrePlot->isWater())
		{
			for (int iDirection = 0; iDirection < NUM_DIRECTION_TYPES; ++iDirection)
			{
				const CvPlot* pAdjacentPlot = plotDirection(pCentrePlot->getX(), pCentrePlot->getY(), (DirectionTypes)iDirection);
				if (pAdjacentPlot == NULL || !pAdjacentPlot->isWater())
				{
					continue;
				}
				const CvArea* pAdjacentArea = pAdjacentPlot->area();
				if (pAdjacentArea == NULL)
				{
					continue;   // the map is unsettled; the maintainer re-runs this once it is
				}
				if (pAdjacentArea->getNumTiles() > m_maxAdjacentWaterTiles)
				{
					m_maxAdjacentWaterTiles = pAdjacentArea->getNumTiles();
				}
			}
		}
	}
	cc_announceCountMove(*m_city, iOldAreaTileCount, m_areaTileCount, emitCityAreaSizeAdded, emitCityAreaSizeRemoved);
}

// The DISTANCE_TO_GOVERNMENT_CENTER store, an event-triggered recalc
// ([docs/cascade/13-context-maintained-events.md] § THE SANCTIONED EXCEPTION).
void CityContext::refreshGovernmentCenterDistance() const
{
	const int iOldDistance = m_governmentCenterDistance;
	m_governmentCenterDistance = 0;
	if (m_city == NULL)
	{
		return;
	}
	if (!m_city->isGovernmentCenter())
	{
		int iNearest = -1;
		foreach_(const CvCity* pLoopCity, GET_PLAYER(m_city->getOwner()).cities())
		{
			if (pLoopCity == m_city || !pLoopCity->isGovernmentCenter())
			{
				continue;
			}
			const int iDistance = plotDistance(m_city->getX(), m_city->getY(), pLoopCity->getX(), pLoopCity->getY());
			if (iNearest < 0 || iDistance < iNearest)
			{
				iNearest = iDistance;
			}
		}
		m_governmentCenterDistance = (iNearest > 0) ? iNearest : 0;
	}
	cc_announceCountMove(*m_city, iOldDistance, m_governmentCenterDistance,
		emitCityGovernmentCenterDistanceAdded, emitCityGovernmentCenterDistanceRemoved);
}

// The CORPORATION-ACTIVE verdict store (see the header): re-read the ONE engine implementation, announce only a
// genuine crossing. The engine keeps owning the verdict's computation -- this neither re-derives a leg nor caches
// for the read side (hasActiveCorporation stays live).
void CityContext::refreshCorporationActive(int iCorporation) const
{
	if (m_city == NULL || iCorporation < 0 || iCorporation >= GC.getNumCorporationInfos())
	{
		return;
	}
	if ((int)m_activeCorporations.size() != GC.getNumCorporationInfos())
	{
		m_activeCorporations.assign(GC.getNumCorporationInfos(), 0);
	}
	const bool bActiveNow = m_city->isActiveCorporation((CorporationTypes)iCorporation);
	if ((m_activeCorporations[iCorporation] != 0) == bActiveNow)
	{
		return;
	}
	m_activeCorporations[iCorporation] = bActiveNow ? 1 : 0;
	if (bActiveNow)
	{
		emitCityCorporationActiveAdded(m_city->getID(), m_city->getOwner(), iCorporation);
	}
	else
	{
		emitCityCorporationActiveRemoved(m_city->getID(), m_city->getOwner(), iCorporation);
	}
}

void CityContext::refreshAllCorporationsActive() const
{
	for (int iCorporation = 0; iCorporation < GC.getNumCorporationInfos(); ++iCorporation)
	{
		refreshCorporationActive(iCorporation);
	}
}

// ±1 from the fact that names the designation. ⛔ Never a recount: the store is zeroed at owner reset and every
// designation announces both ends, so the count IS the number of live designations at every instant.
void CityContext::changeHolyCityCount(int iChange) const
{
	m_holyCityCount += iChange;
	FASSERT_NOT_NEGATIVE(m_holyCityCount);
}

void CityContext::changeHeadquartersCount(int iChange) const
{
	m_headquartersCount += iChange;
	FASSERT_NOT_NEGATIVE(m_headquartersCount);
}


// The AMENITY reads are FORWARDS: the state is owned by CvCity's AmenityContext, which owns its storage, its
// maintenance and the facts that drive it in one place (Engine/AmenityContext.h). This context stores none of
// it and no caller reaches the amenity context THROUGH here.
bool CityContext::hasAmenity(int iAmenityId) const
{
	return m_city != NULL && m_city->amenity().has(iAmenityId);
}

int CityContext::amenityCount(int iAmenityId) const
{
	return m_city != NULL ? m_city->amenity().count(iAmenityId) : 0;
}

bool CityContext::hasAmenityKey(int& iIdCache, const char* szKey) const
{
	return m_city != NULL && m_city->amenity().hasKey(iIdCache, szKey);
}

// ---- the STORED reads: O(1) fetches over the blocks above -------------------------------------------------------

const ContextDict& CityContext::vicinityTier(CvCascVicinity eTier) const
{
	switch (eTier)
	{
	case CASC_VIC_OWNED:  return m_vicinityOwned;
	case CASC_VIC_WORKED: return m_vicinityWorked;
	default:              return m_vicinityAll;   // the composed bands are assembled by the caller below
	}
}

// ⚖ THE BANDS ARE CARVED OUT OF `all`, because NEUTRAL IS THE DEFAULT -- no owner means neutral (owner). So the
// residual `all − owned − foreign` IS the neutral count and nothing has to store or announce it.
bool CityContext::hasVicinityBonusAt(int eBonus, CvCascVicinity eTier) const
{
	if (eBonus < 0)
	{
		return false;
	}
	switch (eTier)
	{
	// crossBorder = ANY ownership, which is the total itself.
	case CASC_VIC_CROSSBORDER:
		return m_vicinityAll.has(eBonus);
	// The DEFAULT band: owned + neutral, NOT foreign -- i.e. everything except the foreign-owned tiles.
	// ⚠ Counted, not OR'd: two radius tiles can carry the same bonus under different ownership, so the test is
	// "is there a non-foreign one", which only the arithmetic answers.
	case CASC_VIC_NONE:
		return (m_vicinityAll.count(eBonus) - m_vicinityForeign.count(eBonus)) > 0;
	// ON SITE: the resource is actually AVAILABLE here -- an owned radius tile whose improvement TRADES it.
	// ⛔ It does NOT consult the network, and that is the ruling rather than an omission: onSite and traded are two
	// COMPLETELY SEPARATE lists, neither derivable from the other, because you can hold a resource on site and not
	// in trade -- having traded your only copy to another civ (owner). ⚠ This is the MAP half; a caller answering a
	// `connection:"vicinity"` atom unions it with the enabler's active-building supply, exactly as it does for
	// every other tier (the header's VICINITY SPLIT) -- a herd building and an improved herd tile are the same act.
	case CASC_VIC_ONSITE:
		return m_onSite.has(eBonus);
	default:
		return vicinityTier(eTier).has(eBonus);
	}
}

// A radius tile's bonus moved, or its ownership moved it between partitions. THE ONE WRITE POINT.
void CityContext::applyVicinityBonus(int iBonus, CityVicinityPartition ePartition, int iSign) const
{
	if (iBonus < 0)
	{
		return;
	}
	switch (ePartition)
	{
	case CITYVIC_ALL:     m_vicinityAll.add(iBonus, iSign);     break;
	case CITYVIC_OWNED:   m_vicinityOwned.add(iBonus, iSign);   break;
	case CITYVIC_FOREIGN: m_vicinityForeign.add(iBonus, iSign); break;
	case CITYVIC_WORKED:  m_vicinityWorked.add(iBonus, iSign);  break;
	case CITYVIC_ONSITE:  m_onSite.add(iBonus, iSign);          break;
	}
}

// The OBTAINED read composes the two stores, which is exactly the engine's own shape: its vicinity check is gated on
// the city HAVING the bonus at all before it looks at any tile, so a resource whose TechCityTrade gate is shut reads
// false even with the tile sitting in the radius. Composing at the read keeps the two derivations independent of
// each other's ordering.

// FORWARDED, never stored: the count belongs to the plot group, which owns it O(1), and the city relays it through
// its group pointer ([state-repositories.md]). A third copy here bought nothing and cost a sweep of every bonus on
// every fact that could move one, so what is forwarded is the city's own gated read.
int  CityContext::tradedBonusCount(int eBonus) const
{
	if (eBonus < 0)
	{
		return 0;
	}
	if (m_city == NULL)
	{
		return 0;
	}
	return m_city->getNumBonuses((BonusTypes)eBonus);
}
void CityContext::collectBonusStores(std::vector<int>& tradedOut, std::vector<int>& onSiteOut) const
{
	tradedOut.clear();
	onSiteOut.clear();
	// The traded half comes from the city's own held-set enumeration, which resolves through the same gates the
	// per-bonus read does -- so this list and tradedBonusCount answer the same question by construction.
	if (m_city != NULL)
	{
		m_city->collectHeldBonuses(tradedOut);
	}
	std::map<int, int>::const_iterator it;
	for (it = m_onSite.m.begin(); it != m_onSite.m.end(); ++it)
	{
		if (it->second > 0) { onSiteOut.push_back(it->first); }
	}
}

void CityContext::reportBonusStoreCensus() const
{
	if (m_city == NULL)
	{
		return;
	}
	// TRADED is the city's GATED held set -- the network list after the tech-trade / minted gates, plus what its
	// corporations produce. It is reported beside the RAW network list below precisely because the two differ:
	// a gap between them is a gate biting, which is a different failure from an empty group and is invisible
	// unless both are shown.
	std::vector<int> kHeld;
	m_city->collectHeldBonuses(kHeld);
	const int iTraded = (int)kHeld.size();
	// ...and the NETWORK LIST beside it, so a city reading zero traded can be told apart from a plot group that
	// holds nothing to begin with. Two different failures, one observable without this pair.
	const CvPlotGroup* pPlotGroup = m_city->plotGroup(m_city->getOwner());
	const int iNetworkList = (pPlotGroup != NULL) ? (int)pPlotGroup->getBonuses().size() : -1;
	CascadeChannelRegistry::reportBonusStores((int)m_city->getOwner(), m_city->getID(),
		(int)m_onSite.m.size(), (int)m_vicinityAll.m.size(), (int)m_vicinityOwned.m.size(),
		(int)m_vicinityWorked.m.size(), iTraded, iNetworkList);
}

int  CityContext::areaId() const                     { return m_areaId; }
int  CityContext::areaSize() const                   { return m_areaTileCount; }
int  CityContext::governmentCenterDistance() const   { return m_governmentCenterDistance; }
// A water body always has at least one tile, so the > 0 test is what distinguishes "no adjacent water at all" from a
// zero threshold -- without it a landlocked city would read coastal at iMinWaterSize 0.
bool CityContext::isCoastal(int iMinWaterSize) const { return m_maxAdjacentWaterTiles > 0 && m_maxAdjacentWaterTiles >= iMinWaterSize; }
bool CityContext::isHolyCityAny() const              { return m_holyCityCount > 0; }

// --- forwarding accessors: read the bound CvCity / its owner; no stored copy (owner: don't duplicate available state) ---
int  CityContext::population() const           { return m_city != NULL ? m_city->getPopulation() : 0; }
const OperatingBuildings* CityContext::operatingBuildings() const
{ return m_city != NULL ? &m_city->m_operatingBuildings : NULL; }
//  Power is an AMENITY (owner), so this reads the fold it lives in rather than forwarding to a counter.
int  CityContext::power() const                { return amenityCount(CLS_AMENITY_PROVIDES_POWER); }
bool CityContext::isPowered() const            { return m_city != NULL && m_city->isPowered(); }
bool CityContext::hasReligion(int eReligion) const   { return m_city != NULL && m_city->isHasReligion((ReligionTypes)eReligion); }
bool CityContext::isHolyCityOf(int eReligion) const  { return m_city != NULL && m_city->isHolyCity((ReligionTypes)eReligion); }
bool CityContext::hasCorporation(int eCorp) const    { return m_city != NULL && m_city->isHasCorporation((CorporationTypes)eCorp); }
bool CityContext::hasActiveCorporation(int eCorp) const { return m_city != NULL && m_city->isActiveCorporation((CorporationTypes)eCorp); }
bool CityContext::isHeadquartersOf(int eCorp) const  { return m_city != NULL && m_city->isHeadquarters((CorporationTypes)eCorp); }
bool CityContext::isHeadquartersAny() const          { return m_headquartersCount > 0; }
bool CityContext::isCapital() const            { return m_city != NULL && m_city->isCapital(); }
bool CityContext::isHomeArea() const           { return m_city != NULL && m_city->isHomeArea(); }
bool CityContext::isGovernmentCenter() const   { return m_city != NULL && m_city->isGovernmentCenter(); }
bool CityContext::hasFreshWaterAccess() const  { return m_city != NULL && m_city->hasFreshWater(); }
int  CityContext::propertyValue(int eProperty) const
{
	if (m_city == NULL)
		return 0;
	return m_city->getPropertiesConst()->getValueByProperty((PropertyTypes)eProperty);
}
// The §3.7 `per` count domains. FORWARDS, not stores: the city already maintains its specialist
// population O(1), and the improved-plot count is asked of the city that owns the radius.
// ⚠ specialistCount answers the ASSIGNED population; the typed-free ledger is not folded in because
// the city no longer carries that member -- when it is restored, it is added HERE.
// ⚠ improvedPlotCount walks the city's radius per call. It is evaluated at package-rebuild and
// per-decision cadence, never on a read path, but the standing target is the id-keyed radius
// dictionary on this context ([contexts.md]) -- this is the read that wants it.
int  CityContext::specialistCount() const
{
	if (m_city == NULL)
		return 0;
	return m_city->getSpecialistPopulation();
}

int  CityContext::improvedPlotCount(int eImprovement) const
{
	if (m_city == NULL || eImprovement < 0)
		return 0;
	return m_city->countNumImprovedPlots((ImprovementTypes)eImprovement, false);
}

int  CityContext::numWorldWonders() const
{
	if (m_city == NULL)
		return 0;
	return m_city->getNumWorldWonders();
}

int  CityContext::numTeamWonders() const
{
	if (m_city == NULL)
		return 0;
	return m_city->getNumTeamWonders();
}

int  CityContext::numNationalWonders() const
{
	if (m_city == NULL)
		return 0;
	return m_city->getNumNationalWonders();
}

int  CityContext::ownCulturePercent() const
{
	if (m_city == NULL || m_city->plot() == NULL)
		return 0;
	return m_city->plot()->calculateCulturePercent(m_city->getOwner());
}
int  CityContext::netHappiness() const         { return m_city != NULL ? m_city->netHappiness() : 0; }
int  CityContext::netHealth() const            { return m_city != NULL ? m_city->netHealth() : 0; }
int  CityContext::religionCount() const        { return m_city != NULL ? m_city->getReligionCount() : 0; }
int  CityContext::owner() const                { return m_city != NULL ? (int)m_city->getOwner() : (int)NO_PLAYER; }
int  CityContext::team() const                 { return m_city != NULL ? (int)m_city->getTeam() : (int)NO_TEAM; }
const CvPlot* CityContext::cityPlot() const    { return m_city != NULL ? m_city->plot() : NULL; }
const CvPlot* CityContext::radiusPlot(int iRingIndex) const { return m_city != NULL ? m_city->getCityIndexPlot(iRingIndex) : NULL; }
bool CityContext::hasBuilding(int eBuilding) const   { return m_city != NULL && eBuilding >= 0 && m_city->hasBuilding((BuildingTypes)eBuilding); }

int CityContext::groupBuildingCount(int iGroup) const
{
	int iCount = 0;
	if (m_city != NULL && iGroup >= 0)
	{
		foreach_(const BuildingTypes eHeld, m_city->getHasBuildings())
		{
			if (GC.getBuildingInfo(eHeld).isInGroup(iGroup))
			{
				++iCount;
			}
		}
	}
	return iCount;
}
// MIN_INT when the city does not hold it -- getBuildingData answers that sentinel for an absent building, and a
// build YEAR is legitimately negative, so absence cannot be signalled by sign.
int  CityContext::buildingBuildYear(int eBuilding) const
{
	if (m_city == NULL || eBuilding < 0 || !m_city->hasBuilding((BuildingTypes)eBuilding))
	{
		return MIN_INT;
	}
	return m_city->getBuildingData((BuildingTypes)eBuilding).iTimeBuilt;
}
int  CityContext::stateReligion() const        { return m_city != NULL ? (int)GET_PLAYER(m_city->getOwner()).getStateReligion() : -1; }
bool CityContext::hasPolicy(int ePolicy) const { return m_city != NULL && GET_PLAYER(m_city->getOwner()).policies().has(ePolicy); }

// The realized-yield group forward: the bound city's own group read, handed on unchanged -- no store, no mirror, no
// second derivation (contexts.md STORES vs FORWARDS: forwarding raw data the object already holds O(1) is not
// duplication; storing a second copy of it would be). The out-array is FULLY DEFINED on every path, so an unbound
// context zero-fills rather than leaving caller memory untouched.
void CityContext::yields(int (&realizedYields)[NUM_YIELD_TYPES]) const
{
	if (m_city == NULL)
	{
		for (int iYield = 0; iYield < NUM_YIELD_TYPES; ++iYield)
		{
			realizedYields[iYield] = 0;
		}
		return;
	}
	m_city->getYields(realizedYields);
}

// The realized-commerce group forward: the bound city's own group read, handed on unchanged -- the split itself
// lives on the calc surface, so nothing about it is repeated here. The out-array is FULLY DEFINED on every path,
// so an unbound context zero-fills rather than leaving caller memory untouched.
void CityContext::commerces(int (&realizedCommerces)[NUM_COMMERCE_TYPES]) const
{
	if (m_city == NULL)
	{
		for (int iCommerce = 0; iCommerce < NUM_COMMERCE_TYPES; ++iCommerce)
		{
			realizedCommerces[iCommerce] = 0;
		}
		return;
	}
	m_city->getCommerces(realizedCommerces);
}

// Fill the CITY half of the eval ctx from the bound city (the context IS the eval state -- no raw pointer leaks to
// the caller; the ctx it fills is what the ONE evaluator reads). EmpireContext::fillEvalCtx fills player/team.
void CityContext::fillEvalCtx(CvCascadeEvalCtx& ec) const
{
	//	The ctx is handed the SILOS, never the objects holding them ([contexts.md]). A city binds its own plot's
	//	context alongside its own, because a city-scope evaluation reads plot facts AT the city centre.
	ec.cityContext = this;
	ec.plotContext = (m_city != NULL) ? &m_city->plot()->getPlotContext() : NULL;
	//	The ENABLER's derived output, fed in rather than re-derived: the ctx's active / obsolete / provided sets
	//	point at the city's own standing set (enabler.md §3.2), so a building-presence or vicinity-provides
	//	predicate reads the cascade-computed verdict and never the engine's (docs/specs/validation.md §pollution guardrail (zero legacy ride-in)).
	const OperatingBuildings* pOperating = operatingBuildings();
	if (pOperating != NULL)
	{
		ec.activeBuildings = &pOperating->active;
		ec.obsoleteBuildings = &pOperating->obsolete;
		ec.vicinityProvidedBonuses = &pOperating->provided;
	}
}

// ============================================================================================================
//	THE STORE'S OWN SPINE CONSUMER -- storage, maintenance and the declared facts in ONE place (owner).
// ============================================================================================================

namespace
{
	// One buffered in-read membership fact: plot index + the assigned city's (owner, id).
	// ⚠ THE BUFFER IS AN ORDERING FACT, NOT A STALENESS MECHANISM. At load the map streams BEFORE the players, so
	// CvPlot::read announces a plot's working city while that city does not yet exist to fold into. The facts are
	// therefore held and applied ONCE after the stream ends -- the "apply once after the stream ends" option of
	// the enabler.md par.7.1 order rule, never the mixed form.
	// ⚑ The plot BITS need no such treatment: by then every plot has announced its own substrate facts and the
	// per-bit table has settled them, so the drain folds final values.
	struct CityContextMembershipFact
	{
		int iPlotIndex;
		int iOwner;
		int iCityId;
	};

	std::vector<CityContextMembershipFact> s_bufferedMembership;

	CvCity* cc_cityFor(int iOwner, int iCityId)
	{
		if (iOwner < 0 || iOwner >= MAX_PLAYERS || iCityId < 0)
		{
			return NULL;
		}
		return GET_PLAYER((PlayerTypes)iOwner).getCity(iCityId);
	}

	// A member plot's bit moved: it lands on the city that WORKS the plot, which is the city whose plotAttrs the
	// plot is a member of.
	void cc_applyPredicate(int iPlotIndex, int iPredicateId, int iSign)
	{
		if (iPlotIndex < 0)
		{
			return;
		}
		const CvPlot* pPlot = GC.getMap().plotByIndex(iPlotIndex);
		if (pPlot == NULL)
		{
			return;
		}
		const CvCity* pCity = pPlot->getWorkingCity();
		if (pCity != NULL)
		{
			pCity->getCityContext().onPlotPredicateChanged(iPredicateId, iSign);
		}
	}

	// ⚖ WHICH OWNERSHIP BAND a radius tile falls in FOR A GIVEN CITY. NEUTRAL is not a case: no owner means the
	// tile contributes to `all` alone, and the neutral count is the residual (owner).
	// ⚠ Returns whether an ownership band applies at all -- an unowned tile has none.
	bool cc_ownershipBand(int iPlotOwner, int iCityOwner, CityVicinityPartition& eBand)
	{
		if (iPlotOwner < 0)
		{
			return false;   // unowned == neutral == the residual
		}
		eBand = (iPlotOwner == iCityOwner) ? CITYVIC_OWNED : CITYVIC_FOREIGN;
		return true;
	}

	// ⚖ THE PLOT KNOWS WHICH CITIES MAY WORK IT -- read its own `workableBy` membership, never a radius inverse.
	// The CITY defines its potential work area (it GROWS with culture), and it hands that definition to the plots
	// as an ordinary membership; so this is an EXACT list, and a growing radius reaches the store as a fact rather
	// than as something a walk has to rediscover.
	template <class TAction>
	void cc_forEachWorkableCity(const CvPlot* pPlot, TAction action)
	{
		if (pPlot == NULL)
		{
			return;
		}
		const std::vector<IDInfo>& kCities = pPlot->workableByCities();
		for (std::vector<IDInfo>::const_iterator it = kCities.begin(); it != kCities.end(); ++it)
		{
			const CvCity* pCity = cc_cityFor((int)it->eOwner, it->iID);
			if (pCity != NULL)
			{
				action(pCity);
			}
		}
	}

	// ⚖ A CITY COUNTS A TILE'S BONUS ONLY ONCE ITS OWN TEAM SEES IT. Reveal belongs to whoever SEES the plot, never
	// to its owner, so every band -- on site included -- is booked against the asking city's team.
	int cc_plotBonusSeenBy(const CvPlot* pPlot, const CvCity* pCity)
	{
		if (pPlot == NULL || pCity == NULL || !pPlot->getPlotContext().isBonusRevealedTo((int)pCity->getTeam()))
		{
			return (int)NO_BONUS;
		}
		return (int)pPlot->getBonusType(NO_TEAM);
	}

	// A radius tile's bonus became visible or invisible to one TEAM: for every city of that team that can work the
	// tile it moves `all`, the ownership band the tile falls in for that city, on site where the tile serves that
	// bonus to its owner's city, and the worked band if that city works it.
	struct ApplyVicinityBonusFromPlot
	{
		const CvPlot* pPlot;
		int iBonus;
		int iTeam;
		int iSign;
		void operator()(const CvCity* pCity) const
		{
			if ((int)pCity->getTeam() != iTeam)
			{
				return;
			}
			const CityContext& kContext = pCity->getCityContext();
			kContext.applyVicinityBonus(iBonus, CITYVIC_ALL, iSign);
			CityVicinityPartition eBand;
			if (cc_ownershipBand((int)pPlot->getOwner(), (int)pCity->getOwner(), eBand))
			{
				kContext.applyVicinityBonus(iBonus, eBand, iSign);
				if (eBand == CITYVIC_OWNED && pPlot->getPlotContext().servedBonus() == iBonus)
				{
					kContext.applyVicinityBonus(iBonus, CITYVIC_ONSITE, iSign);
				}
			}
			if (pPlot->getWorkingCity() == pCity && pPlot->isBeingWorked())
			{
				kContext.applyVicinityBonus(iBonus, CITYVIC_WORKED, iSign);
			}
		}
	};

	// A radius tile's OWNERSHIP moved: only the ownership BAND changes -- `all` does not, because the tile and its
	// bonus are still there. The fact NAMES the owner each half is about, which is what makes the withdrawal exact
	// (the plot's own `m_eOwner` has already moved by emit time).
	// ⚑ ON SITE moves on the SAME fact and for the same reason: it is gated on the tile being this city's owner's,
	// so a tile changing hands enters or leaves it while the tile and its improvement stand untouched. ⚠ It rides
	// the tile's SERVED resource, which is not the same as the resource it carries -- an unimproved tile carries
	// one and serves none.
	struct ApplyVicinityOwnerBand
	{
		const CvPlot* pPlot;
		int iPlotOwner;
		int iSign;
		void operator()(const CvCity* pCity) const
		{
			CityVicinityPartition eBand;
			if (!cc_ownershipBand(iPlotOwner, (int)pCity->getOwner(), eBand))
			{
				return;
			}
			const int iBonus = cc_plotBonusSeenBy(pPlot, pCity);
			if (iBonus < 0)
			{
				return;
			}
			pCity->getCityContext().applyVicinityBonus(iBonus, eBand, iSign);
			if (eBand == CITYVIC_OWNED && pPlot->getPlotContext().servedBonus() == iBonus)
			{
				pCity->getCityContext().applyVicinityBonus(iBonus, CITYVIC_ONSITE, iSign);
			}
		}
	};

	// The tile's SERVED-RESOURCE verdict crossed (an improvement that trades it arrived or went, or the resource
	// itself did). It reaches every city that may work the tile, and lands only where the tile is that city's
	// owner's -- the ownership half no per-plot verdict can answer, applied where the asker's own owner is known.
	struct ApplyOnSiteFromPlot
	{
		const CvPlot* pPlot;
		int iBonus;
		int iSign;
		void operator()(const CvCity* pCity) const
		{
			CityVicinityPartition eBand;
			if (cc_ownershipBand((int)pPlot->getOwner(), (int)pCity->getOwner(), eBand) && eBand == CITYVIC_OWNED
				&& pPlot->getPlotContext().isBonusRevealedTo((int)pCity->getTeam()))
			{
				pCity->getCityContext().applyVicinityBonus(iBonus, CITYVIC_ONSITE, iSign);
			}
		}
	};

	// A plot ENTERED / LEFT ONE city's work area -- the membership fact's whole job. Folds that plot's bonus into
	// that city alone: no radius walk, no re-derivation, and the direction comes from the fact's own id.
	// ⚡ THIS IS ALSO THE SEEDING PATH. A city establishing its work area (born, or rebuilt at load) announces one
	// membership fact per plot, so the store fills through the SAME route that maintains it -- there is no separate
	// build pass, and no second mechanism beside the event stream (docs/spine.md §5 (the load reseed)).
	void cc_applyVicinityMembership(const CvPlot* pPlot, const CvCity* pCity, int iSign)
	{
		if (pPlot == NULL || pCity == NULL)
		{
			return;
		}
		const CityContext& kContext = pCity->getCityContext();
		CityVicinityPartition eBand;
		const bool bOwnershipBand = cc_ownershipBand((int)pPlot->getOwner(), (int)pCity->getOwner(), eBand);

		// ON SITE is folded FIRST and independently of the tile's plain bonus, because the two are different
		// questions about the same tile: an unimproved tile carries a resource and serves none, and a tile whose
		// resource is gone can still be the one the improvement stands on. ⚡ This is also the ON-SITE SEEDING
		// PATH -- the map streams before the cities, so at load nothing could announce a served resource to a city
		// that did not exist, and re-establishing the work area folds each tile's CURRENT verdict through exactly
		// the route that maintains it (docs/spine.md §5 (the load reseed): no second build mechanism beside the event stream).
		const int iServedBonus = pPlot->getPlotContext().servedBonus();
		if (iServedBonus >= 0 && bOwnershipBand && eBand == CITYVIC_OWNED
			&& pPlot->getPlotContext().isBonusRevealedTo((int)pCity->getTeam()))
		{
			kContext.applyVicinityBonus(iServedBonus, CITYVIC_ONSITE, iSign);
		}

		const int iBonus = cc_plotBonusSeenBy(pPlot, pCity);
		if (iBonus < 0)
		{
			return;
		}
		kContext.applyVicinityBonus(iBonus, CITYVIC_ALL, iSign);
		if (bOwnershipBand)
		{
			kContext.applyVicinityBonus(iBonus, eBand, iSign);
		}
		if (pPlot->getWorkingCity() == pCity && pPlot->isBeingWorked())
		{
			kContext.applyVicinityBonus(iBonus, CITYVIC_WORKED, iSign);
		}
	}

	void cc_changeHolyCityCount(int iOwner, int iCityId, int iChange)
	{
		const CvCity* pCity = cc_cityFor(iOwner, iCityId);
		if (pCity != NULL)
		{
			pCity->getCityContext().changeHolyCityCount(iChange);
		}
	}

	void cc_changeHeadquartersCount(int iOwner, int iCityId, int iChange)
	{
		const CvCity* pCity = cc_cityFor(iOwner, iCityId);
		if (pCity != NULL)
		{
			pCity->getCityContext().changeHeadquartersCount(iChange);
		}
	}

	// Every city of ONE player re-measures. A city gaining or losing government-centre status moves the answer for
	// all of its siblings, never only for itself.
	void cc_refreshGovernmentCenterDistanceForPlayer(int iOwner)
	{
		if (iOwner < 0 || iOwner >= MAX_PLAYERS)
		{
			return;
		}
		CvPlayer& kPlayer = GET_PLAYER((PlayerTypes)iOwner);
		if (!kPlayer.isAlive())
		{
			return;
		}
		int iLoop = 0;
		for (const CvCity* pCity = kPlayer.firstCity(&iLoop); pCity != NULL; pCity = kPlayer.nextCity(&iLoop))
		{
			pCity->getCityContext().refreshGovernmentCenterDistance();
		}
	}

	// A PLAYER-LEVEL leg of the corporation-active verdict moved (the HQ designation, an obsoleting tech, a
	// policy-carrying civic or trait): every city of that player re-reads. iCorporation -1 = every corporation.
	void cc_refreshCorporationActiveForPlayer(int iOwner, int iCorporation)
	{
		if (iOwner < 0 || iOwner >= MAX_PLAYERS)
		{
			return;
		}
		CvPlayer& kPlayer = GET_PLAYER((PlayerTypes)iOwner);
		if (!kPlayer.isAlive())
		{
			return;
		}
		int iLoop = 0;
		for (const CvCity* pCity = kPlayer.firstCity(&iLoop); pCity != NULL; pCity = kPlayer.nextCity(&iLoop))
		{
			if (iCorporation >= 0)
			{
				pCity->getCityContext().refreshCorporationActive(iCorporation);
			}
			else
			{
				pCity->getCityContext().refreshAllCorporationsActive();
			}
		}
	}

	// The RADIUS-CITY INVERSE: which cities can see this plot. The workable fat cross is symmetric, so the cities
	// that may hold this plot in radius sit at exactly the same offsets around it. Deliberately over-inclusive --
	// a candidate whose radius has since shrunk simply re-derives its own facts and finds nothing changed.
	void cc_refreshAreaFactsAroundPlot(int iPlotIndex)
	{
		if (iPlotIndex < 0)
		{
			return;
		}
		const CvPlot* pPlot = GC.getMap().plotByIndex(iPlotIndex);
		if (pPlot == NULL)
		{
			return;
		}
		for (int iRingIndex = 0; iRingIndex < NUM_CITY_PLOTS; ++iRingIndex)
		{
			const CvPlot* pCandidatePlot = plotCity(pPlot->getX(), pPlot->getY(), iRingIndex);
			if (pCandidatePlot == NULL)
			{
				continue;
			}
			const CvCity* pCity = pCandidatePlot->getPlotCity();
			if (pCity != NULL)
			{
				pCity->getCityContext().refreshAreaFacts();
			}
		}
	}

	void cc_refreshAreaFactsForAllCities()
	{
		for (int iPlayer = 0; iPlayer < MAX_PLAYERS; ++iPlayer)
		{
			CvPlayer& kPlayer = GET_PLAYER((PlayerTypes)iPlayer);
			if (!kPlayer.isAlive())
			{
				continue;
			}
			int iLoop = 0;
			for (const CvCity* pCity = kPlayer.firstCity(&iLoop); pCity != NULL; pCity = kPlayer.nextCity(&iLoop))
			{
				pCity->getCityContext().refreshAreaFacts();
			}
		}
	}

	class CityContextSpineConsumer : public IEventConsumer
	{
	public:
		int wantedKinds() const { return (1 << EVENTKIND_DOMAIN); }
		void onEvent(const CvSpineEvent& kEvent) { CityContext::onSpineEvent(kEvent); }
	};

	CityContextSpineConsumer s_cityContextConsumer;
	bool s_bCityContextRegistered = false;
}

// ⚖ THE DECLARED INTEREST SET. Everything that maintains this store is named here, at the store.
bool CityContext::wantsEvent(int iEventId)
{
	switch (iEventId)
	{
	// A MEMBER PLOT'S OWN BIT crossed -- the ±1 into plotAttrs. This is the route the per-bit fact exists for.
	case SEVT_PLOT_PREDICATE_ADDED:
	case SEVT_PLOT_PREDICATE_REMOVED:
	// MEMBERSHIP: a plot entered or left this city's workable set -- fold its whole current block.
	case SEVT_PLOT_WORKING_CITY_ADDED:
	case SEVT_PLOT_WORKING_CITY_REMOVED:
	// ...and the SUPPLIED half: a resource an active building in this city PRODUCES (json §5a `provides.bonuses`
	// -- an industrial farm supplying every livestock), or a free bonus the city carries.
	case SEVT_CITY_VICINITY_BONUS_ADDED:
	case SEVT_CITY_VICINITY_BONUS_REMOVED:
	// THE VICINITY STORE -- the MAP half of the json §5a supply, fed ±1 per fact and never by a radius walk.
	// (The BUILDING half stays the enabler's operate/provides fixpoint; the reader unions the two.) A tile's bonus
	// reaches a city on its REVEAL fact, because a city counts it only once its own team sees it.
	case SEVT_PLOT_BONUS_REVEALED_ADDED:
	case SEVT_PLOT_BONUS_REVEALED_REMOVED:
	case SEVT_PLOT_OWNER_ADDED:
	case SEVT_PLOT_OWNER_REMOVED:
	case SEVT_PLOT_WORKED_ADDED:
	case SEVT_PLOT_WORKED_REMOVED:
	// THE ON-SITE STORE -- the tile's own SERVED-RESOURCE verdict crossed. ⛔ The plain BONUS pair above cannot
	// stand in for it: that says what the tile CARRIES, this says what it MAKES AVAILABLE, and the improvement
	// half moves without the bonus half ever firing.
	case SEVT_PLOT_SERVED_BONUS_ADDED:
	case SEVT_PLOT_SERVED_BONUS_REMOVED:
	// A land/ocean flip moves the water-body size the neighbourhood's cities read as their coastal facts.
	case SEVT_PLOT_TYPE_ADDED:
	case SEVT_PLOT_TYPE_REMOVED:
	// The designation counts, applied ±1 by the fact that NAMES the designation -- never re-derived.
	case SEVT_CITY_HOLY_CITY_ADDED:
	case SEVT_CITY_HOLY_CITY_REMOVED:
	case SEVT_CITY_HEADQUARTERS_ADDED:
	case SEVT_CITY_HEADQUARTERS_REMOVED:
	// THE CORPORATION-ACTIVE VERDICT LEGS (refreshCorporationActive): each fact below can move one leg of the
	// four-leg engine verdict, so each triggers a re-read that announces only a genuine crossing. Over-inclusion
	// is the safe side of a re-check (enabler.md §5) -- a fact that moved nothing announces nothing.
	case SEVT_CITY_CORPORATION_ADDED:      // leg 1: presence in this city
	case SEVT_CITY_CORPORATION_REMOVED:
	case SEVT_CITY_BONUS_ADDED:            // leg 4: a consumed bonus' has-verdict crossed
	case SEVT_CITY_BONUS_REMOVED:
	case SEVT_EMPIRE_TECH_ADDED:           // leg 3: the obsoleting tech (both directions -- WB can un-research)
	case SEVT_EMPIRE_TECH_REMOVED:
	case SEVT_CIVIC_ADOPTED:               // leg 2: a policy flip (noCorporations / noForeignCorporations)
	case SEVT_EMPIRE_TRAIT_ADDED:
	case SEVT_EMPIRE_TRAIT_REMOVED:
	// A city gaining an owner (founding or acquisition): leg 2 again, and the city's area facts and its distance to
	// the owner's government centres are measured.
	case SEVT_CITY_OWNER_ADDED:
	// A government centre appeared or went: every city of that player re-measures its distance to the nearest one.
	// ⚑ BOTH directions drive the SAME re-measure, and that is not a discriminator the fact has lost: the answer
	// is a MINIMUM over the player's centres, so gaining one and losing one both move it and neither direction
	// tells a city what its new distance is. The fact says WHICH PLAYER's centre set moved; the re-measure says
	// what that means per city.
	case SEVT_CITY_AMENITY_ADDED:
	case SEVT_CITY_AMENITY_REMOVED:
	// Every area id was reassigned, so every city re-reads its area facts. Rare by construction and not
	// addressable per-source, which is why it is announced wholesale rather than being a self-heal.
	case SEVT_AREAS_RECALCULATED:
	// ONE area's tile count moved (a plot flipped land <-> water). m_areaTileCount is a STORED fact here -- the
	// AREA_SIZE token is served from it -- so without this route it is seeded once and then frozen for the game.
	case SEVT_AREA_TILE_ADDED:
	case SEVT_AREA_TILE_REMOVED:
	// A plot ENTERED / LEFT a city's potential work area -- the membership the city defines, and both the
	// maintenance and the seeding path for the vicinity store.
	case SEVT_PLOT_WORKABLE_BY_ADDED:
	case SEVT_PLOT_WORKABLE_BY_REMOVED:
	// The load bracket: buffer the membership facts, drain them once the stream has ended.
	case SEVT_GAME_LOAD_STARTED:
	case SEVT_GAME_LOAD_FINISHED:
		return true;
	default:
		return false;
	}
}

void CityContext::onSpineEvent(const CvSpineEvent& kEvent)
{
	if (!wantsEvent(kEvent.iEventId))
	{
		return;
	}
	switch (kEvent.iEventId)
	{
	// ⛔ Dropped INSIDE the load bracket, deliberately: the cities do not exist yet while the map streams, and the
	// membership drain below folds each plot's FINAL block once they do. Applying here would fold against a city
	// that is not there and then fold the same bits again at the drain.
	case SEVT_PLOT_PREDICATE_ADDED:
		if (!spineGameLoadInProgress())
		{
			cc_applyPredicate(kEvent.iSrcLoc, kEvent.iType, +1);
		}
		break;
	case SEVT_PLOT_PREDICATE_REMOVED:
		if (!spineGameLoadInProgress())
		{
			cc_applyPredicate(kEvent.iSrcLoc, kEvent.iType, -1);
		}
		break;

	case SEVT_PLOT_WORKING_CITY_ADDED:
	case SEVT_PLOT_WORKING_CITY_REMOVED:
	{
		const int iSign = (kEvent.iEventId == SEVT_PLOT_WORKING_CITY_ADDED) ? +1 : -1;
		if (spineGameLoadInProgress())
		{
			// Only the ASSIGNMENT is buffered: a deserializing plot has no prior working city to unfold.
			if (iSign > 0 && kEvent.iA >= 0 && kEvent.iC >= 0 && kEvent.iC < MAX_PLAYERS && kEvent.iSrcLoc >= 0)
			{
				CityContextMembershipFact kFact;
				kFact.iPlotIndex = kEvent.iSrcLoc;
				kFact.iOwner = kEvent.iC;
				kFact.iCityId = kEvent.iA;
				s_bufferedMembership.push_back(kFact);
			}
			break;
		}
		CvCity* pCity = cc_cityFor(kEvent.iC, kEvent.iA);
		const CvPlot* pPlot = (kEvent.iSrcLoc >= 0) ? GC.getMap().plotByIndex(kEvent.iSrcLoc) : NULL;
		if (pCity != NULL && pPlot != NULL)
		{
			pCity->onCityPlotChanged(pPlot, iSign);
		}
		break;
	}

	case SEVT_PLOT_TYPE_ADDED:
	case SEVT_PLOT_TYPE_REMOVED:
		cc_refreshAreaFactsAroundPlot(kEvent.iSrcLoc);
		break;

	// A tile's bonus became visible / invisible to one TEAM. The fact names the bonus and the team, and reveal does
	// not depend on ownership, so a withdrawal resolves against exactly what each city booked.
	case SEVT_PLOT_BONUS_REVEALED_ADDED:
	case SEVT_PLOT_BONUS_REVEALED_REMOVED:
	{
		const CvPlot* pPlot = (kEvent.iSrcLoc >= 0) ? GC.getMap().plotByIndex(kEvent.iSrcLoc) : NULL;
		if (pPlot != NULL && kEvent.iType >= 0)
		{
			ApplyVicinityBonusFromPlot kApply;
			kApply.pPlot = pPlot;
			kApply.iBonus = kEvent.iType;
			kApply.iTeam = kEvent.iA;
			kApply.iSign = (kEvent.iEventId == SEVT_PLOT_BONUS_REVEALED_ADDED) ? +1 : -1;
			cc_forEachWorkableCity(pPlot, kApply);
		}
		break;
	}

	// Ownership moved the tile between BANDS. `all` does not move -- the tile and its bonus are still there.
	case SEVT_PLOT_OWNER_ADDED:
	case SEVT_PLOT_OWNER_REMOVED:
	{
		const CvPlot* pPlot = (kEvent.iSrcLoc >= 0) ? GC.getMap().plotByIndex(kEvent.iSrcLoc) : NULL;
		// Each city counts the tile's bonus as its own team sees it, so the bonus resolves per city inside the apply.
		if (pPlot != NULL && pPlot->getBonusType(NO_TEAM) != NO_BONUS)
		{
			ApplyVicinityOwnerBand kApply;
			kApply.pPlot = pPlot;
			kApply.iPlotOwner = kEvent.iC;   // the owner THIS half of the pair is about
			kApply.iSign = (kEvent.iEventId == SEVT_PLOT_OWNER_ADDED) ? +1 : -1;
			cc_forEachWorkableCity(pPlot, kApply);
		}
		break;
	}

	// A resource this city PRODUCES arrived or went -- an active building's `provides.bonuses`, or a free bonus.
	// ⛔ IT LANDS IN BOTH LISTS, and that is the whole correction: producing a resource is an ACQUISITION, so the
	// city HAS it on site AND it goes onto the tradeable network -- exactly as an improved tile's resource does
	// (owner: fish "is local to london because it is actually improved there, and then it also goes on the
	// tradeable network"). The enabler already knew -- its `provided` set carried 173 resources for London --
	// but that set is the ENABLER's derived output and no cascade store consumed this fact at all, so a deposit
	// asking whether the city holds pig, sheep or cow was answered NO while an industrial farm supplied all
	// three. The count rides the fact (iB), so a second supplier is a second unit and losing one supplier does
	// not drop the resource.
	case SEVT_CITY_VICINITY_BONUS_ADDED:
	case SEVT_CITY_VICINITY_BONUS_REMOVED:
	{
		CvCity* pCity = cc_cityFor(kEvent.iC, kEvent.iSrcLoc);
		if (pCity != NULL && kEvent.iType >= 0)
		{
			const int iCount = (kEvent.iB != 0) ? kEvent.iB : 1;
			const int iSign = (kEvent.iEventId == SEVT_CITY_VICINITY_BONUS_ADDED) ? +1 : -1;
			pCity->getCityContext().applyVicinityBonus(kEvent.iType, CITYVIC_ONSITE, iSign * iCount);
		}
		break;
	}


	// The tile's SERVED-RESOURCE verdict crossed -- an improvement that trades the resource arrived or went, or the
	// resource itself did. ⚠ The REMOVED half is emitted while the tile's OWNERSHIP still holds (the verdict moves
	// on the bonus / improvement axes, never on the owner one), so the withdrawal resolves against exactly the
	// cities the deposit was booked against.
	case SEVT_PLOT_SERVED_BONUS_ADDED:
	case SEVT_PLOT_SERVED_BONUS_REMOVED:
	{
		const CvPlot* pPlot = (kEvent.iSrcLoc >= 0) ? GC.getMap().plotByIndex(kEvent.iSrcLoc) : NULL;
		if (pPlot != NULL && kEvent.iType >= 0)
		{
			ApplyOnSiteFromPlot kApply;
			kApply.pPlot = pPlot;
			kApply.iBonus = kEvent.iType;
			kApply.iSign = (kEvent.iEventId == SEVT_PLOT_SERVED_BONUS_ADDED) ? +1 : -1;
			cc_forEachWorkableCity(pPlot, kApply);
		}
		break;
	}

	// A citizen took or left the tile: only the WORKED band moves, and only for the city that works it -- a tile
	// is worked by exactly one city, so this hottest of the plot facts costs one city, never a neighbourhood.
	case SEVT_PLOT_WORKED_ADDED:
	case SEVT_PLOT_WORKED_REMOVED:
	{
		const CvPlot* pPlot = (kEvent.iSrcLoc >= 0) ? GC.getMap().plotByIndex(kEvent.iSrcLoc) : NULL;
		const CvCity* pCity = cc_cityFor(kEvent.iC, kEvent.iB);
		const int iBonus = cc_plotBonusSeenBy(pPlot, pCity);
		if (pCity != NULL && iBonus >= 0)
		{
			pCity->getCityContext().applyVicinityBonus(iBonus, CITYVIC_WORKED,
				(kEvent.iEventId == SEVT_PLOT_WORKED_ADDED) ? +1 : -1);
		}
		break;
	}

	case SEVT_CITY_HOLY_CITY_ADDED:      cc_changeHolyCityCount(kEvent.iC, kEvent.iSrcLoc, +1); break;
	case SEVT_CITY_HOLY_CITY_REMOVED:    cc_changeHolyCityCount(kEvent.iC, kEvent.iSrcLoc, -1); break;
	case SEVT_CITY_HEADQUARTERS_ADDED:
	case SEVT_CITY_HEADQUARTERS_REMOVED:
		cc_changeHeadquartersCount(kEvent.iC, kEvent.iSrcLoc,
			(kEvent.iEventId == SEVT_CITY_HEADQUARTERS_ADDED) ? +1 : -1);
		// The HQ designation is ALSO a player-level leg of the corporation-active verdict (noForeignCorporations
		// spares the player's own HQ corp), so the fact's owner re-reads that corp across their cities. Each end
		// of a relocation carries its own fact, so both affected players are reached through their own halves.
		if (!spineGameLoadInProgress())
		{
			cc_refreshCorporationActiveForPlayer(kEvent.iC, kEvent.iType);
		}
		break;

	// THE CORPORATION-ACTIVE VERDICT LEGS. The verdict is a four-leg engine composition
	// (CvCity::isActiveCorporation), so each leg's fact triggers a re-read of that ONE implementation; the store
	// announces only a genuine crossing, so a fact that moved nothing announces nothing.
	// ⛔ Dropped inside the load bracket, deliberately: the verdict reads the trade NETWORK (getNumBonuses),
	// which is only final after the load-end re-color -- the GAME_LOAD_FINISHED build below is the one load
	// derivation, exactly as the area facts and the government-centre distance build there.
	case SEVT_CITY_CORPORATION_ADDED:
	case SEVT_CITY_CORPORATION_REMOVED:
	{
		if (spineGameLoadInProgress())
		{
			break;
		}
		const CvCity* pCity = cc_cityFor(kEvent.iC, kEvent.iSrcLoc);
		if (pCity != NULL)
		{
			pCity->getCityContext().refreshCorporationActive(kEvent.iType);
		}
		break;
	}
	case SEVT_CITY_BONUS_ADDED:
	case SEVT_CITY_BONUS_REMOVED:
	{
		if (spineGameLoadInProgress())
		{
			break;
		}
		// The consumed-bonus leg. Which corporations consume this bonus is each corporation's own data, and the
		// re-read is crossing-guarded, so re-reading them all is the safe over-inclusive re-check.
		const CvCity* pCity = cc_cityFor(kEvent.iC, kEvent.iSrcLoc);
		if (pCity != NULL)
		{
			pCity->getCityContext().refreshAllCorporationsActive();
		}
		break;
	}
	case SEVT_EMPIRE_TECH_ADDED:
	case SEVT_EMPIRE_TECH_REMOVED:
	{
		if (spineGameLoadInProgress())
		{
			break;
		}
		// Only the corporations THIS tech obsoletes -- the tech's own edge names the handful, never a registry
		// scan (docs/cascade.md §1 (reverse lookups are populated once, at load)).
		std::set<int> kObsoletedCorporations;
		EnablerKernel::addEdge(EnablerKernel::infoFor(EDGEB_TECHS, kEvent.iType),
			EDGEF_OBSOLETES, EDGEB_CORPORATIONS, kObsoletedCorporations);
		for (std::set<int>::const_iterator itCorp = kObsoletedCorporations.begin();
			itCorp != kObsoletedCorporations.end(); ++itCorp)
		{
			cc_refreshCorporationActiveForPlayer(kEvent.iC, *itCorp);
		}
		break;
	}
	case SEVT_CIVIC_ADOPTED:
	case SEVT_EMPIRE_TRAIT_ADDED:
	case SEVT_EMPIRE_TRAIT_REMOVED:
		// A policy flip (noCorporations / noForeignCorporations) rides civic and trait movement. Which policies
		// the mover carries is not readable from the fact, and the facts are rare, so every corporation of the
		// player's cities re-reads -- the crossing guard keeps a no-op flip silent.
		if (!spineGameLoadInProgress())
		{
			cc_refreshCorporationActiveForPlayer(kEvent.iC, -1);
		}
		break;
	case SEVT_CITY_OWNER_ADDED:
		// Founding or acquisition: the city's verdicts now compose against the NEW owner's player-level legs, and
		// its area and its distance to the owner's government centres are measured. At load the load build below
		// measures them, once the whole stream has landed.
		if (!spineGameLoadInProgress())
		{
			const CvCity* pCity = cc_cityFor(kEvent.iC, kEvent.iSrcLoc);
			if (pCity != NULL)
			{
				pCity->getCityContext().refreshAllCorporationsActive();
				pCity->getCityContext().refreshAreaFacts();
				pCity->getCityContext().refreshGovernmentCenterDistance();
			}
		}
		break;

	// ⛔ ONLY the government-centre key re-measures. The generic amenity fact names WHICH key in iType, so an
	// unfiltered route here would re-measure every city's distance on any amenity crossing anywhere -- an
	// empire-wide walk for a value that did not move.
	case SEVT_CITY_AMENITY_ADDED:
	case SEVT_CITY_AMENITY_REMOVED:
		if (kEvent.iType == CLS_AMENITY_GOVERNMENT_CENTER)
		{
			cc_refreshGovernmentCenterDistanceForPlayer(kEvent.iC);
		}
		break;

	case SEVT_AREAS_RECALCULATED:
		cc_refreshAreaFactsForAllCities();
		break;
	// ONE area's tile count moved: only the cities sitting IN that area re-read. iSrcLoc = the area id.
	// ⛔ DECLINED while recalculateAreas is mid-pass. That pass fires this fact once per plot with every id being
	// reassigned, so a per-tile refresh there would be O(plots x cities) of work against a map that does not
	// exist yet -- and SEVT_AREAS_RECALCULATED closes the bracket by refreshing every city once, which is the
	// answer for that window. ⚑ The EMIT is untouched: the fact fires, this consumer declines it
	// ([event-spine.md] -- never suppress an emit to fix a consumer).
	case SEVT_AREA_TILE_ADDED:
	case SEVT_AREA_TILE_REMOVED:
	{
		if (GC.getMap().isRecalculatingAreas())
		{
			break;
		}
		const int iArea = kEvent.iSrcLoc;
		for (int iPlayer = 0; iPlayer < MAX_PLAYERS; ++iPlayer)
		{
			CvPlayer& kPlayer = GET_PLAYER((PlayerTypes)iPlayer);
			if (!kPlayer.isAlive())
			{
				continue;
			}
			int iLoop = 0;
			for (const CvCity* pCity = kPlayer.firstCity(&iLoop); pCity != NULL; pCity = kPlayer.nextCity(&iLoop))
			{
				// Re-READ rather than apply the payload delta: refreshAreaFacts also re-derives the coastal
				// water-body size, which a tile count moving next door can move too.
				if (pCity->getCityContext().areaId() == iArea)
				{
					pCity->getCityContext().refreshAreaFacts();
				}
			}
		}
		break;
	}

	// ⚑ ONE ROUTE, both jobs. A city establishing its work area announces one of these per plot, so the store is
	// SEEDED through exactly the path that maintains it -- at birth, on a culture level-up, and at load. There is
	// no separate build pass to keep in step, and no ordering window to get right.
	case SEVT_PLOT_WORKABLE_BY_ADDED:
	case SEVT_PLOT_WORKABLE_BY_REMOVED:
		cc_applyVicinityMembership(
			(kEvent.iSrcLoc >= 0) ? GC.getMap().plotByIndex(kEvent.iSrcLoc) : NULL,
			cc_cityFor(kEvent.iC, kEvent.iA),
			(kEvent.iEventId == SEVT_PLOT_WORKABLE_BY_ADDED) ? +1 : -1);
		break;

	case SEVT_GAME_LOAD_STARTED:
		s_bufferedMembership.clear();   // a fresh load: no stale facts from a previous stream
		break;

	case SEVT_GAME_LOAD_FINISHED:
	{
		// THE DRAIN. Every buffered membership fact folds through the ONE applier against the fully-read map and
		// cities, and against plot blocks the per-bit table has already settled. Unresolvable facts (a city razed
		// mid-read) drop -- the same not-present convention the enabler's cityForEvent uses.
		for (size_t iFact = 0; iFact < s_bufferedMembership.size(); ++iFact)
		{
			const CityContextMembershipFact& kFact = s_bufferedMembership[iFact];
			CvCity* pCity = cc_cityFor(kFact.iOwner, kFact.iCityId);
			const CvPlot* pPlot = GC.getMap().plotByIndex(kFact.iPlotIndex);
			if (pCity != NULL && pPlot != NULL)
			{
				pCity->onCityPlotChanged(pPlot, +1);
			}
		}
		s_bufferedMembership.clear();

		// The load build of the blocks that read state only complete once the WHOLE stream has ended: the areas
		// deserialize after the plots. LOAD is the only full build there is (state-repositories.md CAPSTONE) --
		// after this the facts alone maintain them and nothing sweeps them again.
		for (int iPlayer = 0; iPlayer < MAX_PLAYERS; ++iPlayer)
		{
			CvPlayer& kPlayer = GET_PLAYER((PlayerTypes)iPlayer);
			if (!kPlayer.isAlive())
			{
				continue;
			}
			int iLoop = 0;
			for (const CvCity* pCity = kPlayer.firstCity(&iLoop); pCity != NULL; pCity = kPlayer.nextCity(&iLoop))
			{
				pCity->getCityContext().refreshAreaFacts();
				pCity->getCityContext().refreshGovernmentCenterDistance();
				// The corporation-active verdicts read the trade NETWORK, which is only final after the load-end
				// re-color -- so this is their one load derivation, and the crossings it announces are what the
				// {HAS_CORPORATION}-gated deposits book against.
				pCity->getCityContext().refreshAllCorporationsActive();
				// The map streamed BEFORE the cities, so no plot could announce a membership to a city that did
				// not exist. Establishing the work area now fires those facts, and the vicinity store fills
				// through the ordinary route -- not a second build mechanism beside the event stream.
				pCity->changeWorkableArea(0, pCity->getNumCityPlots());
			}
			// The stores are now as full as this load will make them, so this is the ONE moment their contents
			// are worth stating. Emitted AFTER the work areas are established, because that is what fills them.
			for (const CvCity* pCity = kPlayer.firstCity(&iLoop); pCity != NULL; pCity = kPlayer.nextCity(&iLoop))
			{
				pCity->getCityContext().reportBonusStoreCensus();
			}
		}
		break;
	}
	default:
		break;
	}
}

void cityContextRegisterConsumer()
{
	if (s_bCityContextRegistered)
	{
		return;
	}
	s_bCityContextRegistered = true;
	eventSpine().registerConsumer(&s_cityContextConsumer);
}
