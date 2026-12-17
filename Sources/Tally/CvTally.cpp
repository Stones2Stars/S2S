//
//	CvCascadeTally -- the standardized aggregate-count access surface. See CvCascadeTally.h for the model: it READS the
//	object-owned counts (CvPlayer's O(1) maintained aggregates) and rolls them UP the scope spine. No store, no event
//	consumption, no load-time seed, no shadow (the object IS the authoritative source -- a shadow would be tautological).
//

#include "CvGameCoreDLL.h"
#include "Tally/CvTally.h"
#include "AI/CvPlayerAI.h"   // GET_PLAYER + getBuildingCount/getUnitCount (the object-owned aggregate) + getTeam/isAlive
#include "AI/CvTeamAI.h"     // GET_TEAM + isHasTech -- techs are TEAM-held, so the tech count reads the team
#include "Engine/CvCity.h"   // specialistCount -- the per-player city iterate + getSpecialistPopulation()
#include "Engine/CvUnit.h"   // countUnitsWithTag -- the per-player unit iterate + getUnitInfo()
#include "CvBuildingInfo.h"  // getGroups() -- the group->members derivation
#include "CvUnitInfo.h"      // getTags() (the unit tag bitset)
#include "CvClassificationBlock.h" // hasId (the classification bitset O(1) test)

// Does this alive player contribute to a roll-up at (eScope, iEntity)? EMPIRE = the one player; TEAM = the team's
// players; WORLD = all. The single place the spine roll-up membership is decided.
static bool tallyPlayerInScope(const CvPlayer& kPlayer, CascadeCountScope eScope, int iEntity)
{
	if (!kPlayer.isAlive())
	{
		return false;
	}
	switch (eScope)
	{
	case CASCADE_COUNT_EMPIRE: return (int)kPlayer.getID() == iEntity;
	case CASCADE_COUNT_TEAM:   return (int)kPlayer.getTeam() == iEntity;
	case CASCADE_COUNT_WORLD:  return true;
	}
	return false;
}

int CvCascadeTally::buildingCount(int iEntity, int iBuilding, CascadeCountScope eScope)
{
	if (iBuilding < 0)
	{
		return 0;
	}
	const BuildingTypes eBuilding = (BuildingTypes)iBuilding;
	// EMPIRE is the hot, common case -> the player's own O(1) aggregate directly (no scan).
	if (eScope == CASCADE_COUNT_EMPIRE)
	{
		return (iEntity >= 0 && iEntity < MAX_PLAYERS) ? GET_PLAYER((PlayerTypes)iEntity).getBuildingCount(eBuilding) : 0;
	}
	int iSum = 0;
	for (int iP = 0; iP < MAX_PLAYERS; ++iP)
	{
		const CvPlayer& kP = GET_PLAYER((PlayerTypes)iP);
		if (tallyPlayerInScope(kP, eScope, iEntity))
		{
			iSum += kP.getBuildingCount(eBuilding);
		}
	}
	return iSum;
}

int CvCascadeTally::unitCount(int iEntity, int iUnit, CascadeCountScope eScope)
{
	if (iUnit < 0)
	{
		return 0;
	}
	const UnitTypes eUnit = (UnitTypes)iUnit;
	if (eScope == CASCADE_COUNT_EMPIRE)
	{
		return (iEntity >= 0 && iEntity < MAX_PLAYERS) ? GET_PLAYER((PlayerTypes)iEntity).getUnitCount(eUnit) : 0;
	}
	int iSum = 0;
	for (int iP = 0; iP < MAX_PLAYERS; ++iP)
	{
		const CvPlayer& kP = GET_PLAYER((PlayerTypes)iP);
		if (tallyPlayerInScope(kP, eScope, iEntity))
		{
			iSum += kP.getUnitCount(eUnit);
		}
	}
	return iSum;
}

static std::map<int, std::vector<int> > s_buildingGroupMembers;
static bool s_buildingGroupMembersBuilt = false;

const std::vector<int>& CvCascadeTally::buildingGroupMembers(int iGroup)
{
	if (!s_buildingGroupMembersBuilt)
	{
		s_buildingGroupMembersBuilt = true;
		for (int iBuilding = 0; iBuilding < GC.getNumBuildingInfos(); ++iBuilding)
		{
			const std::vector<int>& groups = GC.getBuildingInfo((BuildingTypes)iBuilding).getGroups();
			for (size_t iGroupIndex = 0; iGroupIndex < groups.size(); ++iGroupIndex)
			{
				s_buildingGroupMembers[groups[iGroupIndex]].push_back(iBuilding);
			}
		}
	}
	return s_buildingGroupMembers[iGroup];
}

void CvCascadeTally::clearBuildingGroupMembers()
{
	s_buildingGroupMembersBuilt = false;
	s_buildingGroupMembers.clear();
}

int CvCascadeTally::buildingGroupCount(int iEntity, int iGroup, CascadeCountScope eScope)
{
	if (iGroup < 0)
	{
		return 0;
	}
	const std::vector<int>& members = buildingGroupMembers(iGroup);
	int iSum = 0;
	for (size_t iMember = 0; iMember < members.size(); ++iMember)
	{
		iSum += buildingCount(iEntity, members[iMember], eScope);
	}
	return iSum;
}

static std::map<int, std::vector<int> > s_unitCombatMembers;
static bool s_unitCombatMembersBuilt = false;

