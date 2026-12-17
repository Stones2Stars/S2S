#pragma once
#ifndef CV_STATUS_H
#define CV_STATUS_H

#include "CvInfoKinds.h"   // ModifierFamily -- the family a sized status deposits into

//
//	STATUS -- an APPLIED COUNTER THAT TICKS DOWN, one enum per SCOPE that carries them.
//
//	⚖ THE MODEL (docs/specs/state.md): a status is a buff or a debuff -- something applies it, it decrements EVERY
//	TURN, and it is OVER at zero. The scope owner holds its INSTANCES (CvStatusStore below): which status, its size,
//	and its turns left; the gate is simply "held", so expiry needs no second fact, and no per-status named accessor
//	exists (`hasStatus(STATUS_X)` IS the read; a named twin per status is the per-channel getter shape this rebuild
//	deletes).
//
//	⚖ IT IS NOT A UNIT CONCEPT -- IT IS A SCOPE ONE (owner). A unit is paralyzed, a PLAYER is in a golden age, a
//	CITY is celebrating. All three are the same mechanic: applied, ticking, over. So each scope that carries
//	statuses gets its own enum below and the identical store/accessor/tick shape on its owner, rather than each
//	timer being a hand-named member with its own getter, setter, decrement and save field.
//	⚑ That is the whole point: the legacy engine wrote this mechanic out longhand once per timer.
//
//	⛔ A STATUS IS NOT A SKILL, and not an amenity either. A skill is an ability the holder HAS; an amenity's
//	count is a REFCOUNT of live grantors; a status's count is TURNS REMAINING and moves on its own, every turn,
//	with nothing granting it after the moment it was applied. Same id->COUNT shape, different model -- never
//	merged.
//
//	⚑ GREENFIELD and OPEN: statuses are authored fresh, never migrated from a legacy field, and the enums are
//	HAND-MAINTAINED -- when we find more, we add more (owner). More arriving is the normal state, never a gap to
//	close. Glossary: docs/specs/state.md.
//
//	⚖ THE STORE IS SERIALIZED (owner). Turns-remaining is genuine NON-DERIVABLE state -- nothing can reconstruct
//	"three turns of blackout left" from anything else -- so it is exactly the class save.md par.5 keeps a
//	serialized store for, and docs/specs/save.md §5 (derived data serializes NOTHING) does not reach it (that rule bans serializing DERIVED
//	data). ⛔ What is deliberately NOT carried is the CONVERSION of a legacy timer into this store: re-homing one
//	drops its old save field, the in-flight value is lost on existing saves, and that is accepted rather than
//	migrated. Re-home, name the old tag in savemigration.txt, take the loss.
//	⚠ A loaded status must LAND THROUGH setStatus, never straight into the array: the array read is wholesale, so
//	a status written directly announces nothing and every consumer gating on it reads a holder that is not held.
//
//	⚖ A STATUS ACTS ON ITS OWN OBJECT, and its consumers are NOTIFICATIONS and LOGGING (owner). A paralyzed unit
//	cannot move, a blackout city is not powered -- the effect lands where the status is HELD, so almost nothing
//	downstream needs to hear about it. ⛔ Hence NO context store, NO dictionary, NO mirror: it is object-owned and
//	O(1), so it is FORWARDED, and a second copy is the duplication the contexts split exists to prevent. The
//	wiring is a hasStatus() call at the point of use. ⚑ It is also why ONE generic fact per scope is enough --
//	with no machine folding on a status, per-status facts would buy precision nobody consumes and cost an engine
//	change per authored status. ⚠ The one cross-machine reader is CITYSTATUS_POWER_DISABLED, a leg of
//	CvCity::isPowered() that HAS_POWER gates on -- and even there the consumer reads the verdict off the CITY while
//	the fact only tells it to re-gate. The fact carries the TRIGGER, never the value.
//

enum UnitStatus
{
	STATUS_PARALYZED = 0,   // immobilised while it runs -- applied by an event
	NUM_UNIT_STATUSES
};

