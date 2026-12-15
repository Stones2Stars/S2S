//
//	CyEnums -- the Python ENUM VOCABULARY, and the name->id resolution beside it.
//
//	⛔ THIS IS NOT THE BANNED BINDING SURFACE, and the distinction is what makes it publishable at all.
//	docs/architecture/patterns.md §THE PYTHON READ BOUNDARY (Cy* is not a fixed contract) bans the `Cy*` .def GETTER contract -- a surface of reads. This file contains ZERO `.def`
//	and ZERO class_: it publishes CONSTANTS, and constants are what the new surface's own grammar is written in.
//	`CyCity::getYields()[YieldTypes.YIELD_FOOD]` is the specified shape (patterns.md § THE TWO READ ROLES: "the
//	EXISTING ENGINE ENUM indexes the RESULT, not the call"), so without this publication the replacement surface
//	cannot be consumed at all. It is a PREREQUISITE of the new surface, never a survival of the old one.
//
//	⚑ ENUM OPERATIONS ARE FIRST CLASS (patterns.md § THE PYTHON READ BOUNDARY), covering RESOLUTION and
//	EXTENSION:
//	  - RESOLUTION by name is `getInfoType` below -- the generalization of the engine's own getInfoTypeForString,
//	    which every script that turns a config string into an id needs.
//	  - EXTENSION is served BY THE PUBLISHED ENUM OBJECTS THEMSELVES. A boost enum is a real Python type, so
//	    BUG's existing mechanism -- construct from an int, setattr a new member onto the type -- mints new
//	    WidgetTypes at runtime with no further engine surface. ⛔ No separate mint API is invented here: a verb
//	    with no caller is machinery for a hypothetical, and the three enums that need extension already have
//	    their path the moment these types exist.
//
//	BOOST: only the `python::` alias, never a bare `boost::` -- the tree carries two Boosts (engine.md).
//

#include "CvGameCoreDLL.h"
#include "Python/CyEnums.h"
#include "Defines/CvGlobals.h"
#include "Enabler/CvEnabler.h"   // EnablerDomain::State -- the availability tri-state
#include "Infos/CvAllowed.h"    // EnAllowedCap -- the cap axes
#include "Infos/CvEdges.h"       // EnEdgeFamily / EnEdgeBucket -- the edge axes (docs/cascade.md §1 (reverse lookups are populated once, at load))
#include "Conditions/CvConditionQuery.h" // EnRequiresClause -- mandatory / one-of / FORBIDDEN
#include "Python/CyInfo.h"       // PyIntrinsicSlot -- the straggler slots CyInfo::getIntrinsic is addressed by
#include "Infos/CvInfoKinds.h"  // WellbeingChannel -- the group enum getRealizedWellbeing is indexed by
#include "Engine/CvStatus.h"    // UnitStatus -- the vocabulary ACT.setUnitStatus is indexed by
#include "Engine/CvCityBreakdown.h"   // CityBreakdownRole -- the row roles CyCity::getYieldBreakdownRows carries
#include "Infos/CvVictoryInfo.h" // VictoryConditionFlag / Value -- CyVictoryInfo's two grouped reads' key spaces
#include "Infos/CvClassificationIds.h"  // CapabilityClsTypes -- the GENERATED capability ids (docs/specs/json.md §8 + docs/architecture/patterns.md §The coherent surface (THE GETTER SETUP))
#include "UI/CvBuildingFilters.h"
#include "UI/CvBuildingGrouping.h"
#include "UI/CvBuildingSort.h"
#include "UI/CvUnitFilters.h"
#include "Engine/CvUnitGrouping.h"
#include "UI/CvUnitSort.h"
#include "CvGameCoreDLLUnDefNew.h"
#include "CvGameCoreDLLDefNew.h"

// Resolution: an INFOTYPE_NAME ("BUILDING_FORGE", "TECH_POTTERY") to its engine id, -1 when unknown. Assert is
// suppressed because a script legitimately probes for a type that may not exist in this ruleset.
int CyEnums::getInfoType(const std::string& szType) const
{
	return GC.getInfoTypeForString(szType.c_str(), /*hideAssert*/ true);
}