const std::vector<int>& CvCascadeTally::unitCombatMembers(int iUnitCombat)
{
	if (!s_unitCombatMembersBuilt)
	{
		s_unitCombatMembersBuilt = true;
		for (int iUnit = 0; iUnit < GC.getNumUnitInfos(); ++iUnit)
		{
			const CvUnitInfo& kUnitInfo = GC.getUnitInfo((UnitTypes)iUnit);
			const int iPrimary = kUnitInfo.getCombatClass();
			if (iPrimary >= 0)
			{
				s_unitCombatMembers[iPrimary].push_back(iUnit);
			}
			const std::vector<int>& subClasses = kUnitInfo.getCombatClasses();
			for (size_t iSub = 0; iSub < subClasses.size(); ++iSub)
			{
				if (subClasses[iSub] >= 0 && subClasses[iSub] != iPrimary)
				{
					s_unitCombatMembers[subClasses[iSub]].push_back(iUnit);
				}
			}
		}
	}
	return s_unitCombatMembers[iUnitCombat];
}

void CvCascadeTally::clearUnitCombatMembers()
{
	s_unitCombatMembersBuilt = false;
	s_unitCombatMembers.clear();
}

int CvCascadeTally::unitCombatCount(int iEntity, int iUnitCombat, CascadeCountScope eScope)
{
	if (iUnitCombat < 0)
	{
		return 0;
	}
	const UnitCombatTypes eUnitCombat = (UnitCombatTypes)iUnitCombat;
	if (eScope == CASCADE_COUNT_EMPIRE)
	{
		return (iEntity >= 0 && iEntity < MAX_PLAYERS) ? GET_PLAYER((PlayerTypes)iEntity).getUnitCombatCount(eUnitCombat) : 0;
	}
	int iSum = 0;
	for (int iPlayer = 0; iPlayer < MAX_PLAYERS; ++iPlayer)
	{
		const CvPlayer& kLoopPlayer = GET_PLAYER((PlayerTypes)iPlayer);
		if (tallyPlayerInScope(kLoopPlayer, eScope, iEntity))
		{
			iSum += kLoopPlayer.getUnitCombatCount(eUnitCombat);
		}
	}
	return iSum;
}

int CvCascadeTally::techCount(int iEntity, int iTech, CascadeCountScope eScope)
{
	if (iTech < 0)
	{
		return 0;
	}
	const TechTypes eTech = (TechTypes)iTech;
	// WORLD: the engine already owns this aggregate -- read it, never re-derive it by walking teams.
	if (eScope == CASCADE_COUNT_WORLD)
	{
		return GC.getGame().countKnownTechNumTeams(eTech);
	}
	// TEAM / EMPIRE: a tech is TEAM-held, so the asking side's answer is a held FLAG, not a sum. EMPIRE resolves
	// through the player's team -- the same "team facts route through the empire" rule the contexts use.
	TeamTypes eTeam = NO_TEAM;
	if (eScope == CASCADE_COUNT_TEAM)
	{
		eTeam = (iEntity >= 0 && iEntity < MAX_TEAMS) ? (TeamTypes)iEntity : NO_TEAM;
	}
	else if (iEntity >= 0 && iEntity < MAX_PLAYERS)
	{
		eTeam = GET_PLAYER((PlayerTypes)iEntity).getTeam();
	}
	return (eTeam != NO_TEAM && GET_TEAM(eTeam).isHasTech(eTech)) ? 1 : 0;
}

int CvCascadeTally::specialistCount(int iEntity, CascadeCountScope eScope)
{
	// The cross-city specialist count. No player-side O(1) aggregate exists, so this iterates on read over the
	// in-scope alive players' cities, summing each city's own maintained population (tally.md read-not-store).
	int iSum = 0;
	for (int iP = 0; iP < MAX_PLAYERS; ++iP)
	{
		const CvPlayer& kP = GET_PLAYER((PlayerTypes)iP);
		if (tallyPlayerInScope(kP, eScope, iEntity))
		{
			foreach_(const CvCity* pLoopCity, kP.cities())
			{
				iSum += pLoopCity->getSpecialistPopulation();
			}
		}
	}
	return iSum;
}


int CvCascadeTally::eventCount(int iEntity, int iEvent, CascadeCountScope eScope)
{
	int iSum = 0;
	for (int iP = 0; iP < MAX_PLAYERS; ++iP)
	{
		const CvPlayer& kP = GET_PLAYER((PlayerTypes)iP);
		if (tallyPlayerInScope(kP, eScope, iEntity))
		{
			iSum += kP.getEventOccurrences((EventTypes)iEvent);
		}
	}
	return iSum;
}

int CvCascadeTally::countUnitsWithTag(int iEntity, int iTagId, CascadeCountScope eScope)
{
	if (iTagId < 0)
	{
		return 0;
	}
	// No O(1) object aggregate exists for a tag (unlike the building/unit-TYPE counts above), so this iterates
	// on read (tally.md read-not-store): each in-scope alive player's units, testing the unit-info tag bitset.
	int iSum = 0;
	for (int iP = 0; iP < MAX_PLAYERS; ++iP)
	{
		const CvPlayer& kP = GET_PLAYER((PlayerTypes)iP);
		if (tallyPlayerInScope(kP, eScope, iEntity))
		{
			foreach_(CvUnit* pLoopUnit, kP.units())
			{
				if (pLoopUnit->getUnitInfo().getTags()->hasId(iTagId))
				{
					++iSum;
				}
			}
		}
	}
	return iSum;
}