///<summary>Each UnitStatus's authored name (the state.md glossary), index-parallel to the enum: a status added is
/// named here, beside its member.</summary>
static const char* const UNIT_STATUS_NAMES[NUM_UNIT_STATUSES] = { "paralyze" };

enum PlayerStatus
{
	PLAYERSTATUS_GOLDEN_AGE = 0,           // the empire-wide boost period; starting one ends anarchy
	PLAYERSTATUS_ANARCHY,                  // city disorder, empire-wide; never lands during a golden age
	PLAYERSTATUS_REVOLUTION_COOLDOWN,      // the turns until civics may change again
	PLAYERSTATUS_CONVERSION_COOLDOWN,      // the turns until the state religion may change again
	NUM_PLAYER_STATUSES
};

///<summary>Each PlayerStatus's authored name (the state.md glossary), index-parallel to the enum.</summary>
static const char* const PLAYER_STATUS_NAMES[NUM_PLAYER_STATUSES] =
	{ "goldenAge", "anarchy", "revolutionCooldown", "conversionCooldown" };

///<summary>The step of the player's own turn a player status ticks on (state.md): before the cities' deposits, or
/// once they are done.</summary>
enum PlayerStatusTick
{
	PLAYERSTATUS_TICK_CITIES_STARTED = 0,
	PLAYERSTATUS_TICK_CITIES_ENDED
};

///<summary>Each PlayerStatus's tick step, index-parallel to the enum.</summary>
static const PlayerStatusTick PLAYER_STATUS_TICKS[NUM_PLAYER_STATUSES] =
	{ PLAYERSTATUS_TICK_CITIES_ENDED, PLAYERSTATUS_TICK_CITIES_ENDED,
	  PLAYERSTATUS_TICK_CITIES_STARTED, PLAYERSTATUS_TICK_CITIES_STARTED };

///<summary>Whether a PlayerStatus reduces only if it was held when the player's own step began (state.md: a
/// golden age begun during that step covers as many city passes as its length), index-parallel to the enum.</summary>
static const bool PLAYER_STATUS_ONLY_IF_HELD_AT_STEP_START[NUM_PLAYER_STATUSES] = { true, false, false, false };

enum CityStatus
{
	// We Love the King/Emperor Day. ⚖ A ONE-TURN status, RE-APPLIED EVERY TURN BY A TRIGGER while its
	// conditions match (owner) -- so it lapses by simply not being re-applied, and needs no separate clear.
	// ⚑ That is why a duration-1 status is not a degenerate case but the natural shape for a "while X holds"
	// condition: the trigger owns the test, the counter owns the ending.
	// ⚖ ITS LEGACY TRIGGER WIRING STAYS (owner) -- re-applying it from the trigger plane is funky, so the
	// per-turn CONDITION test keeps its existing home. The status owns the STORAGE and the READ; the legacy
	// code owns deciding whether the conditions match. ⛔ Not a half-migration to finish opportunistically --
	// an owner-ruled carve-out.
	CITYSTATUS_WE_LOVE_THE_KING_DAY = 0,
	// A blackout: the city's power is out for N turns and comes back on its own. Applied by an event, ticking
	// down, over at zero -- the model exactly, and previously written out longhand as a hand-named member with
	// its own getter, changer, per-turn decrement and save field.
	// ⚠ What is not carried is the CONVERSION from that old member -- an existing save's in-flight blackout is
	// simply lost, because migrating a transient counter is not worth it for a short-term changeover (owner).
	// The status STORE itself serializes like every other, so a blackout applied from here on survives a save.
	CITYSTATUS_POWER_DISABLED,
	// A happiness buff or debuff of its own size for N turns -- the `happiness` family's timed effect (json §8).
	CITYSTATUS_HAPPINESS,
	// The city's unrest from any source but its owner's anarchy -- a conquest's occupation, a culture revolt, an
	// espionage revolt, an event's `occupationTime`. A city in unrest is in disorder.
	CITYSTATUS_UNREST,
	// The owner's golden age and anarchy, landed on each of its cities (state.md, the fan): held while the owner
	// holds them, never ticked or saved by the city.
	CITYSTATUS_GOLDEN_AGE,
	CITYSTATUS_ANARCHY,
	NUM_CITY_STATUSES
};