void CyEnums::pythonPublish()
{
	OutputDebugString("Python Extension Module - CyEnumsPythonInterface\n");

	// The ENABLER's availability tri-state (enabler.md §6) -- HIDDEN is "not in the tree at all", GREYED is
	// "in the tree, requirements unmet". A script that only wants a boolean tests == LISTED.
	python::enum_<EnablerDomain::State>("EnablerState")
		.value("ENABLER_HIDDEN", EnablerDomain::STATE_HIDDEN)
		.value("ENABLER_GREYED", EnablerDomain::STATE_GREYED)
		.value("ENABLER_LISTED", EnablerDomain::STATE_LISTED)
		;

	// The EDGE axes (docs/cascade.md §1 (reverse lookups are populated once, at load)) -- the vocabulary CyInfo::getEdgeIds is addressed by. Every info
	// ALREADY CARRIES its reverse lookups after load, so a consumer asking "what unlocks me" / "what needs me"
	// reads them instead of scanning a whole registry and testing a per-id predicate.
	// ⚠ EDGEF_RELATED is a candidate SUPERSET (display axis): it merges every relation, so it cannot tell an
	// enabling tech from an obsoleting one. A consumer with ANY semantics is safe on it; one with ALL semantics
	// is NOT, and wants EDGEF_ENABLED_BY / EDGEF_REQUIRED_BY, which are the exact axes.
	// The cap axes ([json.md] 4.4). A SELF cap (world/team/empire) is what makes a building a wonder and WHICH
	// scope it sits at is its category; the *_WONDERS entries are the per-city CATEGORY count-caps, a different
	// axis entirely, so a consumer must not conflate them.
	python::enum_<EnAllowedCap>("AllowedCap")
		.value("ALLOWEDCAP_WORLD", ALLOWEDCAP_WORLD)
		.value("ALLOWEDCAP_TEAM", ALLOWEDCAP_TEAM)
		.value("ALLOWEDCAP_EMPIRE", ALLOWEDCAP_EMPIRE)
		.value("ALLOWEDCAP_WORLD_WONDERS", ALLOWEDCAP_WORLD_WONDERS)
		.value("ALLOWEDCAP_TEAM_WONDERS", ALLOWEDCAP_TEAM_WONDERS)
		.value("ALLOWEDCAP_NATIONAL_WONDERS", ALLOWEDCAP_NATIONAL_WONDERS)
		.value("NUM_ALLOWEDCAP", NUM_ALLOWEDCAP)
	;

	python::enum_<EnEdgeFamily>("EdgeFamily")
		.value("EDGEF_ENABLES",      EDGEF_ENABLES)
		.value("EDGEF_OBSOLETES",    EDGEF_OBSOLETES)
		.value("EDGEF_REPLACES",     EDGEF_REPLACES)
		.value("EDGEF_DISABLES",     EDGEF_DISABLES)
		.value("EDGEF_OBSOLETED_BY", EDGEF_OBSOLETED_BY)
		.value("EDGEF_RELATED",      EDGEF_RELATED)
		.value("EDGEF_REQUIRED_BY",  EDGEF_REQUIRED_BY)
		.value("EDGEF_ENABLED_BY",   EDGEF_ENABLED_BY)
		.value("EDGEF_MEMBERS",      EDGEF_MEMBERS)
		;

	// The INTRINSIC STRAGGLER slots ([patterns.md] THE GETTER SETUP category 4) -- the lone values that belong
	// to no group, no classification block and no edge family. Addressed by slot so the read surface grows by
	// an enum entry rather than a getter per value.
	// The scalar/scope/unit vocabulary the straggler read (CyInfo::getScalar) is addressed by. Constants, not
	// reads: a publication carrying zero .def and zero class_ is the VOCABULARY, and a script cannot name the
	// slot it wants until the types exist (patterns.md: enum operations are first class).
	// The straggler-scalar vocabulary (CyInfo::getScalar). ⚑ Entries are added AS CONSUMERS APPEAR -- the
	// surface is meant to grow by an enum entry rather than by a method per value, and listing slots nothing
	// reads yet would be vocabulary for nobody.
	//	Grows one value per call site that asks -- the straggler scalars are a long tail and publishing the whole
	//	tail ahead of demand is the pre-emptive surface [patterns.md] refuses.
	//	⚑ STRENGTH and RANGE are the UNIT stat columns an enumeration screen renders: a unit fights with ONE of
	//	them (a land unit's strength, an air unit's range beside its `identity.base.airCombat`), never both.
	// The modifier-FAMILY axis of the conditioned-entry read (CyInfo::getConditionedEntries). ⚑ Entries are
	// added AS CONSUMERS APPEAR, exactly like the straggler scalars below -- the family vocabulary is large and
	// publishing all of it ahead of demand is the pre-emptive surface [patterns.md] refuses.
	python::enum_<ModifierFamily>("ModifierFamily")
		//	What SPEEDS UP building a specific thing -- the resource page's "units this makes cheaper" panel,
		//	where the bonus is the entry's GATE rather than a key (docs/specs/json.md §3.5 Predicates (conditions are predicates, never bespoke members)).
		.value("MODFAM_BUILD_RATE", MODFAM_BUILD_RATE)
		//	The three OUTPUT-producing yields ([modifier.md] §1 THE ORIGIN RULE). They are SPLIT families, one
		//	per concept ([json.md] §6), so a consumer wanting "every yield" asks for the three -- there is no
		//	single yield family to name, and inventing one here would contradict the split.
		.value("MODFAM_FOOD", MODFAM_FOOD)
		.value("MODFAM_PRODUCTION", MODFAM_PRODUCTION)
		.value("MODFAM_COMMERCE", MODFAM_COMMERCE)
		;

	python::enum_<InfoScalar>("InfoScalar")
		.value("SCALAR_SPEED", SCALAR_SPEED)
		.value("SCALAR_STRENGTH", SCALAR_STRENGTH)
		.value("SCALAR_RANGE", SCALAR_RANGE)
		//	The ERA pacing stragglers beside the cost/duration groups: growth and great-people are PERCENTS
		//	against 100, event chance is a flat per-turn probability.
		.value("SCALAR_GROWTH", SCALAR_GROWTH)
		.value("SCALAR_GREAT_PEOPLE_RATE", SCALAR_GREAT_PEOPLE_RATE)
		.value("SCALAR_EVENT_CHANCE", SCALAR_EVENT_CHANCE)
		//	A percent on how fast WORKERS build -- the tech page's own row (19 techs author
		//	workRate.empire.percent). ⚠ The keyed BUILD_*/TERRAIN_* targets stay entry-list reads and are NOT
		//	this slot ([CvInfoKinds.h]); this is the memberless scope-wide percent.
		.value("SCALAR_WORK_RATE", SCALAR_WORK_RATE)
		;

	// The UNIT STATUS vocabulary -- what ACT.setUnitStatus is indexed by. An engine enum, so it IS the
	// consumer's vocabulary ([patterns.md] THE TWO READ ROLES rule 2), and it grows by an enum member rather
	// than by a verb per timer ([state.md]: a status is the standardized shape the legacy hand-named timers
	// collapse into).
	python::enum_<UnitStatus>("UnitStatus")
		.value("STATUS_PARALYZED", STATUS_PARALYZED)
		;

	// The PLAYER STATUS vocabulary -- what CyPlayer.getStatus / hasStatus / changeStatus are indexed by.
	python::enum_<PlayerStatus>("PlayerStatus")
		.value("PLAYERSTATUS_GOLDEN_AGE", PLAYERSTATUS_GOLDEN_AGE)
		.value("PLAYERSTATUS_ANARCHY", PLAYERSTATUS_ANARCHY)
		.value("PLAYERSTATUS_REVOLUTION_COOLDOWN", PLAYERSTATUS_REVOLUTION_COOLDOWN)
		.value("PLAYERSTATUS_CONVERSION_COOLDOWN", PLAYERSTATUS_CONVERSION_COOLDOWN)
		;

	// The CITY STATUS vocabulary -- what CyCity.addStatus / getStatusSize / tickStatus are indexed by.
	python::enum_<CityStatus>("CityStatus")
		.value("CITYSTATUS_WE_LOVE_THE_KING_DAY", CITYSTATUS_WE_LOVE_THE_KING_DAY)
		.value("CITYSTATUS_POWER_DISABLED", CITYSTATUS_POWER_DISABLED)
		.value("CITYSTATUS_HAPPINESS", CITYSTATUS_HAPPINESS)
		.value("CITYSTATUS_UNREST", CITYSTATUS_UNREST)
		.value("CITYSTATUS_GOLDEN_AGE", CITYSTATUS_GOLDEN_AGE)
		.value("CITYSTATUS_ANARCHY", CITYSTATUS_ANARCHY)
		;

	python::enum_<CvCascScope>("CascScope")
		.value("CASC_SCOPE_WORLD",  CASC_SCOPE_WORLD)
		.value("CASC_SCOPE_TEAM",   CASC_SCOPE_TEAM)
		.value("CASC_SCOPE_EMPIRE", CASC_SCOPE_EMPIRE)
		.value("CASC_SCOPE_CITY",   CASC_SCOPE_CITY)
		.value("CASC_SCOPE_PLOT",   CASC_SCOPE_PLOT)
		//	The UNIT plane is a self-accumulator ([modifier.md] par.6), so it is the scope a unit's own stat
		//	deposits are authored at -- and therefore the one a stat column reads.
		.value("CASC_SCOPE_UNIT",   CASC_SCOPE_UNIT)
		;

	python::enum_<CvCascUnit>("CascUnit")
		.value("CASC_UNIT_FLAT",    CASC_UNIT_FLAT)
		.value("CASC_UNIT_PERCENT", CASC_UNIT_PERCENT)
		;

	//	The VICTORY `condition` block's two key spaces -- the vocabulary CyVictoryInfo's two grouped reads are
	//	indexed by. Published as the CALLER's vocabulary ([patterns.md]: the existing enum indexes the RESULT,
	//	so the call carries no channel argument of its own invention), which is what lets the whole registry be
	//	served by two reads instead of a getter per condition key.
	python::enum_<VictoryConditionFlag>("VictoryConditionFlag")
		.value("VICTORY_CONDITION_CONQUEST",       VICTORY_CONDITION_CONQUEST)
		.value("VICTORY_CONDITION_DIPLO_VOTE",     VICTORY_CONDITION_DIPLO_VOTE)
		.value("VICTORY_CONDITION_TARGET_SCORE",   VICTORY_CONDITION_TARGET_SCORE)
		.value("VICTORY_CONDITION_END_SCORE",      VICTORY_CONDITION_END_SCORE)
		.value("VICTORY_CONDITION_PERMANENT",      VICTORY_CONDITION_PERMANENT)
		.value("VICTORY_CONDITION_TOTAL_VICTORY",  VICTORY_CONDITION_TOTAL_VICTORY)
		;

	python::enum_<VictoryConditionValue>("VictoryConditionValue")
		.value("VICTORY_CONDITION_LAND_PERCENT",            VICTORY_CONDITION_LAND_PERCENT)
		.value("VICTORY_CONDITION_MIN_LAND_PERCENT",        VICTORY_CONDITION_MIN_LAND_PERCENT)
		.value("VICTORY_CONDITION_POPULATION_PERCENT_LEAD", VICTORY_CONDITION_POPULATION_PERCENT_LEAD)
		.value("VICTORY_CONDITION_RELIGION_PERCENT",        VICTORY_CONDITION_RELIGION_PERCENT)
		.value("VICTORY_CONDITION_NUM_CULTURE_CITIES",      VICTORY_CONDITION_NUM_CULTURE_CITIES)
		.value("VICTORY_CONDITION_DELAY_TURNS",             VICTORY_CONDITION_DELAY_TURNS)
		;

	python::enum_<PyIdListSlot>("IdListSlot")
		.value("PYLIST_HEADQUARTERS_BUILDINGS", PYLIST_HEADQUARTERS_BUILDINGS)
		.value("PYLIST_CONSUMED_BONUSES", PYLIST_CONSUMED_BONUSES)
		.value("PYLIST_GRANTED_BUILDINGS", PYLIST_GRANTED_BUILDINGS)
		.value("PYLIST_PREREQ_AND_TECHS", PYLIST_PREREQ_AND_TECHS)
		.value("PYLIST_PREREQ_OR_TECHS",  PYLIST_PREREQ_OR_TECHS)
		.value("PYLIST_QUALIFIED_UNITCOMBATS",    PYLIST_QUALIFIED_UNITCOMBATS)
		.value("PYLIST_DISQUALIFIED_UNITCOMBATS", PYLIST_DISQUALIFIED_UNITCOMBATS)
		.value("PYLIST_TRADE_PROVIDING_IMPROVEMENTS", PYLIST_TRADE_PROVIDING_IMPROVEMENTS)
	;

	python::enum_<PyIntrinsicSlot>("IntrinsicSlot")
		.value("PYINT_COST",              PYINT_COST)
		.value("PYINT_BONUS_CLASS",       PYINT_BONUS_CLASS)
		.value("PYINT_IS_MAP_BONUS",      PYINT_IS_MAP_BONUS)
		.value("PYINT_IS_VISIBLE",        PYINT_IS_VISIBLE)
		.value("PYINT_COLOR_TYPE",        PYINT_COLOR_TYPE)
		.value("PYINT_ACTION_INFO_INDEX", PYINT_ACTION_INFO_INDEX)
		.value("PYINT_IS_PERMANENT",      PYINT_IS_PERMANENT)
		.value("PYINT_IS_REPEAT",         PYINT_IS_REPEAT)
		.value("PYINT_IS_DISABLED",       PYINT_IS_DISABLED)
		.value("PYINT_DEFAULT_PLAYERS",   PYINT_DEFAULT_PLAYERS)
		.value("PYINT_ERA",              PYINT_ERA)
		.value("PYINT_ADVISOR",          PYINT_ADVISOR)
		.value("PYINT_TOTAL_TURNS",      PYINT_TOTAL_TURNS)
		.value("PYINT_GRID_X",           PYINT_GRID_X)
		.value("PYINT_GRID_Y",           PYINT_GRID_Y)
		.value("PYINT_TRADE_ROUTE_AMOUNT", PYINT_TRADE_ROUTE_AMOUNT)
		.value("PYINT_PILLAGE_GOLD",     PYINT_PILLAGE_GOLD)
		.value("PYINT_ERA_STARTING_GOLD",            PYINT_ERA_STARTING_GOLD)
		.value("PYINT_ERA_STARTING_UNIT_MULTIPLIER", PYINT_ERA_STARTING_UNIT_MULTIPLIER)
		.value("PYINT_ERA_STARTING_DEFENSE_UNITS",   PYINT_ERA_STARTING_DEFENSE_UNITS)
		.value("PYINT_ERA_STARTING_WORKER_UNITS",    PYINT_ERA_STARTING_WORKER_UNITS)
		.value("PYINT_ERA_STARTING_EXPLORE_UNITS",   PYINT_ERA_STARTING_EXPLORE_UNITS)
		.value("PYINT_ERA_FREE_POPULATION",          PYINT_ERA_FREE_POPULATION)
		.value("PYINT_FAVORITE_CIVIC",    PYINT_FAVORITE_CIVIC)
		.value("PYINT_FAVORITE_RELIGION", PYINT_FAVORITE_RELIGION)
		.value("PYINT_IS_BUILD", PYINT_IS_BUILD)
		.value("PYINT_UNIT_COMBAT", PYINT_UNIT_COMBAT)
		.value("PYINT_HURRY_GOLD_PER_PRODUCTION", PYINT_HURRY_GOLD_PER_PRODUCTION)
		.value("PYINT_HURRY_PRODUCTION_PER_POPULATION", PYINT_HURRY_PRODUCTION_PER_POPULATION)
		.value("PYINT_HURRY_IS_ANGER", PYINT_HURRY_IS_ANGER)
		.value("PYINT_TECH_REVEAL", PYINT_TECH_REVEAL)
		.value("PYINT_TECH_CITY_TRADE", PYINT_TECH_CITY_TRADE)
		.value("PYINT_TECH_OBSOLETE", PYINT_TECH_OBSOLETE)
		.value("PYINT_MIN_LATITUDE", PYINT_MIN_LATITUDE)
		.value("PYINT_MAX_LATITUDE", PYINT_MAX_LATITUDE)
		;

	//	The generated CAPABILITY ids (docs/specs/json.md §8 + docs/architecture/patterns.md §The coherent surface (THE GETTER SETUP)) -- CONSTANTS, not a read surface, so this is
	//	not the banned `.def` getter contract ([patterns.md] THE PYTHON READ BOUNDARY: an enum publication
	//	carrying zero .def and zero class_ is vocabulary). Script asks providesCapability() BY ID, exactly as
	//	the engine does, never by key name.
	python::enum_<CapabilityClsTypes>("CapabilityId")
		.value("CLS_CAPABILITY_HAS_CENTERED_MAP",           CLS_CAPABILITY_HAS_CENTERED_MAP)
		.value("CLS_CAPABILITY_HAS_WHOLE_MAP_REVEALED",     CLS_CAPABILITY_HAS_WHOLE_MAP_REVEALED)
		.value("CLS_CAPABILITY_HAS_LANGUAGE",               CLS_CAPABILITY_HAS_LANGUAGE)
		.value("CLS_CAPABILITY_HAS_RIVER_TRADE",            CLS_CAPABILITY_HAS_RIVER_TRADE)
		.value("CLS_CAPABILITY_CAN_PASS_PEAKS",             CLS_CAPABILITY_CAN_PASS_PEAKS)
		.value("CLS_CAPABILITY_CAN_FOUND_ON_PEAKS",         CLS_CAPABILITY_CAN_FOUND_ON_PEAKS)
		.value("CLS_CAPABILITY_CAN_MOVE_FAST_ON_PEAKS",     CLS_CAPABILITY_CAN_MOVE_FAST_ON_PEAKS)
		.value("CLS_CAPABILITY_CAN_FARM_DESERT",            CLS_CAPABILITY_CAN_FARM_DESERT)
		.value("CLS_CAPABILITY_CAN_SPREAD_IRRIGATION",      CLS_CAPABILITY_CAN_SPREAD_IRRIGATION)
		.value("CLS_CAPABILITY_CAN_IGNORE_IRRIGATION",      CLS_CAPABILITY_CAN_IGNORE_IRRIGATION)
		.value("CLS_CAPABILITY_CAN_BUILD_BRIDGES",          CLS_CAPABILITY_CAN_BUILD_BRIDGES)
		.value("CLS_CAPABILITY_CAN_REBASE_ANYWHERE",        CLS_CAPABILITY_CAN_REBASE_ANYWHERE)
		.value("CLS_CAPABILITY_CAN_SET_SCIENCE_RATE",       CLS_CAPABILITY_CAN_SET_SCIENCE_RATE)
		.value("CLS_CAPABILITY_CAN_SET_CULTURE_RATE",       CLS_CAPABILITY_CAN_SET_CULTURE_RATE)
		.value("CLS_CAPABILITY_CAN_SET_ESPIONAGE_RATE",     CLS_CAPABILITY_CAN_SET_ESPIONAGE_RATE)
		;

	//	WHICH COMBINATOR a requires atom sits under -- the vocabulary CyInfo::getRequiresIdsInClause is asked in.
	//	⛔ REQCLAUSE_NONE is the FORBIDDEN set: a `noneOf` names the thing it bars, so a display that renders it
	//	as a requirement tells the player to go and get what would refuse the entity.
	python::enum_<EnRequiresClause>("RequiresClause")
		.value("REQCLAUSE_ALL",  REQCLAUSE_ALL)
		.value("REQCLAUSE_ANY",  REQCLAUSE_ANY)
		.value("REQCLAUSE_NONE", REQCLAUSE_NONE)
		;

	python::enum_<EnEdgeBucket>("EdgeBucket")
		.value("EDGEB_BUILDINGS",   EDGEB_BUILDINGS)
		.value("EDGEB_UNITS",       EDGEB_UNITS)
		.value("EDGEB_BUILDS",      EDGEB_BUILDS)
		.value("EDGEB_TECHS",       EDGEB_TECHS)
		.value("EDGEB_CIVICS",      EDGEB_CIVICS)
		.value("EDGEB_RELIGIONS",   EDGEB_RELIGIONS)
		.value("EDGEB_CORPORATIONS",EDGEB_CORPORATIONS)
		.value("EDGEB_PROJECTS",    EDGEB_PROJECTS)
		.value("EDGEB_PROCESSES",   EDGEB_PROCESSES)
		.value("EDGEB_PROMOTIONS",  EDGEB_PROMOTIONS)
		.value("EDGEB_HERITAGES",   EDGEB_HERITAGES)
		.value("EDGEB_IMPROVEMENTS",EDGEB_IMPROVEMENTS)
		.value("EDGEB_BONUSES",     EDGEB_BONUSES)
		.value("EDGEB_ROUTES",      EDGEB_ROUTES)
		.value("EDGEB_VOTES",       EDGEB_VOTES)
		.value("EDGEB_HURRIES",     EDGEB_HURRIES)
		.value("EDGEB_TRAITS",      EDGEB_TRAITS)
		.value("EDGEB_SPECIALISTS", EDGEB_SPECIALISTS)
		//	The two DERIVED-ONLY buckets ([CvEdges.h]) -- the load-built inverses of a roster FK list, which is
		//	the only way "which leaders hold this trait" / "which civs may this leader lead" is answerable.
		.value("EDGEB_LEADERS",       EDGEB_LEADERS)
		.value("EDGEB_CIVILIZATIONS", EDGEB_CIVILIZATIONS)
		;

	python::enum_<GameStateTypes>("GameStateTypes")
		.value("GAMESTATE_ON", GAMESTATE_ON)
		.value("GAMESTATE_OVER", GAMESTATE_OVER)
		.value("GAMESTATE_EXTENDED", GAMESTATE_EXTENDED)
	;

	//	The empire POLICY ids -- the generated sibling of the capability block ([json.md] §9: a policy is a
	//	pure empire STATE a civic or trait enacts). Constants, not reads.
	python::enum_<PolicyClsTypes>("PolicyId")
		.value("CLS_POLICY_ALL_RELIGIONS_ACTIVE", CLS_POLICY_ALL_RELIGIONS_ACTIVE)
		.value("CLS_POLICY_ALLOW_INQUISITIONS", CLS_POLICY_ALLOW_INQUISITIONS)
		.value("CLS_POLICY_BANS_NON_STATE_RELIGIONS", CLS_POLICY_BANS_NON_STATE_RELIGIONS)
		.value("CLS_POLICY_CAN_DO_ELECTION", CLS_POLICY_CAN_DO_ELECTION)
		.value("CLS_POLICY_CITIES_START_WITH_STATE_RELIGION", CLS_POLICY_CITIES_START_WITH_STATE_RELIGION)
		.value("CLS_POLICY_COMMUNISM", CLS_POLICY_COMMUNISM)
		.value("CLS_POLICY_DISALLOW_INQUISITIONS", CLS_POLICY_DISALLOW_INQUISITIONS)
		.value("CLS_POLICY_DRAFTS_ON_CITY_CAPTURE", CLS_POLICY_DRAFTS_ON_CITY_CAPTURE)
		.value("CLS_POLICY_EXTRA_GOODY", CLS_POLICY_EXTRA_GOODY)
		.value("CLS_POLICY_FIXED_BORDERS", CLS_POLICY_FIXED_BORDERS)
		.value("CLS_POLICY_FREE_SPEECH", CLS_POLICY_FREE_SPEECH)
		.value("CLS_POLICY_MILITARY_FOOD_PRODUCTION", CLS_POLICY_MILITARY_FOOD_PRODUCTION)
		.value("CLS_POLICY_NO_CORPORATIONS", CLS_POLICY_NO_CORPORATIONS)
		.value("CLS_POLICY_NO_FOREIGN_CORPORATIONS", CLS_POLICY_NO_FOREIGN_CORPORATIONS)
		.value("CLS_POLICY_NO_FOREIGN_TRADE", CLS_POLICY_NO_FOREIGN_TRADE)
		.value("CLS_POLICY_NO_NON_STATE_RELIGION_SPREAD", CLS_POLICY_NO_NON_STATE_RELIGION_SPREAD)
		.value("CLS_POLICY_NON_STATE_RELIGION_COMMERCE", CLS_POLICY_NON_STATE_RELIGION_COMMERCE)
		.value("CLS_POLICY_STATE_RELIGION", CLS_POLICY_STATE_RELIGION)
		.value("CLS_POLICY_UPGRADE_ANYWHERE", CLS_POLICY_UPGRADE_ANYWHERE)
	;

	python::enum_<PopupStates>("PopupStates")
		.value("POPUPSTATE_IMMEDIATE", POPUPSTATE_IMMEDIATE)
		.value("POPUPSTATE_QUEUED", POPUPSTATE_QUEUED)
		.value("POPUPSTATE_MINIMIZED", POPUPSTATE_MINIMIZED)
	;

	python::enum_<CameraLookAtTypes>("CameraLookAtTypes")
		.value("CAMERALOOKAT_NORMAL", CAMERALOOKAT_NORMAL)
		.value("CAMERALOOKAT_CITY_ZOOM_IN", CAMERALOOKAT_CITY_ZOOM_IN)
		.value("CAMERALOOKAT_BATTLE", CAMERALOOKAT_BATTLE)
		.value("CAMERALOOKAT_BATTLE_ZOOM_IN", CAMERALOOKAT_BATTLE_ZOOM_IN)
		.value("CAMERALOOKAT_IMMEDIATE", CAMERALOOKAT_IMMEDIATE)
	;

	python::enum_<CameraMovementSpeeds>("CameraMovementSpeeds")
		.value("CAMERAMOVEMENTSPEED_NORMAL", CAMERAMOVEMENTSPEED_NORMAL)
		.value("CAMERAMOVEMENTSPEED_SLOW", CAMERAMOVEMENTSPEED_SLOW)
		.value("CAMERAMOVEMENTSPEED_FAST", CAMERAMOVEMENTSPEED_FAST)
	;

	python::enum_<ZoomLevelTypes>("ZoomLevelTypes")
		.value("ZOOM_UNKNOWN", ZOOM_UNKNOWN)
		.value("ZOOM_GLOBEVIEW", ZOOM_GLOBEVIEW)
		.value("ZOOM_NORMAL", ZOOM_NORMAL)
		.value("ZOOM_DETAIL", ZOOM_DETAIL)
	;

	python::enum_<DirectionTypes>("DirectionTypes")
		.value("NO_DIRECTION", NO_DIRECTION)
		.value("DIRECTION_NORTH", DIRECTION_NORTH)
		.value("DIRECTION_NORTHEAST", DIRECTION_NORTHEAST)
		.value("DIRECTION_EAST", DIRECTION_EAST)
		.value("DIRECTION_SOUTHEAST", DIRECTION_SOUTHEAST)
		.value("DIRECTION_SOUTH", DIRECTION_SOUTH)
		.value("DIRECTION_SOUTHWEST", DIRECTION_SOUTHWEST)
		.value("DIRECTION_WEST", DIRECTION_WEST)
		.value("DIRECTION_NORTHWEST", DIRECTION_NORTHWEST)
		.value("NUM_DIRECTION_TYPES", NUM_DIRECTION_TYPES)
	;

	python::enum_<CardinalDirectionTypes>("CardinalDirectionTypes")
		.value("NO_CARDINALDIRECTION", NO_CARDINALDIRECTION)
		.value("CARDINALDIRECTION_NORTH", CARDINALDIRECTION_NORTH)
		.value("CARDINALDIRECTION_EAST", CARDINALDIRECTION_EAST)
		.value("CARDINALDIRECTION_SOUTH", CARDINALDIRECTION_SOUTH)
		.value("CARDINALDIRECTION_WEST", CARDINALDIRECTION_WEST)
		.value("NUM_CARDINALDIRECTION_TYPES", NUM_CARDINALDIRECTION_TYPES)
	;

	python::enum_<ColorTypes>("ColorTypes").value("NO_COLOR", NO_COLOR);

	python::enum_<PlayerColorTypes>("PlayerColorTypes").value("NO_PLAYERCOLOR", NO_PLAYERCOLOR);

	python::enum_<PlotStyles>("PlotStyles")
		.value("PLOT_STYLE_NONE", PLOT_STYLE_NONE)
		.value("PLOT_STYLE_NUMPAD_1", PLOT_STYLE_NUMPAD_1)
		.value("PLOT_STYLE_NUMPAD_2", PLOT_STYLE_NUMPAD_2)
		.value("PLOT_STYLE_NUMPAD_3", PLOT_STYLE_NUMPAD_3)
		.value("PLOT_STYLE_NUMPAD_4", PLOT_STYLE_NUMPAD_4)
		.value("PLOT_STYLE_NUMPAD_6", PLOT_STYLE_NUMPAD_6)
		.value("PLOT_STYLE_NUMPAD_7", PLOT_STYLE_NUMPAD_7)
		.value("PLOT_STYLE_NUMPAD_8", PLOT_STYLE_NUMPAD_8)
		.value("PLOT_STYLE_NUMPAD_9", PLOT_STYLE_NUMPAD_9)
		.value("PLOT_STYLE_NUMPAD_1_ANGLED", PLOT_STYLE_NUMPAD_1_ANGLED)
		.value("PLOT_STYLE_NUMPAD_2_ANGLED", PLOT_STYLE_NUMPAD_2_ANGLED)
		.value("PLOT_STYLE_NUMPAD_3_ANGLED", PLOT_STYLE_NUMPAD_3_ANGLED)
		.value("PLOT_STYLE_NUMPAD_4_ANGLED", PLOT_STYLE_NUMPAD_4_ANGLED)
		.value("PLOT_STYLE_NUMPAD_6_ANGLED", PLOT_STYLE_NUMPAD_6_ANGLED)
		.value("PLOT_STYLE_NUMPAD_7_ANGLED", PLOT_STYLE_NUMPAD_7_ANGLED)
		.value("PLOT_STYLE_NUMPAD_8_ANGLED", PLOT_STYLE_NUMPAD_8_ANGLED)
		.value("PLOT_STYLE_NUMPAD_9_ANGLED", PLOT_STYLE_NUMPAD_9_ANGLED)
		.value("PLOT_STYLE_BOX_FILL", PLOT_STYLE_BOX_FILL)
		.value("PLOT_STYLE_BOX_OUTLINE", PLOT_STYLE_BOX_OUTLINE)
		.value("PLOT_STYLE_RIVER_SOUTH", PLOT_STYLE_RIVER_SOUTH)
		.value("PLOT_STYLE_RIVER_EAST", PLOT_STYLE_RIVER_EAST)
		.value("PLOT_STYLE_SIDE_ARROWS", PLOT_STYLE_SIDE_ARROWS)
		.value("PLOT_STYLE_CIRCLE", PLOT_STYLE_CIRCLE)
		.value("PLOT_STYLE_TARGET", PLOT_STYLE_TARGET)
		.value("PLOT_STYLE_DOT_TARGET", PLOT_STYLE_DOT_TARGET)
		.value("PLOT_STYLE_WAVES", PLOT_STYLE_WAVES)
		.value("PLOT_STYLE_DOTS", PLOT_STYLE_DOTS)
		.value("PLOT_STYLE_CIRCLES", PLOT_STYLE_CIRCLES)
	;

	python::enum_<PlotLandscapeLayers>("PlotLandscapeLayers")
		.value("PLOT_LANDSCAPE_LAYER_ALL", PLOT_LANDSCAPE_LAYER_ALL)
		.value("PLOT_LANDSCAPE_LAYER_BASE", PLOT_LANDSCAPE_LAYER_BASE)
		.value("PLOT_LANDSCAPE_LAYER_RECOMMENDED_PLOTS", PLOT_LANDSCAPE_LAYER_RECOMMENDED_PLOTS)
		.value("PLOT_LANDSCAPE_LAYER_WORLD_BUILDER", PLOT_LANDSCAPE_LAYER_WORLD_BUILDER)
		.value("PLOT_LANDSCAPE_LAYER_NUMPAD_HELP", PLOT_LANDSCAPE_LAYER_NUMPAD_HELP)
		.value("PLOT_LANDSCAPE_LAYER_REVEALED_PLOTS", PLOT_LANDSCAPE_LAYER_REVEALED_PLOTS)
	;

	python::enum_<AreaBorderLayers>("AreaBorderLayers")
		.value("AREA_BORDER_LAYER_REVEALED_PLOTS", AREA_BORDER_LAYER_REVEALED_PLOTS)
		.value("AREA_BORDER_LAYER_WORLD_BUILDER", AREA_BORDER_LAYER_WORLD_BUILDER)
		.value("AREA_BORDER_LAYER_FOUNDING_BORDER", AREA_BORDER_LAYER_FOUNDING_BORDER)
		.value("AREA_BORDER_LAYER_CITY_RADIUS", AREA_BORDER_LAYER_CITY_RADIUS)
		.value("AREA_BORDER_LAYER_RANGED", AREA_BORDER_LAYER_RANGED)
		.value("AREA_BORDER_LAYER_HIGHLIGHT_PLOT", AREA_BORDER_LAYER_HIGHLIGHT_PLOT)
		.value("AREA_BORDER_LAYER_BLOCKADING", AREA_BORDER_LAYER_BLOCKADING)
		.value("AREA_BORDER_LAYER_BLOCKADED", AREA_BORDER_LAYER_BLOCKADED)
		.value("AREA_BORDER_LAYER_COMMAND_FIELD", AREA_BORDER_LAYER_COMMAND_FIELD)
		.value("NUM_AREA_BORDER_LAYERS", NUM_AREA_BORDER_LAYERS)
	;

	python::enum_<InterfaceModeTypes>("InterfaceModeTypes")
		.value("NO_INTERFACEMODE", NO_INTERFACEMODE)
		.value("INTERFACEMODE_SELECTION", INTERFACEMODE_SELECTION)
		.value("INTERFACEMODE_PING", INTERFACEMODE_PING)
		.value("INTERFACEMODE_SIGN", INTERFACEMODE_SIGN)
		.value("INTERFACEMODE_GRIP", INTERFACEMODE_GRIP)
		.value("INTERFACEMODE_GLOBELAYER_INPUT", INTERFACEMODE_GLOBELAYER_INPUT)
		.value("INTERFACEMODE_GO_TO", INTERFACEMODE_GO_TO)
		.value("INTERFACEMODE_GO_TO_TYPE", INTERFACEMODE_GO_TO_TYPE)
		.value("INTERFACEMODE_GO_TO_ALL", INTERFACEMODE_GO_TO_ALL)
		.value("INTERFACEMODE_ROUTE_TO", INTERFACEMODE_ROUTE_TO)
		.value("INTERFACEMODE_AIRLIFT", INTERFACEMODE_AIRLIFT)
		.value("INTERFACEMODE_NUKE", INTERFACEMODE_NUKE)
		.value("INTERFACEMODE_RECON", INTERFACEMODE_RECON)
		.value("INTERFACEMODE_PARADROP", INTERFACEMODE_PARADROP)
		.value("INTERFACEMODE_AIRBOMB", INTERFACEMODE_AIRBOMB)
		.value("INTERFACEMODE_RANGE_ATTACK", INTERFACEMODE_RANGE_ATTACK)
		.value("INTERFACEMODE_AIRSTRIKE", INTERFACEMODE_AIRSTRIKE)
		.value("INTERFACEMODE_REBASE", INTERFACEMODE_REBASE)
		.value("INTERFACEMODE_DOTMAP", INTERFACEMODE_DOTMAP)
		.value("INTERFACEMODE_SAVE_PLOT_NIFS", INTERFACEMODE_SAVE_PLOT_NIFS)

		.value("INTERFACEMODE_FENGAGE", INTERFACEMODE_FENGAGE)

#ifdef _MOD_SENTRY
		.value("INTERFACEMODE_GO_TO_SENTRY", INTERFACEMODE_GO_TO_SENTRY)
#endif
		.value("INTERFACEMODE_SHADOW_UNIT", INTERFACEMODE_SHADOW_UNIT)

		.value("NUM_INTERFACEMODE_TYPES", NUM_INTERFACEMODE_TYPES)
	;

	python::enum_<InterfaceMessageTypes>("InterfaceMessageTypes")
		.value("NO_MESSAGE_TYPE", NO_MESSAGE_TYPE)
		.value("MESSAGE_TYPE_INFO", MESSAGE_TYPE_INFO)
		.value("MESSAGE_TYPE_DISPLAY_ONLY", MESSAGE_TYPE_DISPLAY_ONLY)
		.value("MESSAGE_TYPE_MAJOR_EVENT", MESSAGE_TYPE_MAJOR_EVENT)
		.value("MESSAGE_TYPE_MINOR_EVENT", MESSAGE_TYPE_MINOR_EVENT)
		.value("MESSAGE_TYPE_CHAT", MESSAGE_TYPE_CHAT)
		.value("MESSAGE_TYPE_COMBAT_MESSAGE", MESSAGE_TYPE_COMBAT_MESSAGE)
		.value("MESSAGE_TYPE_QUEST", MESSAGE_TYPE_QUEST)
		.value("NUM_INTERFACE_MESSAGE_TYPES", NUM_INTERFACE_MESSAGE_TYPES)
	;

	python::enum_<MinimapModeTypes>("MinimapModeTypes")
		.value("NO_MINIMAPMODE", NO_MINIMAPMODE)
		.value("MINIMAPMODE_TERRITORY", MINIMAPMODE_TERRITORY)
		.value("MINIMAPMODE_TERRAIN", MINIMAPMODE_TERRAIN)
		.value("MINIMAPMODE_REPLAY", MINIMAPMODE_REPLAY)
		.value("MINIMAPMODE_MILITARY", MINIMAPMODE_MILITARY)
		.value("NUM_MINIMAPMODE_TYPES", NUM_MINIMAPMODE_TYPES)
	;

	python::enum_<EngineDirtyBits>("EngineDirtyBits")
		.value("GlobeTexture_DIRTY_BIT", GlobeTexture_DIRTY_BIT)
		.value("MinimapTexture_DIRTY_BIT", MinimapTexture_DIRTY_BIT)
		.value("CultureBorders_DIRTY_BIT", CultureBorders_DIRTY_BIT)
		.value("NUM_ENGINE_DIRTY_BITS", NUM_ENGINE_DIRTY_BITS)
	;

	python::enum_<InterfaceDirtyBits>("InterfaceDirtyBits")
		.value("SelectionCamera_DIRTY_BIT", SelectionCamera_DIRTY_BIT)
		.value("Fog_DIRTY_BIT", Fog_DIRTY_BIT)
		.value("GlobeLayer_DIRTY_BIT", GlobeLayer_DIRTY_BIT)
		.value("GlobeInfo_DIRTY_BIT", GlobeInfo_DIRTY_BIT)
		.value("Waypoints_DIRTY_BIT", Waypoints_DIRTY_BIT)
		.value("PercentButtons_DIRTY_BIT", PercentButtons_DIRTY_BIT)
		.value("MiscButtons_DIRTY_BIT", MiscButtons_DIRTY_BIT)
		.value("PlotListButtons_DIRTY_BIT", PlotListButtons_DIRTY_BIT)
		.value("SelectionButtons_DIRTY_BIT", SelectionButtons_DIRTY_BIT)
		.value("CitizenButtons_DIRTY_BIT", CitizenButtons_DIRTY_BIT)
		.value("ResearchButtons_DIRTY_BIT", ResearchButtons_DIRTY_BIT)
		.value("Event_DIRTY_BIT", Event_DIRTY_BIT)
		.value("Center_DIRTY_BIT", Center_DIRTY_BIT)
		.value("GameData_DIRTY_BIT", GameData_DIRTY_BIT)
		.value("Score_DIRTY_BIT", Score_DIRTY_BIT)
		.value("TurnTimer_DIRTY_BIT", TurnTimer_DIRTY_BIT)
		.value("Help_DIRTY_BIT", Help_DIRTY_BIT)
		.value("MinimapSection_DIRTY_BIT", MinimapSection_DIRTY_BIT)
		.value("SelectionSound_DIRTY_BIT", SelectionSound_DIRTY_BIT)
		.value("Cursor_DIRTY_BIT", Cursor_DIRTY_BIT)
		.value("CityInfo_DIRTY_BIT", CityInfo_DIRTY_BIT)
		.value("UnitInfo_DIRTY_BIT", UnitInfo_DIRTY_BIT)
		.value("Popup_DIRTY_BIT", Popup_DIRTY_BIT)
		.value("CityScreen_DIRTY_BIT", CityScreen_DIRTY_BIT)
		.value("InfoPane_DIRTY_BIT", InfoPane_DIRTY_BIT)
		.value("Flag_DIRTY_BIT", Flag_DIRTY_BIT)
		.value("HighlightPlot_DIRTY_BIT", HighlightPlot_DIRTY_BIT)
		.value("ColoredPlots_DIRTY_BIT", ColoredPlots_DIRTY_BIT)
		.value("BlockadedPlots_DIRTY_BIT", BlockadedPlots_DIRTY_BIT)
		.value("Financial_Screen_DIRTY_BIT", Financial_Screen_DIRTY_BIT)
		.value("Foreign_Screen_DIRTY_BIT", Foreign_Screen_DIRTY_BIT)
		.value("Soundtrack_DIRTY_BIT", Soundtrack_DIRTY_BIT)
		.value("Domestic_Advisor_DIRTY_BIT", Domestic_Advisor_DIRTY_BIT)
		.value("Espionage_Advisor_DIRTY_BIT", Espionage_Advisor_DIRTY_BIT)
		.value("Advanced_Start_DIRTY_BIT", Advanced_Start_DIRTY_BIT)
		.value("NUM_INTERFACE_DIRTY_BITS", NUM_INTERFACE_DIRTY_BITS)
	;

	python::enum_<CityTabTypes>("CityTabTypes")
		.value("CITYTAB_UNITS", CITYTAB_UNITS)
		.value("CITYTAB_BUILDINGS", CITYTAB_BUILDINGS)
		.value("CITYTAB_WONDERS", CITYTAB_WONDERS)
		.value("NUM_CITYTAB_TYPES", NUM_CITYTAB_TYPES)
	;

	//	The four wellbeing channels (modifier.md §2b) -- what getWellbeing / getRealizedWellbeing hand back. Each
	//	is a POSITIVE magnitude; the opposing pairs are summed by the reader, because the final-state values
	//	(angryPopulation, healthRate) are a calculation DOWNSTREAM of the group, never slots in it
	//	([patterns.md] THE TWO READ ROLES, rule 6).
	python::enum_<WellbeingChannel>("WellbeingChannel")
		.value("WELLBEING_HAPPINESS", WELLBEING_HAPPINESS)
		.value("WELLBEING_ANGER", WELLBEING_ANGER)
		.value("WELLBEING_HEALTH", WELLBEING_HEALTH)
		.value("WELLBEING_UNHEALTH", WELLBEING_UNHEALTH)
		.value("NUM_WELLBEING_CHANNELS", NUM_WELLBEING_CHANNELS)
	;

	//	The DEFENSE group's kinds -- what getDefenseKinds / expectedDefenseKinds are indexed by. The whole
	//	family is authored `percent` ([json.md] §6: additive defense points APPLIED as a percentage), so no
	//	slot here is x100 and a reader never divides one.
	python::enum_<DefenseKind>("DefenseKind")
		.value("DEFENSE_AMOUNT", DEFENSE_AMOUNT)
		.value("DEFENSE_MIN", DEFENSE_MIN)
		.value("DEFENSE_AIR", DEFENSE_AIR)
		.value("DEFENSE_BOMBARD", DEFENSE_BOMBARD)
		.value("DEFENSE_NUKE", DEFENSE_NUKE)
		.value("DEFENSE_DYNAMIC", DEFENSE_DYNAMIC)
		.value("DEFENSE_NO_ENTRY_LEVEL", DEFENSE_NO_ENTRY_LEVEL)
		.value("DEFENSE_RIVER_PENALTY", DEFENSE_RIVER_PENALTY)
		.value("DEFENSE_BUILDING_RECOVERY", DEFENSE_BUILDING_RECOVERY)
		.value("DEFENSE_CITY_RECOVERY", DEFENSE_CITY_RECOVERY)
		.value("DEFENSE_ADJACENT_DAMAGE", DEFENSE_ADJACENT_DAMAGE)
		.value("DEFENSE_COUNTER_DAMAGE", DEFENSE_COUNTER_DAMAGE)
		.value("DEFENSE_COUNTER_DAMAGE_CHANCE", DEFENSE_COUNTER_DAMAGE_CHANCE)
		.value("NUM_DEFENSE_KINDS", NUM_DEFENSE_KINDS)
	;

	//	The REVOLUTION group's kinds. Revolutions is Python-authoritative and due its own rework, so this
	//	vocabulary only carries the authored data faithfully -- revolution is parsed, never modelled.
	//	⛔ LOCAL and NATIONAL are DISTINCT MECHANICS, not scope variants -- never collapse
	//	them onto the scope axis (CvInfoKinds.h).
	python::enum_<RevolutionKind>("RevolutionKind")
		.value("REVOLUTION_AMOUNT", REVOLUTION_AMOUNT)
		.value("REVOLUTION_LOCAL", REVOLUTION_LOCAL)
		.value("REVOLUTION_NATIONAL", REVOLUTION_NATIONAL)
		.value("REVOLUTION_DISTANCE_MODIFIER", REVOLUTION_DISTANCE_MODIFIER)
		.value("REVOLUTION_HOLY_CITY_GOOD", REVOLUTION_HOLY_CITY_GOOD)
		.value("REVOLUTION_HOLY_CITY_BAD", REVOLUTION_HOLY_CITY_BAD)
		.value("REVOLUTION_DEMOCRACY_LEVEL", REVOLUTION_DEMOCRACY_LEVEL)
		.value("REVOLUTION_GOOD_RELIGION", REVOLUTION_GOOD_RELIGION)
		.value("REVOLUTION_BAD_RELIGION", REVOLUTION_BAD_RELIGION)
		.value("REVOLUTION_NATIONALITY", REVOLUTION_NATIONALITY)
		.value("REVOLUTION_RELIGIOUS_FREEDOM", REVOLUTION_RELIGIOUS_FREEDOM)
		.value("REVOLUTION_ENVIRONMENTAL_PROTECTION", REVOLUTION_ENVIRONMENTAL_PROTECTION)
		.value("REVOLUTION_VIOLENT", REVOLUTION_VIOLENT)
		.value("REVOLUTION_LABOR_FREEDOM", REVOLUTION_LABOR_FREEDOM)
		.value("NUM_REVOLUTION_KINDS", NUM_REVOLUTION_KINDS)
	;

	//	The MOVEMENT group enum -- the vocabulary CyInfo::getMovementKinds hands its list back in. An enumeration
	//	screen renders a unit's moves column off it, so publishing it is what makes that read consumable at all
	//	([patterns.md]: the enum indexes the RESULT, never the call).
	//	⚑ MOVEMENT_MOVES is the MEMBERLESS kind -- a unit's base moves author `movement.unit.flat` with no member
	//	spelling, so kind 0 is the one a stat column wants.
	python::enum_<MovementKind>("MovementKind")
		.value("MOVEMENT_MOVES", MOVEMENT_MOVES)
		.value("MOVEMENT_MOVE_DISCOUNT", MOVEMENT_MOVE_DISCOUNT)
		.value("MOVEMENT_DROP_RANGE", MOVEMENT_DROP_RANGE)
		.value("NUM_MOVEMENT_KINDS", NUM_MOVEMENT_KINDS)
	;

	//	The COSTS and DURATIONS group enums -- the era pacing dials. Every kind is a PERCENT against a 100
	//	baseline, so a consumer presents the DIRECTION rather than the raw number.
	python::enum_<CostsKind>("CostsKind")
		.value("COSTS_AMOUNT", COSTS_AMOUNT)
		.value("COSTS_TRAIN", COSTS_TRAIN)
		.value("COSTS_CONSTRUCT", COSTS_CONSTRUCT)
		.value("COSTS_CREATE", COSTS_CREATE)
		.value("COSTS_BUILD", COSTS_BUILD)
		.value("COSTS_RESEARCH", COSTS_RESEARCH)
		.value("COSTS_IMPROVEMENT_UPGRADE", COSTS_IMPROVEMENT_UPGRADE)
		.value("COSTS_RESEARCH_CUT_BELOW_ERA", COSTS_RESEARCH_CUT_BELOW_ERA)
		.value("COSTS_HURRY", COSTS_HURRY)
		.value("COSTS_UPGRADE", COSTS_UPGRADE)
		.value("NUM_COSTS_KINDS", NUM_COSTS_KINDS)
	;

	python::enum_<DurationsKind>("DurationsKind")
		.value("DURATIONS_AMOUNT", DURATIONS_AMOUNT)
		.value("DURATIONS_CIVIC_ANARCHY", DURATIONS_CIVIC_ANARCHY)
		.value("DURATIONS_RELIGIOUS_ANARCHY", DURATIONS_RELIGIOUS_ANARCHY)
		.value("DURATIONS_ANGER", DURATIONS_ANGER)
		.value("NUM_DURATIONS_KINDS", NUM_DURATIONS_KINDS)
	;

	//	The kind enums that index the raw-state city groups. They are the consumer's vocabulary for those
	//	reads exactly as YieldTypes is for getYields -- the enum indexes the RESULT, never the call.
	//	The UNIT plane's two group enums -- what getUnitRead / getUnitFlags hand back.
	python::enum_<UnitReadKind>("UnitReadKind")
		.value("UNIT_READ_TYPE", UNIT_READ_TYPE)
		.value("UNIT_READ_DOMAIN", UNIT_READ_DOMAIN)
		.value("UNIT_READ_LEVEL", UNIT_READ_LEVEL)
		.value("UNIT_READ_HP", UNIT_READ_HP)
		.value("UNIT_READ_MAX_HP", UNIT_READ_MAX_HP)
		.value("UNIT_READ_MOVES_LEFT", UNIT_READ_MOVES_LEFT)
		.value("UNIT_READ_BASE_MOVES", UNIT_READ_BASE_MOVES)
		.value("UNIT_READ_EXPERIENCE", UNIT_READ_EXPERIENCE)
		.value("UNIT_READ_EXPERIENCE_NEEDED", UNIT_READ_EXPERIENCE_NEEDED)
		.value("UNIT_READ_HOTKEY_NUMBER", UNIT_READ_HOTKEY_NUMBER)
		.value("UNIT_READ_BASE_COMBAT", UNIT_READ_BASE_COMBAT)
		.value("UNIT_READ_AIR_BASE_COMBAT", UNIT_READ_AIR_BASE_COMBAT)
		.value("UNIT_READ_CONTROL_POINTS", UNIT_READ_CONTROL_POINTS)
		.value("UNIT_READ_CONTROL_POINTS_LEFT", UNIT_READ_CONTROL_POINTS_LEFT)
		.value("UNIT_READ_COMMODORE_CONTROL_POINTS", UNIT_READ_COMMODORE_CONTROL_POINTS)
		.value("UNIT_READ_COMMODORE_CONTROL_POINTS_LEFT", UNIT_READ_COMMODORE_CONTROL_POINTS_LEFT)
		.value("UNIT_READ_ACTIVITY", UNIT_READ_ACTIVITY)
		.value("UNIT_READ_AUTOMATE", UNIT_READ_AUTOMATE)
		.value("UNIT_READ_MISSION", UNIT_READ_MISSION)
		.value("UNIT_READ_MISSION_QUEUE_LENGTH", UNIT_READ_MISSION_QUEUE_LENGTH)
		.value("UNIT_READ_DAMAGE", UNIT_READ_DAMAGE)
		.value("UNIT_READ_FACING_DIRECTION", UNIT_READ_FACING_DIRECTION)
		.value("UNIT_READ_LEADER_UNIT_TYPE", UNIT_READ_LEADER_UNIT_TYPE)
		.value("UNIT_READ_UNIT_AI", UNIT_READ_UNIT_AI)
		.value("UNIT_READ_GROUP_ID", UNIT_READ_GROUP_ID)
		.value("UNIT_READ_CAPTURE_UNIT_TYPE", UNIT_READ_CAPTURE_UNIT_TYPE)
		.value("UNIT_READ_CAPTURE_PROBABILITY", UNIT_READ_CAPTURE_PROBABILITY)
		.value("UNIT_READ_CAPTURE_RESISTANCE", UNIT_READ_CAPTURE_RESISTANCE)
		.value("UNIT_READ_COMBAT_CLASS", UNIT_READ_COMBAT_CLASS)
		.value("UNIT_READ_PILLAGE_CHANGE", UNIT_READ_PILLAGE_CHANGE)
		.value("UNIT_READ_NUKE_RANGE", UNIT_READ_NUKE_RANGE)
		.value("NUM_UNIT_READS", NUM_UNIT_READS)
	;

	python::enum_<UnitFlagKind>("UnitFlagKind")
		.value("UNIT_FLAG_SELECTED", UNIT_FLAG_SELECTED)
		.value("UNIT_FLAG_IN_BATTLE", UNIT_FLAG_IN_BATTLE)
		.value("UNIT_FLAG_WAITING", UNIT_FLAG_WAITING)
		.value("UNIT_FLAG_HURT", UNIT_FLAG_HURT)
		.value("UNIT_FLAG_FORTIFYABLE", UNIT_FLAG_FORTIFYABLE)
		.value("UNIT_FLAG_COMMANDER", UNIT_FLAG_COMMANDER)
		.value("UNIT_FLAG_COMMODORE", UNIT_FLAG_COMMODORE)
		.value("UNIT_FLAG_PROMOTION_READY", UNIT_FLAG_PROMOTION_READY)
		.value("UNIT_FLAG_HAS_MOVED", UNIT_FLAG_HAS_MOVED)
		.value("UNIT_FLAG_CAN_MOVE", UNIT_FLAG_CAN_MOVE)
		.value("UNIT_FLAG_CAN_FIGHT", UNIT_FLAG_CAN_FIGHT)
		.value("UNIT_FLAG_CAN_AIR_ATTACK", UNIT_FLAG_CAN_AIR_ATTACK)
		.value("UNIT_FLAG_MADE_ATTACK", UNIT_FLAG_MADE_ATTACK)
		.value("UNIT_FLAG_DEAD", UNIT_FLAG_DEAD)
		.value("UNIT_FLAG_AUTO_PROMOTING", UNIT_FLAG_AUTO_PROMOTING)
		.value("UNIT_FLAG_AUTO_UPGRADING", UNIT_FLAG_AUTO_UPGRADING)
		.value("NUM_UNIT_FLAGS", NUM_UNIT_FLAGS)
	;

	python::enum_<CityBuildingRead>("CityBuildingRead")
		.value("CITY_BUILDING_HAS", CITY_BUILDING_HAS)
		.value("CITY_BUILDING_ACTIVE", CITY_BUILDING_ACTIVE)
		.value("CITY_BUILDING_HAPPINESS", CITY_BUILDING_HAPPINESS)
		.value("CITY_BUILDING_HEALTH", CITY_BUILDING_HEALTH)
		.value("CITY_BUILDING_PROGRESS", CITY_BUILDING_PROGRESS)
		.value("CITY_BUILDING_DELAY", CITY_BUILDING_DELAY)
		.value("CITY_BUILDING_PRODUCTION_DECAY", CITY_BUILDING_PRODUCTION_DECAY)
		.value("CITY_BUILDING_ORIGINAL_OWNER", CITY_BUILDING_ORIGINAL_OWNER)
		.value("CITY_BUILDING_YIELD_FIRST", CITY_BUILDING_YIELD_FIRST)
		.value("CITY_BUILDING_COMMERCE_FIRST", CITY_BUILDING_COMMERCE_FIRST)
		.value("NUM_CITY_BUILDING_READS", NUM_CITY_BUILDING_READS)
	;

	python::enum_<CityCountRead>("CityCountRead")
		.value("CITY_COUNT_NATIONAL_WONDERS", CITY_COUNT_NATIONAL_WONDERS)
		.value("CITY_COUNT_MAX_NATIONAL_WONDERS", CITY_COUNT_MAX_NATIONAL_WONDERS)
		.value("CITY_COUNT_WORLD_WONDERS", CITY_COUNT_WORLD_WONDERS)
		.value("CITY_COUNT_MAX_WORLD_WONDERS", CITY_COUNT_MAX_WORLD_WONDERS)
		.value("CITY_COUNT_DEFENSE_MODIFIER", CITY_COUNT_DEFENSE_MODIFIER)
		.value("CITY_COUNT_DEFENSE_DAMAGE", CITY_COUNT_DEFENSE_DAMAGE)
		.value("CITY_COUNT_DEFENSE_STANDING_PERCENT", CITY_COUNT_DEFENSE_STANDING_PERCENT)
		.value("CITY_COUNT_REVOLUTION_INDEX", CITY_COUNT_REVOLUTION_INDEX)
		.value("CITY_COUNT_REVOLUTION_AVERAGE", CITY_COUNT_REVOLUTION_AVERAGE)
		.value("CITY_COUNT_GAME_TURN_FOUNDED", CITY_COUNT_GAME_TURN_FOUNDED)
		.value("CITY_COUNT_GAME_TURN_ACQUIRED", CITY_COUNT_GAME_TURN_ACQUIRED)
		.value("NUM_CITY_COUNT_READS", NUM_CITY_COUNT_READS)
	;

	python::enum_<CitySpecialistRead>("CitySpecialistRead")
		.value("CITY_SPECIALIST_COUNT", CITY_SPECIALIST_COUNT)
		.value("CITY_SPECIALIST_FORCED", CITY_SPECIALIST_FORCED)
		.value("CITY_SPECIALIST_FREE", CITY_SPECIALIST_FREE)
		.value("CITY_SPECIALIST_VALID", CITY_SPECIALIST_VALID)
		.value("CITY_SPECIALIST_EMPHASIZED", CITY_SPECIALIST_EMPHASIZED)
		.value("NUM_CITY_SPECIALIST_READS", NUM_CITY_SPECIALIST_READS)
	;

	python::enum_<CityUnitRead>("CityUnitRead")
		.value("CITY_UNIT_PROGRESS", CITY_UNIT_PROGRESS)
		.value("CITY_UNIT_DELAY", CITY_UNIT_DELAY)
		.value("CITY_UNIT_PRODUCTION_DECAY", CITY_UNIT_PRODUCTION_DECAY)
		.value("NUM_CITY_UNIT_READS", NUM_CITY_UNIT_READS)
	;

	python::enum_<CityFlagKind>("CityFlagKind")
		.value("CITY_FLAG_PRODUCING", CITY_FLAG_PRODUCING)
		.value("CITY_FLAG_CITIZENS_AUTOMATED", CITY_FLAG_CITIZENS_AUTOMATED)
		.value("CITY_FLAG_PRODUCTION_AUTOMATED", CITY_FLAG_PRODUCTION_AUTOMATED)
		.value("CITY_FLAG_CAN_CONSCRIPT", CITY_FLAG_CAN_CONSCRIPT)
		.value("CITY_FLAG_DISORDER", CITY_FLAG_DISORDER)
		.value("CITY_FLAG_CAPITAL", CITY_FLAG_CAPITAL)
		.value("CITY_FLAG_GOVERNMENT_CENTER", CITY_FLAG_GOVERNMENT_CENTER)
		.value("CITY_FLAG_POWER", CITY_FLAG_POWER)
		.value("CITY_FLAG_OCCUPATION", CITY_FLAG_OCCUPATION)
		.value("CITY_FLAG_PLUNDERED", CITY_FLAG_PLUNDERED)
		.value("CITY_FLAG_QUARANTINED", CITY_FLAG_QUARANTINED)
		.value("CITY_FLAG_CONNECTED_TO_CAPITAL", CITY_FLAG_CONNECTED_TO_CAPITAL)
		.value("CITY_FLAG_COASTAL", CITY_FLAG_COASTAL)
		.value("NUM_CITY_FLAGS", NUM_CITY_FLAGS)
	;

	python::enum_<CityCountdownKind>("CityCountdownKind")
		.value("COUNTDOWN_HURRY_ANGER", COUNTDOWN_HURRY_ANGER)
		.value("COUNTDOWN_HURRY_ANGER_PERIOD", COUNTDOWN_HURRY_ANGER_PERIOD)
		.value("COUNTDOWN_CONSCRIPT_ANGER", COUNTDOWN_CONSCRIPT_ANGER)
		.value("COUNTDOWN_CONSCRIPT_ANGER_PERIOD", COUNTDOWN_CONSCRIPT_ANGER_PERIOD)
		.value("COUNTDOWN_DEFY_RESOLUTION_ANGER", COUNTDOWN_DEFY_RESOLUTION_ANGER)
		.value("COUNTDOWN_DEFY_RESOLUTION_ANGER_PERIOD", COUNTDOWN_DEFY_RESOLUTION_ANGER_PERIOD)
		.value("COUNTDOWN_HAPPINESS", COUNTDOWN_HAPPINESS)
		.value("COUNTDOWN_OCCUPATION", COUNTDOWN_OCCUPATION)
		.value("COUNTDOWN_ESPIONAGE_HAPPINESS", COUNTDOWN_ESPIONAGE_HAPPINESS)
		.value("COUNTDOWN_ESPIONAGE_HEALTH", COUNTDOWN_ESPIONAGE_HEALTH)
		.value("COUNTDOWN_REV_REQUEST_ANGER", COUNTDOWN_REV_REQUEST_ANGER)
		.value("COUNTDOWN_REV_SUCCESS", COUNTDOWN_REV_SUCCESS)
		.value("NUM_CITY_COUNTDOWN_KINDS", NUM_CITY_COUNTDOWN_KINDS)
	;

	python::enum_<CityRevolutionRead>("CityRevolutionRead")
		.value("CITY_REV_LOCAL_INDEX", CITY_REV_LOCAL_INDEX)
		.value("CITY_REV_INDEX_DISTANCE_MOD", CITY_REV_INDEX_DISTANCE_MOD)
		.value("CITY_REV_COUNTER", CITY_REV_COUNTER)
		.value("CITY_REV_REINFORCEMENT_COUNTER", CITY_REV_REINFORCEMENT_COUNTER)
		.value("CITY_REV_INDEX_PERCENT_ANGER", CITY_REV_INDEX_PERCENT_ANGER)
		.value("NUM_CITY_REV_READS", NUM_CITY_REV_READS)
	;

	python::enum_<CityOrderRead>("CityOrderRead")
		.value("ORDER_READ_TYPE", ORDER_READ_TYPE)
		.value("ORDER_READ_ID", ORDER_READ_ID)
		.value("ORDER_READ_PRODUCTION_LEFT", ORDER_READ_PRODUCTION_LEFT)
		.value("ORDER_READ_PRODUCTION_PROGRESS", ORDER_READ_PRODUCTION_PROGRESS)
		.value("ORDER_READ_PRODUCTION_NEEDED", ORDER_READ_PRODUCTION_NEEDED)
		.value("ORDER_READ_GENERAL_TURNS_LEFT", ORDER_READ_GENERAL_TURNS_LEFT)
		.value("ORDER_READ_TURNS_LEFT", ORDER_READ_TURNS_LEFT)
		.value("ORDER_READ_PRODUCTION_PER_TURN", ORDER_READ_PRODUCTION_PER_TURN)
		.value("ORDER_READ_PRODUCTION_PER_TURN_NO_FOOD", ORDER_READ_PRODUCTION_PER_TURN_NO_FOOD)
		.value("ORDER_READ_FOOD_TO_PRODUCTION", ORDER_READ_FOOD_TO_PRODUCTION)
		.value("ORDER_READ_MAX_OVERFLOW", ORDER_READ_MAX_OVERFLOW)
		.value("NUM_CITY_ORDER_READS", NUM_CITY_ORDER_READS)
	;

	python::enum_<CityGrantedExtra>("CityGrantedExtra")
		.value("GRANTED_EXTRA_HAPPINESS",    GRANTED_EXTRA_HAPPINESS)
		.value("GRANTED_EXTRA_HEALTH",       GRANTED_EXTRA_HEALTH)
		.value("NUM_CITY_GRANTED_EXTRAS",    NUM_CITY_GRANTED_EXTRAS)
	;

	python::enum_<BuildingGrantedKind>("BuildingGrantedKind")
		.value("BUILDING_GRANTED_HAPPINESS", BUILDING_GRANTED_HAPPINESS)
		.value("BUILDING_GRANTED_HEALTH",    BUILDING_GRANTED_HEALTH)
		.value("NUM_BUILDING_GRANTED_KINDS", NUM_BUILDING_GRANTED_KINDS)
	;

	python::enum_<CityYieldTerm>("CityYieldTerm")
		.value("YIELD_TERM_PLOT_BASE", YIELD_TERM_PLOT_BASE)
		.value("YIELD_TERM_PLOT_NATURE", YIELD_TERM_PLOT_NATURE)
		.value("YIELD_TERM_PLOT_IMPROVEMENT", YIELD_TERM_PLOT_IMPROVEMENT)
		.value("YIELD_TERM_PLOT_REST", YIELD_TERM_PLOT_REST)
		.value("YIELD_TERM_TRADE_YIELD", YIELD_TERM_TRADE_YIELD)
		.value("YIELD_TERM_GOLDEN_AGE", YIELD_TERM_GOLDEN_AGE)
		.value("YIELD_TERM_UPPER_FLAT", YIELD_TERM_UPPER_FLAT)
		.value("YIELD_TERM_SPECIALISTS", YIELD_TERM_SPECIALISTS)
		.value("YIELD_TERM_CITY_FLAT", YIELD_TERM_CITY_FLAT)
		.value("YIELD_TERM_PERCENT_SUM", YIELD_TERM_PERCENT_SUM)
		.value("YIELD_TERM_WORKED_PLOTS", YIELD_TERM_WORKED_PLOTS)
		.value("YIELD_TERM_RATE", YIELD_TERM_RATE)
		.value("NUM_CITY_YIELD_TERMS", NUM_CITY_YIELD_TERMS)
	;

	python::enum_<CityCommerceTerm>("CityCommerceTerm")
		.value("COMMERCE_TERM_COMMERCE_YIELD", COMMERCE_TERM_COMMERCE_YIELD)
		.value("COMMERCE_TERM_SLIDER_PERCENT", COMMERCE_TERM_SLIDER_PERCENT)
		.value("COMMERCE_TERM_SHARE", COMMERCE_TERM_SHARE)
		.value("COMMERCE_TERM_PERCENT_SUM", COMMERCE_TERM_PERCENT_SUM)
		.value("COMMERCE_TERM_DEPOSITS", COMMERCE_TERM_DEPOSITS)
		.value("COMMERCE_TERM_PROCESS_CONVERSION", COMMERCE_TERM_PROCESS_CONVERSION)
		.value("COMMERCE_TERM_RATE", COMMERCE_TERM_RATE)
		.value("NUM_CITY_COMMERCE_TERMS", NUM_CITY_COMMERCE_TERMS)
	;

	python::enum_<CityGrowthRead>("CityGrowthRead")
		.value("GROWTH_READ_FOOD_STORED", GROWTH_READ_FOOD_STORED)
		.value("GROWTH_READ_FOOD_PER_TURN", GROWTH_READ_FOOD_PER_TURN)
		.value("GROWTH_READ_FOOD_CONSUMPTION", GROWTH_READ_FOOD_CONSUMPTION)
		.value("GROWTH_READ_THRESHOLD", GROWTH_READ_THRESHOLD)
		.value("GROWTH_READ_TURNS_LEFT", GROWTH_READ_TURNS_LEFT)
		.value("GROWTH_READ_IS_FOOD_PRODUCTION", GROWTH_READ_IS_FOOD_PRODUCTION)
		.value("GROWTH_READ_FOOD_KEPT", GROWTH_READ_FOOD_KEPT)
		.value("GROWTH_READ_STARVATION_TURNS_LEFT", GROWTH_READ_STARVATION_TURNS_LEFT)
		.value("NUM_CITY_GROWTH_READS", NUM_CITY_GROWTH_READS)
	;

	python::enum_<CityBreakdownSubject>("CityBreakdownSubject")
		.value("CITY_BREAKDOWN_FOOD", CITY_BREAKDOWN_FOOD)
		.value("CITY_BREAKDOWN_PRODUCTION", CITY_BREAKDOWN_PRODUCTION)
		.value("CITY_BREAKDOWN_COMMERCE", CITY_BREAKDOWN_COMMERCE)
		.value("CITY_BREAKDOWN_GOLD", CITY_BREAKDOWN_GOLD)
		.value("CITY_BREAKDOWN_RESEARCH", CITY_BREAKDOWN_RESEARCH)
		.value("CITY_BREAKDOWN_CULTURE", CITY_BREAKDOWN_CULTURE)
		.value("CITY_BREAKDOWN_ESPIONAGE", CITY_BREAKDOWN_ESPIONAGE)
		.value("CITY_BREAKDOWN_MAINTENANCE", CITY_BREAKDOWN_MAINTENANCE)
		.value("CITY_BREAKDOWN_HAPPINESS", CITY_BREAKDOWN_HAPPINESS)
		.value("CITY_BREAKDOWN_ANGER", CITY_BREAKDOWN_ANGER)
		.value("CITY_BREAKDOWN_HEALTH", CITY_BREAKDOWN_HEALTH)
		.value("CITY_BREAKDOWN_UNHEALTH", CITY_BREAKDOWN_UNHEALTH)
		.value("CITY_BREAKDOWN_GREAT_PEOPLE", CITY_BREAKDOWN_GREAT_PEOPLE)
		.value("CITY_BREAKDOWN_DEFENSE", CITY_BREAKDOWN_DEFENSE)
		.value("CITY_BREAKDOWN_TRADE_ROUTE", CITY_BREAKDOWN_TRADE_ROUTE)
		.value("CITY_BREAKDOWN_EXPENSES", CITY_BREAKDOWN_EXPENSES)
		.value("NUM_CITY_BREAKDOWN_SUBJECTS", NUM_CITY_BREAKDOWN_SUBJECTS)
	;

	python::enum_<CityBreakdownTerm>("CityBreakdownTerm")
		.value("CITY_BREAKDOWN_TERM_SOURCE", CITY_BREAKDOWN_TERM_SOURCE)
		.value("CITY_BREAKDOWN_TERM_BUILDINGS", CITY_BREAKDOWN_TERM_BUILDINGS)
		.value("CITY_BREAKDOWN_TERM_HERITAGES", CITY_BREAKDOWN_TERM_HERITAGES)
		.value("CITY_BREAKDOWN_TERM_SPECIALISTS", CITY_BREAKDOWN_TERM_SPECIALISTS)
		.value("CITY_BREAKDOWN_TERM_CIVICS", CITY_BREAKDOWN_TERM_CIVICS)
		.value("CITY_BREAKDOWN_TERM_TECHS", CITY_BREAKDOWN_TERM_TECHS)
		.value("CITY_BREAKDOWN_TERM_TRAITS", CITY_BREAKDOWN_TERM_TRAITS)
		.value("CITY_BREAKDOWN_TERM_PROJECTS", CITY_BREAKDOWN_TERM_PROJECTS)
		.value("CITY_BREAKDOWN_TERM_BONUSES", CITY_BREAKDOWN_TERM_BONUSES)
		.value("CITY_BREAKDOWN_TERM_RELIGIONS", CITY_BREAKDOWN_TERM_RELIGIONS)
		.value("CITY_BREAKDOWN_TERM_CORPORATIONS", CITY_BREAKDOWN_TERM_CORPORATIONS)
		.value("CITY_BREAKDOWN_TERM_PROCESSES", CITY_BREAKDOWN_TERM_PROCESSES)
		.value("CITY_BREAKDOWN_TERM_OTHER", CITY_BREAKDOWN_TERM_OTHER)
		.value("CITY_BREAKDOWN_TERM_SUBTOTAL", CITY_BREAKDOWN_TERM_SUBTOTAL)
		.value("CITY_BREAKDOWN_TERM_TOTAL", CITY_BREAKDOWN_TERM_TOTAL)
		.value("CITY_BREAKDOWN_TERM_FRACTION_DROPPED", CITY_BREAKDOWN_TERM_FRACTION_DROPPED)
		.value("CITY_BREAKDOWN_TERM_DISORDER", CITY_BREAKDOWN_TERM_DISORDER)
		.value("CITY_BREAKDOWN_TERM_WORKED_TILES", CITY_BREAKDOWN_TERM_WORKED_TILES)
		.value("CITY_BREAKDOWN_TERM_TRADE_ROUTES", CITY_BREAKDOWN_TERM_TRADE_ROUTES)
		.value("CITY_BREAKDOWN_TERM_GOLDEN_AGE", CITY_BREAKDOWN_TERM_GOLDEN_AGE)
		.value("CITY_BREAKDOWN_TERM_PRODUCED", CITY_BREAKDOWN_TERM_PRODUCED)
		.value("CITY_BREAKDOWN_TERM_EATEN", CITY_BREAKDOWN_TERM_EATEN)
		.value("CITY_BREAKDOWN_TERM_UNHEALTHY", CITY_BREAKDOWN_TERM_UNHEALTHY)
		.value("CITY_BREAKDOWN_TERM_WASTED", CITY_BREAKDOWN_TERM_WASTED)
		.value("CITY_BREAKDOWN_TERM_FOOD_PRODUCTION", CITY_BREAKDOWN_TERM_FOOD_PRODUCTION)
		.value("CITY_BREAKDOWN_TERM_STARVATION_GUARD", CITY_BREAKDOWN_TERM_STARVATION_GUARD)
		.value("CITY_BREAKDOWN_TERM_OVERFLOW", CITY_BREAKDOWN_TERM_OVERFLOW)
		.value("CITY_BREAKDOWN_TERM_CHOPPING", CITY_BREAKDOWN_TERM_CHOPPING)
		.value("CITY_BREAKDOWN_TERM_FOOD_TO_PRODUCTION", CITY_BREAKDOWN_TERM_FOOD_TO_PRODUCTION)
		.value("CITY_BREAKDOWN_TERM_MINIMUM_PRODUCTION", CITY_BREAKDOWN_TERM_MINIMUM_PRODUCTION)
		.value("CITY_BREAKDOWN_TERM_SLIDER_SHARE", CITY_BREAKDOWN_TERM_SLIDER_SHARE)
		.value("CITY_BREAKDOWN_TERM_MAINTENANCE_NUM_CITIES", CITY_BREAKDOWN_TERM_MAINTENANCE_NUM_CITIES)
		.value("CITY_BREAKDOWN_TERM_MAINTENANCE_DISTANCE", CITY_BREAKDOWN_TERM_MAINTENANCE_DISTANCE)
		.value("CITY_BREAKDOWN_TERM_MAINTENANCE_COLONY", CITY_BREAKDOWN_TERM_MAINTENANCE_COLONY)
		.value("CITY_BREAKDOWN_TERM_MAINTENANCE_BUILDINGS", CITY_BREAKDOWN_TERM_MAINTENANCE_BUILDINGS)
		.value("CITY_BREAKDOWN_TERM_CITY_PERCENTS", CITY_BREAKDOWN_TERM_CITY_PERCENTS)
		.value("CITY_BREAKDOWN_TERM_WE_LOVE_THE_KING_DAY", CITY_BREAKDOWN_TERM_WE_LOVE_THE_KING_DAY)
		.value("CITY_BREAKDOWN_TERM_SPECIALISTS_WELLBEING", CITY_BREAKDOWN_TERM_SPECIALISTS_WELLBEING)
		.value("CITY_BREAKDOWN_TERM_MILITARY_UNITS", CITY_BREAKDOWN_TERM_MILITARY_UNITS)
		.value("CITY_BREAKDOWN_TERM_CELEBRITIES", CITY_BREAKDOWN_TERM_CELEBRITIES)
		.value("CITY_BREAKDOWN_TERM_VASSALS", CITY_BREAKDOWN_TERM_VASSALS)
		.value("CITY_BREAKDOWN_TERM_REVOLUTION_SUCCESS", CITY_BREAKDOWN_TERM_REVOLUTION_SUCCESS)
		.value("CITY_BREAKDOWN_TERM_EVENTS", CITY_BREAKDOWN_TERM_EVENTS)
		.value("CITY_BREAKDOWN_TERM_TEMPORARY_HAPPINESS", CITY_BREAKDOWN_TERM_TEMPORARY_HAPPINESS)
		.value("CITY_BREAKDOWN_TERM_OVERCROWDING", CITY_BREAKDOWN_TERM_OVERCROWDING)
		.value("CITY_BREAKDOWN_TERM_NO_MILITARY", CITY_BREAKDOWN_TERM_NO_MILITARY)
		.value("CITY_BREAKDOWN_TERM_FOREIGN_CULTURE", CITY_BREAKDOWN_TERM_FOREIGN_CULTURE)
		.value("CITY_BREAKDOWN_TERM_RELIGION_STRIFE", CITY_BREAKDOWN_TERM_RELIGION_STRIFE)
		.value("CITY_BREAKDOWN_TERM_HURRY_ANGER", CITY_BREAKDOWN_TERM_HURRY_ANGER)
		.value("CITY_BREAKDOWN_TERM_CONSCRIPT_ANGER", CITY_BREAKDOWN_TERM_CONSCRIPT_ANGER)
		.value("CITY_BREAKDOWN_TERM_DEFIED_RESOLUTION", CITY_BREAKDOWN_TERM_DEFIED_RESOLUTION)
		.value("CITY_BREAKDOWN_TERM_WAR_WEARINESS", CITY_BREAKDOWN_TERM_WAR_WEARINESS)
		.value("CITY_BREAKDOWN_TERM_REVOLUTION_REQUEST", CITY_BREAKDOWN_TERM_REVOLUTION_REQUEST)
		.value("CITY_BREAKDOWN_TERM_REVOLUTION_INDEX", CITY_BREAKDOWN_TERM_REVOLUTION_INDEX)
		.value("CITY_BREAKDOWN_TERM_VASSAL_UNREST", CITY_BREAKDOWN_TERM_VASSAL_UNREST)
		.value("CITY_BREAKDOWN_TERM_ESPIONAGE", CITY_BREAKDOWN_TERM_ESPIONAGE)
		.value("CITY_BREAKDOWN_TERM_LANDMARKS", CITY_BREAKDOWN_TERM_LANDMARKS)
		.value("CITY_BREAKDOWN_TERM_POPULATION", CITY_BREAKDOWN_TERM_POPULATION)
		.value("CITY_BREAKDOWN_TERM_NO_UNHAPPINESS", CITY_BREAKDOWN_TERM_NO_UNHAPPINESS)
		.value("CITY_BREAKDOWN_TERM_STATE_RELIGION", CITY_BREAKDOWN_TERM_STATE_RELIGION)
		.value("CITY_BREAKDOWN_TERM_TRADE_BASE_PROFIT", CITY_BREAKDOWN_TERM_TRADE_BASE_PROFIT)
		.value("CITY_BREAKDOWN_TERM_TRADE_CITY_SIZE", CITY_BREAKDOWN_TERM_TRADE_CITY_SIZE)
		.value("CITY_BREAKDOWN_TERM_TRADE_CAPITAL_CONNECTION", CITY_BREAKDOWN_TERM_TRADE_CAPITAL_CONNECTION)
		.value("CITY_BREAKDOWN_TERM_TRADE_OVERSEAS", CITY_BREAKDOWN_TERM_TRADE_OVERSEAS)
		.value("CITY_BREAKDOWN_TERM_TRADE_FOREIGN", CITY_BREAKDOWN_TERM_TRADE_FOREIGN)
		.value("CITY_BREAKDOWN_TERM_TREASURY_UPKEEP", CITY_BREAKDOWN_TERM_TREASURY_UPKEEP)
		.value("CITY_BREAKDOWN_TERM_CITY_MAINTENANCE", CITY_BREAKDOWN_TERM_CITY_MAINTENANCE)
		.value("CITY_BREAKDOWN_TERM_CIVIC_UPKEEP", CITY_BREAKDOWN_TERM_CIVIC_UPKEEP)
		.value("CITY_BREAKDOWN_TERM_UNIT_UPKEEP", CITY_BREAKDOWN_TERM_UNIT_UPKEEP)
		.value("CITY_BREAKDOWN_TERM_UNIT_SUPPLY", CITY_BREAKDOWN_TERM_UNIT_SUPPLY)
		.value("CITY_BREAKDOWN_TERM_CORPORATE_MAINTENANCE", CITY_BREAKDOWN_TERM_CORPORATE_MAINTENANCE)
		.value("CITY_BREAKDOWN_TERM_INFLATION", CITY_BREAKDOWN_TERM_INFLATION)
		.value("CITY_BREAKDOWN_TERM_FOREIGN_INCOME", CITY_BREAKDOWN_TERM_FOREIGN_INCOME)
		.value("CITY_BREAKDOWN_TERM_FOREIGN_PAYMENTS", CITY_BREAKDOWN_TERM_FOREIGN_PAYMENTS)
		.value("NUM_CITY_BREAKDOWN_TERMS", NUM_CITY_BREAKDOWN_TERMS)
		;

	python::enum_<CityBreakdownRole>("CityBreakdownRole")
		.value("CITY_BREAKDOWN_AMOUNT", CITY_BREAKDOWN_AMOUNT)
		.value("CITY_BREAKDOWN_PERCENT", CITY_BREAKDOWN_PERCENT)
		.value("CITY_BREAKDOWN_SUBTOTAL", CITY_BREAKDOWN_SUBTOTAL)
		.value("CITY_BREAKDOWN_TOTAL", CITY_BREAKDOWN_TOTAL)
		.value("CITY_BREAKDOWN_NOTE", CITY_BREAKDOWN_NOTE)
	;

	python::enum_<FinancePart>("FinancePart")
		.value("FINANCE_PART_COMMERCE", FINANCE_PART_COMMERCE)
		.value("FINANCE_PART_INCOME", FINANCE_PART_INCOME)
		.value("FINANCE_PART_EXPENSES", FINANCE_PART_EXPENSES)
		.value("NUM_FINANCE_PARTS", NUM_FINANCE_PARTS)
		;

	python::enum_<PowerStanding>("PowerStanding")
		.value("POWER_STANDING_WEAKER", POWER_STANDING_WEAKER)
		.value("POWER_STANDING_EVEN", POWER_STANDING_EVEN)
		.value("POWER_STANDING_STRONGER", POWER_STANDING_STRONGER)
		.value("NUM_POWER_STANDINGS", NUM_POWER_STANDINGS)
		;

	python::enum_<DemographicKind>("DemographicKind")
		.value("DEMOGRAPHIC_ECONOMY", DEMOGRAPHIC_ECONOMY)
		.value("DEMOGRAPHIC_INDUSTRY", DEMOGRAPHIC_INDUSTRY)
		.value("DEMOGRAPHIC_AGRICULTURE", DEMOGRAPHIC_AGRICULTURE)
		.value("DEMOGRAPHIC_MILITARY", DEMOGRAPHIC_MILITARY)
		.value("DEMOGRAPHIC_LAND_AREA", DEMOGRAPHIC_LAND_AREA)
		.value("DEMOGRAPHIC_POPULATION", DEMOGRAPHIC_POPULATION)
		.value("DEMOGRAPHIC_HAPPINESS", DEMOGRAPHIC_HAPPINESS)
		.value("DEMOGRAPHIC_HEALTH", DEMOGRAPHIC_HEALTH)
		.value("DEMOGRAPHIC_NET_TRADE", DEMOGRAPHIC_NET_TRADE)
		.value("NUM_DEMOGRAPHIC_KINDS", NUM_DEMOGRAPHIC_KINDS)
		;

	python::enum_<PlayerHistoryKind>("PlayerHistoryKind")
		.value("PLAYER_HISTORY_SCORE", PLAYER_HISTORY_SCORE)
		.value("PLAYER_HISTORY_ECONOMY", PLAYER_HISTORY_ECONOMY)
		.value("PLAYER_HISTORY_INDUSTRY", PLAYER_HISTORY_INDUSTRY)
		.value("PLAYER_HISTORY_AGRICULTURE", PLAYER_HISTORY_AGRICULTURE)
		.value("PLAYER_HISTORY_POWER", PLAYER_HISTORY_POWER)
		.value("PLAYER_HISTORY_CULTURE", PLAYER_HISTORY_CULTURE)
		.value("PLAYER_HISTORY_ESPIONAGE", PLAYER_HISTORY_ESPIONAGE)
		.value("PLAYER_HISTORY_REVOLUTION_STABILITY", PLAYER_HISTORY_REVOLUTION_STABILITY)
		.value("NUM_PLAYER_HISTORY_KINDS", NUM_PLAYER_HISTORY_KINDS)
		;

	python::enum_<WonderListKind>("WonderListKind")
		.value("WONDER_LIST_WORLD", WONDER_LIST_WORLD)
		.value("WONDER_LIST_NATIONAL", WONDER_LIST_NATIONAL)
		.value("WONDER_LIST_PROJECTS", WONDER_LIST_PROJECTS)
		.value("NUM_WONDER_LIST_KINDS", NUM_WONDER_LIST_KINDS)
		;

	python::enum_<VictoryScorePartKind>("VictoryScorePartKind")
		.value("VICTORY_SCORE_WONDERS", VICTORY_SCORE_WONDERS)
		.value("VICTORY_SCORE_POPULATION", VICTORY_SCORE_POPULATION)
		.value("VICTORY_SCORE_LAND", VICTORY_SCORE_LAND)
		.value("VICTORY_SCORE_CULTURE", VICTORY_SCORE_CULTURE)
		.value("VICTORY_SCORE_MONUMENTAL_CITIES", VICTORY_SCORE_MONUMENTAL_CITIES)
		.value("VICTORY_SCORE_POWER", VICTORY_SCORE_POWER)
		.value("VICTORY_SCORE_RELIGION", VICTORY_SCORE_RELIGION)
		.value("VICTORY_SCORE_STARSHIP", VICTORY_SCORE_STARSHIP)
		.value("NUM_VICTORY_SCORE_PARTS", NUM_VICTORY_SCORE_PARTS)
		;

	python::enum_<VictoryMeasureKind>("VictoryMeasureKind")
		.value("VICTORY_MEASURE_SCORE", VICTORY_MEASURE_SCORE)
		.value("VICTORY_MEASURE_POPULATION", VICTORY_MEASURE_POPULATION)
		.value("VICTORY_MEASURE_LAND", VICTORY_MEASURE_LAND)
		.value("VICTORY_MEASURE_RELIGION", VICTORY_MEASURE_RELIGION)
		.value("VICTORY_MEASURE_CULTURE", VICTORY_MEASURE_CULTURE)
		.value("VICTORY_MEASURE_BUILDINGS", VICTORY_MEASURE_BUILDINGS)
		.value("VICTORY_MEASURE_PROJECTS", VICTORY_MEASURE_PROJECTS)
		.value("NUM_VICTORY_MEASURES", NUM_VICTORY_MEASURES)
		;

	python::enum_<CityWellbeingNetRead>("CityWellbeingNetRead")
		.value("WELLBEING_NET_HAPPINESS", WELLBEING_NET_HAPPINESS)
		.value("WELLBEING_NET_HEALTH", WELLBEING_NET_HEALTH)
		.value("WELLBEING_NET_ANGRY_POPULATION", WELLBEING_NET_ANGRY_POPULATION)
		.value("WELLBEING_NET_FOOD_LOST", WELLBEING_NET_FOOD_LOST)
		.value("NUM_CITY_WELLBEING_NET_READS", NUM_CITY_WELLBEING_NET_READS)
	;

	python::enum_<CityTradeRead>("CityTradeRead")
		.value("TRADE_READ_YIELD", TRADE_READ_YIELD)
		.value("TRADE_READ_DOMESTIC_YIELD", TRADE_READ_DOMESTIC_YIELD)
		.value("TRADE_READ_DOMESTIC_ROUTES", TRADE_READ_DOMESTIC_ROUTES)
		.value("TRADE_READ_FOREIGN_YIELD", TRADE_READ_FOREIGN_YIELD)
		.value("TRADE_READ_FOREIGN_ROUTES", TRADE_READ_FOREIGN_ROUTES)
		.value("TRADE_READ_ROUTES", TRADE_READ_ROUTES)
		.value("NUM_CITY_TRADE_READS", NUM_CITY_TRADE_READS)
	;

	python::enum_<CityCultureRead>("CityCultureRead")
		.value("CULTURE_READ_OWNER_AMOUNT", CULTURE_READ_OWNER_AMOUNT)
		.value("CULTURE_READ_THRESHOLD", CULTURE_READ_THRESHOLD)
		.value("CULTURE_READ_LEVEL", CULTURE_READ_LEVEL)
		.value("CULTURE_READ_TURNS_LEFT", CULTURE_READ_TURNS_LEFT)
		.value("NUM_CITY_CULTURE_READS", NUM_CITY_CULTURE_READS)
	;

	python::enum_<CityHurryQuote>("CityHurryQuote")
		.value("HURRY_QUOTE_ALLOWED", HURRY_QUOTE_ALLOWED)
		.value("HURRY_QUOTE_POPULATION_COST", HURRY_QUOTE_POPULATION_COST)
		.value("HURRY_QUOTE_PRODUCTION_GAINED", HURRY_QUOTE_PRODUCTION_GAINED)
		.value("HURRY_QUOTE_GOLD_COST", HURRY_QUOTE_GOLD_COST)
		.value("HURRY_QUOTE_ANGER_TURNS", HURRY_QUOTE_ANGER_TURNS)
		.value("NUM_CITY_HURRY_QUOTES", NUM_CITY_HURRY_QUOTES)
	;

	python::enum_<WidgetTypes>("WidgetTypes")
		.value("WIDGET_PLOT_LIST", WIDGET_PLOT_LIST)
		.value("WIDGET_PLOT_LIST_SHIFT", WIDGET_PLOT_LIST_SHIFT)
		.value("WIDGET_CITY_SCROLL", WIDGET_CITY_SCROLL)
		.value("WIDGET_LIBERATE_CITY", WIDGET_LIBERATE_CITY)
		.value("WIDGET_CITY_NAME", WIDGET_CITY_NAME)
		.value("WIDGET_UNIT_NAME", WIDGET_UNIT_NAME)
		.value("WIDGET_CREATE_GROUP", WIDGET_CREATE_GROUP)
		.value("WIDGET_DELETE_GROUP", WIDGET_DELETE_GROUP)
		.value("WIDGET_TRAIN", WIDGET_TRAIN)
		.value("WIDGET_CONSTRUCT", WIDGET_CONSTRUCT)
		.value("WIDGET_CREATE", WIDGET_CREATE)
		.value("WIDGET_MAINTAIN", WIDGET_MAINTAIN)
		.value("WIDGET_HURRY", WIDGET_HURRY)
		.value("WIDGET_MENU_ICON", WIDGET_MENU_ICON)
		.value("WIDGET_CONSCRIPT", WIDGET_CONSCRIPT)
		.value("WIDGET_ACTION", WIDGET_ACTION)
		.value("WIDGET_DISABLED_CITIZEN", WIDGET_DISABLED_CITIZEN)
		.value("WIDGET_CITIZEN", WIDGET_CITIZEN)
		.value("WIDGET_FREE_CITIZEN", WIDGET_FREE_CITIZEN)
		.value("WIDGET_ANGRY_CITIZEN", WIDGET_ANGRY_CITIZEN)
		.value("WIDGET_CHANGE_SPECIALIST", WIDGET_CHANGE_SPECIALIST)
		.value("WIDGET_RESEARCH", WIDGET_RESEARCH)
		.value("WIDGET_TECH_TREE", WIDGET_TECH_TREE)
		.value("WIDGET_CHANGE_PERCENT", WIDGET_CHANGE_PERCENT)
		.value("WIDGET_CITY_TAB", WIDGET_CITY_TAB)
		.value("WIDGET_CONTACT_CIV", WIDGET_CONTACT_CIV)
		.value("WIDGET_SCORE_BREAKDOWN", WIDGET_SCORE_BREAKDOWN)
		.value("WIDGET_ZOOM_CITY", WIDGET_ZOOM_CITY)
		.value("WIDGET_END_TURN", WIDGET_END_TURN)
		.value("WIDGET_LAUNCH_VICTORY", WIDGET_LAUNCH_VICTORY)
		.value("WIDGET_CONVERT", WIDGET_CONVERT)
		.value("WIDGET_AUTOMATE_CITIZENS", WIDGET_AUTOMATE_CITIZENS)
		.value("WIDGET_UNUSED_32", WIDGET_UNUSED_32)
		.value("WIDGET_EMPHASIZE", WIDGET_EMPHASIZE)
		.value("WIDGET_DIPLOMACY_RESPONSE", WIDGET_DIPLOMACY_RESPONSE)
		.value("WIDGET_GENERAL", WIDGET_GENERAL)
		.value("WIDGET_FILE_LISTBOX", WIDGET_FILE_LISTBOX)
		.value("WIDGET_FILE_EDITBOX", WIDGET_FILE_EDITBOX)
		.value("WIDGET_WB_UNITNAME_EDITBOX", WIDGET_WB_UNITNAME_EDITBOX)
		.value("WIDGET_WB_CITYNAME_EDITBOX", WIDGET_WB_CITYNAME_EDITBOX)
		.value("WIDGET_WB_SAVE_BUTTON", WIDGET_WB_SAVE_BUTTON)
		.value("WIDGET_WB_LOAD_BUTTON", WIDGET_WB_LOAD_BUTTON)
		.value("WIDGET_WB_ALL_PLOTS_BUTTON", WIDGET_WB_ALL_PLOTS_BUTTON)
		.value("WIDGET_WB_LANDMARK_BUTTON", WIDGET_WB_LANDMARK_BUTTON)
		.value("WIDGET_WB_ERASE_BUTTON", WIDGET_WB_ERASE_BUTTON)
		.value("WIDGET_WB_EXIT_BUTTON", WIDGET_WB_EXIT_BUTTON)
		.value("WIDGET_WB_UNIT_EDIT_BUTTON", WIDGET_WB_UNIT_EDIT_BUTTON)
		.value("WIDGET_WB_CITY_EDIT_BUTTON", WIDGET_WB_CITY_EDIT_BUTTON)
		.value("WIDGET_WB_NORMAL_PLAYER_TAB_MODE_BUTTON", WIDGET_WB_NORMAL_PLAYER_TAB_MODE_BUTTON)
		.value("WIDGET_WB_NORMAL_MAP_TAB_MODE_BUTTON", WIDGET_WB_NORMAL_MAP_TAB_MODE_BUTTON)
		.value("WIDGET_WB_REVEAL_TAB_MODE_BUTTON", WIDGET_WB_REVEAL_TAB_MODE_BUTTON)
		.value("WIDGET_WB_DIPLOMACY_MODE_BUTTON", WIDGET_WB_DIPLOMACY_MODE_BUTTON)
		.value("WIDGET_WB_REVEAL_ALL_BUTTON", WIDGET_WB_REVEAL_ALL_BUTTON)
		.value("WIDGET_WB_UNREVEAL_ALL_BUTTON", WIDGET_WB_UNREVEAL_ALL_BUTTON)
		.value("WIDGET_WB_REGENERATE_MAP", WIDGET_WB_REGENERATE_MAP)
		.value("WIDGET_TRADE_ITEM", WIDGET_TRADE_ITEM)
		.value("WIDGET_UNIT_MODEL", WIDGET_UNIT_MODEL)
		.value("WIDGET_UNUSED_57", WIDGET_UNUSED_57)
		.value("WIDGET_POPUP_QUEUE", WIDGET_POPUP_QUEUE)
		.value("WIDGET_PYTHON", WIDGET_PYTHON)
		.value("WIDGET_HELP_MAINTENANCE", WIDGET_HELP_MAINTENANCE)
		.value("WIDGET_HELP_RELIGION", WIDGET_HELP_RELIGION)
		.value("WIDGET_HELP_RELIGION_CITY", WIDGET_HELP_RELIGION_CITY)
		.value("WIDGET_HELP_CORPORATION_CITY", WIDGET_HELP_CORPORATION_CITY)
		.value("WIDGET_HELP_NATIONALITY", WIDGET_HELP_NATIONALITY)
		.value("WIDGET_UNUSED_65", WIDGET_UNUSED_65)
		.value("WIDGET_HELP_HEALTH", WIDGET_HELP_HEALTH)
		.value("WIDGET_HELP_HAPPINESS", WIDGET_HELP_HAPPINESS)
		.value("WIDGET_HELP_POPULATION", WIDGET_HELP_POPULATION)
		.value("WIDGET_HELP_PRODUCTION", WIDGET_HELP_PRODUCTION)
		.value("WIDGET_HELP_CULTURE", WIDGET_HELP_CULTURE)
		.value("WIDGET_HELP_GREAT_PEOPLE", WIDGET_HELP_GREAT_PEOPLE)
		.value("WIDGET_HELP_GREAT_GENERAL", WIDGET_HELP_GREAT_GENERAL)
		.value("WIDGET_HELP_SELECTED", WIDGET_HELP_SELECTED)
		.value("WIDGET_HELP_BUILDING", WIDGET_HELP_BUILDING)
		.value("WIDGET_HELP_TRADE_ROUTE_CITY", WIDGET_HELP_TRADE_ROUTE_CITY)
		.value("WIDGET_HELP_ESPIONAGE_COST", WIDGET_HELP_ESPIONAGE_COST)
		.value("WIDGET_HELP_TECH_ENTRY", WIDGET_HELP_TECH_ENTRY)
		.value("WIDGET_HELP_TECH_PREPREQ", WIDGET_HELP_TECH_PREPREQ)
		.value("WIDGET_HELP_OBSOLETE", WIDGET_HELP_OBSOLETE)
		.value("WIDGET_HELP_OBSOLETE_BONUS", WIDGET_HELP_OBSOLETE_BONUS)
		.value("WIDGET_HELP_OBSOLETE_BUILDING_GROUP", WIDGET_HELP_OBSOLETE_BUILDING_GROUP)
		.value("WIDGET_HELP_MOVE_BONUS", WIDGET_HELP_MOVE_BONUS)
		.value("WIDGET_HELP_FREE_UNIT", WIDGET_HELP_FREE_UNIT)
		.value("WIDGET_HELP_FEATURE_PRODUCTION", WIDGET_HELP_FEATURE_PRODUCTION)
		.value("WIDGET_HELP_WORKER_RATE", WIDGET_HELP_WORKER_RATE)
		.value("WIDGET_HELP_TRADE_ROUTES", WIDGET_HELP_TRADE_ROUTES)
		.value("WIDGET_HELP_HEALTH_RATE", WIDGET_HELP_HEALTH_RATE)
		.value("WIDGET_HELP_HAPPINESS_RATE", WIDGET_HELP_HAPPINESS_RATE)
		.value("WIDGET_HELP_FREE_TECH", WIDGET_HELP_FREE_TECH)
		.value("WIDGET_HELP_MAP_CENTER", WIDGET_HELP_MAP_CENTER)
		.value("WIDGET_HELP_MAP_REVEAL", WIDGET_HELP_MAP_REVEAL)
		.value("WIDGET_HELP_MAP_TRADE", WIDGET_HELP_MAP_TRADE)
		.value("WIDGET_HELP_TECH_TRADE", WIDGET_HELP_TECH_TRADE)
		.value("WIDGET_HELP_GOLD_TRADE", WIDGET_HELP_GOLD_TRADE)
		.value("WIDGET_HELP_OPEN_BORDERS", WIDGET_HELP_OPEN_BORDERS)
		.value("WIDGET_HELP_DEFENSIVE_PACT", WIDGET_HELP_DEFENSIVE_PACT)
		.value("WIDGET_HELP_PERMANENT_ALLIANCE", WIDGET_HELP_PERMANENT_ALLIANCE)
		.value("WIDGET_HELP_VASSAL_STATE", WIDGET_HELP_VASSAL_STATE)
		.value("WIDGET_HELP_BUILD_BRIDGE", WIDGET_HELP_BUILD_BRIDGE)
		.value("WIDGET_HELP_IRRIGATION", WIDGET_HELP_IRRIGATION)
		.value("WIDGET_HELP_IGNORE_IRRIGATION", WIDGET_HELP_IGNORE_IRRIGATION)
		.value("WIDGET_HELP_WATER_WORK", WIDGET_HELP_WATER_WORK)
		.value("WIDGET_HELP_IMPROVEMENT", WIDGET_HELP_IMPROVEMENT)
		.value("WIDGET_HELP_DOMAIN_EXTRA_MOVES", WIDGET_HELP_DOMAIN_EXTRA_MOVES)
		.value("WIDGET_HELP_ADJUST", WIDGET_HELP_ADJUST)
		.value("WIDGET_HELP_TERRAIN_TRADE", WIDGET_HELP_TERRAIN_TRADE)
		.value("WIDGET_HELP_BUILDING_GROUP", WIDGET_HELP_BUILDING_GROUP)
		.value("WIDGET_HELP_YIELD_CHANGE", WIDGET_HELP_YIELD_CHANGE)
		.value("WIDGET_HELP_BONUS_REVEAL", WIDGET_HELP_BONUS_REVEAL)
		.value("WIDGET_HELP_CIVIC_REVEAL", WIDGET_HELP_CIVIC_REVEAL)
		.value("WIDGET_HELP_PROCESS_INFO", WIDGET_HELP_PROCESS_INFO)
		.value("WIDGET_HELP_FOUND_RELIGION", WIDGET_HELP_FOUND_RELIGION)
		.value("WIDGET_HELP_FOUND_CORPORATION", WIDGET_HELP_FOUND_CORPORATION)
		.value("WIDGET_HELP_FINANCE_NUM_UNITS", WIDGET_HELP_FINANCE_NUM_UNITS)
		.value("WIDGET_HELP_IMPROVEMENT_ACTUAL", WIDGET_HELP_IMPROVEMENT_ACTUAL)
		.value("WIDGET_HELP_FINANCE_AWAY_SUPPLY", WIDGET_HELP_FINANCE_AWAY_SUPPLY)
		.value("WIDGET_HELP_FINANCE_CITY_MAINT", WIDGET_HELP_FINANCE_CITY_MAINT)
		.value("WIDGET_HELP_FINANCE_CIVIC_UPKEEP", WIDGET_HELP_FINANCE_CIVIC_UPKEEP)
		.value("WIDGET_HELP_FINANCE_FOREIGN_INCOME", WIDGET_HELP_FINANCE_FOREIGN_INCOME)
		.value("WIDGET_HELP_FINANCE_INFLATED_COSTS", WIDGET_HELP_FINANCE_INFLATED_COSTS)
		.value("WIDGET_HELP_FINANCE_GROSS_INCOME", WIDGET_HELP_FINANCE_GROSS_INCOME)
		.value("WIDGET_HELP_FINANCE_NET_GOLD", WIDGET_HELP_FINANCE_NET_GOLD)
		.value("WIDGET_HELP_FINANCE_GOLD_RESERVE", WIDGET_HELP_FINANCE_GOLD_RESERVE)
		.value("WIDGET_HELP_PROMOTION", WIDGET_HELP_PROMOTION)
		.value("WIDGET_CHOOSE_EVENT", WIDGET_CHOOSE_EVENT)
		.value("WIDGET_PEDIA_JUMP_TO_TECH", WIDGET_PEDIA_JUMP_TO_TECH)
		.value("WIDGET_PEDIA_JUMP_TO_UNIT", WIDGET_PEDIA_JUMP_TO_UNIT)
		.value("WIDGET_PEDIA_JUMP_TO_BUILDING", WIDGET_PEDIA_JUMP_TO_BUILDING)
		.value("WIDGET_PEDIA_JUMP_TO_REQUIRED_TECH", WIDGET_PEDIA_JUMP_TO_REQUIRED_TECH)
		.value("WIDGET_PEDIA_JUMP_TO_DERIVED_TECH", WIDGET_PEDIA_JUMP_TO_DERIVED_TECH)
		.value("WIDGET_PEDIA_BACK", WIDGET_PEDIA_BACK)
		.value("WIDGET_PEDIA_FORWARD", WIDGET_PEDIA_FORWARD)
		.value("WIDGET_PEDIA_JUMP_TO_BONUS", WIDGET_PEDIA_JUMP_TO_BONUS)
		.value("WIDGET_PEDIA_MAIN", WIDGET_PEDIA_MAIN)
		.value("WIDGET_PEDIA_JUMP_TO_PROMOTION", WIDGET_PEDIA_JUMP_TO_PROMOTION)
		.value("WIDGET_UNUSED_111", WIDGET_UNUSED_111)
		.value("WIDGET_PEDIA_JUMP_TO_IMPROVEMENT", WIDGET_PEDIA_JUMP_TO_IMPROVEMENT)
		.value("WIDGET_PEDIA_JUMP_TO_CIVIC", WIDGET_PEDIA_JUMP_TO_CIVIC)
		.value("WIDGET_PEDIA_JUMP_TO_CIV", WIDGET_PEDIA_JUMP_TO_CIV)
		.value("WIDGET_PEDIA_JUMP_TO_LEADER", WIDGET_PEDIA_JUMP_TO_LEADER)
		.value("WIDGET_PEDIA_JUMP_TO_SPECIALIST", WIDGET_PEDIA_JUMP_TO_SPECIALIST)
		.value("WIDGET_PEDIA_JUMP_TO_PROJECT", WIDGET_PEDIA_JUMP_TO_PROJECT)
		.value("WIDGET_PEDIA_JUMP_TO_TERRAIN", WIDGET_PEDIA_JUMP_TO_TERRAIN)
		.value("WIDGET_PEDIA_JUMP_TO_FEATURE", WIDGET_PEDIA_JUMP_TO_FEATURE)
		.value("WIDGET_TURN_EVENT", WIDGET_TURN_EVENT)
		.value("WIDGET_FOREIGN_ADVISOR", WIDGET_FOREIGN_ADVISOR)
		.value("WIDGET_HELP_BUILDUP", WIDGET_HELP_BUILDUP)
		.value("WIDGET_PEDIA_DESCRIPTION", WIDGET_PEDIA_DESCRIPTION)
		.value("WIDGET_PEDIA_DESCRIPTION_NO_HELP", WIDGET_PEDIA_DESCRIPTION_NO_HELP)
		.value("WIDGET_DEAL_KILL", WIDGET_DEAL_KILL)
		.value("WIDGET_MINIMAP_HIGHLIGHT", WIDGET_MINIMAP_HIGHLIGHT)
		.value("WIDGET_PEDIA_JUMP_TO_ROUTE", WIDGET_PEDIA_JUMP_TO_ROUTE)
		.value("WIDGET_LEADERHEAD", WIDGET_LEADERHEAD)
		.value("WIDGET_LEADER_LINE", WIDGET_LEADER_LINE)
		.value("WIDGET_COMMERCE_MOD_HELP", WIDGET_COMMERCE_MOD_HELP)
		.value("WIDGET_CLOSE_SCREEN", WIDGET_CLOSE_SCREEN)
		.value("WIDGET_PEDIA_JUMP_TO_RELIGION", WIDGET_PEDIA_JUMP_TO_RELIGION)
		.value("WIDGET_PEDIA_JUMP_TO_CORPORATION", WIDGET_PEDIA_JUMP_TO_CORPORATION)
		.value("WIDGET_GLOBELAYER", WIDGET_GLOBELAYER)
		.value("WIDGET_GLOBELAYER_OPTION", WIDGET_GLOBELAYER_OPTION)
		.value("WIDGET_GLOBELAYER_TOGGLE", WIDGET_GLOBELAYER_TOGGLE)
		.value("WIDGET_SET_PERCENT", WIDGET_SET_PERCENT)
		.value("WIDGET_HELP_FINANCE_DOMESTIC_TRADE", WIDGET_HELP_FINANCE_DOMESTIC_TRADE)
		.value("WIDGET_HELP_FINANCE_FOREIGN_TRADE", WIDGET_HELP_FINANCE_FOREIGN_TRADE)
		.value("WIDGET_HELP_FINANCE_SPECIALISTS", WIDGET_HELP_FINANCE_SPECIALISTS)
		.value("WIDGET_PEDIA_JUMP_TO_BONUS_TRADE", WIDGET_PEDIA_JUMP_TO_BONUS_TRADE)
		.value("WIDGET_PEDIA_JUMP_TO_TECH_TRADE", WIDGET_PEDIA_JUMP_TO_TECH_TRADE)
		.value("WIDGET_TRADE_ROUTES", WIDGET_TRADE_ROUTES)
		.value("WIDGET_FOOD_MOD_HELP", WIDGET_FOOD_MOD_HELP)
		.value("WIDGET_LEADERHEAD_RELATIONS", WIDGET_LEADERHEAD_RELATIONS)
		.value("WIDGET_HELP_EMPLOYMENT", WIDGET_HELP_EMPLOYMENT)
		.value("WIDGET_HELP_IMPROVEMENT_CAN_UPGRADE", WIDGET_HELP_IMPROVEMENT_CAN_UPGRADE)
		.value("WIDGET_BUILDING_FILTER", WIDGET_BUILDING_FILTER)
		.value("WIDGET_BUILDING_GROUPING", WIDGET_BUILDING_GROUPING)
		.value("WIDGET_BUILDING_SORT", WIDGET_BUILDING_SORT)
		.value("WIDGET_UNIT_FILTER", WIDGET_UNIT_FILTER)
		.value("WIDGET_UNIT_GROUPING", WIDGET_UNIT_GROUPING)
		.value("WIDGET_UNIT_SORT", WIDGET_UNIT_SORT)
		.value("WIDGET_PROPERTY", WIDGET_PROPERTY)
		.value("WIDGET_BUILD_LIST_TRAIN", WIDGET_BUILD_LIST_TRAIN)
		.value("WIDGET_BUILD_LIST_CONSTRUCT", WIDGET_BUILD_LIST_CONSTRUCT)
		.value("WIDGET_BUILD_LIST_CREATE", WIDGET_BUILD_LIST_CREATE)
		.value("WIDGET_BUILD_LIST_QUEUE", WIDGET_BUILD_LIST_QUEUE)
		.value("WIDGET_BUILD_LIST", WIDGET_BUILD_LIST)
		.value("WIDGET_BUILD_LIST_LIST", WIDGET_BUILD_LIST_LIST)
		.value("WIDGET_HELP_TRAIT", WIDGET_HELP_TRAIT)
		.value("WIDGET_PEDIA_JUMP_TO_TRAIT", WIDGET_PEDIA_JUMP_TO_TRAIT)
		.value("WIDGET_PEDIA_JUMP_TO_HERITAGE", WIDGET_PEDIA_JUMP_TO_HERITAGE)
		.value("WIDGET_CITY_GOTO", WIDGET_CITY_GOTO)

		.value("NUM_WIDGET_TYPES", NUM_WIDGET_TYPES)
	;

	python::enum_<ButtonPopupTypes>("ButtonPopupTypes")
		.value("BUTTONPOPUP_TEXT", BUTTONPOPUP_TEXT)
		.value("BUTTONPOPUP_MAIN_MENU", BUTTONPOPUP_MAIN_MENU)
		.value("BUTTONPOPUP_CONFIRM_MENU", BUTTONPOPUP_CONFIRM_MENU)
		.value("BUTTONPOPUP_DECLAREWARMOVE", BUTTONPOPUP_DECLAREWARMOVE)
		.value("BUTTONPOPUP_CONFIRMCOMMAND", BUTTONPOPUP_CONFIRMCOMMAND)
		.value("BUTTONPOPUP_LOADUNIT", BUTTONPOPUP_LOADUNIT)
		.value("BUTTONPOPUP_LEADUNIT", BUTTONPOPUP_LEADUNIT)
		.value("BUTTONPOPUP_DOESPIONAGE", BUTTONPOPUP_DOESPIONAGE)
		.value("BUTTONPOPUP_DOESPIONAGE_TARGET", BUTTONPOPUP_DOESPIONAGE_TARGET)
		.value("BUTTONPOPUP_CHOOSETECH", BUTTONPOPUP_CHOOSETECH)
		.value("BUTTONPOPUP_RAZECITY", BUTTONPOPUP_RAZECITY)
		.value("BUTTONPOPUP_DISBANDCITY", BUTTONPOPUP_DISBANDCITY)
		.value("BUTTONPOPUP_CHOOSEPRODUCTION", BUTTONPOPUP_CHOOSEPRODUCTION)
		.value("BUTTONPOPUP_CHANGECIVIC", BUTTONPOPUP_CHANGECIVIC)
		.value("BUTTONPOPUP_CHANGERELIGION", BUTTONPOPUP_CHANGERELIGION)
		.value("BUTTONPOPUP_CHOOSEELECTION", BUTTONPOPUP_CHOOSEELECTION)
		.value("BUTTONPOPUP_DIPLOVOTE", BUTTONPOPUP_DIPLOVOTE)
		.value("BUTTONPOPUP_ALARM", BUTTONPOPUP_ALARM)
		.value("BUTTONPOPUP_DEAL_CANCELED", BUTTONPOPUP_DEAL_CANCELED)
		.value("BUTTONPOPUP_PYTHON", BUTTONPOPUP_PYTHON)
		.value("BUTTONPOPUP_PYTHON_SCREEN", BUTTONPOPUP_PYTHON_SCREEN)
		.value("BUTTONPOPUP_DETAILS", BUTTONPOPUP_DETAILS)
		.value("BUTTONPOPUP_ADMIN", BUTTONPOPUP_ADMIN)
		.value("BUTTONPOPUP_ADMIN_PASSWORD", BUTTONPOPUP_ADMIN_PASSWORD)
		.value("BUTTONPOPUP_EXTENDED_GAME", BUTTONPOPUP_EXTENDED_GAME)
		.value("BUTTONPOPUP_DIPLOMACY", BUTTONPOPUP_DIPLOMACY)
		.value("BUTTONPOPUP_ADDBUDDY", BUTTONPOPUP_ADDBUDDY)
		.value("BUTTONPOPUP_FORCED_DISCONNECT", BUTTONPOPUP_FORCED_DISCONNECT)
		.value("BUTTONPOPUP_PITBOSS_DISCONNECT", BUTTONPOPUP_PITBOSS_DISCONNECT)
		.value("BUTTONPOPUP_KICKED", BUTTONPOPUP_PITBOSS_DISCONNECT)
		.value("BUTTONPOPUP_VASSAL_DEMAND_TRIBUTE", BUTTONPOPUP_VASSAL_DEMAND_TRIBUTE)
		.value("BUTTONPOPUP_VASSAL_GRANT_TRIBUTE", BUTTONPOPUP_VASSAL_GRANT_TRIBUTE)
		.value("BUTTONPOPUP_EVENT", BUTTONPOPUP_EVENT)
		.value("BUTTONPOPUP_FREE_COLONY", BUTTONPOPUP_FREE_COLONY)
		.value("BUTTONPOPUP_LAUNCH", BUTTONPOPUP_LAUNCH)
		.value("BUTTONPOPUP_FOUND_RELIGION", BUTTONPOPUP_FOUND_RELIGION)

		.value("NUM_BUTTONPOPUP_TYPES", NUM_BUTTONPOPUP_TYPES)
	;

	python::enum_<ClimateTypes>("ClimateTypes").value("NO_CLIMATE", NO_CLIMATE);

	python::enum_<SeaLevelTypes>("SeaLevelTypes").value("NO_SEALEVEL", NO_SEALEVEL);

	python::enum_<CustomMapOptionTypes>("CustomMapOptionTypes").value("NO_CUSTOM_MAPOPTION", NO_CUSTOM_MAPOPTION);

	python::enum_<WorldSizeTypes>("WorldSizeTypes")
		.value("NO_WORLDSIZE", NO_WORLDSIZE)
		.value("WORLDSIZE_DUEL", WORLDSIZE_DUEL)
		.value("WORLDSIZE_TINY", WORLDSIZE_TINY)
		.value("WORLDSIZE_SMALL", WORLDSIZE_SMALL)
		.value("WORLDSIZE_STANDARD", WORLDSIZE_STANDARD)
		.value("WORLDSIZE_LARGE", WORLDSIZE_LARGE)
		.value("WORLDSIZE_HUGE", WORLDSIZE_HUGE)
		.value("NUM_WORLDSIZE_TYPES", NUM_WORLDSIZE_TYPES)
	;

	python::enum_<TerrainTypes>("TerrainTypes").value("NO_TERRAIN", NO_TERRAIN);

	python::enum_<PlotTypes>("PlotTypes")
		.value("NO_PLOT", NO_PLOT)
		.value("PLOT_PEAK", PLOT_PEAK)
		.value("PLOT_HILLS", PLOT_HILLS)
		.value("PLOT_LAND", PLOT_LAND)
		.value("PLOT_OCEAN", PLOT_OCEAN)
		.value("NUM_PLOT_TYPES", NUM_PLOT_TYPES)
	;

	python::enum_<YieldTypes>("YieldTypes")
		.value("NO_YIELD", NO_YIELD)
		.value("YIELD_FOOD", YIELD_FOOD)
		.value("YIELD_PRODUCTION", YIELD_PRODUCTION)
		.value("YIELD_COMMERCE", YIELD_COMMERCE)
		.value("NUM_YIELD_TYPES", NUM_YIELD_TYPES)
	;

	python::enum_<CommerceTypes>("CommerceTypes")
		.value("COMMERCE_GOLD", COMMERCE_GOLD)
		.value("COMMERCE_RESEARCH", COMMERCE_RESEARCH)
		.value("COMMERCE_CULTURE", COMMERCE_CULTURE)
		.value("COMMERCE_ESPIONAGE", COMMERCE_ESPIONAGE)
		.value("NUM_COMMERCE_TYPES", NUM_COMMERCE_TYPES)
	;

	python::enum_<AdvisorTypes>("AdvisorTypes").value("NO_ADVISOR", NO_ADVISOR);

	python::enum_<FlavorTypes>("FlavorTypes").value("NO_FLAVOR", NO_FLAVOR);

	python::enum_<EmphasizeTypes>("EmphasizeTypes").value("NO_EMPHASIZE", NO_EMPHASIZE);

	python::enum_<GameOptionTypes>("GameOptionTypes")
		.value("NO_GAMEOPTION", NO_GAMEOPTION)
		.value("GAMEOPTION_CORE_CUSTOM_START", GAMEOPTION_CORE_CUSTOM_START)
		.value("GAMEOPTION_COMBAT_NEW_RANDOM_SEED", GAMEOPTION_COMBAT_NEW_RANDOM_SEED)
		.value("GAMEOPTION_NO_WORLDBUILDER", GAMEOPTION_NO_WORLDBUILDER)
		.value("GAMEOPTION_MAP_NO_GOODY_HUTS", GAMEOPTION_MAP_NO_GOODY_HUTS)
		.value("GAMEOPTION_NO_FUTURE", GAMEOPTION_NO_FUTURE)
		.value("GAMEOPTION_EXP_COMPLETE_KILLS", GAMEOPTION_EXP_COMPLETE_KILLS)
		.value("GAMEOPTION_NO_EVENTS", GAMEOPTION_NO_EVENTS)
		.value("GAMEOPTION_LEADER_UNRESTRICTED", GAMEOPTION_LEADER_UNRESTRICTED)
		.value("GAMEOPTION_ENABLE_UNITED_NATIONS", GAMEOPTION_ENABLE_UNITED_NATIONS)
		.value("GAMEOPTION_ADVANCED_DIPLOMACY", GAMEOPTION_ADVANCED_DIPLOMACY)
		.value("GAMEOPTION_ADVANCED_REALISTIC_CORPORATIONS", GAMEOPTION_ADVANCED_REALISTIC_CORPORATIONS)
		.value("GAMEOPTION_ADVANCED_ESPIONAGE", GAMEOPTION_ADVANCED_ESPIONAGE)
		.value("GAMEOPTION_NO_CITY_RAZING", GAMEOPTION_NO_CITY_RAZING)
		.value("GAMEOPTION_CULTURE_NO_CITY_FLIPPING", GAMEOPTION_CULTURE_NO_CITY_FLIPPING)
		.value("GAMEOPTION_CULTURE_FLIPPING_AFTER_CONQUEST", GAMEOPTION_CULTURE_FLIPPING_AFTER_CONQUEST)
		.value("GAMEOPTION_CULTURE_REALISTIC_SPREAD", GAMEOPTION_CULTURE_REALISTIC_SPREAD)
		.value("GAMEOPTION_CULTURE_1_CITY_TILE_FOUNDING", GAMEOPTION_CULTURE_1_CITY_TILE_FOUNDING)
		.value("GAMEOPTION_CULTURE_MIN_CITY_BORDER", GAMEOPTION_CULTURE_MIN_CITY_BORDER)
		.value("GAMEOPTION_EXP_LARGER_CITIES", GAMEOPTION_EXP_LARGER_CITIES)
		.value("GAMEOPTION_EXP_OVEREXPANSION_PENALTIES", GAMEOPTION_EXP_OVEREXPANSION_PENALTIES)
		.value("GAMEOPTION_NO_WONDER_LIMIT", GAMEOPTION_NO_WONDER_LIMIT)
		.value("GAMEOPTION_NO_NATIONAL_UNIT_LIMIT", GAMEOPTION_NO_NATIONAL_UNIT_LIMIT)
		.value("GAMEOPTION_EXP_MAXIMUM_POPULATION", GAMEOPTION_EXP_MAXIMUM_POPULATION)
		.value("GAMEOPTION_MAP_MORE_RIVERS", GAMEOPTION_MAP_MORE_RIVERS)
		.value("GAMEOPTION_MAP_MORE_RESOURCES", GAMEOPTION_MAP_MORE_RESOURCES)
		.value("GAMEOPTION_MAP_PERSONALIZED", GAMEOPTION_MAP_PERSONALIZED)
		.value("GAMEOPTION_BARBARIAN_NONE", GAMEOPTION_BARBARIAN_NONE)
		.value("GAMEOPTION_BARBARIAN_RAGING", GAMEOPTION_BARBARIAN_RAGING)
		.value("GAMEOPTION_BARBARIAN_WORLD", GAMEOPTION_BARBARIAN_WORLD)
		.value("GAMEOPTION_BARBARIAN_CIV", GAMEOPTION_BARBARIAN_CIV)
		.value("GAMEOPTION_BARBARIAN_ALWAYS_RAZE", GAMEOPTION_BARBARIAN_ALWAYS_RAZE)
		.value("GAMEOPTION_BARBARIAN_NEANDERTHAL_CITIES", GAMEOPTION_BARBARIAN_NEANDERTHAL_CITIES)
		.value("GAMEOPTION_ANIMAL_TELEPORT_AWARDS", GAMEOPTION_ANIMAL_TELEPORT_AWARDS)
		.value("GAMEOPTION_ANIMAL_PEACE_AMONG_NPCS", GAMEOPTION_ANIMAL_PEACE_AMONG_NPCS)
		.value("GAMEOPTION_ANIMAL_STAY_OUT", GAMEOPTION_ANIMAL_STAY_OUT)
		.value("GAMEOPTION_ANIMAL_RECKLESS", GAMEOPTION_ANIMAL_RECKLESS)
		.value("GAMEOPTION_ANIMAL_DANGEROUS", GAMEOPTION_ANIMAL_DANGEROUS)
		.value("GAMEOPTION_RELIGION_PICK", GAMEOPTION_RELIGION_PICK)
		.value("GAMEOPTION_RELIGION_LIMITED", GAMEOPTION_RELIGION_LIMITED)
		.value("GAMEOPTION_RELIGION_INQUISITIONS", GAMEOPTION_RELIGION_INQUISITIONS)
		.value("GAMEOPTION_RELIGION_DIVINE_PROPHETS", GAMEOPTION_RELIGION_DIVINE_PROPHETS)
		.value("GAMEOPTION_RELIGION_DISABLING", GAMEOPTION_RELIGION_DISABLING)
		.value("GAMEOPTION_AI_RANDOM_PERSONALITIES", GAMEOPTION_AI_RANDOM_PERSONALITIES)
		.value("GAMEOPTION_ENABLE_PERMANENT_ALLIANCES", GAMEOPTION_ENABLE_PERMANENT_ALLIANCES)
		.value("GAMEOPTION_UNSUPPORTED_START_AS_MINORS", GAMEOPTION_UNSUPPORTED_START_AS_MINORS)
		.value("GAMEOPTION_MAP_CULTURALLY_LINKED_STARTS", GAMEOPTION_MAP_CULTURALLY_LINKED_STARTS)
		.value("GAMEOPTION_NO_VASSAL_STATES", GAMEOPTION_NO_VASSAL_STATES)
		.value("GAMEOPTION_UNSUPPORTED_REVOLUTION", GAMEOPTION_UNSUPPORTED_REVOLUTION)
		.value("GAMEOPTION_AI_AGGRESSIVE", GAMEOPTION_AI_AGGRESSIVE)
		.value("GAMEOPTION_AI_RUTHLESS", GAMEOPTION_AI_RUTHLESS)
		.value("GAMEOPTION_NO_TECH_TRADING", GAMEOPTION_NO_TECH_TRADING)
		.value("GAMEOPTION_NO_TECH_BROKERING", GAMEOPTION_NO_TECH_BROKERING)
		.value("GAMEOPTION_TECH_DIFFUSION", GAMEOPTION_TECH_DIFFUSION)
		.value("GAMEOPTION_TECH_WIN_FOR_LOSING", GAMEOPTION_TECH_WIN_FOR_LOSING)
		.value("GAMEOPTION_TECH_CUTTING_EDGE_CUTS", GAMEOPTION_TECH_CUTTING_EDGE_CUTS)
		.value("GAMEOPTION_TECH_NO_HANDICAPS_FOR_HUMANS", GAMEOPTION_TECH_NO_HANDICAPS_FOR_HUMANS)
		.value("GAMEOPTION_TECH_UPSCALED_COSTS", GAMEOPTION_TECH_UPSCALED_COSTS)
		.value("GAMEOPTION_EXP_UPSCALED_BUILDING_AND_UNIT_COSTS", GAMEOPTION_EXP_UPSCALED_BUILDING_AND_UNIT_COSTS)
		.value("GAMEOPTION_LEADER_NO_NEGATIVE_TRAITS", GAMEOPTION_LEADER_NO_NEGATIVE_TRAITS)
		.value("GAMEOPTION_LEADER_PURE_TRAITS", GAMEOPTION_LEADER_PURE_TRAITS)
		.value("GAMEOPTION_LEADER_START_NO_POSITIVE_TRAITS", GAMEOPTION_LEADER_START_NO_POSITIVE_TRAITS)
		.value("GAMEOPTION_LEADER_DEVELOPING", GAMEOPTION_LEADER_DEVELOPING)
		.value("GAMEOPTION_LEADER_COMPLEX_TRAITS", GAMEOPTION_LEADER_COMPLEX_TRAITS)
		.value("GAMEOPTION_COMBAT_VANILLA_ENGINE", GAMEOPTION_COMBAT_VANILLA_ENGINE)
		.value("GAMEOPTION_COMBAT_SIZE_MATTERS", GAMEOPTION_COMBAT_SIZE_MATTERS)
		.value("GAMEOPTION_COMBAT_HIDE_SEEK", GAMEOPTION_COMBAT_HIDE_SEEK)
		.value("GAMEOPTION_COMBAT_WITHOUT_WARNING", GAMEOPTION_COMBAT_WITHOUT_WARNING)
		.value("GAMEOPTION_COMBAT_SURROUND_DESTROY", GAMEOPTION_COMBAT_SURROUND_DESTROY)
		.value("GAMEOPTION_COMBAT_REALISTIC_SIEGE", GAMEOPTION_COMBAT_REALISTIC_SIEGE)
		.value("GAMEOPTION_UNSUPPORTED_ZONE_OF_CONTROL", GAMEOPTION_UNSUPPORTED_ZONE_OF_CONTROL)
		.value("GAMEOPTION_COMBAT_AMNESTY", GAMEOPTION_COMBAT_AMNESTY)
		.value("GAMEOPTION_CULTURE_FIXED_BORDERS", GAMEOPTION_CULTURE_FIXED_BORDERS)
		.value("GAMEOPTION_UNIT_GREAT_COMMANDERS", GAMEOPTION_UNIT_GREAT_COMMANDERS)
		.value("GAMEOPTION_UNIT_GREAT_COMMODORES", GAMEOPTION_UNIT_GREAT_COMMODORES)
		.value("GAMEOPTION_UNIT_INFINITE_XP", GAMEOPTION_UNIT_INFINITE_XP)
		.value("GAMEOPTION_UNIT_XP_FROM_SPECIALISTS", GAMEOPTION_UNIT_XP_FROM_SPECIALISTS)
		.value("GAMEOPTION_UNIT_MORE_XP_TO_LEVEL", GAMEOPTION_UNIT_MORE_XP_TO_LEVEL)
		.value("GAMEOPTION_UNIT_DOWNSIZING_IS_PROFITABLE", GAMEOPTION_UNIT_DOWNSIZING_IS_PROFITABLE)
		.value("GAMEOPTION_ADVANCED_NUKES", GAMEOPTION_ADVANCED_NUKES)
		.value("GAMEOPTION_NO_NUKES", GAMEOPTION_NO_NUKES)
		.value("GAMEOPTION_CHALLENGE_ONE_CITY", GAMEOPTION_CHALLENGE_ONE_CITY)
		.value("GAMEOPTION_CHALLENGE_CUT_LOSERS", GAMEOPTION_CHALLENGE_CUT_LOSERS)
		.value("GAMEOPTION_CHALLENGE_HIGH_TO_LOW", GAMEOPTION_CHALLENGE_HIGH_TO_LOW)
		.value("GAMEOPTION_CHALLENGE_INCREASING_DIFFICULTY", GAMEOPTION_CHALLENGE_INCREASING_DIFFICULTY)
		.value("GAMEOPTION_ADVANCED_ROUTES", GAMEOPTION_ADVANCED_ROUTES)
		.value("GAMEOPTION_EXP_ALWAYS_RAZE_CITIES", GAMEOPTION_EXP_ALWAYS_RAZE_CITIES)
		.value("GAMEOPTION_CULTURE_EQUILIBRIUM", GAMEOPTION_CULTURE_EQUILIBRIUM)
		.value("GAMEOPTION_REALISTIC_BUILDING_COST", GAMEOPTION_REALISTIC_BUILDING_COST)
		.value("GAMEOPTION_AI_BOOST", GAMEOPTION_AI_BOOST)		
	;

	python::enum_<MultiplayerOptionTypes>("MultiplayerOptionTypes")
		.value("NO_MPOPTION", NO_MPOPTION)
		.value("MPOPTION_SIMULTANEOUS_TURNS", MPOPTION_SIMULTANEOUS_TURNS)
		.value("MPOPTION_TAKEOVER_AI", MPOPTION_TAKEOVER_AI)
		.value("MPOPTION_SHUFFLE_TEAMS", MPOPTION_SHUFFLE_TEAMS)
		.value("MPOPTION_ANONYMOUS", MPOPTION_ANONYMOUS)
		.value("MPOPTION_TURN_TIMER", MPOPTION_TURN_TIMER)
		.value("NUM_MPOPTION_TYPES", NUM_MPOPTION_TYPES)
	;

	python::enum_<SpecialOptionTypes>("SpecialOptionTypes")
		.value("NO_SPECIALOPTION", NO_SPECIALOPTION)
		.value("SPECIALOPTION_REPORT_STATS", SPECIALOPTION_REPORT_STATS)
		.value("NUM_SPECIALOPTION_TYPES", NUM_SPECIALOPTION_TYPES)
	;

	python::enum_<PlayerOptionTypes>("PlayerOptionTypes")
		.value("NO_PLAYEROPTION", NO_PLAYEROPTION)
		.value("PLAYEROPTION_ADVISOR_POPUPS", PLAYEROPTION_ADVISOR_POPUPS)
		.value("PLAYEROPTION_ADVISOR_HELP", PLAYEROPTION_ADVISOR_HELP)
		.value("PLAYEROPTION_WAIT_END_TURN", PLAYEROPTION_WAIT_END_TURN)
		.value("PLAYEROPTION_MINIMIZE_POP_UPS", PLAYEROPTION_MINIMIZE_POP_UPS)
		.value("PLAYEROPTION_SHOW_FRIENDLY_MOVES", PLAYEROPTION_SHOW_FRIENDLY_MOVES)
		.value("PLAYEROPTION_SHOW_ENEMY_MOVES", PLAYEROPTION_SHOW_ENEMY_MOVES)
		.value("PLAYEROPTION_QUICK_MOVES", PLAYEROPTION_QUICK_MOVES)
		.value("PLAYEROPTION_QUICK_ATTACK", PLAYEROPTION_QUICK_ATTACK)
		.value("PLAYEROPTION_QUICK_DEFENSE", PLAYEROPTION_QUICK_DEFENSE)
		.value("PLAYEROPTION_STACK_ATTACK", PLAYEROPTION_STACK_ATTACK)
		.value("PLAYEROPTION_AUTO_PROMOTION", PLAYEROPTION_AUTO_PROMOTION)
		.value("PLAYEROPTION_START_AUTOMATED", PLAYEROPTION_START_AUTOMATED)
		.value("PLAYEROPTION_SAFE_AUTOMATION", PLAYEROPTION_SAFE_AUTOMATION)
		.value("PLAYEROPTION_NUMPAD_HELP", PLAYEROPTION_NUMPAD_HELP)
		.value("PLAYEROPTION_NO_UNIT_CYCLING", PLAYEROPTION_NO_UNIT_CYCLING)
		.value("PLAYEROPTION_NO_UNIT_RECOMMENDATIONS", PLAYEROPTION_NO_UNIT_RECOMMENDATIONS)
		.value("PLAYEROPTION_RIGHT_CLICK_MENU", PLAYEROPTION_RIGHT_CLICK_MENU)
		.value("PLAYEROPTION_LEAVE_FORESTS", PLAYEROPTION_LEAVE_FORESTS)
		.value("PLAYEROPTION_MISSIONARIES_AUTOMATED", PLAYEROPTION_MISSIONARIES_AUTOMATED)
		.value("PLAYEROPTION_MODDER_1", PLAYEROPTION_MODDER_1)
		.value("PLAYEROPTION_MODDER_2", PLAYEROPTION_MODDER_2)
		.value("PLAYEROPTION_MODDER_3", PLAYEROPTION_MODDER_3)
		.value("NUM_PLAYEROPTION_TYPES", NUM_PLAYEROPTION_TYPES)
	;

	python::enum_<GraphicOptionTypes>("GraphicOptionTypes")
		.value("NO_GRAPHICOPTION", NO_GRAPHICOPTION)
		.value("GRAPHICOPTION_SINGLE_UNIT_GRAPHICS", GRAPHICOPTION_SINGLE_UNIT_GRAPHICS)
		.value("GRAPHICOPTION_HEALTH_BARS", GRAPHICOPTION_HEALTH_BARS)
		.value("GRAPHICOPTION_CITY_DETAIL", GRAPHICOPTION_CITY_DETAIL)
		.value("GRAPHICOPTION_NO_COMBAT_ZOOM", GRAPHICOPTION_NO_COMBAT_ZOOM)
		.value("GRAPHICOPTION_NO_ENEMY_GLOW", GRAPHICOPTION_NO_ENEMY_GLOW)
		.value("GRAPHICOPTION_FROZEN_ANIMATIONS", GRAPHICOPTION_FROZEN_ANIMATIONS)
		.value("GRAPHICOPTION_EFFECTS_DISABLED", GRAPHICOPTION_EFFECTS_DISABLED)
		.value("GRAPHICOPTION_GLOBE_VIEW_BUILDINGS_DISABLED", GRAPHICOPTION_GLOBE_VIEW_BUILDINGS_DISABLED)
		.value("GRAPHICOPTION_FULLSCREEN", GRAPHICOPTION_FULLSCREEN)
		.value("GRAPHICOPTION_LOWRES_TEXTURES", GRAPHICOPTION_LOWRES_TEXTURES)
		.value("GRAPHICOPTION_HIRES_TERRAIN", GRAPHICOPTION_HIRES_TERRAIN)
		.value("GRAPHICOPTION_NO_MOVIES", GRAPHICOPTION_NO_MOVIES)
		.value("GRAPHICOPTION_CITY_RADIUS", GRAPHICOPTION_CITY_RADIUS)
		.value("NUM_GRAPHICOPTION_TYPES", NUM_GRAPHICOPTION_TYPES)
	;

	python::enum_<ForceControlTypes>("ForceControlTypes")
		.value("NO_FORCECONTROL", NO_FORCECONTROL)
		.value("FORCECONTROL_SPEED", FORCECONTROL_SPEED)
		.value("FORCECONTROL_HANDICAP", FORCECONTROL_HANDICAP)
		.value("FORCECONTROL_OPTIONS", FORCECONTROL_OPTIONS)
		.value("FORCECONTROL_VICTORIES", FORCECONTROL_VICTORIES)
		.value("FORCECONTROL_MAX_TURNS", FORCECONTROL_MAX_TURNS)
		.value("FORCECONTROL_MAX_CITY_ELIMINATIONS", FORCECONTROL_MAX_CITY_ELIMINATION)
		.value("FORCECONTROL_ADVANCED_START", FORCECONTROL_ADVANCED_START)
		.value("NUM_FORCECONTROL_TYPES", NUM_FORCECONTROL_TYPES)
	;

	python::enum_<VictoryTypes>("VictoryTypes").value("NO_VICTORY", NO_VICTORY);

	python::enum_<FeatureTypes>("FeatureTypes").value("NO_FEATURE", NO_FEATURE);

	python::enum_<BonusTypes>("BonusTypes").value("NO_BONUS", NO_BONUS);

	python::enum_<BonusClassTypes>("BonusClassTypes").value("NO_BONUSCLASS", NO_BONUSCLASS);

	python::enum_<ImprovementTypes>("ImprovementTypes").value("NO_IMPROVEMENT", NO_IMPROVEMENT);

	python::enum_<RouteTypes>("RouteTypes").value("NO_ROUTE", NO_ROUTE);

	python::enum_<RiverTypes>("RiverTypes").value("NO_RIVER", NO_RIVER);

	python::enum_<GoodyTypes>("GoodyTypes").value("NO_GOODY", NO_GOODY);

	python::enum_<BuildTypes>("BuildTypes").value("NO_BUILD", NO_BUILD);

	python::enum_<SymbolTypes>("SymbolTypes").value("NO_SYMBOL", NO_SYMBOL);

	python::enum_<FontSymbols>("FontSymbols")
		.value("HAPPY_CHAR", HAPPY_CHAR)
		.value("UNHAPPY_CHAR", UNHAPPY_CHAR)
		.value("HEALTHY_CHAR", HEALTHY_CHAR)
		.value("UNHEALTHY_CHAR", UNHEALTHY_CHAR)
		.value("BULLET_CHAR", BULLET_CHAR)
		.value("STRENGTH_CHAR", STRENGTH_CHAR)
		.value("MOVES_CHAR", MOVES_CHAR)
		.value("RELIGION_CHAR", RELIGION_CHAR)
		.value("STAR_CHAR", STAR_CHAR)
		.value("SILVER_STAR_CHAR", SILVER_STAR_CHAR)
		.value("TRADE_CHAR", TRADE_CHAR)
		.value("DEFENSE_CHAR", DEFENSE_CHAR)
		.value("GREAT_PEOPLE_CHAR", GREAT_PEOPLE_CHAR)
		.value("BAD_GOLD_CHAR", BAD_GOLD_CHAR)
		.value("BAD_FOOD_CHAR", BAD_FOOD_CHAR)
		.value("EATEN_FOOD_CHAR", EATEN_FOOD_CHAR)
		.value("GOLDEN_AGE_CHAR", GOLDEN_AGE_CHAR)
		.value("ANGRY_POP_CHAR", ANGRY_POP_CHAR)
		.value("OPEN_BORDERS_CHAR", OPEN_BORDERS_CHAR)
		.value("DEFENSIVE_PACT_CHAR", DEFENSIVE_PACT_CHAR)
		.value("MAP_CHAR", MAP_CHAR)
		.value("OCCUPATION_CHAR", OCCUPATION_CHAR)
		.value("POWER_CHAR", POWER_CHAR)
		.value("CITIZEN_CHAR", CITIZEN_CHAR)
		.value("GREAT_GENERAL_CHAR", GREAT_GENERAL_CHAR)
		.value("AIRPORT_CHAR", AIRPORT_CHAR)
		.value("ANGRY_CIV_CHAR", ANGRY_CIV_CHAR)
		.value("UNHAPPY_CIV_CHAR", UNHAPPY_CIV_CHAR)
		.value("NORMAL_CIV_CHAR", NORMAL_CIV_CHAR)
		.value("HAPPY_CIV_CHAR", HAPPY_CIV_CHAR)
		.value("VERYHAPPY_CIV_CHAR", VERYHAPPY_CIV_CHAR)
		.value("CROSSED_CHAR", CROSSED_CHAR)
		.value("RANDOM_CHAR", RANDOM_CHAR)

		.value("MAX_NUM_SYMBOLS", MAX_NUM_SYMBOLS)
	;

	python::enum_<HandicapTypes>("HandicapTypes").value("NO_HANDICAP", NO_HANDICAP);

	python::enum_<GameSpeedTypes>("GameSpeedTypes").value("NO_GAMESPEED", NO_GAMESPEED);

	python::enum_<TurnTimerTypes>("TurnTimerTypes").value("NO_TURNTIMER", NO_TURNTIMER);

	python::enum_<EraTypes>("EraTypes").value("NO_ERA", NO_ERA);

	python::enum_<CivilizationTypes>("CivilizationTypes").value("NO_CIVILIZATION", NO_CIVILIZATION);

	python::enum_<LeaderHeadTypes>("LeaderHeadTypes").value("NO_LEADER", NO_LEADER);

	python::enum_<ArtStyleTypes>("ArtStyleTypes").value("NO_ARTSTYLE", NO_ARTSTYLE);

	python::enum_<UnitArtStyleTypes>("UnitArtStyleTypes").value("NO_UNIT_ARTSTYLE", NO_UNIT_ARTSTYLE);

	python::enum_<CitySizeTypes>("CitySizeTypes")
		.value("NO_CITYSIZE", NO_CITYSIZE)
		.value("CITYSIZE_SMALL", CITYSIZE_SMALL)
		.value("CITYSIZE_MEDIUM", CITYSIZE_MEDIUM)
		.value("CITYSIZE_LARGE", CITYSIZE_LARGE)
		.value("NUM_CITYSIZE_TYPES", NUM_CITYSIZE_TYPES)
	;

	python::enum_<FootstepAudioTypes>("FootstepAudioTypes").value("NO_FOOTSTEPAUDIO", NO_FOOTSTEPAUDIO);

	python::enum_<FootstepAudioTags>("FootstepAudioTags").value("NO_FOOTSTEPAUDIO_TAG", NO_FOOTSTEPAUDIO_TAG);

	python::enum_<ChatTargetTypes>("ChatTargetTypes")
		.value("NO_CHATTARGET", NO_CHATTARGET)
		.value("CHATTARGET_ALL", CHATTARGET_ALL)
		.value("CHATTARGET_TEAM", CHATTARGET_TEAM)
	;

	python::enum_<VoiceTargetTypes>("VoiceTargetTypes")
		.value("NO_VOICETARGET", NO_VOICETARGET)
		.value("VOICETARGET_DIPLO", VOICETARGET_DIPLO)
		.value("VOICETARGET_TEAM", VOICETARGET_TEAM)
		.value("VOICETARGET_ALL", VOICETARGET_ALL)
		.value("NUM_VOICETARGETS", NUM_VOICETARGETS)
	;

	python::enum_<TeamTypes>("TeamTypes").value("NO_TEAM", NO_TEAM);

	python::enum_<PlayerTypes>("PlayerTypes").value("NO_PLAYER", NO_PLAYER);

	python::enum_<TraitTypes>("TraitTypes").value("NO_TRAIT", NO_TRAIT);

	python::enum_<OrderTypes>("OrderTypes")
		.value("NO_ORDER", NO_ORDER)
		.value("ORDER_TRAIN", ORDER_TRAIN)
		.value("ORDER_CONSTRUCT", ORDER_CONSTRUCT)
		.value("ORDER_CREATE", ORDER_CREATE)
		.value("ORDER_MAINTAIN", ORDER_MAINTAIN)
		.value("ORDER_LIST", ORDER_LIST)
		.value("NUM_ORDER_TYPES", NUM_ORDER_TYPES)
	;

	python::enum_<TaskTypes>("TaskTypes")
		.value("TASK_RAZE", TASK_RAZE)
		.value("TASK_DISBAND", TASK_DISBAND)
		.value("TASK_GIFT", TASK_GIFT)
		.value("TASK_SET_AUTOMATED_CITIZENS", TASK_SET_AUTOMATED_CITIZENS)
		.value("TASK_SET_AUTOMATED_PRODUCTION", TASK_SET_AUTOMATED_PRODUCTION)
		.value("TASK_SET_EMPHASIZE", TASK_SET_EMPHASIZE)
		.value("TASK_CHANGE_SPECIALIST", TASK_CHANGE_SPECIALIST)
		.value("TASK_CHANGE_WORKING_PLOT", TASK_CHANGE_WORKING_PLOT)
		.value("TASK_CLEAR_WORKING_OVERRIDE", TASK_CLEAR_WORKING_OVERRIDE)
		.value("TASK_HURRY", TASK_HURRY)
		.value("TASK_CONSCRIPT", TASK_CONSCRIPT)
		.value("TASK_CLEAR_ORDERS", TASK_CLEAR_ORDERS)
		.value("TASK_RALLY_PLOT", TASK_RALLY_PLOT)
		.value("TASK_CLEAR_RALLY_PLOT", TASK_CLEAR_RALLY_PLOT)
		.value("TASK_LIBERATE", TASK_LIBERATE)
		.value("TASK_EMPHASIZE_SPECIALIST", TASK_EMPHASIZE_SPECIALIST)
		.value("TASK_KEEP", TASK_KEEP)
		.value("NUM_TASK_TYPES", NUM_TASK_TYPES)
	;

	python::enum_<BuildingTypes>("BuildingTypes").value("NO_BUILDING", NO_BUILDING);

	python::enum_<BuildingGroupTypes>("BuildingGroupTypes").value("NO_BUILDINGGROUP", NO_BUILDINGGROUP);

	python::enum_<ProjectTypes>("ProjectTypes").value("NO_PROJECT", NO_PROJECT);

	python::enum_<ProcessTypes>("ProcessTypes").value("NO_PROCESS", NO_PROCESS);

	python::enum_<VoteTypes>("VoteTypes").value("NO_VOTE", NO_VOTE);

	python::enum_<PlayerVoteTypes>("PlayerVoteTypes")
		.value("NO_PLAYER_VOTE_CHECKED", NO_PLAYER_VOTE_CHECKED)
		.value("PLAYER_VOTE_NEVER", PLAYER_VOTE_NEVER)
		.value("PLAYER_VOTE_ABSTAIN", PLAYER_VOTE_ABSTAIN)
		.value("PLAYER_VOTE_NO", PLAYER_VOTE_NO)
		.value("PLAYER_VOTE_YES", PLAYER_VOTE_YES)
		.value("NO_PLAYER_VOTE", NO_PLAYER_VOTE)
	;

	python::enum_<InfoBarTypes>("InfoBarTypes")
		.value("INFOBAR_STORED", INFOBAR_STORED)
		.value("INFOBAR_RATE", INFOBAR_RATE)
		.value("INFOBAR_RATE_EXTRA", INFOBAR_RATE_EXTRA)
		.value("INFOBAR_EMPTY", INFOBAR_EMPTY)
		.value("NUM_INFOBAR_TYPES", NUM_INFOBAR_TYPES)
	;

	python::enum_<HealthBarTypes>("HealthBarTypes")
		.value("HEALTHBAR_ALIVE_ATTACK", HEALTHBAR_ALIVE_ATTACK)
		.value("HEALTHBAR_ALIVE_DEFEND", HEALTHBAR_ALIVE_DEFEND)
		.value("HEALTHBAR_DEAD", HEALTHBAR_DEAD)
		.value("NUM_HEALTHBAR_TYPES", NUM_HEALTHBAR_TYPES)
	;

	python::enum_<ConceptTypes>("ConceptTypes").value("NO_CONCEPT", NO_CONCEPT);

	python::enum_<NewConceptTypes>("NewConceptTypes").value("NO_NEW_CONCEPT", NO_NEW_CONCEPT);

	python::enum_<CalendarTypes>("CalendarTypes")
		.value("CALENDAR_DEFAULT", CALENDAR_DEFAULT)
		.value("CALENDAR_BI_YEARLY", CALENDAR_BI_YEARLY)
		.value("CALENDAR_YEARS", CALENDAR_YEARS)
		.value("CALENDAR_TURNS", CALENDAR_TURNS)
		.value("CALENDAR_SEASONS", CALENDAR_SEASONS)
		.value("CALENDAR_MONTHS", CALENDAR_MONTHS)
		.value("CALENDAR_WEEKS", CALENDAR_WEEKS)
		.value("CALENDAR_NO_SEASONS", CALENDAR_NO_SEASONS)
	;

	python::enum_<SeasonTypes>("SeasonTypes").value("NO_SEASON", NO_SEASON);

	python::enum_<MonthTypes>("MonthTypes").value("NO_MONTH", NO_MONTH);

	python::enum_<DenialTypes>("DenialTypes")
		.value("NO_DENIAL", NO_DENIAL)
		.value("DENIAL_UNKNOWN", DENIAL_UNKNOWN)
		.value("DENIAL_NEVER", DENIAL_NEVER)
		.value("DENIAL_TOO_MUCH", DENIAL_TOO_MUCH)
		.value("DENIAL_MYSTERY", DENIAL_MYSTERY)
		.value("DENIAL_JOKING", DENIAL_JOKING)
		.value("DENIAL_ANGER_CIVIC", DENIAL_ANGER_CIVIC)
		.value("DENIAL_FAVORITE_CIVIC", DENIAL_FAVORITE_CIVIC)
		.value("DENIAL_MINORITY_RELIGION", DENIAL_MINORITY_RELIGION)
		.value("DENIAL_CONTACT_THEM", DENIAL_CONTACT_THEM)
		.value("DENIAL_VICTORY", DENIAL_VICTORY)
		.value("DENIAL_ATTITUDE", DENIAL_ATTITUDE)
		.value("DENIAL_ATTITUDE_THEM", DENIAL_ATTITUDE_THEM)
		.value("DENIAL_TECH_WHORE", DENIAL_TECH_WHORE)
		.value("DENIAL_TECH_MONOPOLY", DENIAL_TECH_MONOPOLY)
		.value("DENIAL_POWER_US", DENIAL_POWER_US)
		.value("DENIAL_POWER_YOU", DENIAL_POWER_YOU)
		.value("DENIAL_POWER_THEM", DENIAL_POWER_THEM)
		.value("DENIAL_TOO_MANY_WARS", DENIAL_TOO_MANY_WARS)
		.value("DENIAL_NO_GAIN", DENIAL_NO_GAIN)
		.value("DENIAL_NOT_ALLIED", DENIAL_NOT_ALLIED)
		.value("DENIAL_RECENT_CANCEL", DENIAL_RECENT_CANCEL)
		.value("DENIAL_WORST_ENEMY", DENIAL_WORST_ENEMY)
		.value("DENIAL_POWER_YOUR_ENEMIES", DENIAL_POWER_YOUR_ENEMIES)
		.value("DENIAL_TOO_FAR", DENIAL_TOO_FAR)
	;

	python::enum_<DomainTypes>("DomainTypes")
		.value("DOMAIN_SEA", DOMAIN_SEA)
		.value("DOMAIN_AIR", DOMAIN_AIR)
		.value("DOMAIN_LAND", DOMAIN_LAND)
		.value("DOMAIN_IMMOBILE", DOMAIN_IMMOBILE)
		.value("NUM_DOMAIN_TYPES", NUM_DOMAIN_TYPES)
	;

	python::enum_<UnitTypes>("UnitTypes").value("NO_UNIT", NO_UNIT);

	python::enum_<SpecialUnitTypes>("SpecialUnitTypes").value("NO_SPECIALUNIT", NO_SPECIALUNIT);

	python::enum_<UnitCombatTypes>("UnitCombatTypes").value("NO_UNITCOMBAT", NO_UNITCOMBAT);

	python::enum_<PromotionLineTypes>("PromotionLineTypes").value("NO_PROMOTIONLINE", NO_PROMOTIONLINE);

	python::enum_<IdeaClassTypes>("IdeaClassTypes").value("NO_IDEACLASS", NO_IDEACLASS);

	python::enum_<IdeaTypes>("IdeaTypes").value("NO_IDEA", NO_IDEA);

	python::enum_<TraitOptionEditsTypes>("TraitOptionEditsTypes").value("NO_TRAITOPTIONEDITS", NO_TRAITOPTIONEDIT);

	python::enum_<UnitAITypes>("UnitAITypes")
		.value("NO_UNITAI", NO_UNITAI)
		.value("UNITAI_UNKNOWN", UNITAI_UNKNOWN)
		.value("UNITAI_ANIMAL", UNITAI_ANIMAL)
		.value("UNITAI_SETTLE", UNITAI_SETTLE)
		.value("UNITAI_WORKER", UNITAI_WORKER)
		.value("UNITAI_ATTACK", UNITAI_ATTACK)
		.value("UNITAI_ATTACK_CITY", UNITAI_ATTACK_CITY)
		.value("UNITAI_COLLATERAL", UNITAI_COLLATERAL)
		.value("UNITAI_PILLAGE", UNITAI_PILLAGE)
		.value("UNITAI_RESERVE", UNITAI_RESERVE)
		.value("UNITAI_COUNTER", UNITAI_COUNTER)
		.value("UNITAI_CITY_DEFENSE", UNITAI_CITY_DEFENSE)
		.value("UNITAI_CITY_COUNTER", UNITAI_CITY_COUNTER)
		.value("UNITAI_CITY_SPECIAL", UNITAI_CITY_SPECIAL)
		.value("UNITAI_EXPLORE", UNITAI_EXPLORE)
		.value("UNITAI_MISSIONARY", UNITAI_MISSIONARY)
		.value("UNITAI_PROPHET", UNITAI_PROPHET)
		.value("UNITAI_ARTIST", UNITAI_ARTIST)
		.value("UNITAI_SCIENTIST", UNITAI_SCIENTIST)
		.value("UNITAI_GENERAL", UNITAI_GENERAL)
		.value("UNITAI_MERCHANT", UNITAI_MERCHANT)
		.value("UNITAI_ENGINEER", UNITAI_ENGINEER)
		.value("UNITAI_SPY", UNITAI_SPY)
		.value("UNITAI_ICBM", UNITAI_ICBM)
		.value("UNITAI_WORKER_SEA", UNITAI_WORKER_SEA)
		.value("UNITAI_ATTACK_SEA", UNITAI_ATTACK_SEA)
		.value("UNITAI_RESERVE_SEA", UNITAI_RESERVE_SEA)
		.value("UNITAI_ESCORT_SEA", UNITAI_ESCORT_SEA)
		.value("UNITAI_EXPLORE_SEA", UNITAI_EXPLORE_SEA)
		.value("UNITAI_ASSAULT_SEA", UNITAI_ASSAULT_SEA)
		.value("UNITAI_SETTLER_SEA", UNITAI_SETTLER_SEA)
		.value("UNITAI_MISSIONARY_SEA", UNITAI_MISSIONARY_SEA)
		.value("UNITAI_SPY_SEA", UNITAI_SPY_SEA)
		.value("UNITAI_CARRIER_SEA", UNITAI_CARRIER_SEA)
		.value("UNITAI_MISSILE_CARRIER_SEA", UNITAI_MISSILE_CARRIER_SEA)
		.value("UNITAI_PIRATE_SEA", UNITAI_PIRATE_SEA)
		.value("UNITAI_ATTACK_AIR", UNITAI_ATTACK_AIR)
		.value("UNITAI_DEFENSE_AIR", UNITAI_DEFENSE_AIR)
		.value("UNITAI_CARRIER_AIR", UNITAI_CARRIER_AIR)
		.value("UNITAI_MISSILE_AIR", UNITAI_MISSILE_AIR)
		.value("UNITAI_PARADROP", UNITAI_PARADROP)
		.value("UNITAI_ATTACK_CITY_LEMMING", UNITAI_ATTACK_CITY_LEMMING)
		.value("UNITAI_HUNTER", UNITAI_HUNTER)
		.value("UNITAI_GREAT_HUNTER", UNITAI_GREAT_HUNTER)
		.value("UNITAI_GREAT_ADMIRAL", UNITAI_GREAT_ADMIRAL)
		.value("UNITAI_PROPERTY_CONTROL", UNITAI_PROPERTY_CONTROL)
		.value("UNITAI_HEALER", UNITAI_HEALER)
		.value("UNITAI_PROPERTY_CONTROL_SEA", UNITAI_PROPERTY_CONTROL_SEA)
		.value("UNITAI_HEALER_SEA", UNITAI_HEALER_SEA)
		.value("UNITAI_HUNTER_ESCORT", UNITAI_HUNTER_ESCORT)
		.value("UNITAI_SUBDUED_ANIMAL", UNITAI_SUBDUED_ANIMAL)
		.value("NUM_UNITAI_TYPES", NUM_UNITAI_TYPES)
	;

	python::enum_<InvisibleTypes>("InvisibleTypes").value("NO_INVISIBLE", NO_INVISIBLE);

	python::enum_<VoteSourceTypes>("VoteSourceTypes").value("NO_VOTESOURCE", NO_VOTESOURCE);

	python::enum_<ProbabilityTypes>("ProbabilityTypes")
		.value("NO_PROBABILITY", NO_PROBABILITY)
		.value("PROBABILITY_LOW", PROBABILITY_LOW)
		.value("PROBABILITY_REAL", PROBABILITY_REAL)
		.value("PROBABILITY_HIGH", PROBABILITY_HIGH)
	;

	python::enum_<ActivityTypes>("ActivityTypes")
		.value("NO_ACTIVITY", NO_ACTIVITY)
		.value("ACTIVITY_AWAKE", ACTIVITY_AWAKE)
		.value("ACTIVITY_HOLD", ACTIVITY_HOLD)
		.value("ACTIVITY_SLEEP", ACTIVITY_SLEEP)
		.value("ACTIVITY_HEAL", ACTIVITY_HEAL)
		.value("ACTIVITY_SENTRY", ACTIVITY_SENTRY)
		.value("ACTIVITY_INTERCEPT", ACTIVITY_INTERCEPT)
		.value("ACTIVITY_MISSION", ACTIVITY_MISSION)
		.value("ACTIVITY_PATROL", ACTIVITY_PATROL)
		.value("ACTIVITY_PLUNDER", ACTIVITY_PLUNDER)
// BUG - Sentry Actions - start
#ifdef _MOD_SENTRY
		.value("ACTIVITY_SENTRY_WHILE_HEAL", ACTIVITY_SENTRY_WHILE_HEAL)
		.value("ACTIVITY_SENTRY_NAVAL_UNITS", ACTIVITY_SENTRY_NAVAL_UNITS)
		.value("ACTIVITY_SENTRY_LAND_UNITS", ACTIVITY_SENTRY_LAND_UNITS)
#endif
// BUG - Sentry Actions - end
		.value("NUM_ACTIVITY_TYPES", NUM_ACTIVITY_TYPES)
	;

	python::enum_<AutomateTypes>("AutomateTypes")
		.value("NO_AUTOMATE", NO_AUTOMATE)
		.value("AUTOMATE_BUILD", AUTOMATE_BUILD)
		.value("AUTOMATE_NETWORK", AUTOMATE_NETWORK)
		.value("AUTOMATE_CITY", AUTOMATE_CITY)
		.value("AUTOMATE_EXPLORE", AUTOMATE_EXPLORE)
		.value("AUTOMATE_RELIGION", AUTOMATE_RELIGION)

		.value("AUTOMATE_PILLAGE", AUTOMATE_PILLAGE)
		.value("AUTOMATE_HUNT", AUTOMATE_HUNT)
		.value("AUTOMATE_CITY_DEFENSE", AUTOMATE_CITY_DEFENSE)
		.value("AUTOMATE_BORDER_PATROL", AUTOMATE_BORDER_PATROL)
		.value("AUTOMATE_HURRY", AUTOMATE_HURRY)
		.value("AUTOMATE_PIRATE", AUTOMATE_PIRATE)
		.value("AUTOMATE_AIRSTRIKE", AUTOMATE_AIRSTRIKE)
		.value("AUTOMATE_AIRBOMB", AUTOMATE_AIRBOMB)
		.value("AUTOMATE_AIR_RECON", AUTOMATE_AIR_RECON)
		.value("AUTOMATE_UPGRADING", AUTOMATE_UPGRADING)
		.value("AUTOMATE_CANCEL_UPGRADING", AUTOMATE_CANCEL_UPGRADING)
		.value("AUTOMATE_PROMOTIONS", AUTOMATE_PROMOTIONS)
		.value("AUTOMATE_CANCEL_PROMOTIONS", AUTOMATE_CANCEL_PROMOTIONS)
		.value("AUTOMATE_SHADOW", AUTOMATE_SHADOW)
		.value("AUTOMATE_SPREAD", AUTOMATE_SPREAD)

		.value("NUM_AUTOMATE_TYPES", NUM_AUTOMATE_TYPES)
	;

	python::enum_<MissionTypes>("MissionTypes")
		.value("NO_MISSION", NO_MISSION)
		.value("MISSION_MOVE_TO", MISSION_MOVE_TO)
		.value("MISSION_ROUTE_TO", MISSION_ROUTE_TO)
		.value("MISSION_MOVE_TO_UNIT", MISSION_MOVE_TO_UNIT)
		.value("MISSION_SKIP", MISSION_SKIP)
		.value("MISSION_SLEEP", MISSION_SLEEP)
		.value("MISSION_FORTIFY", MISSION_FORTIFY)
		.value("MISSION_BUILDUP", MISSION_BUILDUP)
		.value("MISSION_AUTO_BUILDUP", MISSION_AUTO_BUILDUP)
		.value("MISSION_HEAL_BUILDUP", MISSION_HEAL_BUILDUP)
		.value("MISSION_PLUNDER", MISSION_PLUNDER)
		.value("MISSION_AIRPATROL", MISSION_AIRPATROL)
		.value("MISSION_SEAPATROL", MISSION_SEAPATROL)
		.value("MISSION_HEAL", MISSION_HEAL)
		.value("MISSION_SENTRY", MISSION_SENTRY)
		.value("MISSION_AIRLIFT", MISSION_AIRLIFT)
		.value("MISSION_NUKE", MISSION_NUKE)
		.value("MISSION_RECON", MISSION_RECON)
		.value("MISSION_PARADROP", MISSION_PARADROP)
		.value("MISSION_AIRBOMB", MISSION_AIRBOMB)
		.value("MISSION_RANGE_ATTACK", MISSION_RANGE_ATTACK)
		.value("MISSION_BOMBARD", MISSION_BOMBARD)
		.value("MISSION_PILLAGE", MISSION_PILLAGE)
		.value("MISSION_SABOTAGE", MISSION_SABOTAGE)
		.value("MISSION_DESTROY", MISSION_DESTROY)
		.value("MISSION_STEAL_PLANS", MISSION_STEAL_PLANS)
		.value("MISSION_FOUND", MISSION_FOUND)
		.value("MISSION_SPREAD", MISSION_SPREAD)
		.value("MISSION_SPREAD_CORPORATION", MISSION_SPREAD_CORPORATION)
		.value("MISSION_JOIN", MISSION_JOIN)
		.value("MISSION_CONSTRUCT", MISSION_CONSTRUCT)
		.value("MISSION_DISCOVER", MISSION_DISCOVER)
		.value("MISSION_HURRY", MISSION_HURRY)
		.value("MISSION_TRADE", MISSION_TRADE)
		.value("MISSION_GREAT_WORK", MISSION_GREAT_WORK)
		.value("MISSION_INFILTRATE", MISSION_INFILTRATE)
		.value("MISSION_LEAD", MISSION_LEAD)
		.value("MISSION_ESPIONAGE", MISSION_ESPIONAGE)

		.value("MISSION_GOLDEN_AGE", MISSION_GOLDEN_AGE)
		.value("MISSION_BUILD", MISSION_BUILD)
		.value("MISSION_BEGIN_COMBAT", MISSION_BEGIN_COMBAT )
		.value("MISSION_END_COMBAT", MISSION_END_COMBAT )
		.value("MISSION_AIRSTRIKE", MISSION_AIRSTRIKE )
		.value("MISSION_SURRENDER", MISSION_SURRENDER )
		.value("MISSION_CAPTURED", MISSION_CAPTURED )
		.value("MISSION_IDLE", MISSION_IDLE )
		.value("MISSION_DIE", MISSION_DIE )
		.value("MISSION_DAMAGE", MISSION_DAMAGE )
		.value("MISSION_MULTI_SELECT", MISSION_MULTI_SELECT )
		.value("MISSION_MULTI_DESELECT", MISSION_MULTI_DESELECT )

		.value("MISSION_FENGAGE", MISSION_FENGAGE)

		.value("MISSION_HURRY_FOOD", MISSION_HURRY_FOOD)
		.value("MISSION_INQUISITION", MISSION_INQUISITION)
		.value("MISSION_CLAIM_TERRITORY", MISSION_CLAIM_TERRITORY)
		.value("MISSION_ESPIONAGE_SLEEP", MISSION_ESPIONAGE_SLEEP)
		.value("MISSION_GREAT_COMMANDER", MISSION_GREAT_COMMANDER)
		.value("MISSION_GREAT_COMMODORE", MISSION_GREAT_COMMODORE)
		.value("MISSION_SHADOW", MISSION_SHADOW)

		.value("MISSION_BUTCHER", MISSION_BUTCHER)
		.value("MISSION_DIPLOMAT_ASSIMULATE_IND_PEOPLE", MISSION_DIPLOMAT_ASSIMULATE_IND_PEOPLE)
		.value("MISSION_DIPLOMAT_PRAISE_IND_PEOPLE", MISSION_DIPLOMAT_PRAISE_IND_PEOPLE)
		.value("MISSION_DIPLOMAT_SPEAK_TO_BARBARIAN_LEADERS", MISSION_DIPLOMAT_SPEAK_TO_BARBARIAN_LEADERS)
		.value("MISSION_DIPLOMAT_SPREAD_RELIGION", MISSION_DIPLOMAT_SPREAD_RELIGION)
		.value("MISSION_LAWYER_REMOVE_CORPORATIONS", MISSION_LAWYER_REMOVE_CORPORATIONS)
		.value("MISSION_JOIN_CITY_POPULATION", MISSION_JOIN_CITY_POPULATION)
		.value("MISSION_CURE", MISSION_CURE)
		.value("MISSION_BUILDUP", MISSION_BUILDUP)
		.value("MISSION_AUTO_BUILDUP", MISSION_AUTO_BUILDUP)
		.value("MISSION_HEAL_BUILDUP", MISSION_HEAL_BUILDUP)
		.value("MISSION_ASSASSINATE", MISSION_ASSASSINATE)
		.value("MISSION_ENTERTAIN_CITY", MISSION_ENTERTAIN_CITY)
		.value("MISSION_HURRY_PRODUCTION_CARAVAN", MISSION_HURRY_PRODUCTION_CARAVAN)
		.value("MISSION_CAPTIVE_UPGRADE_TO_SETTLER", MISSION_CAPTIVE_UPGRADE_TO_SETTLER)
		.value("MISSION_CAPTIVE_UPGRADE_TO_GATHERER", MISSION_CAPTIVE_UPGRADE_TO_GATHERER)
		.value("MISSION_CAPTIVE_UPGRADE_TO_WORKER", MISSION_CAPTIVE_UPGRADE_TO_WORKER)
		.value("MISSION_CAPTIVE_UPGRADE_TO_IMMIGRANT", MISSION_CAPTIVE_UPGRADE_TO_IMMIGRANT)
		.value("MISSION_CAPTIVE_UPGRADE_TO_STONE_THROWER", MISSION_CAPTIVE_UPGRADE_TO_STONE_THROWER)
		.value("MISSION_CAPTIVE_UPGRADE_TO_ARCHER", MISSION_CAPTIVE_UPGRADE_TO_ARCHER)
		.value("MISSION_CAPTIVE_UPGRADE_TO_AXEMAN", MISSION_CAPTIVE_UPGRADE_TO_AXEMAN)
		.value("MISSION_CAPTIVE_UPGRADE_TO_SPEARMAN", MISSION_CAPTIVE_UPGRADE_TO_SPEARMAN)
		.value("MISSION_CAPTIVE_UPGRADE_TO_NEANDERTHAL_WARRIOR", MISSION_CAPTIVE_UPGRADE_TO_NEANDERTHAL_WARRIOR)
		.value("MISSION_SELL_CAPTIVE", MISSION_SELL_CAPTIVE)
		.value("MISSION_FREE_CAPTIVE", MISSION_FREE_CAPTIVE)
		.value("MISSION_SLAY_ANIMAL", MISSION_SLAY_ANIMAL)
		.value("MISSION_JOIN_CITY_FREED_SLAVE", MISSION_JOIN_CITY_FREED_SLAVE)
		.value("MISSION_RECORD_TALE", MISSION_RECORD_TALE)
		.value("MISSION_RECORD_TALE_ORAL", MISSION_RECORD_TALE_ORAL)
		.value("MISSION_RECORD_TALE_WRITTEN", MISSION_RECORD_TALE_WRITTEN)
		.value("MISSION_ANIMAL_COMBAT", MISSION_ANIMAL_COMBAT)
		.value("MISSION_ANIMAL_STUDY", MISSION_ANIMAL_STUDY)
		.value("MISSION_ANIMAL_SACRIFICE", MISSION_ANIMAL_SACRIFICE)
		.value("MISSION_BUILD_DOMESTICATED_HERD", MISSION_BUILD_DOMESTICATED_HERD)

		.value("MISSION_HERITAGE", MISSION_HERITAGE)

#ifdef _MOD_SENTRY
		.value("MISSION_SENTRY_WHILE_HEAL", MISSION_SENTRY_WHILE_HEAL)
		.value("MISSION_SENTRY_NAVAL_UNITS", MISSION_SENTRY_NAVAL_UNITS)
		.value("MISSION_SENTRY_LAND_UNITS", MISSION_SENTRY_LAND_UNITS)
		.value("MISSION_MOVE_TO_SENTRY", MISSION_MOVE_TO_SENTRY)
#endif
	;

	python::enum_<MissionAITypes>("MissionAITypes")
		.value("NO_MISSIONAI", NO_MISSIONAI)
		.value("MISSIONAI_SHADOW", MISSIONAI_SHADOW)
		.value("MISSIONAI_GROUP", MISSIONAI_GROUP)
		.value("MISSIONAI_LOAD_ASSAULT", MISSIONAI_LOAD_ASSAULT)
		.value("MISSIONAI_LOAD_SETTLER", MISSIONAI_LOAD_SETTLER)
		.value("MISSIONAI_LOAD_SPECIAL", MISSIONAI_LOAD_SPECIAL)
		.value("MISSIONAI_GUARD_CITY", MISSIONAI_GUARD_CITY)
		.value("MISSIONAI_GUARD_BONUS", MISSIONAI_GUARD_BONUS)
		.value("MISSIONAI_GUARD_TRADE_NET", MISSIONAI_GUARD_TRADE_NET)
		.value("MISSIONAI_GUARD_SPY", MISSIONAI_GUARD_SPY)
		.value("MISSIONAI_ATTACK_SPY", MISSIONAI_ATTACK_SPY)
		.value("MISSIONAI_SPREAD", MISSIONAI_SPREAD)
		.value("MISSIONAI_SPREAD_CORPORATION", MISSIONAI_SPREAD_CORPORATION)
		.value("MISSIONAI_CONSTRUCT", MISSIONAI_CONSTRUCT)
		.value("MISSIONAI_HURRY", MISSIONAI_HURRY)
		.value("MISSIONAI_GREAT_WORK", MISSIONAI_GREAT_WORK)
		.value("MISSIONAI_EXPLORE", MISSIONAI_EXPLORE)
		.value("MISSIONAI_BLOCKADE", MISSIONAI_BLOCKADE)
		.value("MISSIONAI_PILLAGE", MISSIONAI_PILLAGE)
		.value("MISSIONAI_FOUND", MISSIONAI_FOUND)
		.value("MISSIONAI_BUILD", MISSIONAI_BUILD)
		.value("MISSIONAI_ASSAULT", MISSIONAI_ASSAULT)
		.value("MISSIONAI_CARRIER", MISSIONAI_CARRIER)
		.value("MISSIONAI_PICKUP", MISSIONAI_PICKUP)

		.value("MISSIONAI_CLAIM_TERRITORY", MISSIONAI_CLAIM_TERRITORY)
		.value("MISSIONAI_HURRY_FOOD", MISSIONAI_HURRY_FOOD)
		.value("MISSIONAI_INQUISITION", MISSIONAI_INQUISITION)
		.value("MISSIONAI_HUNT", MISSIONAI_HUNT)
	;

	// any additions need to be reflected in GlobalTypes.xml
	python::enum_<CommandTypes>("CommandTypes")
		.value("NO_COMMAND", NO_COMMAND)
		.value("COMMAND_PROMOTION", COMMAND_PROMOTION)
		.value("COMMAND_UPGRADE", COMMAND_UPGRADE)
		.value("COMMAND_AUTOMATE", COMMAND_AUTOMATE)
		.value("COMMAND_WAKE", COMMAND_WAKE)
		.value("COMMAND_CANCEL", COMMAND_CANCEL)
		.value("COMMAND_CANCEL_ALL", COMMAND_CANCEL_ALL)
		.value("COMMAND_STOP_AUTOMATION", COMMAND_STOP_AUTOMATION)
		.value("COMMAND_DELETE", COMMAND_DELETE)
		.value("COMMAND_GIFT", COMMAND_GIFT)
		.value("COMMAND_LOAD", COMMAND_LOAD)
		.value("COMMAND_LOAD_UNIT", COMMAND_LOAD_UNIT)
		.value("COMMAND_UNLOAD", COMMAND_UNLOAD)
		.value("COMMAND_UNLOAD_ALL", COMMAND_UNLOAD_ALL)
		.value("COMMAND_HOTKEY", COMMAND_HOTKEY)
		.value("COMMAND_MERGE", COMMAND_MERGE)
		.value("COMMAND_SPLIT", COMMAND_SPLIT)
		.value("COMMAND_STATUS", COMMAND_STATUS)
		.value("COMMAND_ARREST", COMMAND_ARREST)
		.value("COMMAND_AMBUSH", COMMAND_AMBUSH)
		.value("NUM_COMMAND_TYPES", NUM_COMMAND_TYPES)
	;

	python::enum_<ControlTypes>("ControlTypes")
		.value("NO_CONTROL", NO_CONTROL)
		.value("CONTROL_CENTERONSELECTION", CONTROL_CENTERONSELECTION)
		.value("CONTROL_SELECTYUNITTYPE", CONTROL_SELECTYUNITTYPE)
		.value("CONTROL_SELECTYUNITALL", CONTROL_SELECTYUNITALL)
		.value("CONTROL_SELECTCITY", CONTROL_SELECTCITY)
		.value("CONTROL_SELECTCAPITAL", CONTROL_SELECTCAPITAL)
		.value("CONTROL_NEXTCITY", CONTROL_NEXTCITY)
		.value("CONTROL_PREVCITY", CONTROL_PREVCITY)
		.value("CONTROL_NEXTUNIT", CONTROL_NEXTUNIT)
		.value("CONTROL_PREVUNIT", CONTROL_PREVUNIT)
		.value("CONTROL_CYCLEUNIT", CONTROL_CYCLEUNIT)
		.value("CONTROL_CYCLEUNIT_ALT", CONTROL_CYCLEUNIT_ALT)
		.value("CONTROL_CYCLEWORKER", CONTROL_CYCLEWORKER)
		.value("CONTROL_LASTUNIT", CONTROL_LASTUNIT)
		.value("CONTROL_ENDTURN", CONTROL_ENDTURN)
		.value("CONTROL_ENDTURN_ALT", CONTROL_ENDTURN_ALT)
		.value("CONTROL_FORCEENDTURN", CONTROL_FORCEENDTURN)
		.value("CONTROL_AUTOMOVES", CONTROL_AUTOMOVES)
		.value("CONTROL_PING", CONTROL_PING)
		.value("CONTROL_SIGN", CONTROL_SIGN)
		.value("CONTROL_GRID", CONTROL_GRID)
		.value("CONTROL_YIELDS", CONTROL_YIELDS)
		.value("CONTROL_RESOURCE_ALL", CONTROL_RESOURCE_ALL)
		.value("CONTROL_UNIT_ICONS", CONTROL_UNIT_ICONS)
		.value("CONTROL_GLOBELAYER", CONTROL_GLOBELAYER)
		.value("CONTROL_LOAD_GAME", CONTROL_LOAD_GAME)
		.value("CONTROL_OPTIONS_SCREEN", CONTROL_OPTIONS_SCREEN)
		.value("CONTROL_RETIRE", CONTROL_RETIRE)
		.value("CONTROL_SAVE_GROUP", CONTROL_SAVE_GROUP)
		.value("CONTROL_SAVE_NORMAL", CONTROL_SAVE_NORMAL)
		.value("CONTROL_QUICK_SAVE", CONTROL_QUICK_SAVE)
		.value("CONTROL_QUICK_LOAD", CONTROL_QUICK_LOAD)
		.value("CONTROL_ORTHO_CAMERA", CONTROL_ORTHO_CAMERA)
		.value("CONTROL_CYCLE_CAMERA_FLYING_MODES", CONTROL_CYCLE_CAMERA_FLYING_MODES)
		.value("CONTROL_ISOMETRIC_CAMERA_LEFT", CONTROL_ISOMETRIC_CAMERA_LEFT)
		.value("CONTROL_ISOMETRIC_CAMERA_RIGHT", CONTROL_ISOMETRIC_CAMERA_RIGHT)
		.value("CONTROL_FLYING_CAMERA", CONTROL_FLYING_CAMERA)
		.value("CONTROL_MOUSE_FLYING_CAMERA", CONTROL_MOUSE_FLYING_CAMERA)
		.value("CONTROL_TOP_DOWN_CAMERA", CONTROL_TOP_DOWN_CAMERA)
		.value("CONTROL_CIVILOPEDIA", CONTROL_CIVILOPEDIA)
		.value("CONTROL_RELIGION_SCREEN", CONTROL_RELIGION_SCREEN)
		.value("CONTROL_CORPORATION_SCREEN", CONTROL_CORPORATION_SCREEN)
		.value("CONTROL_CIVICS_SCREEN", CONTROL_CIVICS_SCREEN)
		.value("CONTROL_FOREIGN_SCREEN", CONTROL_FOREIGN_SCREEN)
		.value("CONTROL_FINANCIAL_SCREEN", CONTROL_FINANCIAL_SCREEN)
		.value("CONTROL_MILITARY_SCREEN", CONTROL_MILITARY_SCREEN)
		.value("CONTROL_TECH_CHOOSER", CONTROL_TECH_CHOOSER)
		.value("CONTROL_TURN_LOG", CONTROL_TURN_LOG)
		.value("CONTROL_CHAT_ALL", CONTROL_CHAT_ALL)
		.value("CONTROL_CHAT_TEAM", CONTROL_CHAT_TEAM)
		.value("CONTROL_DOMESTIC_SCREEN", CONTROL_DOMESTIC_SCREEN)
		.value("CONTROL_VICTORY_SCREEN", CONTROL_VICTORY_SCREEN)
		.value("CONTROL_INFO", CONTROL_INFO)
		.value("CONTROL_GLOBE_VIEW", CONTROL_GLOBE_VIEW)
		.value("CONTROL_DETAILS", CONTROL_DETAILS)
		.value("CONTROL_ADMIN_DETAILS", CONTROL_ADMIN_DETAILS)
		.value("CONTROL_HALL_OF_FAME", CONTROL_HALL_OF_FAME)
		.value("CONTROL_WORLD_BUILDER", CONTROL_WORLD_BUILDER)
		.value("CONTROL_DIPLOMACY", CONTROL_DIPLOMACY)
		.value("CONTROL_SELECT_HEALTHY", CONTROL_SELECT_HEALTHY)
		.value("CONTROL_ESPIONAGE_SCREEN", CONTROL_ESPIONAGE_SCREEN)
		.value("CONTROL_FREE_COLONY", CONTROL_FREE_COLONY)

		.value("NUM_CONTROL_TYPES", NUM_CONTROL_TYPES)
	;

	python::enum_<PromotionTypes>("PromotionTypes").value("NO_PROMOTION", NO_PROMOTION);

	python::enum_<TechTypes>("TechTypes").value("NO_TECH", NO_TECH);

	python::enum_<SpecialistTypes>("SpecialistTypes").value("NO_SPECIALIST", NO_SPECIALIST);

	python::enum_<ReligionTypes>("ReligionTypes").value("NO_RELIGION", NO_RELIGION);

	python::enum_<HeritageTypes>("HeritageTypes").value("NO_HERITAGE", NO_HERITAGE);

	python::enum_<CorporationTypes>("CorporationTypes").value("NO_CORPORATION", NO_CORPORATION);

	python::enum_<HurryTypes>("HurryTypes").value("NO_HURRY", NO_HURRY);

	python::enum_<UpkeepTypes>("UpkeepTypes").value("NO_UPKEEP", NO_UPKEEP);

	python::enum_<CultureLevelTypes>("CultureLevelTypes").value("NO_CULTURELEVEL", NO_CULTURELEVEL);

	python::enum_<CivicOptionTypes>("CivicOptionTypes").value("NO_CIVICOPTION", NO_CIVICOPTION);

	python::enum_<CivicTypes>("CivicTypes").value("NO_CIVIC", NO_CIVIC);

	python::enum_<WarPlanTypes>("WarPlanTypes")
		.value("NO_WARPLAN", NO_WARPLAN)
		.value("WARPLAN_ATTACKED_RECENT", WARPLAN_ATTACKED_RECENT)
		.value("WARPLAN_ATTACKED", WARPLAN_ATTACKED)
		.value("WARPLAN_PREPARING_LIMITED", WARPLAN_PREPARING_LIMITED)
		.value("WARPLAN_PREPARING_TOTAL", WARPLAN_PREPARING_TOTAL)
		.value("WARPLAN_LIMITED", WARPLAN_LIMITED)
		.value("WARPLAN_TOTAL", WARPLAN_TOTAL)
		.value("WARPLAN_DOGPILE", WARPLAN_DOGPILE)
	;

	python::enum_<AreaAITypes>("AreaAITypes")
		.value("NO_AREAAI", NO_AREAAI)
		.value("AREAAI_OFFENSIVE", AREAAI_OFFENSIVE)
		.value("AREAAI_DEFENSIVE", AREAAI_DEFENSIVE)
		.value("AREAAI_MASSING", AREAAI_MASSING)
		.value("AREAAI_ASSAULT", AREAAI_ASSAULT)
		.value("AREAAI_NEUTRAL", AREAAI_NEUTRAL)
	;

	python::enum_<EndTurnButtonStates>("EndTurnButtonStates")
		.value("END_TURN_GO", END_TURN_GO)
		.value("END_TURN_OVER_HIGHLIGHT", END_TURN_OVER_HIGHLIGHT)
		.value("END_TURN_OVER_DARK", END_TURN_OVER_DARK)
		.value("NUM_END_TURN_STATES", NUM_END_TURN_STATES)
	;

	python::enum_<FogOfWarModeTypes>("FogOfWarModeTypes")
		.value("FOGOFWARMODE_OFF", FOGOFWARMODE_OFF)
		.value("FOGOFWARMODE_UNEXPLORED", FOGOFWARMODE_UNEXPLORED)
		.value("NUM_FOGOFWARMODE_TYPES", NUM_FOGOFWARMODE_TYPES)
	;

	python::enum_<AnimationTypes>("AnimationTypes")
		.value("NONE_ANIMATION", NONE_ANIMATION)
		.value("BONUSANIMATION_UNIMPROVED", BONUSANIMATION_UNIMPROVED)
		.value("BONUSANIMATION_NOT_WORKED", BONUSANIMATION_NOT_WORKED)
		.value("BONUSANIMATION_WORKED", BONUSANIMATION_WORKED)
		.value("IMPROVEMENTANIMATION_OFF", IMPROVEMENTANIMATION_OFF)
		.value("IMPROVEMENTANIMATION_ON", IMPROVEMENTANIMATION_ON)
		.value("IMPROVEMENTANIMATION_OFF_EXTRA", IMPROVEMENTANIMATION_OFF_EXTRA)
		.value("IMPROVEMENTANIMATION_ON_EXTRA_1", IMPROVEMENTANIMATION_ON_EXTRA_1)
		.value("IMPROVEMENTANIMATION_ON_EXTRA_2", IMPROVEMENTANIMATION_ON_EXTRA_2)
		.value("IMPROVEMENTANIMATION_ON_EXTRA_3", IMPROVEMENTANIMATION_ON_EXTRA_3)
		.value("IMPROVEMENTANIMATION_ON_EXTRA_4", IMPROVEMENTANIMATION_ON_EXTRA_4)
	;

	python::enum_<EntityEventTypes>("EntityEventTypes").value("ENTITY_EVENT_NONE", ENTITY_EVENT_NONE);

	python::enum_<AnimationPathTypes>("AnimationPathTypes")
		.value( "ANIMATIONPATH_NONE", ANIMATIONPATH_NONE )
		.value( "ANIMATIONPATH_IDLE", ANIMATIONPATH_IDLE )
		.value( "ANIMATIONPATH_MOVE", ANIMATIONPATH_MOVE )
		.value( "ANIMATIONPATH_RANDOMIZE_ANIMATION_SET", ANIMATIONPATH_RANDOMIZE_ANIMATION_SET )
		.value( "ANIMATIONPATH_NUKE_STRIKE", ANIMATIONPATH_NUKE_STRIKE )
		.value( "ANIMATIONPATH_MELEE_STRIKE", ANIMATIONPATH_MELEE_STRIKE )
		.value( "ANIMATIONPATH_MELEE_HURT", ANIMATIONPATH_MELEE_HURT )
		.value( "ANIMATIONPATH_MELEE_DIE", ANIMATIONPATH_MELEE_DIE )
		.value( "ANIMATIONPATH_MELEE_FORTIFIED", ANIMATIONPATH_MELEE_FORTIFIED )
		.value( "ANIMATIONPATH_MELEE_DIE_FADE", ANIMATIONPATH_MELEE_DIE_FADE )
		.value( "ANIMATIONPATH_RANGED_STRIKE", ANIMATIONPATH_RANGED_STRIKE )
		.value( "ANIMATIONPATH_RANGED_DIE", ANIMATIONPATH_RANGED_DIE )
		.value( "ANIMATIONPATH_RANGED_FORTIFIED", ANIMATIONPATH_RANGED_FORTIFIED )
		.value( "ANIMATIONPATH_RANGED_RUNHIT", ANIMATIONPATH_RANGED_RUNHIT )
		.value( "ANIMATIONPATH_RANGED_RUNDIE", ANIMATIONPATH_RANGED_RUNDIE )
		.value( "ANIMATIONPATH_RANGED_DIE_FADE", ANIMATIONPATH_RANGED_DIE_FADE )
		.value( "ANIMATIONPATH_LEADER_COMMAND", ANIMATIONPATH_LEADER_COMMAND )
		.value( "ANIMATIONPATH_AIRFADEIN", ANIMATIONPATH_AIRFADEIN )
		.value( "ANIMATIONPATH_AIRFADEOUT", ANIMATIONPATH_AIRFADEOUT )
		.value( "ANIMATIONPATH_AIRSTRIKE", ANIMATIONPATH_AIRSTRIKE )
		.value( "ANIMATIONPATH_AIRBOMB", ANIMATIONPATH_AIRBOMB )
	;

	python::enum_<AnimationCategoryTypes>("AnimationCategoryTypes").value("ANIMCAT_NONE", ANIMCAT_NONE);

	python::enum_<CursorTypes>("CursorTypes").value("NO_CURSOR", NO_CURSOR);

	python::enum_<TradeableItems>("TradeableItems")
		.value("NO_TRADEABLE_ITEMS", TRADE_ITEM_NONE)
		.value("TRADE_GOLD", TRADE_GOLD)
		.value("TRADE_GOLD_PER_TURN", TRADE_GOLD_PER_TURN)
		.value("TRADE_MAPS", TRADE_MAPS)
		.value("TRADE_VASSAL", TRADE_VASSAL)
		.value("TRADE_SURRENDER", TRADE_SURRENDER)
		.value("TRADE_OPEN_BORDERS", TRADE_OPEN_BORDERS)
		.value("TRADE_DEFENSIVE_PACT", TRADE_DEFENSIVE_PACT)
		.value("TRADE_PERMANENT_ALLIANCE", TRADE_PERMANENT_ALLIANCE)
		.value("TRADE_PEACE_TREATY", TRADE_PEACE_TREATY)
		.value("NUM_BASIC_ITEMS", NUM_BASIC_ITEMS)
		.value("TRADE_TECHNOLOGIES", TRADE_TECHNOLOGIES)
		.value("TRADE_RESOURCES", TRADE_RESOURCES)
		.value("TRADE_CITIES", TRADE_CITIES)
		.value("TRADE_PEACE", TRADE_PEACE)
		.value("TRADE_WAR", TRADE_WAR)
		.value("TRADE_EMBARGO", TRADE_EMBARGO)
		.value("TRADE_CIVIC", TRADE_CIVIC)
		.value("TRADE_RELIGION", TRADE_RELIGION)
		.value("TRADE_EMBASSY", TRADE_EMBASSY)
		.value("TRADE_WORKER", TRADE_WORKER)
		.value("TRADE_MILITARY_UNIT", TRADE_MILITARY_UNIT)
		.value("TRADE_CONTACT", TRADE_CONTACT)
		.value("TRADE_CORPORATION", TRADE_CORPORATION)
		.value("TRADE_SECRETARY_GENERAL_VOTE", TRADE_SECRETARY_GENERAL_VOTE)
		.value("TRADE_PLEDGE_VOTE", TRADE_PLEDGE_VOTE)
		.value("TRADE_SECRETARY_GENERAL_VOTE", TRADE_SECRETARY_GENERAL_VOTE)
		.value("TRADE_PLEDGE_VOTE", TRADE_PLEDGE_VOTE)
		.value("TRADE_RITE_OF_PASSAGE", TRADE_RITE_OF_PASSAGE)
		.value("TRADE_FREE_TRADE_ZONE", TRADE_FREE_TRADE_ZONE)
		.value("NUM_TRADEABLE_HEADINGS", NUM_TRADEABLE_HEADINGS)
		.value("NUM_TRADEABLE_ITEMS", NUM_TRADEABLE_ITEMS)
	;

	python::enum_<DiploEventTypes>("DiploEventTypes")

		.value("NO_DIPLOEVENT", NO_DIPLOEVENT)
		.value("DIPLOEVENT_CONTACT", DIPLOEVENT_CONTACT)
		.value("DIPLOEVENT_AI_CONTACT", DIPLOEVENT_AI_CONTACT)
		.value("DIPLOEVENT_FAILED_CONTACT", DIPLOEVENT_FAILED_CONTACT)
		.value("DIPLOEVENT_GIVE_HELP", DIPLOEVENT_GIVE_HELP)
		.value("DIPLOEVENT_REFUSED_HELP", DIPLOEVENT_REFUSED_HELP)
		.value("DIPLOEVENT_ACCEPT_DEMAND", DIPLOEVENT_ACCEPT_DEMAND)
		.value("DIPLOEVENT_REJECTED_DEMAND", DIPLOEVENT_REJECTED_DEMAND)
		.value("DIPLOEVENT_DEMAND_WAR", DIPLOEVENT_DEMAND_WAR)
		.value("DIPLOEVENT_CONVERT", DIPLOEVENT_CONVERT)
		.value("DIPLOEVENT_NO_CONVERT", DIPLOEVENT_NO_CONVERT)
		.value("DIPLOEVENT_REVOLUTION", DIPLOEVENT_REVOLUTION)
		.value("DIPLOEVENT_NO_REVOLUTION", DIPLOEVENT_NO_REVOLUTION)
		.value("DIPLOEVENT_JOIN_WAR", DIPLOEVENT_JOIN_WAR)
		.value("DIPLOEVENT_NO_JOIN_WAR", DIPLOEVENT_NO_JOIN_WAR)
		.value("DIPLOEVENT_STOP_TRADING", DIPLOEVENT_STOP_TRADING)
		.value("DIPLOEVENT_NO_STOP_TRADING", DIPLOEVENT_NO_STOP_TRADING)
		.value("DIPLOEVENT_ASK_HELP", DIPLOEVENT_ASK_HELP)
		.value("DIPLOEVENT_MADE_DEMAND", DIPLOEVENT_MADE_DEMAND)
		.value("DIPLOEVENT_RESEARCH_TECH", DIPLOEVENT_RESEARCH_TECH)
		.value("DIPLOEVENT_TARGET_CITY", DIPLOEVENT_TARGET_CITY)
		.value("DIPLOEVENT_MADE_DEMAND_VASSAL", DIPLOEVENT_MADE_DEMAND_VASSAL)
		.value("DIPLOEVENT_MAKE_PEACE_WITH", DIPLOEVENT_MAKE_PEACE_WITH)
		.value("DIPLOEVENT_NO_MAKE_PEACE_WITH", DIPLOEVENT_NO_MAKE_PEACE_WITH)
		.value("DIPLOEVENT_DO_NOT_BOTHER", DIPLOEVENT_DO_NOT_BOTHER)
		.value("DIPLOEVENT_RESUME_BOTHER", DIPLOEVENT_RESUME_BOTHER)
		.value("NUM_DIPLOEVENT_TYPES", NUM_DIPLOEVENT_TYPES)
	;

	python::enum_<DiploCommentTypes>("DiploCommentTypes")
		.value("NO_DIPLOCOMMENT", NO_DIPLOCOMMENT)
	;

	python::enum_<NetContactTypes>("NetContactTypes")
		.value("NO_NETCONTACT", NO_NETCONTACT)
		.value("NETCONTACT_INITIAL", NETCONTACT_INITIAL)
		.value("NETCONTACT_RESPONSE", NETCONTACT_RESPONSE)
		.value("NETCONTACT_ESTABLISHED", NETCONTACT_ESTABLISHED)
		.value("NETCONTACT_BUSY", NETCONTACT_BUSY)
		.value("NUM_NETCONTACT_TYPES", NUM_NETCONTACT_TYPES)
	;

	python::enum_<ContactTypes>("ContactTypes")
		.value("CONTACT_RELIGION_PRESSURE", CONTACT_RELIGION_PRESSURE)
		.value("CONTACT_CIVIC_PRESSURE", CONTACT_CIVIC_PRESSURE)
		.value("CONTACT_JOIN_WAR", CONTACT_JOIN_WAR)
		.value("CONTACT_STOP_TRADING", CONTACT_STOP_TRADING)
		.value("CONTACT_GIVE_HELP", CONTACT_GIVE_HELP)
		.value("CONTACT_ASK_FOR_HELP", CONTACT_ASK_FOR_HELP)
		.value("CONTACT_DEMAND_TRIBUTE", CONTACT_DEMAND_TRIBUTE)
		.value("CONTACT_OPEN_BORDERS", CONTACT_OPEN_BORDERS)
		.value("CONTACT_DEFENSIVE_PACT", CONTACT_DEFENSIVE_PACT)
		.value("CONTACT_PERMANENT_ALLIANCE", CONTACT_PERMANENT_ALLIANCE)
		.value("CONTACT_PEACE_TREATY", CONTACT_PEACE_TREATY)
		.value("CONTACT_TRADE_TECH", CONTACT_TRADE_TECH)
		.value("CONTACT_TRADE_BONUS", CONTACT_TRADE_BONUS)
		.value("CONTACT_TRADE_MAP", CONTACT_TRADE_MAP)
		.value("CONTACT_PEACE_PRESSURE", CONTACT_PEACE_PRESSURE)
		.value("CONTACT_EMBASSY", CONTACT_EMBASSY)
		.value("CONTACT_TRADE_STOP_TRADING", CONTACT_TRADE_STOP_TRADING)
		.value("CONTACT_TRADE_JOIN_WAR", CONTACT_TRADE_JOIN_WAR)
		.value("CONTACT_SECRETARY_GENERAL_VOTE", CONTACT_SECRETARY_GENERAL_VOTE)
		.value("CONTACT_TRADE_MILITARY_UNITS", CONTACT_TRADE_MILITARY_UNITS)
		.value("CONTACT_TRADE_WORKERS", CONTACT_TRADE_WORKERS)
		.value("CONTACT_TRADE_CONTACTS", CONTACT_TRADE_CONTACTS)
		.value("CONTACT_TRADE_CORPORATION", CONTACT_TRADE_CORPORATION)
		.value("CONTACT_TRADE_BUY_WAR", CONTACT_TRADE_BUY_WAR)

		.value("NUM_CONTACT_TYPES", NUM_CONTACT_TYPES)
	;

	python::enum_<MemoryTypes>("MemoryTypes")
		.value("MEMORY_DECLARED_WAR", MEMORY_DECLARED_WAR)
		.value("MEMORY_DECLARED_WAR_ON_FRIEND", MEMORY_DECLARED_WAR_ON_FRIEND)
		.value("MEMORY_HIRED_WAR_ALLY", MEMORY_HIRED_WAR_ALLY)
		.value("MEMORY_NUKED_US", MEMORY_NUKED_US)
		.value("MEMORY_NUKED_FRIEND", MEMORY_NUKED_FRIEND)
		.value("MEMORY_USED_NUKE", MEMORY_USED_NUKE)
		.value("MEMORY_RAZED_CITY", MEMORY_RAZED_CITY)
		.value("MEMORY_RAZED_HOLY_CITY", MEMORY_RAZED_HOLY_CITY)
		.value("MEMORY_SPY_CAUGHT", MEMORY_SPY_CAUGHT)
		.value("MEMORY_GIVE_HELP", MEMORY_GIVE_HELP)
		.value("MEMORY_REFUSED_HELP", MEMORY_REFUSED_HELP)
		.value("MEMORY_ACCEPT_DEMAND", MEMORY_ACCEPT_DEMAND)
		.value("MEMORY_REJECTED_DEMAND", MEMORY_REJECTED_DEMAND)
		.value("MEMORY_ACCEPTED_RELIGION", MEMORY_ACCEPTED_RELIGION)
		.value("MEMORY_DENIED_RELIGION", MEMORY_DENIED_RELIGION)
		.value("MEMORY_ACCEPTED_CIVIC", MEMORY_ACCEPTED_CIVIC)
		.value("MEMORY_DENIED_CIVIC", MEMORY_DENIED_CIVIC)
		.value("MEMORY_ACCEPTED_JOIN_WAR", MEMORY_ACCEPTED_JOIN_WAR)
		.value("MEMORY_DENIED_JOIN_WAR", MEMORY_DENIED_JOIN_WAR)
		.value("MEMORY_ACCEPTED_STOP_TRADING", MEMORY_ACCEPTED_STOP_TRADING)
		.value("MEMORY_DENIED_STOP_TRADING", MEMORY_DENIED_STOP_TRADING)
		.value("MEMORY_STOPPED_TRADING", MEMORY_STOPPED_TRADING)
		.value("MEMORY_STOPPED_TRADING_RECENT", MEMORY_STOPPED_TRADING_RECENT)
		.value("MEMORY_HIRED_TRADE_EMBARGO", MEMORY_HIRED_TRADE_EMBARGO)
		.value("MEMORY_MADE_DEMAND", MEMORY_MADE_DEMAND)
		.value("MEMORY_MADE_DEMAND_RECENT", MEMORY_MADE_DEMAND_RECENT)
		.value("MEMORY_CANCELLED_OPEN_BORDERS", MEMORY_CANCELLED_OPEN_BORDERS)
		.value("MEMORY_TRADED_TECH_TO_US", MEMORY_TRADED_TECH_TO_US)
		.value("MEMORY_RECEIVED_TECH_FROM_ANY", MEMORY_RECEIVED_TECH_FROM_ANY)
		.value("MEMORY_VOTED_AGAINST_US", MEMORY_VOTED_AGAINST_US)
		.value("MEMORY_VOTED_FOR_US", MEMORY_VOTED_FOR_US)
		.value("MEMORY_EVENT_GOOD_TO_US", MEMORY_EVENT_GOOD_TO_US)
		.value("MEMORY_EVENT_BAD_TO_US", MEMORY_EVENT_BAD_TO_US)
		.value("MEMORY_LIBERATED_CITIES", MEMORY_LIBERATED_CITIES)
		.value("MEMORY_RECALLED_AMBASSADOR", MEMORY_RECALLED_AMBASSADOR)
		.value("MEMORY_WARMONGER", MEMORY_WARMONGER)
		.value("MEMORY_MADE_PEACE", MEMORY_MADE_PEACE)
		.value("MEMORY_INQUISITION", MEMORY_INQUISITION)
		.value("MEMORY_SACKED_CITY", MEMORY_SACKED_CITY)
		.value("MEMORY_SACKED_HOLY_CITY", MEMORY_SACKED_HOLY_CITY)

		.value("NUM_MEMORY_TYPES", NUM_MEMORY_TYPES)
	;

	python::enum_<AttitudeTypes>("AttitudeTypes")
		.value("NO_ATTITUDE", NO_ATTITUDE)
		.value("ATTITUDE_FURIOUS", ATTITUDE_FURIOUS)
		.value("ATTITUDE_ANNOYED", ATTITUDE_ANNOYED)
		.value("ATTITUDE_CAUTIOUS", ATTITUDE_CAUTIOUS)
		.value("ATTITUDE_PLEASED", ATTITUDE_PLEASED)
		.value("ATTITUDE_FRIENDLY", ATTITUDE_FRIENDLY)
		.value("NUM_ATTITUDE_TYPES", NUM_ATTITUDE_TYPES)
	;

	python::enum_<LeaderheadAction>("LeaderheadAction")
		.value( "NO_LEADERANIM", NO_LEADERANIM )
		.value( "LEADERANIM_GREETING", LEADERANIM_GREETING )
		.value( "LEADERANIM_FRIENDLY", LEADERANIM_FRIENDLY )
		.value( "LEADERANIM_PLEASED", LEADERANIM_PLEASED )
		.value( "LEADERANIM_CAUTIOUS", LEADERANIM_CAUTIOUS )
		.value( "LEADERANIM_ANNOYED", LEADERANIM_ANNOYED )
		.value( "LEADERANIM_FURIOUS", LEADERANIM_FURIOUS )
		.value( "LEADERANIM_DISAGREE", LEADERANIM_DISAGREE )
		.value( "LEADERANIM_AGREE", LEADERANIM_AGREE )
		.value( "NUM_LEADERANIM_TYPES", NUM_LEADERANIM_TYPES )
	;

	python::enum_<DiplomacyPowerTypes>("DiplomacyPowerTypes")
		.value("NO_DIPLOMACYPOWER", NO_DIPLOMACYPOWER)
		.value("DIPLOMACYPOWER_WEAKER", DIPLOMACYPOWER_WEAKER)
		.value("DIPLOMACYPOWER_EQUAL", DIPLOMACYPOWER_EQUAL)
		.value("DIPLOMACYPOWER_STRONGER", DIPLOMACYPOWER_STRONGER)
		.value("NUM_DIPLOMACYPOWER_TYPES", NUM_DIPLOMACYPOWER_TYPES)
	;

	python::enum_<FeatTypes>("FeatTypes")
		.value("FEAT_UNITCOMBAT_ARCHER", FEAT_UNITCOMBAT_ARCHER)
		.value("FEAT_UNITCOMBAT_MOUNTED", FEAT_UNITCOMBAT_MOUNTED)
		.value("FEAT_UNITCOMBAT_MELEE", FEAT_UNITCOMBAT_MELEE)
		.value("FEAT_UNITCOMBAT_SIEGE", FEAT_UNITCOMBAT_SIEGE)
		.value("FEAT_UNITCOMBAT_GUN", FEAT_UNITCOMBAT_GUN)
		.value("FEAT_UNITCOMBAT_HELICOPTER", FEAT_UNITCOMBAT_HELICOPTER)
		.value("FEAT_UNITCOMBAT_NAVAL", FEAT_UNITCOMBAT_NAVAL)
		.value("FEAT_UNIT_PRIVATEER", FEAT_UNIT_PRIVATEER)
		.value("FEAT_UNIT_SPY", FEAT_UNIT_SPY)
		.value("FEAT_NATIONAL_WONDER", FEAT_NATIONAL_WONDER)
		.value("FEAT_TRADE_ROUTE", FEAT_TRADE_ROUTE)
		.value("FEAT_COPPER_CONNECTED", FEAT_COPPER_CONNECTED)
		.value("FEAT_HORSE_CONNECTED", FEAT_HORSE_CONNECTED)
		.value("FEAT_IRON_CONNECTED", FEAT_IRON_CONNECTED)
		.value("FEAT_LUXURY_CONNECTED", FEAT_LUXURY_CONNECTED)
		.value("FEAT_FOOD_CONNECTED", FEAT_FOOD_CONNECTED)
		.value("FEAT_POPULATION_HALF_MILLION", FEAT_POPULATION_HALF_MILLION)
		.value("FEAT_POPULATION_1_MILLION", FEAT_POPULATION_1_MILLION)
		.value("FEAT_POPULATION_2_MILLION", FEAT_POPULATION_2_MILLION)
		.value("FEAT_POPULATION_5_MILLION", FEAT_POPULATION_5_MILLION)
		.value("FEAT_POPULATION_10_MILLION", FEAT_POPULATION_10_MILLION)
		.value("FEAT_POPULATION_20_MILLION", FEAT_POPULATION_20_MILLION)
		.value("FEAT_POPULATION_50_MILLION", FEAT_POPULATION_50_MILLION)
		.value("FEAT_POPULATION_100_MILLION", FEAT_POPULATION_100_MILLION)
		.value("FEAT_POPULATION_200_MILLION", FEAT_POPULATION_200_MILLION)
		.value("FEAT_POPULATION_500_MILLION", FEAT_POPULATION_500_MILLION)
		.value("FEAT_POPULATION_1_BILLION", FEAT_POPULATION_1_BILLION)
		.value("FEAT_POPULATION_2_BILLION", FEAT_POPULATION_2_BILLION)
		.value("FEAT_CORPORATION_ENABLED", FEAT_CORPORATION_ENABLED)
		.value("FEAT_PAD", FEAT_PAD)
		.value("NUM_FEAT_TYPES", NUM_FEAT_TYPES)
	;

	python::enum_<SaveGameTypes>("SaveGameTypes")
		.value("SAVEGAME_NONE", SAVEGAME_NONE)
		.value("SAVEGAME_AUTO", SAVEGAME_AUTO)
		.value("SAVEGAME_RECOVERY", SAVEGAME_RECOVERY)
		.value("SAVEGAME_QUICK", SAVEGAME_QUICK)
		.value("SAVEGAME_NORMAL", SAVEGAME_NORMAL)
		.value("SAVEGAME_GROUP", SAVEGAME_GROUP)
		.value("SAVEGAME_DROP_QUIT", SAVEGAME_DROP_QUIT)
		.value("SAVEGAME_DROP_CONTINUE", SAVEGAME_DROP_CONTINUE)
		.value("SAVEGAME_PBEM", SAVEGAME_PBEM)
		.value("SAVEGAME_REPLAY", SAVEGAME_REPLAY)
		.value("NUM_SAVEGAME_TYPES", NUM_SAVEGAME_TYPES)
	;

	python::enum_<GameType>("GameType")
		.value("GAME_NONE", GAME_NONE)
		.value("GAME_SP_NEW", GAME_SP_NEW)
		.value("GAME_SP_SCENARIO", GAME_SP_SCENARIO)
		.value("GAME_SP_LOAD", GAME_SP_LOAD)
		.value("GAME_MP_NEW", GAME_MP_NEW)
		.value("GAME_MP_SCENARIO", GAME_MP_SCENARIO)
		.value("GAME_MP_LOAD", GAME_MP_LOAD)
		.value("GAME_HOTSEAT_NEW", GAME_HOTSEAT_NEW)
		.value("GAME_HOTSEAT_SCENARIO", GAME_HOTSEAT_SCENARIO)
		.value("GAME_HOTSEAT_LOAD", GAME_HOTSEAT_LOAD)
		.value("GAME_PBEM_NEW", GAME_PBEM_NEW)
		.value("GAME_PBEM_SCENARIO", GAME_PBEM_SCENARIO)
		.value("GAME_PBEM_LOAD", GAME_PBEM_LOAD)
		.value("GAME_REPLAY", GAME_REPLAY)
		.value("NUM_GAMETYPES", NUM_GAMETYPES)
	;

	python::enum_<GameMode>("GameMode")
		.value("NO_GAMEMODE", NO_GAMEMODE)
		.value("GAMEMODE_NORMAL", GAMEMODE_NORMAL)
		.value("GAMEMODE_PITBOSS", GAMEMODE_PITBOSS)
		.value("NUM_GAMEMODES", NUM_GAMEMODES)
	;

	python::enum_<InterfaceVisibility>("InterfaceVisibility")
		.value("INTERFACE_SHOW", INTERFACE_SHOW)
		.value("INTERFACE_HIDE", INTERFACE_HIDE)
		.value("INTERFACE_HIDE_ALL", INTERFACE_HIDE_ALL)
		.value("INTERFACE_MINIMAP_ONLY", INTERFACE_MINIMAP_ONLY)
		.value("INTERFACE_ADVANCED_START", INTERFACE_ADVANCED_START)
	;

	python::enum_<GenericButtonSizes>("GenericButtonSizes")
		.value("BUTTON_SIZE_46", BUTTON_SIZE_46)
		.value("BUTTON_SIZE_32", BUTTON_SIZE_32)
		.value("BUTTON_SIZE_24", BUTTON_SIZE_24)
		.value("BUTTON_SIZE_16", BUTTON_SIZE_16)
		.value("BUTTON_SIZE_CUSTOM", BUTTON_SIZE_CUSTOM)
	;

	python::enum_<WorldBuilderPopupTypes>("WorldBuilderPopupTypes")
		.value("WBPOPUP_NONE", WBPOPUP_NONE)
		.value("WBPOPUP_START", WBPOPUP_START)
		.value("WBPOPUP_CITY", WBPOPUP_CITY)
		.value("WBPOPUP_UNIT", WBPOPUP_UNIT)
		.value("WBPOPUP_PLAYER", WBPOPUP_PLAYER)
		.value("WBPOPUP_PLOT", WBPOPUP_PLOT)
		.value("WBPOPUP_TERRAIN", WBPOPUP_TERRAIN)
		.value("WBPOPUP_FEATURE", WBPOPUP_FEATURE)
		.value("WBPOPUP_IMPROVEMENT", WBPOPUP_IMPROVEMENT)
		.value("WBPOPUP_GAME", WBPOPUP_GAME)
		.value("NUM_WBPOPUP", NUM_WBPOPUP)
	;

	python::enum_<EventType>("EventType")
		.value("EVT_LBUTTONDOWN", EVT_LBUTTONDOWN)
		.value("EVT_LBUTTONDBLCLICK", EVT_LBUTTONDBLCLICK)
		.value("EVT_RBUTTONDOWN", EVT_RBUTTONDOWN)
		.value("EVT_BACK", EVT_BACK)
		.value("EVT_FORWARD", EVT_FORWARD)
		.value("EVT_KEYDOWN", EVT_KEYDOWN)
		.value("EVT_KEYUP", EVT_KEYUP)
	;

	python::enum_<LoadType>("LoadType")
		.value("LOAD_NORMAL", LOAD_NORMAL)
		.value("LOAD_INIT", LOAD_INIT)
		.value("LOAD_SETUP", LOAD_SETUP)
		.value("LOAD_GAMETYPE", LOAD_GAMETYPE)
		.value("LOAD_REPLAY", LOAD_REPLAY)
	;

	python::enum_<FontTypes>("FontTypes")
		.value("TITLE_FONT", TITLE_FONT)
		.value("GAME_FONT", GAME_FONT)
		.value("SMALL_FONT", SMALL_FONT)
		.value("MENU_FONT", MENU_FONT)
		.value("MENU_HIGHLIGHT_FONT", MENU_HIGHLIGHT_FONT)
	;

	python::enum_<PanelStyles>("PanelStyles")
		.value("PANEL_STYLE_STANDARD",PANEL_STYLE_STANDARD)
		.value("PANEL_STYLE_SOLID",PANEL_STYLE_SOLID)
		.value("PANEL_STYLE_EMPTY",PANEL_STYLE_EMPTY)
		.value("PANEL_STYLE_FLAT",PANEL_STYLE_FLAT)
		.value("PANEL_STYLE_IN",PANEL_STYLE_IN)
		.value("PANEL_STYLE_OUT",PANEL_STYLE_OUT)
		.value("PANEL_STYLE_EXTERNAL",PANEL_STYLE_EXTERNAL)
		.value("PANEL_STYLE_DEFAULT",PANEL_STYLE_DEFAULT)

		.value("PANEL_STYLE_CIVILPEDIA",PANEL_STYLE_CIVILPEDIA)
		.value("PANEL_STYLE_STONE",PANEL_STYLE_STONE)
		.value("PANEL_STYLE_BLUELARGE",PANEL_STYLE_BLUELARGE)
		.value("PANEL_STYLE_UNITSTAT",PANEL_STYLE_UNITSTAT)
		.value("PANEL_STYLE_BLUE50",PANEL_STYLE_BLUE50)

		.value("PANEL_STYLE_TOPBAR",PANEL_STYLE_TOPBAR)
		.value("PANEL_STYLE_BOTTOMBAR",PANEL_STYLE_BOTTOMBAR)
		.value("PANEL_STYLE_TECH",PANEL_STYLE_TECH)

		.value("PANEL_STYLE_GAMEHUD_LEFT",PANEL_STYLE_GAMEHUD_LEFT)
		.value("PANEL_STYLE_GAMEHUD_RIGHT",PANEL_STYLE_GAMEHUD_RIGHT)
		.value("PANEL_STYLE_GAMEHUD_CENTER",PANEL_STYLE_GAMEHUD_CENTER)
		.value("PANEL_STYLE_GAMEHUD_STATS",PANEL_STYLE_GAMEHUD_STATS)
		.value("PANEL_STYLE_GAME_MAP",PANEL_STYLE_GAME_MAP)
		.value("PANEL_STYLE_GAME_TOPBAR",PANEL_STYLE_GAME_TOPBAR)
		.value("PANEL_STYLE_HUD_HELP", PANEL_STYLE_HUD_HELP)

		.value("PANEL_STYLE_CITY_LEFT",PANEL_STYLE_CITY_LEFT)
		.value("PANEL_STYLE_CITY_RIGHT",PANEL_STYLE_CITY_RIGHT)
		.value("PANEL_STYLE_CITY_TOP",PANEL_STYLE_CITY_TOP)
		.value("PANEL_STYLE_CITY_TANSHADE",PANEL_STYLE_CITY_TANSHADE)
		.value("PANEL_STYLE_CITY_INFO",PANEL_STYLE_CITY_INFO)
		.value("PANEL_STYLE_CITY_TANTL",PANEL_STYLE_CITY_TANTL)
		.value("PANEL_STYLE_CITY_TANTR",PANEL_STYLE_CITY_TANTR)
		.value("PANEL_STYLE_CITY_COLUMNL",PANEL_STYLE_CITY_COLUMNL)
		.value("PANEL_STYLE_CITY_COLUMNC",PANEL_STYLE_CITY_COLUMNC)
		.value("PANEL_STYLE_CITY_COLUMNR",PANEL_STYLE_CITY_COLUMNR)
		.value("PANEL_STYLE_CITY_TITLE",PANEL_STYLE_CITY_TITLE)

		.value("PANEL_STYLE_DAWN",PANEL_STYLE_DAWN)
		.value("PANEL_STYLE_DAWNTOP",PANEL_STYLE_DAWNTOP)
		.value("PANEL_STYLE_DAWNBOTTOM",PANEL_STYLE_DAWNBOTTOM)

		.value("PANEL_STYLE_MAIN",PANEL_STYLE_MAIN)
		.value("PANEL_STYLE_MAIN_BLACK25",PANEL_STYLE_MAIN_BLACK25)
		.value("PANEL_STYLE_MAIN_BLACK50",PANEL_STYLE_MAIN_BLACK50)
		.value("PANEL_STYLE_MAIN_WHITE",PANEL_STYLE_MAIN_WHITE)
		.value("PANEL_STYLE_MAIN_WHITETAB",PANEL_STYLE_MAIN_WHITETAB)
		.value("PANEL_STYLE_MAIN_TAN",PANEL_STYLE_MAIN_TAN)
		.value("PANEL_STYLE_MAIN_TAN15",PANEL_STYLE_MAIN_TAN15)
		.value("PANEL_STYLE_MAIN_TANL",PANEL_STYLE_MAIN_TANL)
		.value("PANEL_STYLE_MAIN_TANR",PANEL_STYLE_MAIN_TANR)
		.value("PANEL_STYLE_MAIN_TANT",PANEL_STYLE_MAIN_TANT)
		.value("PANEL_STYLE_MAIN_TANB",PANEL_STYLE_MAIN_TANB)
		.value("PANEL_STYLE_MAIN_BOTTOMBAR",PANEL_STYLE_MAIN_BOTTOMBAR)
		.value("PANEL_STYLE_MAIN_SELECT",PANEL_STYLE_MAIN_SELECT)
	;

	python::enum_<ButtonStyles>("ButtonStyles")
		.value("BUTTON_STYLE_STANDARD", BUTTON_STYLE_STANDARD)
		.value("BUTTON_STYLE_ETCHED", BUTTON_STYLE_ETCHED)
		.value("BUTTON_STYLE_FLAT", BUTTON_STYLE_FLAT)
		.value("BUTTON_STYLE_IMAGE", BUTTON_STYLE_IMAGE)
		.value("BUTTON_STYLE_LABEL", BUTTON_STYLE_LABEL)
		.value("BUTTON_STYLE_LINK", BUTTON_STYLE_LINK)
		.value("BUTTON_STYLE_SQUARE", BUTTON_STYLE_SQUARE)
		.value("BUTTON_STYLE_TOOL", BUTTON_STYLE_TOOL)
		.value("BUTTON_STYLE_DEFAULT", BUTTON_STYLE_DEFAULT)

		.value("BUTTON_STYLE_CIRCLE", BUTTON_STYLE_CIRCLE)
		.value("BUTTON_STYLE_CITY_B01", BUTTON_STYLE_CITY_B01)
		.value("BUTTON_STYLE_CITY_B02TL", BUTTON_STYLE_CITY_B02TL)
		.value("BUTTON_STYLE_CITY_B02TR", BUTTON_STYLE_CITY_B02TR)
		.value("BUTTON_STYLE_CITY_B02BL", BUTTON_STYLE_CITY_B02BL)
		.value("BUTTON_STYLE_CITY_B02BR", BUTTON_STYLE_CITY_B02BR)
		.value("BUTTON_STYLE_CITY_B03TL", BUTTON_STYLE_CITY_B03TL)
		.value("BUTTON_STYLE_CITY_B03TC", BUTTON_STYLE_CITY_B03TC)
		.value("BUTTON_STYLE_CITY_B03TR", BUTTON_STYLE_CITY_B03TR)
		.value("BUTTON_STYLE_CITY_B03BL", BUTTON_STYLE_CITY_B03BL)
		.value("BUTTON_STYLE_CITY_B03BC", BUTTON_STYLE_CITY_B03BC)
		.value("BUTTON_STYLE_CITY_B03BR", BUTTON_STYLE_CITY_B03BR)
		.value("BUTTON_STYLE_CITY_FLAT", BUTTON_STYLE_CITY_FLAT)
		.value("BUTTON_STYLE_CITY_PLUS", BUTTON_STYLE_CITY_PLUS)
		.value("BUTTON_STYLE_CITY_MINUS", BUTTON_STYLE_CITY_MINUS)
		.value("BUTTON_STYLE_ARROW_LEFT", BUTTON_STYLE_ARROW_LEFT)
		.value("BUTTON_STYLE_ARROW_RIGHT", BUTTON_STYLE_ARROW_RIGHT)
	;

	python::enum_<TableStyles>("TableStyles")
		.value("TABLE_STYLE_STANDARD", TABLE_STYLE_STANDARD)
		.value("TABLE_STYLE_EMPTY", TABLE_STYLE_EMPTY)
		.value("TABLE_STYLE_ALTEMPTY", TABLE_STYLE_ALTEMPTY)
		.value("TABLE_STYLE_CITY", TABLE_STYLE_CITY)
		.value("TABLE_STYLE_EMPTYSELECTINACTIVE", TABLE_STYLE_EMPTYSELECTINACTIVE)
		.value("TABLE_STYLE_ALTDEFAULT", TABLE_STYLE_ALTDEFAULT)
		.value("TABLE_STYLE_STAGINGROOM", TABLE_STYLE_STAGINGROOM)
	;

	python::enum_<EventContextTypes>("EventContextTypes")
		.value("NO_EVENTCONTEXT", NO_EVENTCONTEXT)
		.value("EVENTCONTEXT_SELF", EVENTCONTEXT_SELF)
		.value("EVENTCONTEXT_ALL", EVENTCONTEXT_ALL)
	;

	python::enum_<TabGroupTypes>("TabGroupTypes")
		.value("NO_TABGROUP", NO_TABGROUP)

		.value("TABGROUP_GAME", TABGROUP_GAME)
		.value("TABGROUP_INPUT", TABGROUP_INPUT)
		.value("TABGROUP_GRAPHICS", TABGROUP_GRAPHICS)
		.value("TABGROUP_AUDIO", TABGROUP_AUDIO)
		.value("TABGROUP_CLOCK", TABGROUP_CLOCK)

		.value("NUM_TABGROUPS", NUM_TABGROUPS)
	;

	python::enum_<ReplayMessageTypes>("ReplayMessageTypes")
		.value("NO_REPLAY_MESSAGE", NO_REPLAY_MESSAGE)

		.value("REPLAY_MESSAGE_MAJOR_EVENT", REPLAY_MESSAGE_MAJOR_EVENT)
		.value("REPLAY_MESSAGE_CITY_FOUNDED", REPLAY_MESSAGE_CITY_FOUNDED)
		.value("REPLAY_MESSAGE_PLOT_OWNER_CHANGE", REPLAY_MESSAGE_PLOT_OWNER_CHANGE)

		.value("NUM_REPLAY_MESSAGE_TYPES", NUM_REPLAY_MESSAGE_TYPES)
	;

	python::enum_<AudioTag>("AudioTag")
		.value("AUDIOTAG_NONE", AUDIOTAG_NONE)
		.value("AUDIOTAG_SOUNDID", AUDIOTAG_SOUNDID)
		.value("AUDIOTAG_CONTEXTID", AUDIOTAG_CONTEXTID)
		.value("AUDIOTAG_SOUNDTYPE", AUDIOTAG_SOUNDTYPE)
		.value("AUDIOTAG_2DSCRIPT", AUDIOTAG_2DSCRIPT)
		.value("AUDIOTAG_3DSCRIPT", AUDIOTAG_3DSCRIPT)
		.value("AUDIOTAG_SOUNDSCAPE", AUDIOTAG_SOUNDSCAPE)
		.value("AUDIOTAG_POSITION", AUDIOTAG_POSITION)
		.value("AUDIOTAG_SCRIPTTYPE", AUDIOTAG_SCRIPTTYPE)
		.value("AUDIOTAG_LOADTYPE", AUDIOTAG_LOADTYPE)
		.value("AUDIOTAG_COUNT", AUDIOTAG_COUNT)
	;

	python::enum_<CivilopediaPageTypes>("CivilopediaPageTypes")
		.value("NO_CIVILOPEDIA_PAGE", NO_CIVILOPEDIA_PAGE)

		.value("CIVILOPEDIA_PAGE_TECH", CIVILOPEDIA_PAGE_TECH)
		.value("CIVILOPEDIA_PAGE_UNIT", CIVILOPEDIA_PAGE_UNIT)
		.value("CIVILOPEDIA_PAGE_BUILDING", CIVILOPEDIA_PAGE_BUILDING)
		.value("CIVILOPEDIA_PAGE_WONDER", CIVILOPEDIA_PAGE_WONDER)
		.value("CIVILOPEDIA_PAGE_BONUS", CIVILOPEDIA_PAGE_BONUS)
		.value("CIVILOPEDIA_PAGE_IMPROVEMENT", CIVILOPEDIA_PAGE_IMPROVEMENT)
		.value("CIVILOPEDIA_PAGE_PROMOTION", CIVILOPEDIA_PAGE_PROMOTION)
		.value("CIVILOPEDIA_PAGE_UNIT_GROUP", CIVILOPEDIA_PAGE_UNIT_GROUP)
		.value("CIVILOPEDIA_PAGE_CIV", CIVILOPEDIA_PAGE_CIV)
		.value("CIVILOPEDIA_PAGE_LEADER", CIVILOPEDIA_PAGE_LEADER)
		.value("CIVILOPEDIA_PAGE_RELIGION", CIVILOPEDIA_PAGE_RELIGION)
		.value("CIVILOPEDIA_PAGE_CORPORATION", CIVILOPEDIA_PAGE_CORPORATION)
		.value("CIVILOPEDIA_PAGE_CIVIC", CIVILOPEDIA_PAGE_CIVIC)
		.value("CIVILOPEDIA_PAGE_PROJECT", CIVILOPEDIA_PAGE_PROJECT)
		.value("CIVILOPEDIA_PAGE_CONCEPT", CIVILOPEDIA_PAGE_CONCEPT)
		.value("CIVILOPEDIA_PAGE_CONCEPT_NEW", CIVILOPEDIA_PAGE_CONCEPT_NEW)
		.value("CIVILOPEDIA_PAGE_SPECIALIST", CIVILOPEDIA_PAGE_SPECIALIST)
		.value("CIVILOPEDIA_PAGE_TERRAIN", CIVILOPEDIA_PAGE_TERRAIN)
		.value("CIVILOPEDIA_PAGE_FEATURE", CIVILOPEDIA_PAGE_FEATURE)
		.value("CIVILOPEDIA_PAGE_HINTS", CIVILOPEDIA_PAGE_HINTS)

		.value("NUM_CIVILOPEDIA_PAGE_TYPES", NUM_CIVILOPEDIA_PAGE_TYPES)
	;

	python::enum_<ActionSubTypes>("ActionSubTypes")
		.value("NO_ACTIONSUBTYPE", NO_ACTIONSUBTYPE)

		.value("ACTIONSUBTYPE_INTERFACEMODE", ACTIONSUBTYPE_INTERFACEMODE)
		.value("ACTIONSUBTYPE_COMMAND", ACTIONSUBTYPE_COMMAND)
		.value("ACTIONSUBTYPE_BUILD", ACTIONSUBTYPE_BUILD)
		.value("ACTIONSUBTYPE_PROMOTION", ACTIONSUBTYPE_PROMOTION)
		.value("ACTIONSUBTYPE_UNIT", ACTIONSUBTYPE_UNIT)
		.value("ACTIONSUBTYPE_RELIGION", ACTIONSUBTYPE_RELIGION)
		.value("ACTIONSUBTYPE_SPECIALIST", ACTIONSUBTYPE_SPECIALIST)
		.value("ACTIONSUBTYPE_BUILDING", ACTIONSUBTYPE_BUILDING)
		.value("ACTIONSUBTYPE_CONTROL", ACTIONSUBTYPE_CONTROL)
		.value("ACTIONSUBTYPE_AUTOMATE", ACTIONSUBTYPE_AUTOMATE)
		.value("ACTIONSUBTYPE_MISSION", ACTIONSUBTYPE_MISSION)
		.value("ACTIONSUBTYPE_HERITAGE", ACTIONSUBTYPE_HERITAGE)

		.value("NUM_ACTIONSUBTYPES", NUM_ACTIONSUBTYPES)
	;

	python::enum_<GameMessageTypes>("GameMessageTypes")
		.value("GAMEMESSAGE_NETWORK_READY", GAMEMESSAGE_NETWORK_READY)
		.value("GAMEMESSAGE_SAVE_GAME_FLAG", GAMEMESSAGE_SAVE_GAME_FLAG)
		.value("GAMEMESSAGE_SAVE_FLAG_ACK", GAMEMESSAGE_SAVE_FLAG_ACK)
		.value("GAMEMESSAGE_VERIFY_VERSION", GAMEMESSAGE_VERIFY_VERSION)
		.value("GAMEMESSAGE_VERSION_NACK", GAMEMESSAGE_VERSION_NACK)
		.value("GAMEMESSAGE_VERSION_WARNING", GAMEMESSAGE_VERSION_WARNING)
		.value("GAMEMESSAGE_GAME_TYPE", GAMEMESSAGE_GAME_TYPE)
		.value("GAMEMESSAGE_ID_ASSIGNMENT", GAMEMESSAGE_ID_ASSIGNMENT)
		.value("GAMEMESSAGE_FILE_INFO", GAMEMESSAGE_FILE_INFO)
		.value("GAMEMESSAGE_PICK_YOUR_CIV", GAMEMESSAGE_PICK_YOUR_CIV)
		.value("GAMEMESSAGE_CIV_CHOICE", GAMEMESSAGE_CIV_CHOICE)
		.value("GAMEMESSAGE_CONFIRM_CIV_CLAIM", GAMEMESSAGE_CONFIRM_CIV_CLAIM)
		.value("GAMEMESSAGE_CLAIM_INFO", GAMEMESSAGE_CLAIM_INFO)
		.value("GAMEMESSAGE_CIV_CHOICE_ACK", GAMEMESSAGE_CIV_CHOICE_ACK)
		.value("GAMEMESSAGE_CIV_CHOICE_NACK", GAMEMESSAGE_CIV_CHOICE_NACK)
		.value("GAMEMESSAGE_CIV_CHOSEN", GAMEMESSAGE_CIV_CHOSEN)
		.value("GAMEMESSAGE_INTERIM_NOTICE", GAMEMESSAGE_INTERIM_NOTICE)
		.value("GAMEMESSAGE_INIT_INFO", GAMEMESSAGE_INIT_INFO)
		.value("GAMEMESSAGE_MAPSCRIPT_CHECK", GAMEMESSAGE_MAPSCRIPT_CHECK)
		.value("GAMEMESSAGE_MAPSCRIPT_ACK", GAMEMESSAGE_MAPSCRIPT_ACK)
		.value("GAMEMESSAGE_LOAD_GAME", GAMEMESSAGE_LOAD_GAME)
		.value("GAMEMESSAGE_PLAYER_ID", GAMEMESSAGE_PLAYER_ID)
		.value("GAMEMESSAGE_SLOT_REASSIGNMENT", GAMEMESSAGE_SLOT_REASSIGNMENT)
		.value("GAMEMESSAGE_PLAYER_INFO", GAMEMESSAGE_PLAYER_INFO)
		.value("GAMEMESSAGE_GAME_INFO", GAMEMESSAGE_GAME_INFO)
		.value("GAMEMESSAGE_REASSIGN_PLAYER", GAMEMESSAGE_REASSIGN_PLAYER)
		.value("GAMEMESSAGE_PITBOSS_INFO", GAMEMESSAGE_PITBOSS_INFO)
		.value("GAMEMESSAGE_LAUNCHING_INFO", GAMEMESSAGE_LAUNCHING_INFO)
		.value("GAMEMESSAGE_INIT_GAME", GAMEMESSAGE_INIT_GAME)
		.value("GAMEMESSAGE_INIT_PLAYERS", GAMEMESSAGE_INIT_PLAYERS)
		.value("GAMEMESSAGE_AUTH_REQUEST", GAMEMESSAGE_AUTH_REQUEST)
		.value("GAMEMESSAGE_AUTH_RESPONSE", GAMEMESSAGE_AUTH_RESPONSE)
		.value("GAMEMESSAGE_SYNCH_START", GAMEMESSAGE_SYNCH_START)
		.value("GAMEMESSAGE_PLAYER_OPTION", GAMEMESSAGE_PLAYER_OPTION)
		.value("GAMEMESSAGE_EXTENDED_GAME", GAMEMESSAGE_EXTENDED_GAME)
		.value("GAMEMESSAGE_AUTO_MOVES", GAMEMESSAGE_AUTO_MOVES)
		.value("GAMEMESSAGE_TURN_COMPLETE", GAMEMESSAGE_TURN_COMPLETE)
		.value("GAMEMESSAGE_JOIN_GROUP", GAMEMESSAGE_JOIN_GROUP)
		.value("GAMEMESSAGE_PUSH_MISSION", GAMEMESSAGE_PUSH_MISSION)
		.value("GAMEMESSAGE_AUTO_MISSION", GAMEMESSAGE_AUTO_MISSION)
		.value("GAMEMESSAGE_DO_COMMAND", GAMEMESSAGE_DO_COMMAND)
		.value("GAMEMESSAGE_PUSH_ORDER", GAMEMESSAGE_PUSH_ORDER)
		.value("GAMEMESSAGE_POP_ORDER", GAMEMESSAGE_POP_ORDER)
		.value("GAMEMESSAGE_DO_TASK", GAMEMESSAGE_DO_TASK)
		.value("GAMEMESSAGE_RESEARCH", GAMEMESSAGE_RESEARCH)
		.value("GAMEMESSAGE_PERCENT_CHANGE", GAMEMESSAGE_PERCENT_CHANGE)
		.value("GAMEMESSAGE_ESPIONAGE_CHANGE", GAMEMESSAGE_ESPIONAGE_CHANGE)
		.value("GAMEMESSAGE_CONVERT", GAMEMESSAGE_CONVERT)
		.value("GAMEMESSAGE_CHAT", GAMEMESSAGE_CHAT)
		.value("GAMEMESSAGE_PING", GAMEMESSAGE_PING)
		.value("GAMEMESSAGE_SIGN", GAMEMESSAGE_SIGN)
		.value("GAMEMESSAGE_LINE_ENTITY", GAMEMESSAGE_LINE_ENTITY)
		.value("GAMEMESSAGE_SIGN_DELETE", GAMEMESSAGE_SIGN_DELETE)
		.value("GAMEMESSAGE_LINE_ENTITY_DELETE", GAMEMESSAGE_LINE_ENTITY_DELETE)
		.value("GAMEMESSAGE_LINE_GROUP_DELETE", GAMEMESSAGE_LINE_GROUP_DELETE)
		.value("GAMEMESSAGE_PAUSE", GAMEMESSAGE_PAUSE)
		.value("GAMEMESSAGE_MP_KICK", GAMEMESSAGE_MP_KICK)
		.value("GAMEMESSAGE_MP_RETIRE", GAMEMESSAGE_MP_RETIRE)
		.value("GAMEMESSAGE_CLOSE_CONNECTION", GAMEMESSAGE_CLOSE_CONNECTION)
		.value("GAMEMESSAGE_NEVER_JOINED", GAMEMESSAGE_NEVER_JOINED)
		.value("GAMEMESSAGE_MP_DROP_INIT", GAMEMESSAGE_MP_DROP_INIT)
		.value("GAMEMESSAGE_MP_DROP_VOTE", GAMEMESSAGE_MP_DROP_VOTE)
		.value("GAMEMESSAGE_MP_DROP_UPDATE", GAMEMESSAGE_MP_DROP_UPDATE)
		.value("GAMEMESSAGE_MP_DROP_RESULT", GAMEMESSAGE_MP_DROP_RESULT)
		.value("GAMEMESSAGE_MP_DROP_SAVE", GAMEMESSAGE_MP_DROP_SAVE)
		.value("GAMEMESSAGE_TOGGLE_TRADE", GAMEMESSAGE_TOGGLE_TRADE)
		.value("GAMEMESSAGE_IMPLEMENT_OFFER", GAMEMESSAGE_IMPLEMENT_OFFER)
		.value("GAMEMESSAGE_CHANGE_WAR", GAMEMESSAGE_CHANGE_WAR)
		.value("GAMEMESSAGE_CHANGE_VASSAL", GAMEMESSAGE_CHANGE_VASSAL)
		.value("GAMEMESSAGE_CHOOSE_ELECTION", GAMEMESSAGE_CHOOSE_ELECTION)
		.value("GAMEMESSAGE_DIPLO_VOTE", GAMEMESSAGE_DIPLO_VOTE)
		.value("GAMEMESSAGE_APPLY_EVENT", GAMEMESSAGE_APPLY_EVENT)
		.value("GAMEMESSAGE_CONTACT_CIV", GAMEMESSAGE_CONTACT_CIV)
		.value("GAMEMESSAGE_DIPLO_CHAT", GAMEMESSAGE_DIPLO_CHAT)
		.value("GAMEMESSAGE_SEND_OFFER", GAMEMESSAGE_SEND_OFFER)
		.value("GAMEMESSAGE_DIPLO_EVENT", GAMEMESSAGE_DIPLO_EVENT)
		.value("GAMEMESSAGE_RENEGOTIATE", GAMEMESSAGE_RENEGOTIATE)
		.value("GAMEMESSAGE_RENEGOTIATE_ITEM", GAMEMESSAGE_RENEGOTIATE_ITEM)
		.value("GAMEMESSAGE_EXIT_TRADE", GAMEMESSAGE_EXIT_TRADE)
		.value("GAMEMESSAGE_KILL_DEAL", GAMEMESSAGE_KILL_DEAL)
		.value("GAMEMESSAGE_SAVE_GAME", GAMEMESSAGE_SAVE_GAME)
		.value("GAMEMESSAGE_UPDATE_CIVICS", GAMEMESSAGE_UPDATE_CIVICS)
		.value("GAMEMESSAGE_CLEAR_TABLE", GAMEMESSAGE_CLEAR_TABLE)
		.value("GAMEMESSAGE_POPUP_PROCESSED", GAMEMESSAGE_POPUP_PROCESSED)
		.value("GAMEMESSAGE_DIPLOMACY_PROCESSED", GAMEMESSAGE_DIPLOMACY_PROCESSED)
		.value("GAMEMESSAGE_HOT_JOIN_NOTICE", GAMEMESSAGE_HOT_JOIN_NOTICE)
		.value("GAMEMESSAGE_HOT_DROP_NOTICE", GAMEMESSAGE_HOT_DROP_NOTICE)
		.value("GAMEMESSAGE_DIPLOMACY", GAMEMESSAGE_DIPLOMACY)
		.value("GAMEMESSAGE_POPUP", GAMEMESSAGE_POPUP)
		.value("GAMEMESSAGE_EVENT_TRIGGERED", GAMEMESSAGE_EVENT_TRIGGERED)
		.value("GAMEMESSAGE_EMPIRE_SPLIT", GAMEMESSAGE_EMPIRE_SPLIT)
		.value("GAMEMESSAGE_LAUNCH_SPACESHIP", GAMEMESSAGE_LAUNCH_SPACESHIP)
		.value("GAMEMESSAGE_ADVANCED_START_ACTION", GAMEMESSAGE_ADVANCED_START_ACTION)
		.value("GAMEMESSAGE_FOUND_RELIGION", GAMEMESSAGE_FOUND_RELIGION)
		.value("GAMEMESSAGE_MOD_NET_MESSAGE", GAMEMESSAGE_MOD_NET_MESSAGE)
		.value("GAMEMESSAGE_BUILD_LISTS", GAMEMESSAGE_BUILD_LISTS)
		.value("GAMEMESSAGE_CHOOSE_TRAIT", GAMEMESSAGE_CHOOSE_TRAIT)
		.value("GAMEMESSAGE_CHOOSE_MERGE_UNIT", GAMEMESSAGE_CHOOSE_MERGE_UNIT)
		.value("GAMEMESSAGE_CONFIRM_SPLIT_UNIT", GAMEMESSAGE_CONFIRM_SPLIT_UNIT)
		.value("GAMEMESSAGE_IMPROVEMENT_UPGRADE", GAMEMESSAGE_IMPROVEMENT_UPGRADE)
		.value("GAMEMESSAGE_CHOOSE_BUILDUP", GAMEMESSAGE_CHOOSE_BUILDUP)
		.value("GAMEMESSAGE_CHOOSE_ARREST_UNIT", GAMEMESSAGE_CHOOSE_ARREST_UNIT)
		.value("GAMEMESSAGE_CONFIRM_AMBUSH", GAMEMESSAGE_CONFIRM_AMBUSH)
	;

	python::enum_<PopupControlLayout>("PopupControlLayout")
		.value("POPUP_LAYOUT_LEFT", POPUP_LAYOUT_LEFT)
		.value("POPUP_LAYOUT_CENTER", POPUP_LAYOUT_CENTER)
		.value("POPUP_LAYOUT_RIGHT", POPUP_LAYOUT_RIGHT)
		.value("POPUP_LAYOUT_STRETCH", POPUP_LAYOUT_STRETCH)
		.value("POPUP_LAYOUT_NUMLAYOUTS", POPUP_LAYOUT_NUMLAYOUTS)
	;

	python::enum_<JustificationTypes>("JustificationTypes")
		.value("DLL_FONT_LEFT_JUSTIFY", DLL_FONT_LEFT_JUSTIFY)
		.value("DLL_FONT_RIGHT_JUSTIFY", DLL_FONT_RIGHT_JUSTIFY)
		.value("DLL_FONT_CENTER_JUSTIFY", DLL_FONT_CENTER_JUSTIFY)
		.value("DLL_FONT_CENTER_VERTICALLY", DLL_FONT_CENTER_VERTICALLY)
		.value("DLL_FONT_ADDITIVE", DLL_FONT_ADDITIVE)
	;

	python::enum_<ToolTipAlignTypes>("ToolTipAlignTypes")
		.value("TOOLTIP_TOP_LEFT", TOOLTIP_TOP_LEFT)
		.value("TOOLTIP_TOP_INLEFT", TOOLTIP_TOP_INLEFT)
		.value("TOOLTIP_TOP_CENTER", TOOLTIP_TOP_CENTER)
		.value("TOOLTIP_TOP_INRIGHT", TOOLTIP_TOP_INRIGHT)
		.value("TOOLTIP_TOP_RIGHT", TOOLTIP_TOP_RIGHT)

		.value("TOOLTIP_INTOP_RIGHT", TOOLTIP_INTOP_RIGHT)
		.value("TOOLTIP_CENTER_RIGHT", TOOLTIP_CENTER_RIGHT)
		.value("TOOLTIP_INBOTTOM_RIGHT", TOOLTIP_INBOTTOM_RIGHT)

		.value("TOOLTIP_BOTTOM_RIGHT", TOOLTIP_BOTTOM_RIGHT)
		.value("TOOLTIP_BOTTOM_INRIGHT", TOOLTIP_BOTTOM_INRIGHT)
		.value("TOOLTIP_BOTTOM_CENTER", TOOLTIP_BOTTOM_CENTER)
		.value("TOOLTIP_BOTTOM_INLEFT", TOOLTIP_BOTTOM_INLEFT)
		.value("TOOLTIP_BOTTOM_LEFT", TOOLTIP_BOTTOM_LEFT)

		.value("TOOLTIP_INBOTTOM_LEFT", TOOLTIP_INBOTTOM_LEFT)
		.value("TOOLTIP_CENTER_LEFT", TOOLTIP_CENTER_LEFT)
		.value("TOOLTIP_INTOP_LEFT", TOOLTIP_INTOP_LEFT)
	;

	python::enum_<ActivationTypes>("ActivationTypes")
		.value("ACTIVATE_NORMAL", ACTIVATE_NORMAL)
		.value("ACTIVATE_CHILDFOCUS", ACTIVATE_CHILDFOCUS)
		.value("ACTIVATE_MIMICPARENT", ACTIVATE_MIMICPARENT)
		.value("ACTIVATE_MIMICPARENTFOCUS", ACTIVATE_MIMICPARENTFOCUS)
	;

	python::enum_<HitTestTypes>("HitTestTypes")
		.value("HITTEST_DEFAULT", HITTEST_DEFAULT)
		.value("HITTEST_NOHIT", HITTEST_NOHIT)
		.value("HITTEST_SOLID", HITTEST_SOLID)
		.value("HITTEST_ON", HITTEST_ON)
		.value("HITTEST_CHILDREN", HITTEST_CHILDREN)
	;

	python::enum_<GraphicLevelTypes>("GraphicLevelTypes")
		.value("GRAPHICLEVEL_HIGH", GRAPHICLEVEL_HIGH)
		.value("GRAPHICLEVEL_MEDIUM", GRAPHICLEVEL_MEDIUM)
		.value("GRAPHICLEVEL_LOW", GRAPHICLEVEL_LOW)
		.value("GRAPHICLEVEL_CURRENT", GRAPHICLEVEL_CURRENT)
		.value("NUM_GRAPHICLEVELS", NUM_GRAPHICLEVELS)
	;

	python::enum_<EventTypes>("EventTypes").value("NO_EVENT", NO_EVENT);

	python::enum_<EspionageMissionTypes>("EspionageMissionTypes").value("NO_ESPIONAGEMISSION", NO_ESPIONAGEMISSION);

	python::enum_<AdvancedStartActionTypes>("AdvancedStartActionTypes")
		.value("NO_ADVANCEDSTARTACTION", NO_ADVANCEDSTARTACTION)

		.value("ADVANCEDSTARTACTION_EXIT", ADVANCEDSTARTACTION_EXIT)
		.value("ADVANCEDSTARTACTION_UNIT", ADVANCEDSTARTACTION_UNIT)
		.value("ADVANCEDSTARTACTION_CITY", ADVANCEDSTARTACTION_CITY)
		.value("ADVANCEDSTARTACTION_POP", ADVANCEDSTARTACTION_POP)
		.value("ADVANCEDSTARTACTION_CULTURE", ADVANCEDSTARTACTION_CULTURE)
		.value("ADVANCEDSTARTACTION_BUILDING", ADVANCEDSTARTACTION_BUILDING)
		.value("ADVANCEDSTARTACTION_IMPROVEMENT", ADVANCEDSTARTACTION_IMPROVEMENT)
		.value("ADVANCEDSTARTACTION_ROUTE", ADVANCEDSTARTACTION_ROUTE)
		.value("ADVANCEDSTARTACTION_TECH", ADVANCEDSTARTACTION_TECH)
		.value("ADVANCEDSTARTACTION_VISIBILITY", ADVANCEDSTARTACTION_VISIBILITY)
		.value("ADVANCEDSTARTACTION_AUTOMATE", ADVANCEDSTARTACTION_AUTOMATE)
	;


	python::enum_<ModderOptionTypes>("ModderOptionTypes")
		.value("NO_MODDEROPTION", NO_MODDEROPTION)

		.value("MODDEROPTION_FLEXIBLE_DIFFICULTY", MODDEROPTION_FLEXIBLE_DIFFICULTY)
		.value("MODDEROPTION_HIDE_REPLACED_BUILDINGS", MODDEROPTION_HIDE_REPLACED_BUILDINGS)
		.value("MODDEROPTION_NO_FRIENDLY_PILLAGING", MODDEROPTION_NO_FRIENDLY_PILLAGING)
		.value("MODDEROPTION_HIDE_UNAVAILBLE_BUILDS", MODDEROPTION_HIDE_UNAVAILBLE_BUILDS)
		.value("MODDEROPTION_SHOW_REV_EFFECTS", MODDEROPTION_SHOW_REV_EFFECTS)
		.value("MODDEROPTION_USE_LANDMARK_NAMES", MODDEROPTION_USE_LANDMARK_NAMES)
		.value("MODDEROPTION_FLEXIBLE_DIFFICULTY_TURN_INCREMENTS", MODDEROPTION_FLEXIBLE_DIFFICULTY_TURN_INCREMENTS)
		.value("MODDEROPTION_FLEXIBLE_DIFFICULTY_TIMER", MODDEROPTION_FLEXIBLE_DIFFICULTY_TIMER)
		.value("MODDEROPTION_FLEXIBLE_DIFFICULTY_MIN_DIFFICULTY", MODDEROPTION_FLEXIBLE_DIFFICULTY_MIN_DIFFICULTY)
		.value("MODDEROPTION_FLEXIBLE_DIFFICULTY_MAX_DIFFICULTY", MODDEROPTION_FLEXIBLE_DIFFICULTY_MAX_DIFFICULTY)
		.value("MODDEROPTION_FLEXIBLE_DIFFICULTY_MIN_RANK", MODDEROPTION_FLEXIBLE_DIFFICULTY_MIN_RANK)
		.value("MODDEROPTION_FLEXIBLE_DIFFICULTY_MAX_RANK", MODDEROPTION_FLEXIBLE_DIFFICULTY_MAX_RANK)
		.value("MODDEROPTION_IGNORE_DISABLED_ALERTS", MODDEROPTION_IGNORE_DISABLED_ALERTS)
		.value("MODDEROPTION_AUTO_PILLAGE_AVOID_ENEMY_UNITS", MODDEROPTION_AUTO_PILLAGE_AVOID_ENEMY_UNITS)
		.value("MODDEROPTION_AUTO_PILLAGE_AVOID_BARBARIAN_CITIES", MODDEROPTION_AUTO_PILLAGE_AVOID_BARBARIAN_CITIES)
		.value("MODDEROPTION_HIDE_AUTO_PILLAGE", MODDEROPTION_HIDE_AUTO_PILLAGE)
		.value("MODDEROPTION_AUTO_HUNT_NO_CITY_CAPTURING", MODDEROPTION_AUTO_HUNT_NO_CITY_CAPTURING)
		.value("MODDEROPTION_AUTO_HUNT_ALLOW_UNIT_SUICIDING", MODDEROPTION_AUTO_HUNT_ALLOW_UNIT_SUICIDING)
		.value("MODDEROPTION_HIDE_AUTO_HUNT", MODDEROPTION_HIDE_AUTO_HUNT)
		.value("MODDEROPTION_AUTO_HUNT_RETURN_FOR_UPGRADES", MODDEROPTION_AUTO_HUNT_RETURN_FOR_UPGRADES)
		.value("MODDEROPTION_AUTO_HUNT_MIN_COMBAT_ODDS", MODDEROPTION_AUTO_HUNT_MIN_COMBAT_ODDS)
		.value("MODDEROPTION_AUTO_PATROL_CAN_LEAVE_BORDERS", MODDEROPTION_AUTO_PATROL_CAN_LEAVE_BORDERS)
		.value("MODDEROPTION_AUTO_PATROL_ALLOW_UNIT_SUICIDING", MODDEROPTION_AUTO_PATROL_ALLOW_UNIT_SUICIDING)
		.value("MODDEROPTION_AUTO_PATROL_NO_CITY_CAPTURING", MODDEROPTION_AUTO_PATROL_NO_CITY_CAPTURING)
		.value("MODDEROPTION_HIDE_AUTO_PATROL", MODDEROPTION_HIDE_AUTO_PATROL)
		.value("MODDEROPTION_AUTO_PATROL_MIN_COMBAT_ODDS", MODDEROPTION_AUTO_PATROL_MIN_COMBAT_ODDS)
		.value("MODDEROPTION_AUTO_DEFENSE_CAN_LEAVE_CITY", MODDEROPTION_AUTO_DEFENSE_CAN_LEAVE_CITY)
		.value("MODDEROPTION_HIDE_AUTO_DEFENSE", MODDEROPTION_HIDE_AUTO_DEFENSE)
		.value("MODDEROPTION_AUTO_DEFENSE_MIN_COMBAT_ODDS", MODDEROPTION_AUTO_DEFENSE_MIN_COMBAT_ODDS)
		.value("MODDEROPTION_AUTO_AIR_CAN_DEFEND", MODDEROPTION_AUTO_AIR_CAN_DEFEND)
		.value("MODDEROPTION_AUTO_AIR_CAN_REBASE", MODDEROPTION_AUTO_AIR_CAN_REBASE)
		.value("MODDEROPTION_HIDE_AUTO_AIR", MODDEROPTION_HIDE_AUTO_AIR)
		.value("MODDEROPTION_HIDE_AUTO_EXPLORE", MODDEROPTION_HIDE_AUTO_EXPLORE)
		.value("MODDEROPTION_HIDE_AUTO_SPREAD", MODDEROPTION_HIDE_AUTO_SPREAD)
		.value("MODDEROPTION_HIDE_AUTO_CARAVAN", MODDEROPTION_HIDE_AUTO_CARAVAN)
		.value("MODDEROPTION_HIDE_AUTO_PIRATE", MODDEROPTION_HIDE_AUTO_PIRATE)
		.value("MODDEROPTION_AUTO_PIRATE_MIN_COMBAT_ODDS", MODDEROPTION_AUTO_PIRATE_MIN_COMBAT_ODDS)
		.value("MODDEROPTION_HIDE_AUTO_PROTECT", MODDEROPTION_HIDE_AUTO_PROTECT)
		.value("MODDEROPTION_HIDE_AUTO_UPGRADE", MODDEROPTION_HIDE_AUTO_UPGRADE)
		.value("MODDEROPTION_UPGRADE_MOST_EXPENSIVE", MODDEROPTION_UPGRADE_MOST_EXPENSIVE)
		.value("MODDEROPTION_UPGRADE_MOST_EXPERIENCED", MODDEROPTION_UPGRADE_MOST_EXPERIENCED)
		.value("MODDEROPTION_UPGRADE_MIN_GOLD", MODDEROPTION_UPGRADE_MIN_GOLD)
		.value("MODDEROPTION_HIDE_AUTO_PROMOTE", MODDEROPTION_HIDE_AUTO_PROMOTE)
		.value("MODDEROPTION_INFRASTRUCTURE_IGNORES_IMPROVEMENTS", MODDEROPTION_INFRASTRUCTURE_IGNORES_IMPROVEMENTS)
		.value("MODDEROPTION_PRODUCTION_OVERFLOW_LIMIT", MODDEROPTION_PRODUCTION_OVERFLOW_LIMIT)
		.value("MODDEROPTION_BASE_WEIGHT_FOOD", MODDEROPTION_BASE_WEIGHT_FOOD)
		.value("MODDEROPTION_BASE_WEIGHT_HAMMER", MODDEROPTION_BASE_WEIGHT_HAMMER)
		.value("MODDEROPTION_BASE_WEIGHT_COMMERCE", MODDEROPTION_BASE_WEIGHT_COMMERCE)
		.value("MODDEROPTION_USE_AI_PATHING", MODDEROPTION_USE_AI_PATHING)
		.value("MODDEROPTION_SENTRY_HEALING", MODDEROPTION_SENTRY_HEALING)
		.value("MODDEROPTION_SENTRY_HEALING_ONLY_NEUTRAL", MODDEROPTION_SENTRY_HEALING_ONLY_NEUTRAL)
		.value("MODDEROPTION_PRE_CHOP_FORESTS", MODDEROPTION_PRE_CHOP_FORESTS)
		.value("MODDEROPTION_PRE_CHOP_IMPROVEMENTS", MODDEROPTION_PRE_CHOP_IMPROVEMENTS)
		.value("MODDEROPTION_UPDATE_UNIT_NAME_ON_UPGRADE", MODDEROPTION_UPDATE_UNIT_NAME_ON_UPGRADE)

		.value("NUM_MODDEROPTION_TYPES", NUM_MODDEROPTION_TYPES)
	;

	python::enum_<ModderGameOptionTypes>("ModderGameOptionTypes")
		.value("NO_MODDERGAMEOPTION", NO_MODDERGAMEOPTION)

		.value("MODDERGAMEOPTION_DEFENDER_WITHDRAW", MODDERGAMEOPTION_DEFENDER_WITHDRAW)
		.value("MODDERGAMEOPTION_MAX_UNITS_PER_TILES", MODDERGAMEOPTION_MAX_UNITS_PER_TILES)
		.value("MODDERGAMEOPTION_MAX_BOMBARD_DEFENSE", MODDERGAMEOPTION_MAX_BOMBARD_DEFENSE)
		.value("MODDERGAMEOPTION_MIN_CITY_DISTANCE", MODDERGAMEOPTION_MIN_CITY_DISTANCE)
		.value("MODDERGAMEOPTION_CANNOT_CLAIM_OCEAN", MODDERGAMEOPTION_CANNOT_CLAIM_OCEAN)
		.value("MODDERGAMEOPTION_RESOURCE_DEPLETION", MODDERGAMEOPTION_RESOURCE_DEPLETION)
		.value("MODDERGAMEOPTION_GREATER_GREAT_FARMER", MODDERGAMEOPTION_GREATER_GREAT_FARMER)
		.value("MODDERGAMEOPTION_BETTER_INTERCETION", MODDERGAMEOPTION_BETTER_INTERCETION)
		.value("MODDERGAMEOPTION_AIRLIFT_RANGE", MODDERGAMEOPTION_AIRLIFT_RANGE)
		.value("MODDERGAMEOPTION_FLEXIBLE_DIFFICULTY_AI_MIN_DIFFICULTY", MODDERGAMEOPTION_FLEXIBLE_DIFFICULTY_AI_MIN_DIFFICULTY)
		.value("MODDERGAMEOPTION_FLEXIBLE_DIFFICULTY_AI_MAX_DIFFICULTY", MODDERGAMEOPTION_FLEXIBLE_DIFFICULTY_AI_MAX_DIFFICULTY)
		.value("MODDERGAMEOPTION_FLEXIBLE_DIFFICULTY_AI_TURN_INCREMENTS", MODDERGAMEOPTION_FLEXIBLE_DIFFICULTY_AI_TURN_INCREMENTS)
		.value("MODDERGAMEOPTION_MERCY_RULE", MODDERGAMEOPTION_MERCY_RULE)
		.value("MODDERGAMEOPTION_REALISTIC_DIPLOMACY", MODDERGAMEOPTION_REALISTIC_DIPLOMACY)
		.value("MODDERGAMEOPTION_BATTLEFIELD_PROMOTIONS", MODDERGAMEOPTION_BATTLEFIELD_PROMOTIONS)
		.value("MODDERGAMEOPTION_STARSIGNS", MODDERGAMEOPTION_STARSIGNS)
		.value("MODDERGAMEOPTION_IMPROVED_XP", MODDERGAMEOPTION_IMPROVED_XP)
		.value("MODDERGAMEOPTION_RELIGION_DECAY", MODDERGAMEOPTION_RELIGION_DECAY)
		.value("MODDERGAMEOPTION_MULTIPLE_RELIGION_SPREAD", MODDERGAMEOPTION_MULTIPLE_RELIGION_SPREAD)
		.value("MODDERGAMEOPTION_NO_AUTO_CORPORATION_FOUNDING", MODDERGAMEOPTION_NO_AUTO_CORPORATION_FOUNDING)
		.value("MODDERGAMEOPTION_AI_USE_FLEXIBLE_DIFFICULTY", MODDERGAMEOPTION_AI_USE_FLEXIBLE_DIFFICULTY)
		.value("MODDERGAMEOPTION_USE_HISTORICAL_ACCURATE_CALENDAR", MODDERGAMEOPTION_USE_HISTORICAL_ACCURATE_CALENDAR)
		.value("MODDERGAMEOPTION_FOGWAR_DECAY", MODDERGAMEOPTION_FOGWAR_DECAY)
		.value("MODDERGAMEOPTION_FOGWAR_NBTURNS", MODDERGAMEOPTION_FOGWAR_NBTURNS)
		.value("MODDERGAMEOPTION_MINORCIV_TECH", MODDERGAMEOPTION_MINORCIV_TECH)
		.value("MODDERGAMEOPTION_ASSASSINATE_MINIMAL", MODDERGAMEOPTION_ASSASSINATE_MINIMAL)
		.value("MODDERGAMEOPTION_ASSASSINATE_CHOICE", MODDERGAMEOPTION_ASSASSINATE_CHOICE)
		.value("MODDERGAMEOPTION_NEXT_TRAIT_CULTURE_REQ_PERCENT", MODDERGAMEOPTION_NEXT_TRAIT_CULTURE_REQ_PERCENT)

		.value("NUM_MODDERGAMEOPTION_TYPES", NUM_MODDERGAMEOPTION_TYPES)
	;

	//AIAndy: Expose the PathGenerator flags to Python
	python::enum_<int>("PathingFlags")
		.value("MOVE_IGNORE_DANGER", MOVE_IGNORE_DANGER)
		.value("MOVE_SAFE_TERRITORY", MOVE_SAFE_TERRITORY)
		.value("MOVE_NO_ENEMY_TERRITORY", MOVE_NO_ENEMY_TERRITORY)
		.value("MOVE_DECLARE_WAR", MOVE_DECLARE_WAR)
		.value("MOVE_DIRECT_ATTACK", MOVE_DIRECT_ATTACK)
		.value("MOVE_THROUGH_ENEMY", MOVE_THROUGH_ENEMY)
		.value("MOVE_MAX_MOVES", MOVE_MAX_MOVES)
		.value("MOVE_AVOID_ENEMY_WEIGHT_2", MOVE_AVOID_ENEMY_WEIGHT_2)
		.value("MOVE_AVOID_ENEMY_WEIGHT_3", MOVE_AVOID_ENEMY_WEIGHT_3)
		.value("MOVE_AVOID_ENEMY_UNITS", MOVE_AVOID_ENEMY_UNITS)
		.value("MOVE_WITH_CAUTION", MOVE_WITH_CAUTION)
		.value("MOVE_OUR_TERRITORY", MOVE_OUR_TERRITORY)
	;

	python::enum_<BuildingFilterTypes>("BuildingFilterTypes")
		.value("NO_BUILDING_FILTER", NO_BUILDING_FILTER)
		.value("BUILDING_FILTER_HIDE_BASIC_INVISIBLE", BUILDING_FILTER_HIDE_BASIC_INVISIBLE)
		.value("BUILDING_FILTER_HIDE_BUILDABLE", BUILDING_FILTER_HIDE_BUILDABLE)
		.value("BUILDING_FILTER_HIDE_UNBUILDABLE", BUILDING_FILTER_HIDE_UNBUILDABLE)
		.value("BUILDING_FILTER_HIDE_GREAT_WONDER", BUILDING_FILTER_HIDE_GREAT_WONDER)
		.value("BUILDING_FILTER_HIDE_NATIONAL_WONDER", BUILDING_FILTER_HIDE_NATIONAL_WONDER)
		.value("BUILDING_FILTER_HIDE_NORMAL", BUILDING_FILTER_HIDE_NORMAL)
		.value("BUILDING_FILTER_SHOW_SCIENCE", BUILDING_FILTER_SHOW_SCIENCE)
		.value("BUILDING_FILTER_SHOW_FOOD", BUILDING_FILTER_SHOW_FOOD)
		.value("BUILDING_FILTER_SHOW_CULTURE", BUILDING_FILTER_SHOW_CULTURE)
		.value("BUILDING_FILTER_SHOW_ESPIONAGE", BUILDING_FILTER_SHOW_ESPIONAGE)
		.value("BUILDING_FILTER_SHOW_GOLD", BUILDING_FILTER_SHOW_GOLD)
		.value("BUILDING_FILTER_SHOW_PRODUCTION", BUILDING_FILTER_SHOW_PRODUCTION)
		.value("BUILDING_FILTER_SHOW_HAPPINESS", BUILDING_FILTER_SHOW_HAPPINESS)
		.value("BUILDING_FILTER_SHOW_HEALTH", BUILDING_FILTER_SHOW_HEALTH)
		.value("BUILDING_FILTER_SHOW_MILITARY", BUILDING_FILTER_SHOW_MILITARY)
		.value("BUILDING_FILTER_SHOW_CITY_DEFENSE", BUILDING_FILTER_SHOW_CITY_DEFENSE)
		.value("BUILDING_FILTER_HIDE_UNHAPPINESS", BUILDING_FILTER_HIDE_UNHAPPINESS)
		.value("BUILDING_FILTER_HIDE_UNHEALTHINESS", BUILDING_FILTER_HIDE_UNHEALTHINESS)
		.value("BUILDING_FILTER_SHOW_CRIME", BUILDING_FILTER_SHOW_CRIME)
		.value("BUILDING_FILTER_SHOW_FLAMMABILITY", BUILDING_FILTER_SHOW_FLAMMABILITY)
		.value("BUILDING_FILTER_SHOW_EDUCATION", BUILDING_FILTER_SHOW_EDUCATION)
		.value("BUILDING_FILTER_SHOW_DISEASE", BUILDING_FILTER_SHOW_DISEASE)
		.value("BUILDING_FILTER_SHOW_AIR_POLLUTION", BUILDING_FILTER_SHOW_AIR_POLLUTION)
		.value("BUILDING_FILTER_SHOW_WATER_POLLUTION", BUILDING_FILTER_SHOW_WATER_POLLUTION)
		.value("BUILDING_FILTER_SHOW_TOURISM", BUILDING_FILTER_SHOW_TOURISM)
	;

	python::enum_<BuildingGroupingTypes>("BuildingGroupingTypes")
		.value("NO_BUILDING_GROUPING", NO_BUILDING_GROUPING)
		.value("BUILDING_GROUPING_SINGLE", BUILDING_GROUPING_SINGLE)
		.value("BUILDING_GROUPING_WONDER_TYPE", BUILDING_GROUPING_WONDER_TYPE)
		.value("BUILDING_GROUPING_DOMAIN", BUILDING_GROUPING_DOMAIN)
	;

	python::enum_<BuildingSortTypes>("BuildingSortTypes")
		.value("NO_BUILDING_SORT", NO_BUILDING_SORT)
		.value("BUILDING_SORT_NAME", BUILDING_SORT_NAME)
		.value("BUILDING_SORT_COST", BUILDING_SORT_COST)
		.value("BUILDING_SORT_SCIENCE", BUILDING_SORT_SCIENCE)
		.value("BUILDING_SORT_CULTURE", BUILDING_SORT_CULTURE)
		.value("BUILDING_SORT_ESPIONAGE", BUILDING_SORT_ESPIONAGE)
		.value("BUILDING_SORT_GOLD", BUILDING_SORT_GOLD)
		.value("BUILDING_SORT_FOOD", BUILDING_SORT_FOOD)
		.value("BUILDING_SORT_PRODUCTION", BUILDING_SORT_PRODUCTION)
		.value("BUILDING_SORT_HAPPINESS", BUILDING_SORT_HAPPINESS)
		.value("BUILDING_SORT_HEALTH", BUILDING_SORT_HEALTH)
		.value("BUILDING_SORT_CRIME", BUILDING_SORT_CRIME)
		.value("BUILDING_SORT_FLAMMABILITY", BUILDING_SORT_FLAMMABILITY)
	;

	python::enum_<UnitFilterTypes>("UnitFilterTypes")
		.value("NO_UNIT_FILTER", NO_UNIT_FILTER)
		.value("UNIT_FILTER_HIDE_BASIC_INVISIBLE", UNIT_FILTER_HIDE_BASIC_INVISIBLE)
		.value("UNIT_FILTER_HIDE_BUILDABLE", UNIT_FILTER_HIDE_BUILDABLE)
		.value("UNIT_FILTER_HIDE_UNBUILDABLE", UNIT_FILTER_HIDE_UNBUILDABLE)
		.value("UNIT_FILTER_HIDE_LIMITED", UNIT_FILTER_HIDE_LIMITED)
		.value("UNIT_FILTER_SHOW_LAND", UNIT_FILTER_SHOW_LAND)
		.value("UNIT_FILTER_SHOW_AIR", UNIT_FILTER_SHOW_AIR)
		.value("UNIT_FILTER_SHOW_WATER", UNIT_FILTER_SHOW_WATER)
		.value("UNIT_FILTER_SHOW_WORKERS", UNIT_FILTER_SHOW_WORKERS)
		.value("UNIT_FILTER_SHOW_CIVILIAN", UNIT_FILTER_SHOW_CIVILIAN)
		.value("UNIT_FILTER_SHOW_SIEGE", UNIT_FILTER_SHOW_SIEGE)
		.value("UNIT_FILTER_SHOW_MOUNTED", UNIT_FILTER_SHOW_MOUNTED)
		.value("UNIT_FILTER_SHOW_HEROES", UNIT_FILTER_SHOW_HEROES)
		.value("UNIT_FILTER_SHOW_MILITARY", UNIT_FILTER_SHOW_MILITARY)
		.value("UNIT_FILTER_SHOW_DEFENSE", UNIT_FILTER_SHOW_DEFENSE)
		.value("UNIT_FILTER_SHOW_MISSIONARY", UNIT_FILTER_SHOW_MISSIONARY)
	;

	python::enum_<UnitGroupingTypes>("UnitGroupingTypes")
		.value("NO_UNIT_GROUPING", NO_UNIT_GROUPING)
		.value("UNIT_GROUPING_SINGLE", UNIT_GROUPING_SINGLE)
		.value("UNIT_GROUPING_COMBAT", UNIT_GROUPING_COMBAT)
		.value("UNIT_GROUPING_DOMAIN", UNIT_GROUPING_DOMAIN)
		.value("UNIT_GROUPING_HERO", UNIT_GROUPING_HERO)
	;

	python::enum_<UnitSortTypes>("UnitSortTypes")
		.value("NO_UNIT_SORT", NO_UNIT_SORT)
		.value("UNIT_SORT_NAME", UNIT_SORT_NAME)
		.value("UNIT_SORT_COST", UNIT_SORT_COST)
		.value("UNIT_SORT_STRENGTH", UNIT_SORT_STRENGTH)
		.value("UNIT_SORT_MOVE", UNIT_SORT_MOVE)
		.value("UNIT_SORT_COLLATERAL", UNIT_SORT_COLLATERAL)
		.value("UNIT_SORT_RANGE", UNIT_SORT_RANGE)
		.value("UNIT_SORT_BOMBARD", UNIT_SORT_BOMBARD)
		.value("UNIT_SORT_CARGO", UNIT_SORT_CARGO)
		.value("UNIT_SORT_WITHDRAWAL", UNIT_SORT_WITHDRAWAL)
		.value("UNIT_SORT_POWER", UNIT_SORT_POWER)
	;

	python::enum_<MapTypes>("MapTypes")
		.value("MAP_EARTH", MAP_EARTH)
		.value("MAP_SUBTERRAIN", MAP_SUBTERRAIN)
		.value("MAP_CISLUNAR", MAP_CISLUNAR)
		.value("MAP_MOON", MAP_MOON)
		.value("MAP_MARS", MAP_MARS)
		.value("MAP_VENUS", MAP_VENUS)
		.value("MAP_INNER_SOLAR_SYSTEM", MAP_INNER_SOLAR_SYSTEM)
		.value("MAP_OUTER_SOLAR_SYSTEM", MAP_OUTER_SOLAR_SYSTEM)
		.value("MAP_TITAN", MAP_TITAN)
		.value("MAP_TRANSNEPTUNIAN", MAP_TRANSNEPTUNIAN)
		.value("MAP_NEARBY_STARS", MAP_NEARBY_STARS)
		.value("MAP_ORION_ARM", MAP_ORION_ARM)
		.value("MAP_MILKY_WAY", MAP_MILKY_WAY)
		.value("MAP_LOCAL_GROUP", MAP_LOCAL_GROUP)
		.value("MAP_VIRGO_SUPERCLUSTER", MAP_VIRGO_SUPERCLUSTER)
		.value("MAP_UNIVERSE", MAP_UNIVERSE)
		.value("MAP_DISTANT_COSMOS", MAP_DISTANT_COSMOS)

		.value("NUM_MAPS", NUM_MAPS)
	;

	python::enum_<ClimateZoneTypes>("ClimateZoneTypes")
		.value("NO_CLIMATE_ZONE", NO_CLIMATE_ZONE)

		.value("CLIMATE_ZONE_TROPICAL", CLIMATE_ZONE_TROPICAL)
		.value("CLIMATE_ZONE_TEMPERATE", CLIMATE_ZONE_TEMPERATE)
		.value("CLIMATE_ZONE_POLAR", CLIMATE_ZONE_POLAR)

		.value("NUM_CLIMATE_ZONE_TYPES", NUM_CLIMATE_ZONE_TYPES)
	;

	// The surface itself: a plain published class carrying the resolution operation, beside the constants above.
	python::class_<CyEnums>("CyEnums")
		.def("getInfoType", &CyEnums::getInfoType)
		;
}