///<summary>Each CityStatus's authored name (the state.md glossary), index-parallel to the enum.</summary>
static const char* const CITY_STATUS_NAMES[NUM_CITY_STATUSES] =
	{ "weLoveTheKingDay", "powerDisabled", "happiness", "unrest", "goldenAge", "anarchy" };

///<summary>The family a sized CityStatus deposits its size into, index-parallel to the enum; MODFAM_NONE for a
/// status that acts only through what it gates (state.md).</summary>
static const ModifierFamily CITY_STATUS_FAMILIES[NUM_CITY_STATUSES] =
	{ MODFAM_NONE, MODFAM_NONE, MODFAM_HAPPINESS, MODFAM_NONE, MODFAM_NONE, MODFAM_NONE };

///<summary>The step of the player's turn a city status ticks on (state.md): as the city pass starts, before anything
/// in a city's turn re-applies it; as the pass ends, once the cities' deposits are done; or never, for a status the
/// city mirrors from its owner, which ends when the owner's does.</summary>
enum CityStatusTick
{
	CITYSTATUS_TICK_CITIES_STARTED = 0,
	CITYSTATUS_TICK_CITIES_ENDED,
	CITYSTATUS_TICK_NEVER
};

///<summary>Each CityStatus's tick step, index-parallel to the enum.</summary>
static const CityStatusTick CITY_STATUS_TICKS[NUM_CITY_STATUSES] =
	{ CITYSTATUS_TICK_CITIES_STARTED, CITYSTATUS_TICK_CITIES_STARTED, CITYSTATUS_TICK_CITIES_STARTED,
	  CITYSTATUS_TICK_CITIES_ENDED, CITYSTATUS_TICK_NEVER, CITYSTATUS_TICK_NEVER };

///<summary>The PlayerStatus a CityStatus mirrors from the city's owner (state.md, the fan), or -1 for a status the
/// city holds in its own right. A mirrored status is landed from the owner, and is never ticked, saved or granted
/// to the city directly. Index-parallel to the enum.</summary>
static const int CITY_STATUS_MIRRORS[NUM_CITY_STATUSES] =
	{ -1, -1, -1, -1, PLAYERSTATUS_GOLDEN_AGE, PLAYERSTATUS_ANARCHY };

///<summary>One held status (state.md): which status, its size (0 for one that acts only through what it gates), and
/// the turns it has left.</summary>
struct CvStatusInstance
{
	int iStatus;
	int iSize;
	int iTurns;
};

///<summary>An instance beginning or ending -- the 0-crossing its owner announces as its scope's status fact.</summary>
struct CvStatusCrossing
{
	int iStatus;
	int iSize;
	int iTurns;
	bool bAdded;
};

///<summary>
/// The status store every scope holds -- ONE implementation for the unit, the city and the player (state.md).
/// It keeps the instances and reports each crossing to its owner, which announces it; it never announces itself,
/// so no owner gains a virtual base. A status of size 0 holds one instance whose turns are set and changed; a sized
/// status is a new instance per application, so two stay two and each ends on its own.
///</summary>
class CvStatusStore
{
public:
	///<summary>The turns left on a status's longest-running instance; 0 when it is not held.</summary>
	int turns(int iStatus) const;
	bool holds(int iStatus) const;
	///<summary>The summed size of a status's held buffs (bDebuffs false) or the summed magnitude of its debuffs.</summary>
	int heldSize(int iStatus, bool bDebuffs) const;
	///<summary>Sets the turns of a status's size-0 instance, starting or ending it at the 0-crossing.</summary>
	void set(int iStatus, int iTurns, std::vector<CvStatusCrossing>& crossings);
	///<summary>Adds a new instance of a status with a size, for iTurns turns.</summary>
	void add(int iStatus, int iSize, int iTurns, std::vector<CvStatusCrossing>& crossings);
	///<summary>Reduces every instance of one status by a turn, ending those that reach zero.</summary>
	void tick(int iStatus, std::vector<CvStatusCrossing>& crossings);
	///<summary>Reduces every instance by a turn, ending those that reach zero.</summary>
	void tickAll(std::vector<CvStatusCrossing>& crossings);
	///<summary>Moves every instance out, leaving the store empty -- how a loaded store lands back through its owner.</summary>
	void takeInstances(std::vector<CvStatusInstance>& out);
	///<summary>Removes a status's instances and announces nothing -- for a copy of the store being saved without
	/// the statuses that are not saved.</summary>
	void dropUnannounced(int iStatus);
	void clear();

	//	Serialization support (the CvEventGrantStore shape: the owner's class name must be a literal at the call site).
	int count() const;
	const CvStatusInstance& instance(int iIndex) const;
	void resize(int iCount);
	CvStatusInstance& mutableInstance(int iIndex);

private:
	std::vector<CvStatusInstance> m_instances;
};

#define STATUS_STORE_READ(wrapper, className, store)                                                      \
	{                                                                                                     \
		int iStatusCount = 0;                                                                             \
		WRAPPER_READ_DECORATED(wrapper, className, &iStatusCount, "StatusCount");                         \
		(store).resize(iStatusCount);                                                                     \
		for (int iStatusIndex = 0; iStatusIndex < iStatusCount; iStatusIndex++)                           \
		{                                                                                                 \
			CvStatusInstance& kStatus = (store).mutableInstance(iStatusIndex);                            \
			WRAPPER_READ_DECORATED(wrapper, className, &kStatus.iStatus, "StatusType");                   \
			WRAPPER_READ_DECORATED(wrapper, className, &kStatus.iSize,   "StatusSize");                   \
			WRAPPER_READ_DECORATED(wrapper, className, &kStatus.iTurns,  "StatusTurns");                  \
		}                                                                                                 \
	}

#define STATUS_STORE_WRITE(wrapper, className, store)                                                     \
	{                                                                                                     \
		const int iStatusCount = (store).count();                                                         \
		WRAPPER_WRITE_DECORATED(wrapper, className, iStatusCount, "StatusCount");                         \
		for (int iStatusIndex = 0; iStatusIndex < iStatusCount; iStatusIndex++)                           \
		{                                                                                                 \
			const CvStatusInstance& kStatus = (store).instance(iStatusIndex);                             \
			WRAPPER_WRITE_DECORATED(wrapper, className, kStatus.iStatus, "StatusType");                   \
			WRAPPER_WRITE_DECORATED(wrapper, className, kStatus.iSize,   "StatusSize");                   \
			WRAPPER_WRITE_DECORATED(wrapper, className, kStatus.iTurns,  "StatusTurns");                  \
		}                                                                                                 \
	}

///<summary>The status an authored name names, at one scope (state.md): the engine reads a `status` grant's name
/// here when it applies it. -1 for a name that scope does not hold.</summary>
inline int unitStatusOfName(const char* szName)
{
	for (int iStatus = 0; iStatus < NUM_UNIT_STATUSES; ++iStatus)
	{
		if (strcmp(UNIT_STATUS_NAMES[iStatus], szName) == 0) return iStatus;
	}
	return -1;
}

inline int cityStatusOfName(const char* szName)
{
	for (int iStatus = 0; iStatus < NUM_CITY_STATUSES; ++iStatus)
	{
		// a status the city mirrors from its owner is the owner's to hold, never granted to the city
		if (CITY_STATUS_MIRRORS[iStatus] < 0 && strcmp(CITY_STATUS_NAMES[iStatus], szName) == 0) return iStatus;
	}
	return -1;
}

#endif // CV_STATUS_H
