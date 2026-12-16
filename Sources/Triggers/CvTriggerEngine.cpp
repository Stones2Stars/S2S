//
//	CvTriggerEngine -- the #430 GRANTS machine consumer + the [GRANTS] spine domain. See the header + grants-machine.md.
//	Slice-1: on a building-built / unit-created DOMAIN event, resolve the source entity's GENUINE grants off its mapped
//	CvJson<X>Info (the composed CvGrants unit in the InfoRepo, minus the deferred mission-keys) and emit a [GRANTS]
//	diagnostic. Resolution only -- it does NOT apply (legacy applies); un-run parity (owner: no live parity until everything is in).
//

#include "CvGameCoreDLL.h"          // PCH umbrella
#include "Infos/CvClassificationIds.h"   // the generated classification id table
#include "Triggers/CvTriggerEngine.h"
#include "Spine/CvEventSpine.h"
#include "CvInfo.h"             // CvInfo::grantList / grantAmount / grantFlag (the CvGrants unit's read-throughs)
#include "Repos/InfoRepo.h"        // InfoRepo<CvXInfo>::get().get(id) -> the mapped CvInfo*
#include "CvBuildingInfo.h"        // InfoRepo<CvBuildingInfo>
#include "CvUnitInfo.h"            // InfoRepo<CvUnitInfo>
#include "CvTechInfo.h"           // InfoRepo<CvTechInfo> (tech first-discover grants)
#include "CvReligionInfo.h" // InfoRepo<CvReligionInfo> (religion founder grants)
#include "CvCivicInfo.h"    // InfoRepo<CvCivicInfo> (civic revolution grant)
#include "Infos/CvCivilizationInfo.h" // InfoRepo<CvCivilizationInfo> (game-start civ grants)
#include "Infos/CvEraInfo.h"      // InfoRepo<CvEraInfo> (game-start era grants)
#include "Infos/CvHandicapInfo.h" // InfoRepo<CvHandicapInfo> (game-start handicap grants)
#include "Infos/CvEventInfo.h"    // InfoRepo<CvEventInfo> (an event set off)
#include "CvTerrainInfo.h"        // InfoRepo<CvTerrainInfo> (a plot's terrain triggers on the global turn)
#include "CvFeatureInfo.h"        // InfoRepo<CvFeatureInfo> (a plot's feature triggers on the global turn)
#include "CvPopupInfo.h"          // the choice popup a fired event puts up for a human
#include "AI/CvPlayerAI.h"        // GET_PLAYER -- the player's civ/era/handicap for the game-start resolve
#include "AI/CvEventChoiceAI.h"   // the AI's pick among an event's choices
#include "AI/CvTeamAI.h"          // GET_TEAM -- the obsolete-building guard on a granted placement
#include "Engine/CvGame.h"        // GC.getGame().getStartEra() -- the era the game-start grants key on
#include "Engine/CvGameSpeedScale.h" // the ONE consuming-system speed calc -- never re-read the raw scalar
#include "Engine/CvCity.h"        // the per-turn apply walks the player's cities
#include "Engine/CityContext.h"   // fillEvalCtx (city/plot) -- the contexts fill the eval state (contexts.md)
#include "Engine/EmpireContext.h" // fillEvalCtx (player/team)
#include "Engine/CvUnit.h"        // the spawned unit + the full-heal targets
#include "Engine/CvPlot.h"        // the city plot's units (full heal) + the criminal count (crime spawn odds)
#include "Infos/CvPropertyInfo.h" // getAIWeight -- the positive/negative property split (spawn owner)
#include "Infos/CvTriggers.h"     // CvTriggerEntry -- the COMPOSED `triggers` entries (trigger/chance/action)
#include "Enabler/CvEnablerKernel.h"      // operatingBuildings/wireOperatingBuildings -- a dormant building grants nothing
#include "Conditions/CvConditionEval.h" // cascadeEvalCondition -- the ONE evaluator for a trigger entry's condition
#include "AI/BetterBTSAI.h"        // gPlayerLogLevel -- the slice-1 observe gate
#include "Engine/CvVerbs.h"        // the verb appliers every plane calls -- a grant's amounts
#include "Data/CvReadJson.h"       // rjInfoForTypeConst -- the entity a record or a quest names by its type
#include "Infos/CvClassificationRegistry.h"   // an event category's name -> its id
#include <map>
#include <string>
#include <vector>

// ===================== [GRANTS] spine domain (logging.md §4: logging is a spine CONSUMER) =====================
enum TrEvt { TRE_BUILDING = 1, TRE_UNIT, TRE_TECH, TRE_RELIGION, TRE_CIVIC, TRE_GAMESTART, TRE_REPEAT, TRE_FOUND, TRE_ERA, TRE_EVENT, TRE_EVENT_PICK, TRE_EVENT_AI_PICK, TRE_QUEST, TRE_PLOT_TURN };
enum GrFld
{
	TF_PLAYER = 1, TF_BUILDING, TF_UNIT, TF_TECH, TF_RELIGION, TF_CIVIC,
	TF_PROMOTIONS, TF_GRANTBUILDINGS,                        // unit genuine grants (promotions + settle-time buildings)
	TF_TRIGGERENTRIES, TF_FREEPROMOS, TF_FREETECHS,          // building triggers + genuine grants
	TF_GOLDENAGE, TF_POPULATION,                             // building flag + scoped-pulse grants (increment 2)
	TF_FIRSTUNIT, TF_FIRSTPROPHET,                           // tech first-discover grants (increment 3a)
	TF_NUMFREEUNITS, TF_FREEUNIT, TF_REVOLUTION,             // religion + civic grants (increment 3b)
	TF_CIVICS, TF_TECHS, TF_BUILDINGS, TF_STARTINGGOLD,      // game-start civ + era/handicap grants (increment 3c)
	TF_SUPPRESSED,                                           // 1 = resolved but WITHHELD
	TF_FIRSTACQUIRE,                                         // buildings: 1 = genuine first build, 0 = conquest/restore
	TF_CITY, TF_SPAWNED, TF_HEALED,                          // the per-turn apply (increment 5): what actually LANDED
	TF_APPLIED,                                              // 1 = the machine ran the FIRST-BUILD apply (NOT a claim about every grant on the line)
	TF_MATMISMATCH,                                          // 1 = a mapFrom-materialized getter disagrees with its composed grants read
	TF_ERA, TF_SPECIALISTS,                                  // the era-advance apply: which era, and how many specialists LANDED
	TF_TRAIT,                                                // the trait half of the free-promotion relation
	TF_EVENT, TF_CONTEXTS, TF_UNITS, TF_FIRED, TF_CHOICES,   // an event set off: where it could happen, and what landed
	TF_UNAPPLIED,                                            // verbs the event carries that the engine does not apply yet
	TF_PLOT,                                                 // the plot an event picked to happen on
	TF_CHOICE, TF_EXPIRED,                                   // the pick among an event's choices; 1 = it went unanswered
	TF_PLACED, TF_AMOUNTS,                                   // an event's plot things set, and its grant amounts handed over
	TF_DESTROYED,                                            // the buildings, plot things and units its destroy removed
	TF_DEPOSITED,                                            // the values it left in a store (json §5)
	TF_GRANTED,                                              // the civics, resources and specialists its grant handed over
	TF_HELD,                                                 // the places an event's condition held in, landable or not
	TF_RELATIONS, TF_SPREAD,                                 // its wars, peaces and attitudes; cities a faith or company spread to
	TF_COLLATERAL, TF_TIMERS, TF_OCCUPATION_REDUCED,         // units its collateral hit; timers it ran; unrest turns run down
	TF_ROLL, TF_ODDS, TF_CANDIDATES,                         // the turn's random pick: its draw against the era's odds, the events in it
	TF_WORTH, TF_UNVALUED,                                   // the AI's pick: the chosen choice's worth in gold, the verbs it could not value
	TF_QUEST, TF_SUCCEEDED, TF_FAILED, TF_LOST,              // a quest: its place in its carrier; how it closed (lost = its context is gone)
	TF_PROPERTY,                                             // the property whose trigger offered a choice
	TF_COUNTERPART                                           // the other player an event involves
};
static const char* tr_prefix(int evt)
{
	switch (evt)
	{
	case TRE_BUILDING: return "[TRIGGERS/building]";
	case TRE_UNIT:     return "[TRIGGERS/unit]";
	case TRE_TECH:     return "[TRIGGERS/tech]";
	case TRE_RELIGION: return "[TRIGGERS/religion]";
	case TRE_CIVIC:    return "[TRIGGERS/civic]";
	case TRE_GAMESTART: return "[TRIGGERS/gameStart]";
	case TRE_REPEAT:   return "[TRIGGERS/repeat]";
	case TRE_FOUND:    return "[TRIGGERS/cityFounded]";
	case TRE_ERA:      return "[TRIGGERS/era]";
	case TRE_EVENT:    return "[TRIGGERS/event]";
	case TRE_EVENT_PICK: return "[TRIGGERS/eventPick]";
	case TRE_EVENT_AI_PICK: return "[TRIGGERS/eventAIPick]";
	case TRE_QUEST:    return "[TRIGGERS/quest]";
	case TRE_PLOT_TURN: return "[TRIGGERS/plotTurn]";
	default:           return "[GRANTS]";
	}
}
static const char* tr_field(int tag, SpineFieldType* peType)
{
	*peType = SFT_INT;
	switch (tag)
	{
	case TF_PLAYER:         *peType = SFT_PLAYER;   return "player";
	case TF_BUILDING:       *peType = SFT_BUILDING; return "building";
	case TF_UNIT:           *peType = SFT_UNIT;     return "unit";
	case TF_TECH:           *peType = SFT_TECH;     return "tech";
	case TF_RELIGION:       *peType = SFT_RELIGION; return "religion";
	case TF_CIVIC:          *peType = SFT_CIVIC;    return "civic";
	case TF_FIRSTUNIT:      *peType = SFT_UNIT;     return "firstFreeUnit";
	case TF_FIRSTPROPHET:   *peType = SFT_UNIT;     return "firstFreeProphet";
	case TF_FREEUNIT:       *peType = SFT_UNIT;     return "freeUnit";
	case TF_NUMFREEUNITS:   return "numFreeUnits";
	case TF_REVOLUTION:     return "revolution";
	case TF_CIVICS:         return "civics";
	case TF_TECHS:          return "techs";
	case TF_BUILDINGS:      return "buildings";
	case TF_STARTINGGOLD:   return "startingGold";
	case TF_SUPPRESSED:     return "suppressed";
	case TF_FIRSTACQUIRE:   return "firstAcquire";
	case TF_PROMOTIONS:     return "promotions";
	case TF_GRANTBUILDINGS: return "grantBuildings";
	case TF_TRIGGERENTRIES: return "triggerEntries";
	case TF_FREEPROMOS:     return "freePromotions";
	case TF_FREETECHS:      return "freeTechs";
	case TF_GOLDENAGE:      return "goldenAge";
	case TF_POPULATION:     return "population";
	case TF_CITY:           *peType = SFT_INT;      return "city";
	case TF_SPAWNED:        *peType = SFT_UNIT;     return "spawned";
	case TF_HEALED:         return "healed";
	case TF_APPLIED:        return "appliedFirstBuild";
	case TF_MATMISMATCH:    return "matMismatch";
	case TF_ERA:            return "era";
	case TF_SPECIALISTS:    return "specialists";
	case TF_TRAIT:          *peType = SFT_TRAIT;    return "trait";
	case TF_EVENT:          *peType = SFT_EVENT;    return "event";
	case TF_CONTEXTS:       return "contexts";
	case TF_UNITS:          return "units";
	case TF_FIRED:          return "fired";
	case TF_CHOICES:        return "choices";
	case TF_UNAPPLIED:      return "unapplied";
	case TF_PLOT:           return "plot";
	case TF_CHOICE:         return "choice";
	case TF_EXPIRED:        return "expired";
	case TF_PLACED:         return "placed";
	case TF_AMOUNTS:        return "amounts";
	case TF_DESTROYED:      return "destroyed";
	case TF_DEPOSITED:      return "deposited";
	case TF_GRANTED:        return "granted";
	case TF_HELD:           return "held";
	case TF_RELATIONS:      return "relations";
	case TF_SPREAD:         return "spread";
	case TF_COLLATERAL:     return "collateral";
	case TF_TIMERS:         return "timers";
	case TF_OCCUPATION_REDUCED: return "occupationReduced";
	case TF_ROLL:           return "roll";
	case TF_ODDS:           return "odds";
	case TF_CANDIDATES:     return "candidates";
	case TF_WORTH:          return "worth";
	case TF_UNVALUED:       return "unvalued";
	case TF_QUEST:          return "quest";
	case TF_SUCCEEDED:      return "succeeded";
	case TF_FAILED:         return "failed";
	case TF_LOST:           return "lost";
	case TF_PROPERTY:       *peType = SFT_PROPERTY; return "property";
	case TF_COUNTERPART:    *peType = SFT_PLAYER;   return "counterpart";
	default:                return NULL;
	}
}
static void tr_registerDomain()
{
	static bool s_reg = false;
	if (!s_reg) { spineRegisterDomain(SD_TRIGGERS, tr_prefix, "Cascade.log", tr_field); s_reg = true; }
}

// The LOAD-BRACKET flag (event-spine.md / docs/spine.md §5 (the load reseed)). A grant is the RESULT of a genuine in-play
// acquisition and a LOAD IS NOT ONE: the save read replays every present fact as a DOMAIN event, so an applying
// machine would re-grant a whole empire on every load. Suppression withholds the APPLY ONLY -- the machine still
// RESOLVES and still emits, carrying `suppressed=1`, so "saw them and withheld" is distinguishable from "saw
// nothing" on /events. A bare early-return makes those two identical.
static bool s_bSuppressed = false;
// Buildings only: whether the acquisition that triggered this resolve was a GENUINE first build. Conquest
// (CvPlayer::acquireCity re-adding the captured buildings with bFirst=false) and the load restore are NOT, and
// the engine's own grant block is gated on exactly this bit -- so acting on them would re-grant a captured
// city's entire first-build set. Emitted beside `suppressed` so the REASON is on the wire: suppressed=1 with
// firstAcquire=0 is "conquest/restore", with firstAcquire=1 is "the load bracket was open".
static bool s_bFirstAcquire = true;

// ===================== the grant-key handles =====================
// Minted ONCE off the CvGrants LOCAL intern table (every runtime grant read is int-keyed; the authored strings
// live on the parse surface only, docs/architecture/patterns.md §Materialize at mapFrom). Mint-on-first-ask makes static-init order safe.
static const int tr_keyPromotions       = CvGrants::key("promotions");
static const int tr_keyBuildings        = CvGrants::key("buildings");
static const int tr_keyUnits            = CvGrants::key("units");
static const int tr_keyTechs            = CvGrants::key("techs");
static const int tr_keyCivics           = CvGrants::key("civics");
static const int tr_keyFreeTechs        = CvGrants::key("freeTechs");
static const int tr_keyGoldenAge        = CvGrants::key("goldenAge");
static const int tr_keyPopulation       = CvGrants::key("population");
static const int tr_keyCulture          = CvGrants::key("culture");
static const int tr_keyScopeCity        = CvGrants::key("city");
static const int tr_keyScopeEmpire      = CvGrants::key("empire");
static const int tr_keySpecialists      = CvGrants::key("specialists");
static const int tr_keyFirstFreeUnit    = CvGrants::key("firstFreeUnit");
static const int tr_keyFirstFreeProphet = CvGrants::key("firstFreeProphet");
static const int tr_keyNumFreeUnits     = CvGrants::key("numFreeUnits");
static const int tr_keyFreeUnit         = CvGrants::key("freeUnit");
static const int tr_keyRevolution       = CvGrants::key("revolution");
static const int tr_keyStartingGold     = CvGrants::key("startingGold");

// ===================== resolution off the mapped CvInfo =====================
// A grantList bucket's id-count (0 if absent). GENUINE buckets only -- the deferred mission-keys (unit `buildings`/
// `greatPeople`/`greatPersonAction`/`goldenAge`) are simply not read here (they migrate in the missions pass).
static int tr_listCount(const CvInfo* j, int iBucketKey)
{
	const std::vector<int>* l = j->grantList(iBucketKey);
	return (l != NULL) ? (int)l->size() : 0;
}
static int tr_amount(const CvInfo* j, int iChannelKey)   // a grant amount over every scope, ×100 -> /100 to the human count
{
	return j->grantAmount(iChannelKey) / 100;
}
static int tr_flag(const CvInfo* j, int iFlagKey)   // a bool grant present? (goldenAge)
{
	return j->grantFlag(iFlagKey) ? 1 : 0;
}
static int tr_promoteEntryCount(const CvInfo* j)   // `triggers` promote entries (the end-turn free-promotion plane)
{
	const CvTriggers* pTriggers = j->getTriggers();
	if (pTriggers == NULL) return 0;
	int iCount = 0;
	for (size_t i = 0; i < pTriggers->entries().size(); ++i)
	{
		if (!pTriggers->entries()[i]->action.promotePromotions.empty()) ++iCount;
	}
	return iCount;
}

// Whether an entry is in play and its trigger's condition holds: its own `enabled` / `disabled` (json §3.9), then its
// condition, through the one evaluator.
static bool tr_entryHolds(const CvTriggerEntry& kEntry, const CvCascadeEvalCtx& ec)
{
	const CvCascadeEvalFlags kFlags;
	if (kEntry.enabled != NULL && !cascadeEvalCondition(kEntry.enabled, ec, kFlags)) return false;
	if (kEntry.disabled != NULL && cascadeEvalCondition(kEntry.disabled, ec, kFlags)) return false;
	return kEntry.condition == NULL || cascadeEvalCondition(kEntry.condition, ec, kFlags);
}

// The payload plane of the entity a record or a quest names by its type, or NULL when the data no longer has it.
// The entity a record or a quest names as its carrier, or NULL when the data no longer has it.
static const CvInfo* tr_carrierInfo(const std::string& szCarrier)
{
	if (szCarrier.empty()) return NULL;
	const int iId = GC.getInfoTypeForString(szCarrier.c_str(), true);
	return (iId >= 0) ? rjInfoForTypeConst(szCarrier, iId) : NULL;
}

static const CvTriggers* tr_carrierPlane(const std::string& szCarrier)
{
	const CvInfo* pInfo = tr_carrierInfo(szCarrier);
	return (pInfo != NULL) ? pInfo->getTriggers() : NULL;
}

// A placed quest's compiled form, or NULL when its carrier no longer authors it.
static const CvTriggerQuest* tr_questOf(const QuestData& kQuest)
{
	const CvTriggers* pPlane = tr_carrierPlane(kQuest.m_szCarrier);
	return (pPlane != NULL) ? pPlane->questAt(kQuest.m_iQuest) : NULL;
}

// A line names its carrier by its id: an event, or the building whose trigger it is.
static void tr_addCarrier(CvSpineEvent& ev, const std::string& szCarrier)
{
	const int iId = GC.getInfoTypeForString(szCarrier.c_str(), true);
	if (szCarrier.compare(0, 6, "EVENT_") == 0)
	{
		ev.addI(TF_EVENT, iId);
	}
	else if (szCarrier.compare(0, 9, "BUILDING_") == 0)
	{
		ev.addI(TF_BUILDING, iId);
	}
	else if (szCarrier.compare(0, 9, "PROPERTY_") == 0)
	{
		ev.addI(TF_PROPERTY, iId);
	}
}

// ===== FREE PROMOTIONS (json §5) -- TARGETED PROPAGATION, never a per-turn rescan =====
//
// Two triggers cover the whole (active promo building x unit present) relation, each firing only when that
// relation actually CHANGES:
//   (1) a unit ENTERS the city      -> grant it from every active promo building   (SEVT_UNIT_ENTERED_CITY)
//   (2) a promo building GOES ACTIVE -> grant to every own-team unit present       (SEVT_CITY_BUILDING_ACTIVATED)
// (2) rides PROCESSED rather than the first-build apply because processBuilding fires on BOTH a fresh build AND a
// dormancy WAKE -- so one hook covers "the building was just built" and "the building stepped out of dormancy"
// (owner: both must grant). A unit TRAINED here is covered by its own creation path.
// The rejected alternative was rescanning every city's buildings x units every turn: measured at 42,336
// assign calls in ONE turn (one city alone at 1,859), nearly all of them re-checking promotions units already
// held. That is the blanket-recompute shape docs/cascade.md §A SELF-HEAL IS THE FOSSIL OF A MISSING EMIT rejects, and the enabler's targeted-propagation
// model is the house pattern for exactly this.
//
// It also closes a live defect: a unit that WALKED into a city never gained its promotions at all -- only units
// trained there did -- because the path that should have handled it was gated on a flag hardcoded to false.
// Apply ONE source's promote entries to ONE unit -- the whole free-promotion plane, read off the
// TRIGGER entries the data actually authors (264 of them) -- the ONE place the payload lives, so every route
// (trained here, walked in, a building completing) lands through this single applier.
//
// Two gates survive the move, for different reasons. `canAcquirePromotion(Promote|ForFree)` is the PROMOTION
// SYSTEM's own validity rule and stays -- it is also why a granted promotion needs no take-away verb: when the
// promotion stops being valid that system drops it (owner). The legacy per-promotion BoolExpr becomes the entry's
// parsed `condition`, evaluated through the ONE evaluator (docs/architecture/patterns.md §DRY (single implementation)) instead of a second tree.
static int tr_promoteFromEntryList(CvCity* pCity, CvUnit* pUnit, const std::vector<CvTriggerEntry*>& entries)
{
	CvCascadeEvalCtx ec;
	pCity->getCityContext().fillEvalCtx(ec);
	GET_PLAYER(pCity->getOwner()).getEmpireContext().fillEvalCtx(ec);
	// The ENABLER's precomputed sets are the third leg of the eval state, fed in rather than re-derived
	// (patterns.md: the active/dormant verdict is the enabler's and the modifier READS it). Without this the
	// operating-set legs are EMPTY, so an entry condition asking an active-building or vicinity-provides
	// question evaluates against nothing and quietly answers false.
	EnablerKernel::wireOperatingBuildings(pCity, ec);
	ec.unit = pUnit;                                  // the entry's condition may ask about the unit being promoted
	ec.target = CASC_TARGET_UNIT;
	CvCascadeEvalFlags kFlags;

	// The relation names the unit: this unit, present in the city. Each promotion's own gate reads it through the
	// same ctx the entry condition does (`ec.unit`), so an IS_<TAG> filter answers about the unit being promoted.
	CvActionContext context;
	context.player = &GET_PLAYER(pCity->getOwner());
	context.city = pCity;
	context.plot = pCity->plot();
	context.unit = pUnit;
	context.evalCtx = &ec;

	int n = 0;
	for (size_t i = 0; i < entries.size(); ++i)
	{
		const CvTriggerEntry* pEntry = entries[i];
		if (pEntry->happening != TRIGGER_UNIT_ENTERED_CITY) continue;
		if (!tr_entryHolds(*pEntry, ec)) continue;
		CvActionReport report;
		CvVerbs::apply(pEntry->action, context, report);
		n += (int)report.promoted.size();
	}
	return n;
}

static int tr_promoteFromEntries(CvCity* pCity, CvUnit* pUnit, const CvInfo* j)
{
	if (pCity == NULL || pUnit == NULL || j == NULL || j->getTriggers() == NULL) return 0;
	// Settle "has this source anything to hand over at all?" BEFORE building an eval ctx: the walk runs once per
	// active building AND once per held trait, and a source whose triggers are all `onTurn` would otherwise pay for
	// a context it never reads.
	if (j->getTriggers()->entries().empty() || !j->hasTriggerPromotions()) return 0;
	return tr_promoteFromEntryList(pCity, pUnit, j->getTriggers()->entries());
}

// The QUEST half of the relation (triggers.md): a quest the unit's OWNER holds arms it in any of the owner's cities,
// as a held trait does -- the owner axis, never the city's. Each quest that promoted counts one application.
static int tr_promoteFromQuests(CvCity* pCity, CvUnit* pUnit)
{
	CvPlayer& unitOwner = GET_PLAYER(pUnit->getOwner());
	if (pCity->getOwner() != unitOwner.getID()) return 0;
	int n = 0;
	for (int i = 0; i < (int)unitOwner.getQuests().size(); ++i)
	{
		const CvTriggerQuest* pQuest = tr_questOf(unitOwner.getQuests()[i]);
		if (pQuest == NULL || pQuest->triggers.empty()) continue;
		const int iPromoted = tr_promoteFromEntryList(pCity, pUnit, pQuest->triggers);
		if (iPromoted > 0)
		{
			unitOwner.addQuestApplication(i);
			n += iPromoted;
		}
	}
	return n;
}

// The TRAIT half of the same relation. A curated trait authors the IDENTICAL `onUnitEnteredCity` ->
// `action.promote` shape a building does, so there is nothing trait-specific about the payload -- only about
// who owns it, and that difference is the whole reason this is its own walk.
// ⚠ The traits are the UNIT OWNER's, while the buildings are the CITY's: a same-team ally's unit standing in
// your city is armed by your BUILDING and by its OWN empire's traits, never by yours.
// ⚑ A PRESENCE read (which traits does this player HOLD), never the banned own-data inversion.
static int tr_promoteFromHeldTraits(CvCity* pCity, CvUnit* pUnit)
{
	const CvPlayer& unitOwner = GET_PLAYER(pUnit->getOwner());
	int n = 0;
	for (int iTrait = 0; iTrait < GC.getNumTraitInfos(); ++iTrait)
	{
		if (!unitOwner.hasTrait((TraitTypes)iTrait)) continue;
		n += tr_promoteFromEntries(pCity, pUnit, InfoRepo<CvTraitInfo>::get().get(iTrait));
	}
	return n;
}

static int tr_promoteOneUnit(CvCity* pCity, CvUnit* pUnit)
{
	if (pCity == NULL || pUnit == NULL) return 0;
	if (pUnit->getTeam() != GET_PLAYER(pCity->getOwner()).getTeam()) return 0;
	const OperatingBuildings& ob = EnablerKernel::operatingBuildings(pCity);
	int n = 0;
	for (std::set<int>::const_iterator it = ob.active.begin(); it != ob.active.end(); ++it)
	{
		n += tr_promoteFromEntries(pCity, pUnit, InfoRepo<CvBuildingInfo>::get().get(*it));
	}
	n += tr_promoteFromHeldTraits(pCity, pUnit);
	n += tr_promoteFromQuests(pCity, pUnit);
	return n;
}

// Leg (2) for the trait side: the empire GAINED a trait, so complete the relation for every own unit already
// standing in one of its cities -- the twin of a building going active in one city, fanned over the empire
// because a trait is held at the empire scope.
// ⚠ Filtered on the unit's OWNER, not its team: tr_promoteCityUnits' team filter is right for a BUILDING (the
// city arms whoever it shelters) and wrong here, since a teammate's units are not armed by your trait.
static int tr_promoteTraitUnits(CvPlayer& player, const CvInfo* jTrait)
{
	if (jTrait == NULL) return 0;
	int n = 0;
	foreach_(CvCity* pCity, player.cities())
	{
		foreach_(CvUnit* pLoopUnit, pCity->plot()->units())
		{
			if (pLoopUnit->getOwner() != player.getID()) continue;
			n += tr_promoteFromEntries(pCity, pLoopUnit, jTrait);
		}
	}
	return n;
}

static int tr_promoteCityUnits(CvCity* pCity, const CvInfo* j)
{
	if (pCity == NULL || j == NULL) return 0;
	const TeamTypes eTeam = GET_PLAYER(pCity->getOwner()).getTeam();
	int n = 0;
	foreach_(CvUnit* pLoopUnit, pCity->plot()->units())
	{
		if (pLoopUnit->getTeam() != eTeam) continue;
		n += tr_promoteFromEntries(pCity, pLoopUnit, j);
	}
	return n;
}

// The FIRST-BUILD provisions apply. Mirrors the legacy CvCity::setupBuilding `bFirst` block, which is DELETED:
// local population, empire/team population, the player-chosen free techs, and the golden age. Only these FOUR are
// live -- `grants.techs` (the legacy getFreeSpecialTech branch) has ZERO authorings across all 5,180 buildings, so
// that branch was dead code and is not ported.
//
// THE FREE BUILDING -- the ONE placement both legs share (docs/architecture/patterns.md §DRY (single implementation)). A grant hands the
// building OVER and the receiving city genuinely HAS it, which is load-bearing rather than cosmetic: the
// authored data gates on holding these targets in over a thousand `requires` atoms, so a shape delivering only
// the EFFECTS would satisfy none of them.
//
// An entry's SCOPE says WHERE it lands (json §3.9's universal entry field): `empire` reaches every city the
// player holds; absent means the considered action's own city, which is why the settler's founder-buildings and
// the civ capital list are unaffected.
//
// ⚠ Deliberately NOT refcounted against the source's presence. Legacy removed the copies when the source went;
// a grant PERSISTS (owner: "in all scenarios they behave like grants") -- a stated behaviour change, not an
// omission ([legacy-grant-apply-sites.md] §4).
static int tr_grantBuildingsFrom(const CvInfo* j, CvCity* pSourceCity, CvPlayer& player)
{
	if (j == NULL || j->consideredGrants() == NULL)
	{
		return 0;
	}
	const std::vector<int>* pList = j->consideredGrants()->list(tr_keyBuildings);
	if (pList == NULL || pList->empty())
	{
		return 0;
	}
	int nPlaced = 0;
	const CvCascadeEvalFlags kFlags;
	for (size_t i = 0; i < pList->size(); ++i)
	{
		const int iBuilding = (*pList)[i];
		const int iScope = j->consideredGrants()->listScope(tr_keyBuildings, i);
		// the entry's own `enabled` condition (the §3.9 conditioned object form), index-parallel to the ids
		const CvCondition* pEnabled = j->consideredGrants()->listCond(tr_keyBuildings, i);

		if (iScope == tr_keyScopeEmpire)
		{
			foreach_(CvCity* pLoopCity, player.cities())
			{
				nPlaced += CvVerbs::placeGrantedBuilding(pLoopCity, iBuilding, pEnabled, kFlags);
			}
		}
		else
		{
			nPlaced += CvVerbs::placeGrantedBuilding(pSourceCity, iBuilding, pEnabled, kFlags);
		}
	}
	return nPlaced;
}

// THE CONTESTED-AUTOBUILD AWARD -- first-to-earn (enabler.md §3). A world/team-capped autoBuild (Valley of the
// Kings is the whole shipped population) is excluded from system placement: its cap is a cross-player race
// dormancy cannot express, and its one-shot pulses (freeTechs, goldenAge) need a genuine first acquisition. So
// it is AWARDED once, in the city whose state first satisfies its operate gate while the cap has room -- placed
// with bFirst=true, so the ordinary ADDED path fires the pulses exactly once; thereafter it stands and dormancy
// toggles its standing effects like anything else.
// ⚑ Called from the facts that can move such a gate (a building added, a tech acquired, a population step); the
// contested census is one entity, so the check is an early-out for everyone else.
static void tr_awardContestedAutoBuilds(CvCity* pCity)
{
	PROFILE_EXTRA_FUNC();
	if (pCity == NULL) return;
	const std::vector<int>& aContested = EnablerKernel::contestedAutoBuildings();
	if (aContested.empty()) return;
	for (size_t i = 0; i < aContested.size(); ++i)
	{
		const int iBuilding = aContested[i];
		// the ONE arrival gate for a queue-excluded building -- cap + obsolescence + the operate condition
		// (docs/architecture/patterns.md §DRY (single implementation); the mission-construct path asks the same question of the same body)
		if (!EnablerKernel::queueExcludedArrivalOk(pCity, iBuilding)) continue;
		pCity->changeHasBuilding((BuildingTypes)iBuilding, true);   // a genuine first acquisition: bFirst fires the pulses
	}
}

// Ordering note: the legacy applied these MID-setup; the machine applies at SEVT_CITY_BUILDING_ADDED, which fires at
// the END of setHasBuilding (after setupBuilding) -- so the building is fully set up before its provisions land,
// which is strictly the safer order.
static void tr_applyBuildingFirstBuild(const CvInfo* j, int iBuilding, int iPlayer, int iCity)
{
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	CvCity* pCity = player.getCity(iCity);
	if (pCity == NULL || j->consideredGrants() == NULL) return;


	// LOCAL population -- legacy applied this OUTSIDE the isFinalInitialized/WorldBuilder guard, so it does too.
	const int iPopCity = j->grantAmount(tr_keyPopulation, CASC_SCOPE_CITY) / 100;
	if (iPopCity != 0)
	{
		if (iPopCity > 0)
			for (int i = 0; i < iPopCity; ++i) pCity->changeFood(pCity->growthThreshold(), true);
		else
			for (int i = 0; i < -iPopCity; ++i) pCity->changeFood(-std::max(pCity->growthThreshold(-1), pCity->getFood() + 1), true);
		pCity->AI_updateAssignWork();   // don't starve with the extra citizen working nothing
	}

	// The rest are gated exactly as legacy gated them.
	if (!GC.getGame().isFinalInitialized() || gDLL->GetWorldBuilderMode()) return;

	if (j->consideredGrants()->flag(tr_keyGoldenAge))
	{
		player.changeGoldenAgeTurns(1 + player.getGoldenAgeLength());
	}

	const int iPopEmpire = j->grantAmount(tr_keyPopulation, CASC_SCOPE_EMPIRE) / 100;
	if (iPopEmpire > 0)
	{
		const CvBuildingInfo& kB = GC.getBuildingInfo((BuildingTypes)iBuilding);
		for (int iI = 0; iI < MAX_PC_PLAYERS; iI++)
		{
			// isTeamShare spreads it across the TEAM; otherwise just the owner's own cities.
			if (!kB.hasAttribute(CLS_ATTRIBUTE_TEAM_SHARE) ? (iI != iPlayer) : !GET_PLAYER((PlayerTypes)iI).isAliveAndTeam(pCity->getTeam())) continue;
			foreach_(CvCity* pLoopCity, GET_PLAYER((PlayerTypes)iI).cities())
			{
				for (int i = 0; i < iPopEmpire; ++i) pLoopCity->changeFood(pLoopCity->growthThreshold());
				pLoopCity->AI_updateAssignWork();
			}
		}
	}

	// THE FREE BUILDING -- `grants.buildings` on the source (owner: "in all scenarios they behave like grants").
	// An entry's SCOPE says WHERE it lands: `empire` reaches every city the player holds, absent means this city.
	// ⚑ This is leg ONE of two. It fans over the cities that ALREADY STAND; a city founded or acquired LATER is
	// covered by the city-founded leg, which folds what its owner already holds. A fan alone would pass on every
	// city standing today and silently miss every future one ("every city AFTERWARDS gets a free copy", owner).
	tr_grantBuildingsFrom(j, pCity, player);

	const int iFreeTechs = j->grantAmount(tr_keyFreeTechs) / 100;
	if (iFreeTechs > 0)
	{
		if (pCity->isHuman())
		{
			player.chooseTech(iFreeTechs,
				gDLL->getText("TXT_KEY_MISC_COMPLETED_WONDER_CHOOSE_TECH", GC.getBuildingInfo((BuildingTypes)iBuilding).getTextKeyWide()));
		}
		else for (int i = 0; i < iFreeTechs; ++i) player.AI_chooseFreeTech();
	}
}

static int tr_triggerChance10000(const CvCity* pCity, const CvTriggerEntry* pEntry);
static int tr_entryOdds10000(const CvTriggerEntry& kEntry, const CvCity* pCity, const CvCascadeEvalCtx& ec);

// The building's own `onConstructed` entries (json.md §5): asked in the city it arrived in, each through its own
// condition and odds, and applied through the one verb applier.
static void tr_applyConstructed(const CvInfo* j, int iPlayer, int iCity)
{
	// gated as the first-build's one-shot provisions are: none while the game is still being set up, or from WorldBuilder
	if (j->getTriggers() == NULL || !GC.getGame().isFinalInitialized() || gDLL->GetWorldBuilderMode())
	{
		return;
	}
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	CvCity* pCity = player.getCity(iCity);
	if (pCity == NULL)
	{
		return;
	}
	const std::vector<CvTriggerEntry*>& entries = j->getTriggers()->entries();
	for (size_t iEntry = 0; iEntry < entries.size(); ++iEntry)
	{
		const CvTriggerEntry* pEntry = entries[iEntry];
		if (pEntry->happening != TRIGGER_CONSTRUCTED)
		{
			continue;
		}
		CvCascadeEvalCtx ec;
		pCity->getCityContext().fillEvalCtx(ec);
		player.getEmpireContext().fillEvalCtx(ec);
		EnablerKernel::wireOperatingBuildings(pCity, ec);
		if (!tr_entryHolds(*pEntry, ec))
		{
			continue;
		}
		const int iOdds = tr_entryOdds10000(*pEntry, pCity, ec);
		if (iOdds >= 0 && (iOdds == 0 || GC.getGame().getSorenRandNum(10000, "Trigger Constructed Check") >= iOdds))
		{
			continue;
		}
		CvActionContext context;
		context.player = &player;
		context.city = pCity;
		context.plot = pCity->plot();
		context.evalCtx = &ec;
		CvActionReport report;
		CvVerbs::apply(pEntry->action, context, report);
	}
}

static void tr_resolveBuilding(int iBuilding, int iPlayer, int iCity)
{
	const CvInfo* j = InfoRepo<CvBuildingInfo>::get().get(iBuilding);
	if (j == NULL) return;
	const int nRepeat    = (j->getTriggers() != NULL) ? (int)j->getTriggers()->entries().size() : 0;   // the `triggers` entries (per-turn spawn/heal/promote)
	const int nFreePromo = tr_promoteEntryCount(j);   // end-turn promotions to units in the city (triggers promote entries)
	const int nFreeTech  = tr_amount(j, tr_keyFreeTechs);           // one-shot on first build
	const int nGoldenAge = tr_flag(j, tr_keyGoldenAge);             // one-shot golden age (bool grant, increment 2)
	const int nPop       = tr_amount(j, tr_keyPopulation);          // one-shot population boost
	const int nGrantBld  = tr_listCount(j, tr_keyBuildings);        // the free building (grants.buildings on the source)
	if (nRepeat == 0 && nFreePromo == 0 && nFreeTech == 0 && nGoldenAge == 0 && nPop == 0 && nGrantBld == 0) return;
	// The two population scopes SEPARATELY (nPop is their sum) -- the apply and the tripwire need them apart.
	const int nPopCity   = j->grantAmount(tr_keyPopulation, CASC_SCOPE_CITY) / 100;
	const int nPopEmpire = j->grantAmount(tr_keyPopulation, CASC_SCOPE_EMPIRE) / 100;
	// The MATERIALIZATION tripwire: the mapFrom-materialized getters must agree with the composed grants read they
	// were materialized FROM. They are otherwise unobservable (grants are not on /state/info), so a silent zeroing
	// -- the real hazard of moving a live read to load time -- would never surface. 1 = they diverged.
	const CvBuildingInfo& kB = GC.getBuildingInfo((BuildingTypes)iBuilding);
	const bool bMatMismatch =
		   kB.getPopulationChange()       != nPopCity
		|| kB.getGlobalPopulationChange() != nPopEmpire
		|| kB.getFreeTechs()              != nFreeTech;

	// APPLY -- the machine hands the provisions over; legacy's bFirst block is deleted. Withheld exactly when the
	// resolution is (load bracket, or a conquest/restore that is not a genuine first acquisition).
	const bool bApplied = !s_bSuppressed && (iCity >= 0);
	if (bApplied)
	{
		tr_applyBuildingFirstBuild(j, iBuilding, iPlayer, iCity);
		tr_applyConstructed(j, iPlayer, iCity);
	}

	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_BUILDING, 1)
		.addI(TF_SUPPRESSED, s_bSuppressed ? 1 : 0).addI(TF_FIRSTACQUIRE, s_bFirstAcquire ? 1 : 0)
		.addI(TF_APPLIED, bApplied ? 1 : 0).addI(TF_MATMISMATCH, bMatMismatch ? 1 : 0)
		.addI(TF_PLAYER, iPlayer).addI(TF_BUILDING, iBuilding)
		.addI(TF_TRIGGERENTRIES, nRepeat).addI(TF_FREEPROMOS, nFreePromo).addI(TF_FREETECHS, nFreeTech)
		.addI(TF_GOLDENAGE, nGoldenAge).addI(TF_POPULATION, nPop));
}

// The unit's OWN `grants.promotions`, handed to the created INSTANCE.
static void tr_resolveUnit(int iUnit, int iPlayer, int iUnitId)
{
	const CvInfo* j = InfoRepo<CvUnitInfo>::get().get(iUnit);
	if (j == NULL) return;
	const int nPromos = tr_listCount(j, tr_keyPromotions);   // free promotions on creation
	const int nFound  = tr_listCount(j, tr_keyBuildings);    // settle-time building seeds (grants.buildings on the settler)
	if (nPromos == 0 && nFound == 0) return;

	int nApplied = 0;
	if (!s_bSuppressed && iUnitId >= 0 && iPlayer >= 0 && nPromos > 0)
	{
		CvUnit* pUnit = GET_PLAYER((PlayerTypes)iPlayer).getUnit(iUnitId);
		const std::vector<int>* promos = (j->consideredGrants() != NULL) ? j->consideredGrants()->list(tr_keyPromotions) : NULL;
		if (pUnit != NULL && promos != NULL)
		{
			for (size_t i = 0; i < promos->size(); ++i)
			{
				const PromotionTypes eP = (PromotionTypes)(*promos)[i];
				if (!pUnit->isHasPromotion(eP)) { pUnit->setHasPromotion(eP, true, true); ++nApplied; }
			}
		}
	}
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_UNIT, 1)
		.addI(TF_SUPPRESSED, s_bSuppressed ? 1 : 0).addI(TF_APPLIED, nApplied)
		.addI(TF_PLAYER, iPlayer).addI(TF_UNIT, iUnit)
		.addI(TF_PROMOTIONS, nPromos).addI(TF_GRANTBUILDINGS, nFound));
}

static int tr_firstId(const CvInfo* j, int iBucketKey)   // a single-id grant bucket's id (-1 if absent)
{
	return (j->consideredGrants() != NULL) ? j->consideredGrants()->firstListId(iBucketKey) : -1;
}

// The TECH first-discoverer provisions. Mirrors the CvTeam::setHasTech first-discover block, whose apply legs are
// DELETED -- what stays there is the non-grant residue: the `bClearResearchQueueAI` rider (a free tech invalidates
// the AI's queued research) and the "first to tech" announcements, both keyed off the same data.
// The prophet leg is the tech's own `firstFreeProphet` bucket gated on GAMEOPTION_RELIGION_DIVINE_PROPHETS: a pure
// grant read plus the live option, resolved here beside the other two first-discoverer legs.
static void tr_applyTechFirstDiscover(int iTech, int iPlayer, int iFirstUnit, int iFirstProphet, int nFreeTechs)
{
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	CvCity* pCapital = player.getCapitalCity();

	if (iFirstUnit >= 0 && pCapital != NULL) pCapital->createGreatPeople((UnitTypes)iFirstUnit, false, false);
	if (iFirstProphet >= 0 && pCapital != NULL && GC.getGame().isOption(GAMEOPTION_RELIGION_DIVINE_PROPHETS))
		pCapital->createGreatPeople((UnitTypes)iFirstProphet, false, false);

	if (nFreeTechs > 0)
	{
		if (player.isHuman())
			player.chooseTech(nFreeTechs, gDLL->getText("TXT_KEY_MISC_FIRST_TECH_CHOOSE_FREE",
				GC.getTechInfo((TechTypes)iTech).getTextKeyWide()));
		else for (int i = 0; i < nFreeTechs; ++i) player.AI_chooseFreeTech();
	}
}

static void tr_resolveTech(int iTech, int iPlayer)
{
	const CvInfo* j = InfoRepo<CvTechInfo>::get().get(iTech);
	if (j == NULL) return;
	const int iFirstUnit    = tr_firstId(j, tr_keyFirstFreeUnit);     // first-discover free unit id (-1 none)
	const int iFirstProphet = tr_firstId(j, tr_keyFirstFreeProphet);  // first-discover free prophet id (option-gated)
	const int nFreeTechs    = tr_amount(j, tr_keyFreeTechs);           // first-discover free tech picks (count)
	if (iFirstUnit < 0 && iFirstProphet < 0 && nFreeTechs == 0) return;
	const bool bApplied = !s_bSuppressed && iPlayer >= 0;
	if (bApplied) tr_applyTechFirstDiscover(iTech, iPlayer, iFirstUnit, iFirstProphet, nFreeTechs);
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_TECH, 1)
		.addI(TF_SUPPRESSED, s_bSuppressed ? 1 : 0).addI(TF_APPLIED, bApplied ? 1 : 0)
		.addI(TF_PLAYER, iPlayer).addI(TF_TECH, iTech)
		.addI(TF_FIRSTUNIT, iFirstUnit).addI(TF_FIRSTPROPHET, iFirstProphet).addI(TF_FREETECHS, nFreeTechs));
}

// The RELIGION FOUNDER provisions. The two religions are DIFFERENT on purpose (CvPlayer::foundReligion): the SLOT
// being claimed sets the COUNT, the religion the player CHOSE sets the unit TYPE. Legacy's apply is deleted.
// (Under GAMEOPTION_RELIGION_DIVINE_PROPHETS foundReligion never runs -- founding is an OUTCOME there, a separate
// system -- so this path simply does not fire, by design.)
static void tr_resolveReligion(int iReligion, int iSlotReligion, int iPlayer, int iCity, bool bAward)
{
	const CvInfo* jChosen = InfoRepo<CvReligionInfo>::get().get(iReligion);
	const CvInfo* jSlot   = InfoRepo<CvReligionInfo>::get().get(iSlotReligion);
	if (jChosen == NULL || jSlot == NULL) return;
	const int nNumFree  = tr_amount(jSlot, tr_keyNumFreeUnits);   // count of founder units -- from the SLOT
	const int iFreeUnit = tr_firstId(jChosen, tr_keyFreeUnit);   // the founder unit type -- from the CHOSEN religion
	if (nNumFree == 0 && iFreeUnit < 0) return;

	const bool bApplied = !s_bSuppressed && bAward && iFreeUnit >= 0 && nNumFree > 0 && iPlayer >= 0;
	if (bApplied)
	{
		CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
		CvCity* pCity = player.getCity(iCity);
		if (pCity != NULL)
		{
			for (int i = 0; i < nNumFree; ++i)
				player.createUnit((UnitTypes)iFreeUnit, pCity->getX(), pCity->getY());
		}
	}
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_RELIGION, 1)
		.addI(TF_SUPPRESSED, s_bSuppressed ? 1 : 0).addI(TF_APPLIED, bApplied ? 1 : 0)
		.addI(TF_PLAYER, iPlayer).addI(TF_RELIGION, iReligion).addI(TF_CITY, iCity)
		.addI(TF_NUMFREEUNITS, nNumFree).addI(TF_FREEUNIT, iFreeUnit));
}

static void tr_resolveCivic(int iCivic, int iPlayer)
{
	const CvInfo* j = InfoRepo<CvCivicInfo>::get().get(iCivic);
	if (j == NULL) return;
	const int nRev = tr_amount(j, tr_keyRevolution);   // rev-index pulse on adopt (signed; Python-applied in legacy)
	if (nRev == 0) return;
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_CIVIC, 1)
		.addI(TF_SUPPRESSED, s_bSuppressed ? 1 : 0)
		.addI(TF_PLAYER, iPlayer).addI(TF_CIVIC, iCivic).addI(TF_REVOLUTION, nRev));
}

// The player's ERA ADVANCED. Era advance is TECH-DRIVEN (owner): researching a tech whose era exceeds the
// player's raises it (CvTeam::setHasTech), so the era is a happening no single source owns -- which is exactly
// why a trait's era-advance specialist fires HERE and not on the trait's own considered action (json.md §5).
// ⚑ The grant is a persisted PULSE, the one carve-out on `grants.specialists`: it lands in the city's
// UNATTRIBUTED typed-free ledger, so it OUTLIVES the trait that paid for it. An alive-with-source specialist is
// the freeSpecialists MODIFIER family instead and never reaches this plane.
// ⚠ The trait walk is a PRESENCE read (the HAVE axis), not the banned own-data inversion: it asks which traits
// the player HOLDS, never asks every trait what it deposits. Era advance fires a handful of times per game.
static void tr_resolveEraChanged(int iPlayer)
{
	// A load RESTORES an era rather than advancing into one, so the reseed's emit must not hand out the pulse
	// again (docs/spine.md §5 (the load reseed): a grant is the RESULT of a genuine in-play acquisition).
	if (s_bSuppressed) return;
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	int iGranted = 0;
	for (int iTrait = 0; iTrait < GC.getNumTraitInfos(); iTrait++)
	{
		if (!player.hasTrait((TraitTypes)iTrait)) continue;
		const CvInfo* j = InfoRepo<CvTraitInfo>::get().get(iTrait);
		if (j == NULL || j->getTriggers() == NULL) continue;
		const std::vector<CvTriggerEntry*>& entries = j->getTriggers()->entries();
		for (size_t iEntry = 0; iEntry < entries.size(); ++iEntry)
		{
			const CvTriggerEntry* pEntry = entries[iEntry];
			if (pEntry->happening != "onEraChanged") continue;
			if (pEntry->action.grant == NULL) continue;
			const std::vector<int>* pSpecialists = pEntry->action.grant->list(tr_keySpecialists);
			if (pSpecialists == NULL || pSpecialists->empty()) continue;
			// Every city of the empire, matching the legacy apply's own fan.
			foreach_(CvCity* pCity, player.cities())
			{
				for (size_t iSpec = 0; iSpec < pSpecialists->size(); ++iSpec)
				{
					pCity->changeFreeSpecialistCount((SpecialistTypes)(*pSpecialists)[iSpec], 1, true);
					++iGranted;
				}
			}
		}
	}
	if (iGranted > 0)
	{
		eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_ERA, 1)
			.addI(TF_SUPPRESSED, 0).addI(TF_PLAYER, iPlayer)
			.addI(TF_ERA, (int)player.getCurrentEra()).addI(TF_SPECIALISTS, iGranted));
	}
}

// Game start: resolve the player's game-start grants off its civilization (civics/techs/buildings), era + handicap
// (startingGold). The apply is spread across legacy init points; the cascade resolves the whole set at ONE trigger.
static void tr_resolvePlayerInit(int iPlayer)
{
	const CvPlayer& p = GET_PLAYER((PlayerTypes)iPlayer);
	const CvInfo* jc = InfoRepo<CvCivilizationInfo>::get().get(p.getCivilizationType());
	// ⛔ The era-sourced game-start grants key on the game's START ERA, never the player's CURRENT era. Every
	// legacy site reads GC.getGame().getStartEra() (CvPlayer::initFreeState:1802, initFreeUnits:1853/1885,
	// CvCity::init:352). m_eCurrentEra starts at 0 and only advances through CvTeam::setHasTech, whose game-start
	// tech loop grants techs of era < startEra -- so at this trigger getCurrentEra() is startEra-1 at best, and 0
	// for a start era with no prior-era techs. Reading it resolves the wrong era's gold/units for every player.
	const CvInfo* je = InfoRepo<CvEraInfo>::get().get((int)GC.getGame().getStartEra());
	const CvInfo* jh = InfoRepo<CvHandicapInfo>::get().get(p.getHandicapType());
	const int nCivics = (jc != NULL) ? tr_listCount(jc, tr_keyCivics)    : 0;
	const int nTechs  = (jc != NULL) ? tr_listCount(jc, tr_keyTechs)     : 0;
	const int nBuild  = (jc != NULL) ? tr_listCount(jc, tr_keyBuildings) : 0;
	const int nGold   = ((je != NULL) ? tr_amount(je, tr_keyStartingGold) : 0) + ((jh != NULL) ? tr_amount(jh, tr_keyStartingGold) : 0);
	if (nCivics == 0 && nTechs == 0 && nBuild == 0 && nGold == 0) return;

	// STARTING GOLD is the machine's: (handicap + era startingGold) x gamespeed, replacing CvPlayer::initFreeState's
	// apply. The gamespeed scaling is engine pacing, not data ([mission-outcome-system.md]: Adapt* is pure engine),
	// so it stays here rather than being baked into the grant.
	const bool bApplied = !s_bSuppressed && nGold > 0;
	if (bApplied)
	{
		CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
		player.setGold(0);
		// nGold is already HUMAN (tr_amount reduces the ×100 amount), and the speed percent is a PERCENT, which is
		// NOT scaled (docs/specs/curators/fixed-point-and-scales.md §1 (the x100 fixed-point model)) -- so this is the ordinary percent-as-ratio /100. ⛔ A /10000 here
		// reads the percent as ×100 and truncates the whole starting grant to nothing.
		// ⚑ Asked through CvGameSpeedScale, the ONE consuming-system speed calc: re-reading the raw scalar per
		// call site is what let three separate consumers each invent their own scale (docs/architecture/patterns.md §DRY (single implementation)).
		player.changeGold(nGold * CvGameSpeedScale::speedPercent() / 100);
	}
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_GAMESTART, 1)
		.addI(TF_SUPPRESSED, s_bSuppressed ? 1 : 0).addI(TF_APPLIED, bApplied ? 1 : 0)
		.addI(TF_PLAYER, iPlayer).addI(TF_CIVICS, nCivics).addI(TF_TECHS, nTechs)
		.addI(TF_BUILDINGS, nBuild).addI(TF_STARTINGGOLD, nGold));
}

// ===================== THE LOAD-BRACKET SUPPRESSION (event-spine.md; docs/spine.md §5 (the load reseed)) =====================
// A grant is the RESULT of a genuine in-play acquisition, and a LOAD IS NOT ONE: the save read replays every
// present fact as a DOMAIN event, so an applying machine would re-grant a whole empire's history on every load.
// The suppression is therefore MANDATORY before the apply lands.
//
// It suppresses the APPLY ONLY -- never the resolution. The machine still resolves each grant during the load and
// records it here, so "the machine saw these and withheld them" is DISTINGUISHABLE from "the machine saw nothing"
// (a bare early-return makes those two identical, which is how a resolution that reads 0 hides as normal quiet --
// exactly the failure that let the game-start resolver no-op unnoticed). Read via /computed/grants: no log file,
// no gate (docs/spine.md §The three hook shapes hook 3).
// ===================== increment 5: the PER-TURN provisions APPLY =====================
//
// The machine's per-turn work arrives on the PLAYER-scoped SEVT_TURN_STARTED. The machine is an IEventConsumer and
// the spine is its ONLY way in: a bespoke CvCity::doTurn entry point would give ONE machine TWO front doors -- the
// scattered-endpoint disease the machine exists to cure ("the eventSpine is the ONLY place any 'happening' lives",
// observability.md). It is the ONLY per-turn spawn/heal path in the engine, and being on the spine is the point:
// every evaluation ANNOUNCES itself (the TRE_REPEAT line below), so a spawn that fires -- or fails to -- is
// visible. An off-loop path that rolls dice silently is invisible on both axes at once, unexercised AND
// uninstrumented, which is what makes that class the worst legacy to leave standing.
//
// It reads the COMPOSED getTriggers() entries (json.md §5 trigger -> chance -> action), never any legacy collapse
// member. Gated on the enabler's operating-building set: a DORMANT building grants nothing.
//
// A granted unit is an ORDINARY unit (owner ruling): created through CvPlayer::createUnit, the ONE creation step a
// trained unit also ends at, so it is owed identically and nothing downstream can tell the difference -- only the
// production debit is skipped.

// The property-scaled unit spawn -- the city's current
// property value, halved, is the per-10000 chance; PROPERTY index 0 (crime) additionally backs off by the plot's
// criminal count and bails once criminals reach half the population. A NEGATIVE-weight property spawns for the
// BARBARIAN player (the crime/disease case), a positive one for the city owner.
// THE TRIGGER'S ODDS, as a per-10000 chance. json.md §5: the odds live ON THE TRIGGER, never inside a payload,
// so this is the entry's business and the action below merely places what the roll allows. Two authored shapes:
//   - `chance: { per: PROPERTY_X }` -- a chance carrying ONLY a per means the SCALED COUNT *is* the odds (§5).
//     The city's property value, halved, per-10000; PROPERTY index 0 (crime) additionally backs off by the plot's
//     criminal count and yields nothing once criminals reach half the population.
//   - `chance: N` -- a flat percent. Parsed ×100, and a percent ×100 IS its own per-10000 figure (5% -> 500).
// ⛔ The flat form previously could not fire at all: the spawn was reached through a property lookup that
// returned early on the absent per, so every entry authored with plain odds was silently inert.
static int tr_triggerChance10000(const CvCity* pCity, const CvTriggerEntry* pEntry)
{
	const PropertyTypes eProperty = (PropertyTypes)pEntry->chancePerTypeId;
	if (eProperty < 0 || eProperty >= GC.getNumPropertyInfos())
	{
		return std::max(0, pEntry->chanceValue);
	}
	int iValue = std::max(0, pCity->getPropertiesConst()->getValueByProperty(eProperty));
	if (eProperty == 0)
	{
		const int iNumCriminals = pCity->plot()->getNumCriminals();
		if (iNumCriminals >= pCity->getPopulation() / 2) return 0;
		iValue -= iNumCriminals * iValue / 10;
	}
	return std::max(0, iValue) / 2;
}

// THE ENTRY'S ODDS as a per-10000 figure (json.md §5), or -1 when it authors none: its §3.9 entries summed in the
// evaluation where it authors a list (the odds that change with the era, json §6), else the forms above, a city
// property's scaling read in pCity.
static int tr_entryOdds10000(const CvTriggerEntry& kEntry, const CvCity* pCity, const CvCascadeEvalCtx& ec)
{
	if (!kEntry.chanceEntries.empty())
	{
		int iOdds = 0;
		for (size_t i = 0; i < kEntry.chanceEntries.size(); ++i)
		{
			iOdds += CvVerbs::entryAmount(*kEntry.chanceEntries[i], ec);
		}
		return std::max(0, iOdds);
	}
	if (kEntry.chanceValue <= 0 && kEntry.chancePerTypeId < 0)
	{
		return -1;
	}
	return (pCity != NULL) ? tr_triggerChance10000(pCity, &kEntry) : std::max(0, kEntry.chanceValue);
}

// WHO RECEIVES the units an entry spawns: a negative-weight property (crime, disease) the entry's odds read is
// hostile, so its units are the BARBARIAN player's; a positive one -- and an entry with no property -- spawns for
// the city owner. The receiver is the owner (triggers.md, one step creates a unit).
static bool tr_spawnsHostile(const CvTriggerEntry* pEntry)
{
	const PropertyTypes eProperty = (PropertyTypes)pEntry->chancePerTypeId;
	return eProperty >= 0 && eProperty < GC.getNumPropertyInfos() && GC.getPropertyInfo(eProperty).getAIWeight() < 0;
}

// The city owner hears of a unit an entry spawned in the city.
static void tr_spawnMessage(const CvCity* pCity, const CvUnit* pUnit, bool bHostile)
{
	if (GET_PLAYER(pCity->getOwner()).isModderOption(MODDEROPTION_IGNORE_DISABLED_ALERTS)) return;
	const CvUnitInfo& kInfo = pUnit->getUnitInfo();
	AddDLLMessage(
		pCity->getOwner(), false, GC.getEVENT_MESSAGE_TIME(),
		gDLL->getText(bHostile ? "TXT_KEY_CITY_PROPERTY_SPAWN_BARB" : "TXT_KEY_CITY_PROPERTY_SPAWN_FRIENDLY",
			kInfo.getDescription(), pCity->getNameKey()),
		NULL, MESSAGE_TYPE_MINOR_EVENT, kInfo.getButton(),
		bHostile ? GC.getCOLOR_WARNING_TEXT() : GC.getCOLOR_HIGHLIGHT_TEXT(),
		pCity->getX(), pCity->getY(), true, true
	);
}

// ⚖ THE FEATURE DIES AS ITS CITY GROWS -- the `destroy: self` action, whose one live carrier is a FEATURE.
// The containment chain is ordinary and needs no target vocabulary: a city knows its plot, the plot carries the
// feature, so the feature reads the city's POPULATION fact and goes.
// ⛔ THE SUBJECT IS THE CITY'S OWN PLOT, NEVER ITS WORKED RADIUS. This is urbanisation consuming the tile the
// city stands on; FOREST / JUNGLE / SWAMP / FLOOD_PLAINS all author it, so reading "self" as the radius would
// strip every one of them from every city that reached the threshold.
// ⚑ ONE hook covers founding AND growth: CvCity::init sets the population, so the ADDED fact fires there too --
// which is why the legacy pair (a founding branch plus a setPopulation branch) collapses to this single route.
static void tr_resolveFeatureDestroy(int iOwner, int iCity)
{
	if (iOwner < 0 || iOwner >= MAX_PLAYERS)
	{
		return;
	}
	CvCity* pCity = GET_PLAYER((PlayerTypes)iOwner).getCity(iCity);
	if (pCity == NULL)
	{
		return;
	}
	CvPlot* pPlot = pCity->plot();
	if (pPlot == NULL || pPlot->getFeatureType() == NO_FEATURE)
	{
		return;
	}
	const CvTriggers* pTriggers = GC.getFeatureInfo(pPlot->getFeatureType()).getTriggers();
	if (pTriggers == NULL)
	{
		return;
	}
	const CvPlayer& player = GET_PLAYER((PlayerTypes)iOwner);
	CvCascadeEvalCtx ec;
	pCity->getCityContext().fillEvalCtx(ec);
	player.getEmpireContext().fillEvalCtx(ec);
	EnablerKernel::wireOperatingBuildings(pCity, ec);
	const CvCascadeEvalFlags kFlags;

	CvActionContext context;
	context.player = &GET_PLAYER((PlayerTypes)iOwner);
	context.city = pCity;
	context.plot = pPlot;
	context.evalCtx = &ec;
	context.selfFeature = pPlot;   // the feature on the city's own plot is the carrier, `self`

	const std::vector<CvTriggerEntry*>& entries = pTriggers->entries();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		const CvTriggerEntry* pEntry = entries[i];
		// the state-conditioned entries -- asked when the city's population changes; an `on*` happening is not this one
		if (!pEntry->happening.empty())
		{
			continue;
		}
		// The threshold is an ordinary §3 state condition, through the ONE evaluator (docs/architecture/patterns.md §DRY (single implementation)).
		if (pEntry->condition != NULL && !cascadeEvalCondition(pEntry->condition, ec, kFlags))
		{
			continue;
		}
		CvActionReport report;
		CvVerbs::apply(pEntry->action, context, report);
		if (pPlot->getFeatureType() == NO_FEATURE)
		{
			return;   // the subject is gone -- a second entry has nothing left to act on
		}
	}
}

///<summary>One place an event can happen (triggers.md, the data never targets): a city of the player and a plot of
/// its vicinity, with the parts of the context the event reads -- a unit of the player's on that plot, the
/// counterpart and its city, a religion -- tested together. A part the event does not read is none.</summary>
struct TrEventContext
{
	CvCity* pCity;
	const CvPlot* pPlot;
	CvUnit* pUnit;                  // NULL = none
	PlayerTypes eCounterpart;       // NO_PLAYER = none
	CvCity* pCounterpartCity;       // NULL = none
	ReligionTypes eReligion;        // NO_RELIGION = none
	PlayerTypes eSetOffBy;          // the player whose `fires` set the event off; NO_PLAYER = none
	TrEventContext(CvCity* pPlaceCity, const CvPlot* pPlacePlot)
		: pCity(pPlaceCity), pPlot(pPlacePlot), pUnit(NULL), eCounterpart(NO_PLAYER), pCounterpartCity(NULL),
		  eReligion(NO_RELIGION), eSetOffBy(NO_PLAYER) {}
};

static void tr_offerChoices(int iPlayer, const CvTriggers& kPlane, const CvTriggerEntry& kEntry, int iEvent,
	const TrEventContext& kContext);
static void tr_fillEventCtx(const CvPlayer& player, const TrEventContext& kContext, CvCascadeEvalCtx& ec);
static void tr_placeContexts(const CvPlayer& player, const TrEventContext& kPlace, int iNeeds,
	std::vector<TrEventContext>& aContexts);

///<summary>An entry the per-turn pass offers, with the context it fired in.</summary>
struct TrCityOffer
{
	const CvTriggers* pPlane;
	const CvTriggerEntry* pEntry;
	TrEventContext kContext;
	TrCityOffer(const CvTriggers* pOfferPlane, const CvTriggerEntry* pOfferEntry, const TrEventContext& kOfferContext)
		: pPlane(pOfferPlane), pEntry(pOfferEntry), kContext(kOfferContext) {}
};

// The turn's planes of a city's active buildings and of every property, the `onTurn` entries and the state-only
// ones: each entry that holds
// rolls its odds, when it authors any, and its action applies through the one dispatch every plane shares (json §1),
// or its `choices` wait on the owner's pick.
static void tr_applyCityPerTurn(CvCity* pCity)
{
	CvPlayer& player = GET_PLAYER(pCity->getOwner());
	// the contexts ARE the eval state (contexts.md): city/plot + player/team through the fill seams, never a
	// hand-assembled raw-pointer ctx beside them
	CvCascadeEvalCtx ec;
	pCity->getCityContext().fillEvalCtx(ec);
	player.getEmpireContext().fillEvalCtx(ec);
	EnablerKernel::wireOperatingBuildings(pCity, ec);

	const OperatingBuildings& ob = EnablerKernel::operatingBuildings(pCity);
	const int iTurn = GC.getGame().getGameTurn();
	int iHealed = 0;
	int iSpawned = -1;
	int iSpawnCount = 0;
	std::vector<TrCityOffer> aOffered;

	// the planes asked here: the city's operating buildings, and every property, whose triggers fire in a city by
	// its value there (triggers.md)
	std::vector<const CvTriggers*> aPlanes;
	for (std::set<int>::const_iterator it = ob.active.begin(); it != ob.active.end(); ++it)
	{
		const CvInfo* pBuilding = InfoRepo<CvBuildingInfo>::get().get(*it);
		if (pBuilding != NULL && pBuilding->getTriggers() != NULL)
		{
			aPlanes.push_back(pBuilding->getTriggers());
		}
	}
	for (int iProperty = 0; iProperty < GC.getNumPropertyInfos(); ++iProperty)
	{
		const CvTriggers* pTriggers = GC.getPropertyInfo((PropertyTypes)iProperty).getTriggers();
		if (pTriggers != NULL && !pTriggers->entries().empty())
		{
			aPlanes.push_back(pTriggers);
		}
	}

	for (size_t iPlane = 0; iPlane < aPlanes.size(); ++iPlane)
	{
		const CvTriggers* pPlane = aPlanes[iPlane];
		const std::vector<CvTriggerEntry*>& entries = pPlane->entries();
		for (size_t i = 0; i < entries.size(); ++i)
		{
			const CvTriggerEntry* pEntry = entries[i];
			// The onTurn entries and the state-only ones (json §5: a state-only trigger is asked each turn) -- the
			// promote entries ride the targeted-propagation free-promotion path (SEVT_CITY_BUILDING_ACTIVATED /
			// SEVT_UNIT_ENTERED_CITY), never a per-turn rescan.
			const bool bStateOnly = pEntry->happening.empty() && !pEntry->consideredAction && pEntry->condition != NULL;
			if (pEntry->happening != "onTurn" && !bStateOnly) continue;
			// RECURRENCE (json §3.8 / §5): "onTurn" = every turn; {"onTurn": N} = every Nth.
			if (pEntry->happeningInterval > 1 && (iTurn % pEntry->happeningInterval) != 0) continue;
			// The entry's own gate and its state condition, through the ONE evaluator (docs/architecture/patterns.md §DRY (single implementation)).
			// An entry reading more of its context than the city -- a counterpart, a religion, a unit -- holds in the
			// contexts the city's own plot gives it (triggers.md, the data never targets).
			std::vector<TrEventContext> aHolding;
			if ((pEntry->contextNeeds & TRIGGER_NEEDS_BESIDE_PLACE) != 0)
			{
				std::vector<TrEventContext> aPlaceContexts;
				tr_placeContexts(player, TrEventContext(pCity, pCity->plot()), pEntry->contextNeeds, aPlaceContexts);
				for (size_t iContext = 0; iContext < aPlaceContexts.size(); ++iContext)
				{
					CvCascadeEvalCtx contextEc;
					tr_fillEventCtx(player, aPlaceContexts[iContext], contextEc);
					if (tr_entryHolds(*pEntry, contextEc)) aHolding.push_back(aPlaceContexts[iContext]);
				}
				if (aHolding.empty()) continue;
			}
			else if (!tr_entryHolds(*pEntry, ec)) continue;
			if (pEntry->action.healUnitCombatId >= 0) continue;   // the heal RATE -- the modifier plane's, not an action
			// THE TRIGGER'S ODDS (json.md §5): rolled once per entry, only when the entry authors any -- an entry with
			// no `chance` fires whenever its condition holds
			const int iOdds = tr_entryOdds10000(*pEntry, pCity, ec);
			if (iOdds >= 0 && (iOdds == 0 || GC.getGame().getSorenRandNum(10000, "Trigger Spawn Check") >= iOdds)) continue;
			// the context it fires in: the city, or one of those it holds in, picked off the synchronized stream
			TrEventContext kContext(pCity, pCity->plot());
			if (!aHolding.empty())
			{
				kContext = aHolding[(aHolding.size() == 1) ? 0 : GC.getGame().getSorenRandNum((int)aHolding.size(), "Trigger Context")];
			}

			// an entry offering choices (triggers.md) waits on the owner's pick, as an event's does -- offered once
			// this walk is done, since the AI answers at once and its pick may change the set being walked
			if (!pEntry->choices.empty())
			{
				aOffered.push_back(TrCityOffer(pPlane, pEntry, kContext));
				continue;
			}

			const bool bHostile = tr_spawnsHostile(pEntry);
			CvCascadeEvalCtx contextEc;
			tr_fillEventCtx(player, kContext, contextEc);
			CvActionContext context;
			context.player = &player;
			context.city = pCity;
			context.plot = pCity->plot();
			context.unit = kContext.pUnit;
			if (kContext.eCounterpart != NO_PLAYER)
			{
				context.counterpartPlayer = kContext.eCounterpart;
				context.counterpartTeam = GET_PLAYER(kContext.eCounterpart).getTeam();
			}
			context.evalCtx = ((pEntry->contextNeeds & TRIGGER_NEEDS_BESIDE_PLACE) != 0) ? &contextEc : &ec;
			if (bHostile)
			{
				context.unitReceiver = &GET_PLAYER((PlayerTypes)BARBARIAN_PLAYER);
			}
			CvActionReport report;
			CvVerbs::apply(pEntry->action, context, report);
			iHealed += report.healed;
			for (size_t u = 0; u < report.spawned.size(); ++u)
			{
				iSpawned = (int)report.spawned[u].first->getUnitType();
				++iSpawnCount;
				tr_spawnMessage(pCity, report.spawned[u].first, bHostile);
			}
		}
	}

	if (iSpawnCount > 0 || iHealed > 0)
	{
		// The SPAWNED field is added ONLY when a unit actually landed: a sentinel -1 through the SFT_UNIT index
		// formatter renders "spawned=?", which cannot be told apart from "a spawn was attempted and failed" --
		// an ambiguous line defeats the point of a surface you reconstruct state from.
		CvSpineEvent ev(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_REPEAT, 1);
		ev.addI(TF_SUPPRESSED, s_bSuppressed ? 1 : 0)
		  .addI(TF_PLAYER, pCity->getOwner()).addI(TF_CITY, pCity->getID())
		  .addI(TF_HEALED, iHealed);
		if (iSpawnCount > 0) { ev.addI(TF_SPAWNED, iSpawned); }
		eventSpine().emit(ev);
	}

	for (size_t i = 0; i < aOffered.size(); ++i)
	{
		tr_offerChoices(player.getID(), *aOffered[i].pPlane, *aOffered[i].pEntry, NO_EVENT, aOffered[i].kContext);
	}
}

// The player's per-turn provisions. Suppressed inside the load bracket like every other apply: a grant is the
// RESULT of a genuine in-play acquisition, and a load is not one (docs/spine.md §5 (the load reseed)).
static void tr_applyPerTurn(int iPlayer)
{
	if (s_bSuppressed) return;
	if (iPlayer < 0 || iPlayer >= MAX_PLAYERS) return;
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	if (!player.isAlive()) return;
	foreach_(CvCity* pLoopCity, player.cities())
	{
		tr_applyCityPerTurn(pLoopCity);
	}
}

// A CITY WAS FOUNDED -- the settle-time provisions. Today this hands over the FOUNDER's `grants.buildings`
// (json §5: the settler's considered action IS founding): a settler seeding buildings into the city it founds.
// That is a NEW mechanic coined for this rework, so there is no legacy apply to mirror -- the data has been
// authored and inert, waiting for a trigger.
// It also hands over the founder's conditioned NUMERIC pulses -- the trait start CULTURE and bonus POPULATION,
// which are conditional grants living on the founder ([json.md] §5), each gated by the trait as the entry's own
// `enabled`. They are read off the conditioned-pulse tail rather than the pulse MAP: the map holds one summed
// number per channel with nowhere to put a condition, so reading them there would hand every civilization the
// sum of every trait's bonus ([CvGrants.h] -- the split mirrors the modifier plane's compiled-sum + tail).
// ⛔ The other settle-time provisions (start-era freePopulation, civilization buildings, FreeStartEra,
// barbarianInitialDefenders) still apply in CvPlayer::found: several are not authored in a `grants` block at
// all, so the machine cannot resolve them off consideredGrants() until the curator emits them
// (grant-apply-sites.md §5.4).
static void tr_resolveCityFounded(int iOwner, int iCity, int iFounderType)
{
	if (iOwner < 0 || iFounderType < 0) return;
	const CvInfo* j = InfoRepo<CvUnitInfo>::get().get(iFounderType);
	if (j == NULL || j->consideredGrants() == NULL) return;
	const std::vector<int>* pSeeds = j->consideredGrants()->list(tr_keyBuildings);
	const std::vector<int>* pUnits = j->consideredGrants()->list(tr_keyUnits);
	// ⚠ The guard covers EVERY payload this resolver hands over, not just the buildings. A founder carrying only
	// amounts would otherwise return before applying any of them.
	if ((pSeeds == NULL || pSeeds->empty())
	&& (pUnits == NULL || pUnits->empty())
	&& j->consideredGrants()->amountCount() == 0) return;

	CvPlayer& player = GET_PLAYER((PlayerTypes)iOwner);
	CvCity* pCity = player.getCity(iCity);
	int nPlaced = 0;
	if (!s_bSuppressed && pCity != NULL)
	{
		// the contexts ARE the eval state (contexts.md): the fill seams, never a hand-assembled raw ctx
		CvCascadeEvalCtx ec;
		pCity->getCityContext().fillEvalCtx(ec);
		player.getEmpireContext().fillEvalCtx(ec);
		EnablerKernel::wireOperatingBuildings(pCity, ec);   // the enabler's sets are the third leg (see above)
		const CvCascadeEvalFlags kFlags;
		for (size_t i = 0; pSeeds != NULL && i < pSeeds->size(); ++i)
		{
			const int iBuilding = (*pSeeds)[i];
			if (iBuilding < 0) continue;
			// the entry's own `enabled` condition (the §3.9 conditioned object form), index-parallel to the ids
			const CvCondition* pEnabled = j->consideredGrants()->listCond(tr_keyBuildings, i);
			if (pEnabled != NULL && !cascadeEvalCondition(pEnabled, ec, kFlags)) continue;
			if (pCity->hasBuilding((BuildingTypes)iBuilding)) continue;
			pCity->changeHasBuilding((BuildingTypes)iBuilding, true);
			++nPlaced;
		}
		// The founder's `grants.units` -- a settler that CARRIES an escort hands it over on its considered action,
		// exactly as it hands over its founder buildings. A granted unit is an ORDINARY unit ([triggers.md]):
		// created through the ONE creation step, so it is owed exactly what a trained unit is owed and nothing
		// downstream can tell it apart from one.
		// ⛔ It inherits NOTHING from the founder. Handing the escort the settler's accumulated experience was the
		// legacy Python shape and is DEAD (owner: paying XP for walking a settler is bad game design) -- the unit
		// is created fresh, like any other.
		for (size_t i = 0; pUnits != NULL && i < pUnits->size(); ++i)
		{
			const int iUnit = (*pUnits)[i];
			if (iUnit < 0) continue;
			const CvCondition* pEnabled = j->consideredGrants()->listCond(tr_keyUnits, i);
			if (pEnabled != NULL && !cascadeEvalCondition(pEnabled, ec, kFlags)) continue;
			player.createUnit((UnitTypes)iUnit, pCity->getX(), pCity->getY());
			++nPlaced;
		}
		// The founder's amounts (the trait-conditioned start culture and population), each entry gated in this
		// city's context by the one applier every plane calls.
		std::vector<std::pair<int, int> > applied;
		CvVerbs::handOver(*j->consideredGrants(), player, pCity, NULL, NO_TEAM, ec, applied);
		nPlaced += (int)applied.size();
	}
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_FOUND, 1)
		.addI(TF_SUPPRESSED, s_bSuppressed ? 1 : 0).addI(TF_APPLIED, nPlaced)
		.addI(TF_PLAYER, iOwner).addI(TF_CITY, iCity).addI(TF_UNIT, iFounderType)
		// ⚠ NULL-guarded: the payload guard above admits a founder carrying only pulses or only units, so
		// `pSeeds` is legitimately absent here.
		.addI(TF_GRANTBUILDINGS, (pSeeds != NULL) ? (int)pSeeds->size() : 0));
}

// LEG TWO of the free building: a city that STARTS EXISTING folds what its owner ALREADY holds. Leg one fans the
// grantor over the cities standing at the time, so without this a city founded or acquired AFTERWARDS never
// receives its copies -- *"I build it in the first city, and then every city afterwards gets a free copy"*
// (owner). ⚑ It is the amenity fold's two-leg shape, for the same reason: a grantor fact cannot reach a city
// that does not exist yet, so the CITY side folds on arrival ([contexts.md](../architecture/contexts.md)).
//
// ⛔ EMPIRE-scoped entries ONLY. An unscoped entry is the considered action's own target and was already placed
// where it was earned; re-placing it in every later city would silently promote a local grant to an empire one.
//
// ⚑ The self-granting population needs no special case and that is the point: once ANY city holds the source its
// empire count is non-zero, so every city arriving afterwards folds a copy -- which is exactly what "build it in
// the first city, every city afterwards gets one" means.
static int tr_foldOwnerGrantedBuildings(int iOwner, int iCity)
{
	if (iOwner < 0 || iCity < 0 || s_bSuppressed)
	{
		return 0;
	}
	CvPlayer& player = GET_PLAYER((PlayerTypes)iOwner);
	CvCity* pCity = player.getCity(iCity);
	if (pCity == NULL)
	{
		return 0;
	}
	int nPlaced = 0;
	const CvCascadeEvalFlags kFlags;
	const int iNumBuildings = GC.getNumBuildingInfos();
	for (int iSource = 0; iSource < iNumBuildings; ++iSource)
	{
		// the player's own O(1) empire aggregate -- the tally's read-not-store rule (tally.md §2)
		if (player.getBuildingCount((BuildingTypes)iSource) <= 0)
		{
			continue;
		}
		const CvInfo* jSource = InfoRepo<CvBuildingInfo>::get().get(iSource);
		if (jSource == NULL || jSource->consideredGrants() == NULL)
		{
			continue;
		}
		const std::vector<int>* pList = jSource->consideredGrants()->list(tr_keyBuildings);
		if (pList == NULL)
		{
			continue;
		}
		for (size_t i = 0; i < pList->size(); ++i)
		{
			if (jSource->consideredGrants()->listScope(tr_keyBuildings, i) != tr_keyScopeEmpire)
			{
				continue;
			}
			nPlaced += CvVerbs::placeGrantedBuilding(pCity, (*pList)[i],
				jSource->consideredGrants()->listCond(tr_keyBuildings, i), kFlags);
		}
	}
	return nPlaced;
}

// THE CAPITAL RELOCATED -- re-seed the palace into the new capital. The palace is what MAKES a city the capital
// (setupBuilding's isCapital branch calls setCapitalCity), so without this a captured capital never relocates:
// the settler's `grants.buildings` covers FOUNDING only, and the civilization building list that used to carry the palace on
// relocation no longer does. Same gate as the founding case -- the building on its OWN absence -- so an empire
// that still holds a palace somewhere gets nothing.
static void tr_resolveCapitalChanged(int iOwner, int iCity)
{
	if (iOwner < 0 || iCity < 0) return;   // -1 city = no city left to be a capital
	CvPlayer& player = GET_PLAYER((PlayerTypes)iOwner);
	CvCity* pCity = player.getCity(iCity);
	if (pCity == NULL) return;

	// The capital building is the one flagged isCapital -- the same identity the engine keys setCapitalCity on.
	static int s_iCapitalBuilding = -2;
	if (s_iCapitalBuilding == -2)
	{
		s_iCapitalBuilding = -1;
		for (int i = 0; i < GC.getNumBuildingInfos(); ++i)
		{
			if (GC.getBuildingInfo((BuildingTypes)i).providesAmenity(CLS_AMENITY_CAPITAL)) { s_iCapitalBuilding = i; break; }
		}
	}
	if (s_iCapitalBuilding < 0) return;

	const int nHave = player.getBuildingCount((BuildingTypes)s_iCapitalBuilding);
	const bool bApplied = !s_bSuppressed && nHave == 0 && !pCity->hasBuilding((BuildingTypes)s_iCapitalBuilding);
	if (bApplied) pCity->changeHasBuilding((BuildingTypes)s_iCapitalBuilding, true);

	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_FOUND, 1)
		.addI(TF_SUPPRESSED, s_bSuppressed ? 1 : 0).addI(TF_APPLIED, bApplied ? 1 : 0)
		.addI(TF_PLAYER, iOwner).addI(TF_CITY, iCity).addI(TF_BUILDING, s_iCapitalBuilding));
}

// ===================== EVENTS -- set off by hand or by a `fires` (docs/specs/triggers.md) =====================

// What one event's action did where it landed, for its diagnostic line.
struct TrEventApplied
{
	int iBuildings;
	int iUnits;
	int iPlaced;
	int iAmounts;
	int iFired;
	int iDestroyed;
	int iDeposited;
	int iGranted;
	int iRelations;
	int iSpread;
	int iCollateral;
	int iTimers;
	int iOccupationReduced;
	int iUnapplied;
	CvCity* pSelfCity;   // the city `destroy: self` names, disbanded once the event is done with it (tr_disbandSelfCity)
	TrEventApplied() : iBuildings(0), iUnits(0), iPlaced(0), iAmounts(0), iFired(0), iDestroyed(0), iDeposited(0), iGranted(0),
		iRelations(0), iSpread(0), iCollateral(0), iTimers(0), iOccupationReduced(0), iUnapplied(0), pSelfCity(NULL) {}
};

///<summary>The context a `fires` carries forward beyond the city and plot its spine fact names -- the unit, the
/// counterpart and its city, the religion. Set around the fire's synchronous emit and taken by the set-off that emit
/// causes; NULL outside a fire, so an event set off by hand carries none.</summary>
static const TrEventContext* s_pFiredContext = NULL;

// `fires` sets another event off for the same player, now, through the same fact a hand fire announces, carrying
// the context it fired in forward (triggers.md). A delayed fire is not applied yet and counts as unapplied; its odds
// are drawn here, off the synchronized stream.
static int tr_pickCategoryEvent(int iPlayer, const CvTriggerFire& kFire, const TrEventContext& kContext);

static void tr_applyEventFires(const CvTriggerAction& kAction, int iPlayer, const TrEventContext& kContext,
	TrEventApplied& kApplied)
{
	const int iCity = (kContext.pCity != NULL) ? kContext.pCity->getID() : -1;
	const int iPlot = (kContext.pPlot != NULL) ? GC.getMap().plotNum(kContext.pPlot->getX(), kContext.pPlot->getY()) : -1;
	for (size_t i = 0; i < kAction.fires.size(); ++i)
	{
		const CvTriggerFire& kFire = kAction.fires[i];
		if (kFire.delay > 0)
		{
			++kApplied.iUnapplied;
			continue;
		}
		if (kFire.chance > 0 && GC.getGame().getSorenRandNum(10000, "Event Fires Chance") >= kFire.chance)
		{
			continue;
		}
		// a category fire sets off the one event its loop picks for this context, or none
		const int iEvent = (kFire.eventId >= 0) ? kFire.eventId : tr_pickCategoryEvent(iPlayer, kFire, kContext);
		if (iEvent < 0)
		{
			continue;
		}
		++kApplied.iFired;
		const TrEventContext* pOuter = s_pFiredContext;
		s_pFiredContext = &kContext;
		emitEventSetOff(iPlayer, iEvent, iCity, iPlot);
		s_pFiredContext = pOuter;
	}
}

// A `fires` chain is followed synchronously, so an event that sets itself off (directly or round a loop) would
// never return; the chain stops at this depth and the line that hits it says so.
static const int TR_EVENT_MAX_DEPTH = 16;
static int s_iEventDepth = 0;

// An unanswered choice expires this many turns after its event fired (triggers.md: a safety net for a pick that
// never arrives -- the popup offers no way to close it while an option is available).
static const int TR_EVENT_CHOICE_TURNS = 2;

// The parts of the context an event picked, on its line: each only when the context holds it.
static void tr_addContext(CvSpineEvent& ev, const TrEventContext& kContext)
{
	if (kContext.pCity != NULL)
	{
		ev.addI(TF_CITY, kContext.pCity->getID());
	}
	if (kContext.pPlot != NULL)
	{
		ev.addI(TF_PLOT, GC.getMap().plotNum(kContext.pPlot->getX(), kContext.pPlot->getY()));
	}
	if (kContext.pUnit != NULL)
	{
		ev.addI(TF_UNIT, kContext.pUnit->getUnitType());
	}
	if (kContext.eCounterpart != NO_PLAYER)
	{
		ev.addI(TF_COUNTERPART, kContext.eCounterpart);
	}
	if (kContext.eReligion != NO_RELIGION)
	{
		ev.addI(TF_RELIGION, kContext.eReligion);
	}
}

// The evaluation for one context of an event: the city's and the player's contexts, the operating set, the plot
// bound as the evaluation's target, and the unit, counterpart and religion in context.
static void tr_fillEventCtx(const CvPlayer& player, const TrEventContext& kContext, CvCascadeEvalCtx& ec)
{
	if (kContext.pCity != NULL)
	{
		kContext.pCity->getCityContext().fillEvalCtx(ec);
	}
	player.getEmpireContext().fillEvalCtx(ec);
	if (kContext.pCity != NULL)
	{
		EnablerKernel::wireOperatingBuildings(kContext.pCity, ec);
	}
	if (kContext.pPlot != NULL)
	{
		ec.target = CASC_TARGET_PLOT;
		ec.plotContext = &kContext.pPlot->getPlotContext();
	}
	ec.unit = kContext.pUnit;
	ec.religion = kContext.eReligion;
	ec.counterpart = (kContext.eCounterpart != NO_PLAYER) ? &GET_PLAYER(kContext.eCounterpart).getEmpireContext() : NULL;
	ec.counterpartCity = (kContext.pCounterpartCity != NULL) ? &kContext.pCounterpartCity->getCityContext() : NULL;
	ec.setOffBy = kContext.eSetOffBy;
}

// Where an event's action lands: the player, the city and the plot it happens in, the unit, and the counterpart a
// relation verb acts toward, asked in its evaluation.
static CvActionContext tr_eventActionCtx(int iPlayer, int iEvent, const TrEventContext& kContext, const CvCascadeEvalCtx& ec)
{
	CvActionContext context;
	context.eventId = iEvent;
	context.player = &GET_PLAYER((PlayerTypes)iPlayer);
	context.city = kContext.pCity;
	context.plot = (kContext.pPlot != NULL) ? GC.getMap().plot(kContext.pPlot->getX(), kContext.pPlot->getY()) : NULL;
	context.unit = kContext.pUnit;
	if (kContext.eCounterpart != NO_PLAYER)
	{
		context.counterpartPlayer = kContext.eCounterpart;
		context.counterpartTeam = GET_PLAYER(kContext.eCounterpart).getTeam();
	}
	context.evalCtx = &ec;
	return context;
}

static void tr_askQuests(int iPlayer, int iFacts, int iTargetTile);

// THE QUEST IS PLACED (triggers.md): the empire holds it, with the city and plot the action happened in as its
// context. Its free promotions complete the relation for the units already standing in the empire's cities, as a
// trait gained does.
static void tr_placeQuest(int iPlayer, const CvTriggerQuest& kQuest, const CvActionContext& context)
{
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	QuestData kData;
	kData.m_szCarrier = kQuest.carrier->carrier();
	kData.m_iQuest = kQuest.index;
	kData.m_iTurn = GC.getGame().getGameTurn();
	kData.m_iCityId = (context.city != NULL) ? context.city->getID() : -1;
	kData.m_iPlotX = (context.plot != NULL) ? context.plot->getX() : -1;
	kData.m_iPlotY = (context.plot != NULL) ? context.plot->getY() : -1;
	kData.m_eOtherPlayer = (PlayerTypes)context.counterpartPlayer;
	kData.m_eReligion = (context.evalCtx != NULL) ? (ReligionTypes)context.evalCtx->religion : NO_RELIGION;
	// another player's city is the quest's target, followed by its tile whoever holds it (triggers.md)
	if (context.city != NULL && context.city->getOwner() != iPlayer)
	{
		kData.m_iTargetX = context.city->getX();
		kData.m_iTargetY = context.city->getY();
	}
	player.addQuest(kData);
	const int iPlaced = (int)player.getQuests().size() - 1;

	int iPromoted = 0;
	if (!kQuest.triggers.empty())
	{
		foreach_(CvCity* pLoopCity, player.cities())
		{
			foreach_(CvUnit* pLoopUnit, pLoopCity->plot()->units())
			{
				if (pLoopUnit->getOwner() != player.getID()) continue;
				iPromoted += tr_promoteFromEntryList(pLoopCity, pLoopUnit, kQuest.triggers);
			}
		}
		if (iPromoted > 0)
		{
			player.addQuestApplication(iPlaced);
		}
	}
	CvSpineEvent ev(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_QUEST, 1);
	ev.addI(TF_PLAYER, iPlayer);
	tr_addCarrier(ev, kData.m_szCarrier);
	ev.addI(TF_QUEST, kQuest.index).addI(TF_CITY, kData.m_iCityId).addI(TF_FREEPROMOS, iPromoted);
	eventSpine().emit(ev);
	// a goal already met when the quest is placed has no fact still to come; it is asked now
	tr_askQuests(iPlayer, QUEST_FACT_BUILDINGS | QUEST_FACT_UNITS | QUEST_FACT_TECHS | QUEST_FACT_OTHER, -1);
}

// One action of an event, applied where it fired, through the one action dispatch every plane shares (json §1).
// kContext is the event context the action context was made from, which a `fires` carries forward.
static void tr_applyEventAction(const CvTriggerAction& kAction, int iPlayer, const TrEventContext& kContext,
	const CvActionContext& context, TrEventApplied& kApplied)
{
	CvActionReport report;
	CvVerbs::apply(kAction, context, report);
	kApplied.iBuildings += report.buildings;
	kApplied.iUnits += (int)report.spawned.size();
	kApplied.iPlaced += (int)(report.placedBonuses.size() + report.placedFeatures.size() + report.placedImprovements.size())
		+ (report.terraformed ? 1 : 0);
	kApplied.iAmounts += (int)report.amounts.size();
	kApplied.iDestroyed += report.destroyed;
	kApplied.iDeposited += report.deposited;
	kApplied.iGranted += report.granted;
	kApplied.iRelations += report.relations;
	kApplied.iSpread += report.spread;
	kApplied.iCollateral += report.collateralHit;
	kApplied.iTimers += report.timers;
	kApplied.iOccupationReduced += report.occupationReduced;
	kApplied.iUnapplied += report.unapplied;
	if (report.destroyedSelf)
	{
		++kApplied.iDestroyed;
	}
	if (report.selfCity != NULL)
	{
		kApplied.pSelfCity = report.selfCity;
	}
	if (kAction.consumes)
	{
		++kApplied.iUnapplied;   // an event has no acting unit to spend
	}
	++s_iEventDepth;
	tr_applyEventFires(kAction, iPlayer, kContext, kApplied);
	--s_iEventDepth;
	if (kAction.quest != NULL)
	{
		tr_placeQuest(iPlayer, *kAction.quest, context);
	}
}

// The city `destroy: self` named, disbanded through the one engine step once the event has said and done all it
// does with it (triggers.md: `self` is the object the event happens on).
static void tr_disbandSelfCity(TrEventApplied& kApplied)
{
	if (kApplied.pSelfCity == NULL)
	{
		return;
	}
	CvCity* pCity = kApplied.pSelfCity;
	kApplied.pSelfCity = NULL;
	GET_PLAYER(pCity->getOwner()).disband(pCity);
}

static bool tr_eventInGame(const CvInfo& kEvent);
static bool tr_eventLandsInCarried(int iPlayer, int iEvent, const CvInfo& kEvent, const TrEventContext& kCarried);

// How deep the offer check is following the events a choice fires, each of which may offer choices that fire.
static int s_iOfferDepth = 0;

// Whether every event a choice's action fires by name, now, can happen in the context the `fires` carries forward
// (triggers.md, what a choice offers). A chain deeper than an event chain may run is not followed further.
static bool tr_firedEventsLand(const CvTriggerAction& kAction, int iPlayer, const TrEventContext& kContext)
{
	if (s_iOfferDepth >= TR_EVENT_MAX_DEPTH)
	{
		return true;
	}
	TrEventContext kCarried = kContext;
	kCarried.eSetOffBy = (PlayerTypes)iPlayer;
	bool bLands = true;
	++s_iOfferDepth;
	for (size_t i = 0; i < kAction.fires.size() && bLands; ++i)
	{
		const CvTriggerFire& kFire = kAction.fires[i];
		if (kFire.eventId < 0 || kFire.delay > 0)
		{
			continue;
		}
		const CvInfo* pEvent = InfoRepo<CvEventInfo>::get().get(kFire.eventId);
		bLands = pEvent != NULL && pEvent->getTriggers() != NULL && tr_eventInGame(*pEvent)
			&& tr_eventLandsInCarried(iPlayer, kFire.eventId, *pEvent, kCarried);
	}
	--s_iOfferDepth;
	return bLands;
}

// Whether a choice is offered in a context (triggers.md, what a choice offers): its own `enabled` / `disabled`
// precondition holds there, its action can land there, and every event it fires can happen there. context is the
// action context made from kContext.
static bool tr_eventChoiceOffered(const CvTriggerChoice& kChoice, const CvActionContext& context, const TrEventContext& kContext)
{
	const CvCascadeEvalFlags kFlags;
	const CvCascadeEvalCtx& ec = *context.evalCtx;
	if (kChoice.enabled != NULL && !cascadeEvalCondition(kChoice.enabled, ec, kFlags)) return false;
	if (kChoice.disabled != NULL && cascadeEvalCondition(kChoice.disabled, ec, kFlags)) return false;
	return CvVerbs::canLand(kChoice.action, context)
		&& tr_firedEventsLand(kChoice.action, context.player->getID(), kContext);
}

// Whether an event can happen in a context it holds in: its action can land there, or, when it offers choices, at
// least one of them is offered there (triggers.md: the engine finds a context where it can land). context is the
// action context made from kContext.
static bool tr_eventLands(const CvTriggerEntry& kEntry, const CvActionContext& context, const TrEventContext& kContext)
{
	if (kEntry.choices.empty())
	{
		return CvVerbs::canLand(kEntry.action, context);
	}
	for (size_t i = 0; i < kEntry.choices.size(); ++i)
	{
		if (tr_eventChoiceOffered(*kEntry.choices[i], context, kContext))
		{
			return true;
		}
	}
	return false;
}

// The record's entry -- an event's, a building's, or a quest's inside either -- or NULL when the record names nothing
// the loaded data still has.
static const CvTriggerEntry* tr_recordEntry(const EventTriggeredData& kRecord)
{
	const CvTriggers* pPlane = tr_carrierPlane(kRecord.m_szCarrier);
	return (pPlane != NULL) ? pPlane->entryAt(kRecord.m_iEntry) : NULL;
}

// The record's context, or false when a city or plot it was recorded with is gone (one it was recorded without
// stays none). A unit, counterpart or counterpart city gone since it fired is none, so a verb that needs it no
// longer lands.
static bool tr_recordCtx(const EventTriggeredData& kRecord, CvCascadeEvalCtx& ec, TrEventContext& kContext)
{
	const CvPlayer& player = GET_PLAYER(kRecord.m_ePlayer);
	const PlayerTypes eCityOwner = (kRecord.m_eCityOwner != NO_PLAYER) ? kRecord.m_eCityOwner : kRecord.m_ePlayer;
	kContext.pCity = (kRecord.m_iCityId >= 0) ? GET_PLAYER(eCityOwner).getCity(kRecord.m_iCityId) : NULL;
	kContext.pPlot = (kRecord.m_iPlotX >= 0) ? GC.getMap().plot(kRecord.m_iPlotX, kRecord.m_iPlotY) : NULL;
	if ((kRecord.m_iCityId >= 0 && kContext.pCity == NULL) || (kRecord.m_iPlotX >= 0 && kContext.pPlot == NULL)) return false;
	kContext.pUnit = (kRecord.m_iUnitId >= 0) ? player.getUnit(kRecord.m_iUnitId) : NULL;
	if (kRecord.m_eOtherPlayer != NO_PLAYER && GET_PLAYER(kRecord.m_eOtherPlayer).isAlive())
	{
		kContext.eCounterpart = kRecord.m_eOtherPlayer;
		kContext.pCounterpartCity = (kRecord.m_iOtherPlayerCityId >= 0)
			? GET_PLAYER(kRecord.m_eOtherPlayer).getCity(kRecord.m_iOtherPlayerCityId) : NULL;
	}
	kContext.eReligion = kRecord.m_eReligion;
	tr_fillEventCtx(player, kContext, ec);
	return true;
}

// One of a list of texts whose condition holds in the event's context, drawn at random off the ASYNC stream: the
// draw only decides what is shown (triggers.md). NULL when none holds.
static const CvTriggerText* tr_pickText(const std::vector<CvTriggerText*>& texts, const CvCascadeEvalCtx& ec)
{
	const CvCascadeEvalFlags kFlags;
	std::vector<const CvTriggerText*> aHolding;
	for (size_t i = 0; i < texts.size(); ++i)
	{
		const CvTriggerText* pText = texts[i];
		if (pText->enabled != NULL && !cascadeEvalCondition(pText->enabled, ec, kFlags)) continue;
		if (pText->disabled != NULL && cascadeEvalCondition(pText->disabled, ec, kFlags)) continue;
		aHolding.push_back(pText);
	}
	if (aHolding.empty()) return NULL;
	const int iPick = (aHolding.size() == 1) ? 0 : GC.getASyncRand().get((unsigned short)aHolding.size(), "Event text");
	return aHolding[iPick];
}

// The context's other player's adjective, its city's name and the religion's adjective, empty where it holds none.
static const wchar_t* tr_counterpartAdjective(const TrEventContext& kContext)
{
	return (kContext.eCounterpart != NO_PLAYER) ? GET_PLAYER(kContext.eCounterpart).getCivilizationAdjectiveKey() : L"";
}

static const wchar_t* tr_counterpartCityName(const TrEventContext& kContext)
{
	return (kContext.pCounterpartCity != NULL) ? kContext.pCounterpartCity->getNameKey() : L"";
}

static const wchar_t* tr_religionAdjective(const TrEventContext& kContext)
{
	return (kContext.eReligion != NO_RELIGION) ? GC.getReligionInfo(kContext.eReligion).getAdjectiveKey() : L"";
}

// What the player an event happens to reads -- its text and a choice's line -- with the arguments the authored keys
// are written against, in their order: the other player's adjective, the city, the unit, the religion's adjective,
// the building, the other player's city, then the plot's terrain, improvement, bonus and route, then the
// corporation. ⛔ `getText` is varargs, so every argument a key can name is passed; one the context does not hold
// is empty. The bonus is the one the reading player sees.
static CvWString tr_playerText(const CvTriggerText* pText, TeamTypes eReader, const TrEventContext& kContext)
{
	if (pText == NULL)
	{
		return CvWString();
	}
	const CvCity* pCity = kContext.pCity;
	const CvPlot* pPlot = kContext.pPlot;
	const BonusTypes eBonus = (pPlot != NULL) ? pPlot->getBonusType(eReader) : NO_BONUS;
	return gDLL->getText(pText->key.c_str(),
		tr_counterpartAdjective(kContext),
		pCity != NULL ? pCity->getNameKey() : L"",
		kContext.pUnit != NULL ? kContext.pUnit->getNameKey() : L"",
		tr_religionAdjective(kContext),
		L"",
		tr_counterpartCityName(kContext),
		pPlot != NULL && pPlot->getTerrainType() != NO_TERRAIN ? GC.getTerrainInfo(pPlot->getTerrainType()).getTextKeyWide() : L"",
		pPlot != NULL && pPlot->getImprovementType() != NO_IMPROVEMENT ? GC.getImprovementInfo(pPlot->getImprovementType()).getTextKeyWide() : L"",
		eBonus != NO_BONUS ? GC.getBonusInfo(eBonus).getTextKeyWide() : L"",
		pPlot != NULL && pPlot->getRouteType() != NO_ROUTE ? GC.getRouteInfo(pPlot->getRouteType()).getTextKeyWide() : L"",
		L"");
}

// What the other players read when it happens (an `announcement`), against its own order: the empire's adjective, the
// city, the religion's adjective, the other player's adjective, the other player's city, the corporation.
static CvWString tr_announcementText(const CvTriggerText* pText, const CvPlayer& player, const TrEventContext& kContext)
{
	if (pText == NULL)
	{
		return CvWString();
	}
	return gDLL->getText(pText->key.c_str(),
		player.getCivilizationAdjectiveKey(),
		kContext.pCity != NULL ? kContext.pCity->getNameKey() : L"",
		tr_religionAdjective(kContext),
		tr_counterpartAdjective(kContext),
		tr_counterpartCityName(kContext),
		L"");
}

// The announcement goes to every other player who has met the empire, pointing at the plot where they have seen it.
static void tr_announce(const std::vector<CvTriggerText*>& texts, const CvPlayer& player, const TrEventContext& kContext,
	const CvCascadeEvalCtx& ec)
{
	const CvTriggerText* pText = tr_pickText(texts, ec);
	if (pText == NULL)
	{
		return;
	}
	const CvPlot* pPlot = kContext.pPlot;
	const CvWString szText = tr_announcementText(pText, player, kContext);
	for (int iOther = 0; iOther < MAX_PC_PLAYERS; ++iOther)
	{
		const CvPlayer& other = GET_PLAYER((PlayerTypes)iOther);
		if (!other.isAlive() || other.getID() == player.getID() || !GET_TEAM(other.getTeam()).isHasMet(player.getTeam()))
		{
			continue;
		}
		if (pPlot != NULL && pPlot->isRevealed(other.getTeam(), false))
		{
			AddDLLMessage(other.getID(), false, GC.getEVENT_MESSAGE_TIME(), szText, "AS2D_CIVIC_ADOPT",
				MESSAGE_TYPE_MINOR_EVENT, NULL, GC.getCOLOR_WHITE(), pPlot->getX(), pPlot->getY(), true, true);
		}
		else
		{
			AddDLLMessage(other.getID(), false, GC.getEVENT_MESSAGE_TIME(), szText, "AS2D_CIVIC_ADOPT", MESSAGE_TYPE_MINOR_EVENT);
		}
	}
}

static void tr_applyEventChoice(int iPlayer, int iRecord, int iChoice);

// THE AI'S PICK (triggers.md, what a choice offers): every choice offered where the event fired, valued by what its
// action does (CvEventChoiceAI), the best applied at once through the same pick a human's travels; equal values go to
// the first. No draw: the valuation decides.
static void tr_aiPickChoice(int iPlayer, int iEvent, const CvTriggerEntry& kEntry, int iRecord, const TrEventContext& kContext)
{
	CvCascadeEvalCtx ec;
	tr_fillEventCtx(GET_PLAYER((PlayerTypes)iPlayer), kContext, ec);
	const CvActionContext context = tr_eventActionCtx(iPlayer, iEvent, kContext, ec);
	int iBestChoice = -1;
	int iBestWorth = 0;
	int iBestUnvalued = 0;
	int iOffered = 0;
	for (size_t i = 0; i < kEntry.choices.size(); ++i)
	{
		if (!tr_eventChoiceOffered(*kEntry.choices[i], context, kContext))
		{
			continue;
		}
		++iOffered;
		int iUnvalued = 0;
		const int iWorth = CvEventChoiceAI::actionValue(kEntry.choices[i]->action, context, 0, iUnvalued);
		if (iBestChoice < 0 || iWorth > iBestWorth)
		{
			iBestChoice = (int)i;
			iBestWorth = iWorth;
			iBestUnvalued = iUnvalued;
		}
	}
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_EVENT_AI_PICK, 1)
		.addI(TF_PLAYER, iPlayer).addI(TF_EVENT, iEvent).addI(TF_CHOICES, iOffered).addI(TF_CHOICE, iBestChoice)
		.addI(TF_WORTH, iBestWorth).addI(TF_UNVALUED, iBestUnvalued));
	if (iBestChoice >= 0)
	{
		tr_applyEventChoice(iPlayer, iRecord, iBestChoice);
	}
}

// What the moment says to the player it happens to, when it offers no choice to say it in: one of the entry's texts
// whose condition holds, as a message pointed at the plot.
static void tr_tellPlayer(const std::vector<CvTriggerText*>& texts, const CvPlayer& player, const TrEventContext& kContext,
	const CvCascadeEvalCtx& ec)
{
	const CvTriggerText* pText = tr_pickText(texts, ec);
	if (pText == NULL)
	{
		return;
	}
	// pointed at the plot, or the city's tile, or at nothing when the event involves neither
	const CvPlot* pPointAt = (kContext.pPlot != NULL) ? kContext.pPlot : (kContext.pCity != NULL ? kContext.pCity->plot() : NULL);
	const CvWString szText = tr_playerText(pText, player.getTeam(), kContext);
	if (pPointAt != NULL)
	{
		AddDLLMessage(player.getID(), false, GC.getEVENT_MESSAGE_TIME(), szText, "AS2D_CIVIC_ADOPT", MESSAGE_TYPE_MAJOR_EVENT,
			NULL, GC.getCOLOR_HIGHLIGHT_TEXT(), pPointAt->getX(), pPointAt->getY(), true, true);
	}
	else
	{
		AddDLLMessage(player.getID(), false, GC.getEVENT_MESSAGE_TIME(), szText, "AS2D_CIVIC_ADOPT", MESSAGE_TYPE_MAJOR_EVENT);
	}
}

// AN ENTRY OFFERS ITS CHOICES (triggers.md): a record of where it happened waits on the pick -- a human answers in the
// popup, the AI at once. The record names the entry by its carrier and its place in that carrier's plane, so an
// event's, a building's and a quest's choices travel the same way. iEvent is the event the pick closes, counted as an
// occurrence; NO_EVENT for a building's or a quest's.
static void tr_offerChoices(int iPlayer, const CvTriggers& kPlane, const CvTriggerEntry& kEntry, int iEvent,
	const TrEventContext& kContext)
{
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	EventTriggeredData* pRecord = player.addEventTriggered();
	pRecord->m_eEvent = (EventTypes)iEvent;
	pRecord->m_szCarrier = kPlane.carrier();
	pRecord->m_iEntry = kPlane.entryIndex(&kEntry);
	pRecord->m_iTurn = GC.getGame().getGameTurn();
	pRecord->m_ePlayer = (PlayerTypes)iPlayer;
	pRecord->m_iCityId = (kContext.pCity != NULL) ? kContext.pCity->getID() : -1;
	pRecord->m_eCityOwner = (kContext.pCity != NULL && kContext.pCity->getOwner() != iPlayer) ? kContext.pCity->getOwner() : NO_PLAYER;
	pRecord->m_iPlotX = (kContext.pPlot != NULL) ? kContext.pPlot->getX() : -1;
	pRecord->m_iPlotY = (kContext.pPlot != NULL) ? kContext.pPlot->getY() : -1;
	pRecord->m_iUnitId = (kContext.pUnit != NULL) ? kContext.pUnit->getID() : -1;
	pRecord->m_eOtherPlayer = kContext.eCounterpart;
	pRecord->m_iOtherPlayerCityId = (kContext.pCounterpartCity != NULL) ? kContext.pCounterpartCity->getID() : -1;
	pRecord->m_eReligion = kContext.eReligion;
	CvCascadeEvalCtx ec;
	tr_fillEventCtx(player, kContext, ec);
	tr_announce(kEntry.announcement, player, kContext, ec);
	if (player.isHumanPlayer())
	{
		player.addPopup(new CvPopupInfo(BUTTONPOPUP_EVENT, pRecord->getID()));
	}
	else
	{
		tr_aiPickChoice(iPlayer, iEvent, kEntry, pRecord->getID(), kContext);
	}
}

// ===================== quests (triggers.md, choices, `fires` and quests) =====================

// A quest's `success` or `fail` fired: its choices are offered, or its action applies and its text is told.
static void tr_closeQuestWith(int iPlayer, const CvTriggerQuest& kQuest, const CvTriggerEntry& kEntry,
	const TrEventContext& kContext)
{
	if (!kEntry.choices.empty())
	{
		tr_offerChoices(iPlayer, *kQuest.carrier, kEntry, NO_EVENT, kContext);
		return;
	}
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	CvCascadeEvalCtx ec;
	tr_fillEventCtx(player, kContext, ec);
	TrEventApplied kApplied;
	tr_applyEventAction(kEntry.action, iPlayer, kContext, tr_eventActionCtx(iPlayer, NO_EVENT, kContext, ec), kApplied);
	tr_tellPlayer(kEntry.text, player, kContext, ec);
	tr_announce(kEntry.announcement, player, kContext, ec);
	tr_disbandSelfCity(kApplied);
}

// A quest is asked again while it is being asked: an action a closing quest applies can move a count, and the fact
// it emits comes back here. That second ask waits for the first to finish, carrying the facts it was for.
static int s_iQuestAskDepth = 0;
static int s_iQuestFactsPending = 0;

// THE QUESTS ARE ASKED AGAIN (triggers.md: a stored quest is an ordinary consumer of the spine): a fact of one of the
// kinds iFacts names arrived for the player, so each of its open quests whose `success` or `fail` reads such a fact
// -- or reads something no count fact answers -- is asked in the context it was placed in. `success` is asked first;
// the one that holds closes the quest. A quest whose city is no longer the empire's has no context to be asked in and
// closes, unapplied.
static void tr_askQuests(int iPlayer, int iFacts, int iTargetTile);

// A fact about a tile -- its owner, the city on it, that city's owner -- asks every player's quests that follow it
// (triggers.md: a quest on a target follows it, and succeeds when the target's state is what it asks).
static void tr_askQuestsOnTile(int iTile)
{
	if (iTile < 0) return;
	for (int iPlayer = 0; iPlayer < MAX_PLAYERS; ++iPlayer)
	{
		if (GET_PLAYER((PlayerTypes)iPlayer).isAlive() && !GET_PLAYER((PlayerTypes)iPlayer).getQuests().empty())
		{
			tr_askQuests(iPlayer, QUEST_FACT_OTHER, iTile);
		}
	}
}

// Whether a quest follows a tile: its target's tile, or the plot of its context.
static bool tr_questFollows(const QuestData& kData, int iTile)
{
	return (kData.m_iTargetX >= 0 && GC.getMap().plotNum(kData.m_iTargetX, kData.m_iTargetY) == iTile)
		|| (kData.m_iPlotX >= 0 && GC.getMap().plotNum(kData.m_iPlotX, kData.m_iPlotY) == iTile);
}

static void tr_askQuests(int iPlayer, int iFacts, int iTargetTile)
{
	if (s_bSuppressed || iPlayer < 0 || iPlayer >= MAX_PLAYERS) return;
	if (s_iQuestAskDepth > 0)
	{
		// a fact about a target arriving while quests are being asked re-asks every quest of the one being asked
		s_iQuestFactsPending |= (iTargetTile >= 0) ? QUEST_FACT_OTHER : iFacts;
		return;
	}
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	++s_iQuestAskDepth;
	while (iFacts != 0)
	{
		s_iQuestFactsPending = 0;
		int iQuest = 0;
		while (iQuest < (int)player.getQuests().size())
		{
			const QuestData kData = player.getQuests()[iQuest];
			const CvTriggerQuest* pQuest = tr_questOf(kData);
			// a fact about a tile asks the quests following that tile (triggers.md: a quest on a target follows it);
			// any other fact the quests whose conditions read its kind
			const bool bAsked = (pQuest != NULL) && ((iTargetTile >= 0) ? tr_questFollows(kData, iTargetTile)
				: (pQuest->bearsOn & (iFacts | QUEST_FACT_OTHER)) != 0);
			if (!bAsked)
			{
				++iQuest;
				continue;
			}
			// the context it was placed in: the city, plot, counterpart and religion it held then, each only if it
			// held one; one of those no longer in the game is a context gone. A target -- another player's city --
			// is followed by its tile: whichever city stands there now, and none if it was razed, is never gone.
			const bool bTarget = kData.m_iTargetX >= 0;
			const CvPlot* pTargetPlot = bTarget ? GC.getMap().plot(kData.m_iTargetX, kData.m_iTargetY) : NULL;
			CvCity* pQuestCity = bTarget ? (pTargetPlot != NULL ? pTargetPlot->getPlotCity() : NULL)
				: (kData.m_iCityId >= 0 ? player.getCity(kData.m_iCityId) : NULL);
			TrEventContext kContext(pQuestCity, (kData.m_iPlotX >= 0) ? GC.getMap().plot(kData.m_iPlotX, kData.m_iPlotY) : NULL);
			const bool bCounterpartGone = kData.m_eOtherPlayer != NO_PLAYER && !GET_PLAYER(kData.m_eOtherPlayer).isAlive();
			// a target's former holder may be gone because the target was taken: the quest is still asked, without it
			kContext.eCounterpart = (bTarget && bCounterpartGone) ? NO_PLAYER : kData.m_eOtherPlayer;
			kContext.eReligion = kData.m_eReligion;
			const bool bContextGone = (!bTarget && kData.m_iCityId >= 0 && kContext.pCity == NULL)
				|| (kData.m_iPlotX >= 0 && kContext.pPlot == NULL)
				|| (!bTarget && bCounterpartGone);
			const CvTriggerEntry* pClosing = NULL;
			bool bSucceeded = false;
			if (!bContextGone)
			{
				CvCascadeEvalCtx ec;
				tr_fillEventCtx(player, kContext, ec);
				if (pQuest->success != NULL && tr_entryHolds(*pQuest->success, ec))
				{
					pClosing = pQuest->success;
					bSucceeded = true;
				}
				else if (pQuest->fail != NULL && tr_entryHolds(*pQuest->fail, ec))
				{
					pClosing = pQuest->fail;
				}
				if (pClosing == NULL)
				{
					++iQuest;
					continue;
				}
			}
			// closed before its action applies: that action may place quests of its own
			player.removeQuest(iQuest);
			CvSpineEvent ev(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_QUEST, 1);
			ev.addI(TF_PLAYER, iPlayer);
			tr_addCarrier(ev, kData.m_szCarrier);
			ev.addI(TF_QUEST, kData.m_iQuest);
			tr_addContext(ev, kContext);
			if (pClosing == NULL)
			{
				ev.addI(TF_LOST, 1);
			}
			else
			{
				ev.addI(bSucceeded ? TF_SUCCEEDED : TF_FAILED, 1);
			}
			eventSpine().emit(ev);
			if (pClosing != NULL)
			{
				tr_closeQuestWith(iPlayer, *pQuest, *pClosing, kContext);
			}
		}
		iFacts = s_iQuestFactsPending;
		iTargetTile = -1;   // what came in meanwhile are ordinary facts
	}
	--s_iQuestAskDepth;
}

// Whether the event is in this game: its entity-level `enabled` / `disabled` (json §2, the applicability row),
// which reads game options and no scope, so it is asked with a bare evaluation.
static bool tr_eventInGame(const CvInfo& kEvent)
{
	const CvCascadeEvalCtx ec;
	const CvCascadeEvalFlags kFlags;
	return cascadeGateOk(kEvent.getGate(), ec, kFlags);
}

// A place's contexts for an entry (triggers.md, how an event is chosen, step 3): the place with one of each part the
// entry reads -- a counterpart among the other living players and, when it reads one, a city of theirs; a founded
// religion; a unit of the player's on the plot. A plot another empire owns is that empire's, so it is a place only
// for an entry that reads a counterpart, with that empire as the counterpart.
static void tr_placeContexts(const CvPlayer& player, const TrEventContext& kPlace, int iNeeds,
	std::vector<TrEventContext>& aContexts)
{
	aContexts.clear();
	// a place at another player's city, or on a plot another player owns, is that player's: the counterpart
	const PlayerTypes ePlotOwner = (kPlace.pCity != NULL && kPlace.pCity->getOwner() != player.getID())
		? kPlace.pCity->getOwner() : (kPlace.pPlot != NULL) ? kPlace.pPlot->getOwner() : NO_PLAYER;
	const bool bForeignPlot = ePlotOwner != NO_PLAYER && ePlotOwner != player.getID();
	const bool bCounterpart = (iNeeds & (TRIGGER_NEEDS_COUNTERPART | TRIGGER_NEEDS_COUNTERPART_CITY)) != 0;
	if (bForeignPlot && !bCounterpart)
	{
		return;
	}
	aContexts.push_back(kPlace);
	if (bCounterpart)
	{
		std::vector<TrEventContext> aWith;
		for (int iOther = 0; iOther < MAX_PC_PLAYERS; ++iOther)
		{
			const CvPlayer& other = GET_PLAYER((PlayerTypes)iOther);
			if (!other.isAlive() || other.isNPC() || other.getID() == player.getID()) continue;
			if (bForeignPlot && other.getID() != ePlotOwner) continue;
			TrEventContext kWith = kPlace;
			kWith.eCounterpart = other.getID();
			if ((iNeeds & TRIGGER_NEEDS_COUNTERPART_CITY) == 0)
			{
				aWith.push_back(kWith);
				continue;
			}
			foreach_(CvCity* pOtherCity, other.cities())
			{
				kWith.pCounterpartCity = pOtherCity;
				aWith.push_back(kWith);
			}
		}
		aContexts.swap(aWith);
	}
	if (iNeeds & TRIGGER_NEEDS_RELIGION)
	{
		std::vector<TrEventContext> aWith;
		for (size_t i = 0; i < aContexts.size(); ++i)
		{
			for (int iReligion = 0; iReligion < GC.getNumReligionInfos(); ++iReligion)
			{
				if (!GC.getGame().isReligionFounded((ReligionTypes)iReligion)) continue;
				TrEventContext kWith = aContexts[i];
				kWith.eReligion = (ReligionTypes)iReligion;
				aWith.push_back(kWith);
			}
		}
		aContexts.swap(aWith);
	}
	if (iNeeds & TRIGGER_NEEDS_UNIT)
	{
		std::vector<TrEventContext> aWith;
		CvPlot* pPlot = (kPlace.pPlot != NULL) ? GC.getMap().plot(kPlace.pPlot->getX(), kPlace.pPlot->getY()) : NULL;
		for (size_t i = 0; i < aContexts.size() && pPlot != NULL; ++i)
		{
			foreach_(CvUnit* pLoopUnit, pPlot->units())
			{
				if (pLoopUnit->getOwner() != player.getID()) continue;
				TrEventContext kWith = aContexts[i];
				kWith.pUnit = pLoopUnit;
				aWith.push_back(kWith);
			}
		}
		aContexts.swap(aWith);
	}
}

// The places an entry set off with nothing carried is searched in (triggers.md: a context holds only what the
// event involves): each city with each plot of its vicinity when the entry involves both, each city alone when
// only a city, every plot the player owns or borders when only a plot, and the player alone when neither.
static void tr_eventPlaces(const CvPlayer& player, int iNeeds, std::vector<TrEventContext>& aPlaces)
{
	aPlaces.clear();
	const bool bCity = (iNeeds & TRIGGER_NEEDS_CITY) != 0;
	const bool bPlot = (iNeeds & TRIGGER_NEEDS_PLOT) != 0;
	if (bCity)
	{
		// the player's cities, and with a counterpart involved the other players' too: an event's target may be
		// another player's city, which makes that player the counterpart (tr_placeContexts)
		const bool bTargets = (iNeeds & (TRIGGER_NEEDS_COUNTERPART | TRIGGER_NEEDS_COUNTERPART_CITY)) != 0;
		for (int iOwner = 0; iOwner < MAX_PLAYERS; ++iOwner)
		{
			const CvPlayer& owner = GET_PLAYER((PlayerTypes)iOwner);
			if (owner.getID() != player.getID() && (!bTargets || !owner.isAlive() || owner.isNPC()))
			{
				continue;
			}
			foreach_(CvCity* pLoopCity, owner.cities())
			{
				if (!bPlot)
				{
					aPlaces.push_back(TrEventContext(pLoopCity, NULL));
					continue;
				}
				foreach_(const CvPlot* pLoopPlot, pLoopCity->plots())
				{
					aPlaces.push_back(TrEventContext(pLoopCity, pLoopPlot));
				}
			}
		}
		return;
	}
	if (bPlot)
	{
		const CvMap& kMap = GC.getMap();
		for (int iPlot = 0; iPlot < kMap.numPlots(); ++iPlot)
		{
			const CvPlot* pLoopPlot = kMap.plotByIndex(iPlot);
			if (pLoopPlot->getOwner() == player.getID() || pLoopPlot->isAdjacentPlayer(player.getID()))
			{
				aPlaces.push_back(TrEventContext(NULL, pLoopPlot));
			}
		}
		return;
	}
	aPlaces.push_back(TrEventContext(NULL, NULL));
}

// A carried context with the roles swapped (triggers.md, a second party is the counterpart): the counterpart is the
// empire in context and the first party its counterpart; the event happens in the counterpart's city in context, or
// its capital when none was picked, on that city's own plot. False when the context has no counterpart, or the
// counterpart no city.
static bool tr_swappedContext(int iFirstPlayer, const TrEventContext& kCarried, TrEventContext& kSwapped)
{
	if (kCarried.eCounterpart == NO_PLAYER || !GET_PLAYER(kCarried.eCounterpart).isAlive()) return false;
	CvCity* pCity = (kCarried.pCounterpartCity != NULL) ? kCarried.pCounterpartCity
		: GET_PLAYER(kCarried.eCounterpart).getCapitalCity();
	if (pCity == NULL) return false;
	kSwapped = TrEventContext(pCity, pCity->plot());
	kSwapped.eCounterpart = (PlayerTypes)iFirstPlayer;
	kSwapped.pCounterpartCity = kCarried.pCity;
	kSwapped.eReligion = kCarried.eReligion;
	kSwapped.eSetOffBy = kCarried.eSetOffBy;
	return true;
}

// An event's weight as the picks read it (triggers.md): its entries' `weight`s in the evaluation, a range counting as
// its middle, with no draw of its own; one when none authors a weight.
static int tr_eventWeight(const CvInfo& kEvent, const CvCascadeEvalCtx& ec)
{
	int iWeight = 0;
	bool bAuthored = false;
	const std::vector<CvTriggerEntry*>& entries = kEvent.getTriggers()->entries();
	for (size_t iEntry = 0; iEntry < entries.size(); ++iEntry)
	{
		const std::vector<CvModEntry*>& weight = entries[iEntry]->weight;
		for (size_t iPart = 0; iPart < weight.size(); ++iPart)
		{
			iWeight += CvVerbs::expectedAmount(*weight[iPart], ec);
			bAuthored = true;
		}
	}
	return bAuthored ? iWeight : 1;
}

// The id of an event category by its type name, or -1. The id must map back to the same name in the category
// domain: the specialists' `CATEGORY_` infos share the prefix, and one of theirs is never an event's category.
static int tr_categoryId(const std::string& szName)
{
	const int iCategory = GC.getInfoTypeForString(szName.c_str(), true);
	if (iCategory < 0
	|| ClassificationRegistry::typeName(CLSD_CATEGORY, ClassificationRegistry::keyOf(CLSD_CATEGORY, iCategory)) != szName)
	{
		return -1;
	}
	return iCategory;
}

// Does an event carry the category a `fires` names (triggers.md)? Every one of its `all` names and, when it names
// any, one of its `any` names. A name no event carries matches nothing.
static bool tr_eventMatchesCategory(const CvInfo& kEvent, const CvTriggerFire& kFire)
{
	for (size_t i = 0; i < kFire.categoryAll.size(); ++i)
	{
		const int iCategory = tr_categoryId(kFire.categoryAll[i]);
		if (iCategory < 0 || !kEvent.hasEventCategory(iCategory))
		{
			return false;
		}
	}
	if (kFire.categoryAny.empty())
	{
		return true;
	}
	for (size_t i = 0; i < kFire.categoryAny.size(); ++i)
	{
		const int iCategory = tr_categoryId(kFire.categoryAny[i]);
		if (iCategory >= 0 && kEvent.hasEventCategory(iCategory))
		{
			return true;
		}
	}
	return false;
}

// Can an event happen in the context a `fires` carried, as its set-off searches it (triggers.md): one of its entries
// holds there and its action can land, or, for an entry that asks who set it off, with the roles swapped.
static bool tr_eventLandsInCarried(int iPlayer, int iEvent, const CvInfo& kEvent, const TrEventContext& kCarried)
{
	const std::vector<CvTriggerEntry*>& entries = kEvent.getTriggers()->entries();
	for (size_t iEntry = 0; iEntry < entries.size(); ++iEntry)
	{
		const CvTriggerEntry& kEntry = *entries[iEntry];
		CvCascadeEvalCtx ec;
		tr_fillEventCtx(GET_PLAYER((PlayerTypes)iPlayer), kCarried, ec);
		if (tr_entryHolds(kEntry, ec) && tr_eventLands(kEntry, tr_eventActionCtx(iPlayer, iEvent, kCarried, ec), kCarried))
		{
			return true;
		}
		TrEventContext kSwapped(NULL, NULL);
		if ((kEntry.contextNeeds & TRIGGER_NEEDS_SET_OFF_BY) && tr_swappedContext(iPlayer, kCarried, kSwapped))
		{
			const int iSwappedPlayer = (int)kCarried.eCounterpart;
			CvCascadeEvalCtx swappedEc;
			tr_fillEventCtx(GET_PLAYER((PlayerTypes)iSwappedPlayer), kSwapped, swappedEc);
			if (tr_entryHolds(kEntry, swappedEc) && tr_eventLands(kEntry, tr_eventActionCtx(iSwappedPlayer, iEvent, kSwapped, swappedEc), kSwapped))
			{
				return true;
			}
		}
	}
	return false;
}

// THE CATEGORY'S PICK (triggers.md, each category is its own loop): of the events carrying it that can happen in the
// context the `fires` carried, ONE by its weight, off the synchronized stream; an event that authors no weight counts
// as one. -1 when none can.
static int tr_pickCategoryEvent(int iPlayer, const CvTriggerFire& kFire, const TrEventContext& kContext)
{
	const CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	TrEventContext kCarried = kContext;
	kCarried.eSetOffBy = (PlayerTypes)iPlayer;
	CvCascadeEvalCtx ec;
	tr_fillEventCtx(player, kCarried, ec);
	std::vector<std::pair<int, int> > aWeights;   // (event, running total)
	int iTotal = 0;
	for (int iEvent = 0; iEvent < GC.getNumEventInfos(); ++iEvent)
	{
		const CvInfo* pEvent = InfoRepo<CvEventInfo>::get().get(iEvent);
		if (pEvent == NULL || pEvent->getTriggers() == NULL || !tr_eventMatchesCategory(*pEvent, kFire)
		|| !tr_eventInGame(*pEvent) || !tr_eventLandsInCarried(iPlayer, iEvent, *pEvent, kCarried))
		{
			continue;
		}
		const int iWeight = tr_eventWeight(*pEvent, ec);
		if (iWeight <= 0)
		{
			continue;
		}
		iTotal += iWeight;
		aWeights.push_back(std::make_pair(iEvent, iTotal));
	}
	CvSpineEvent ev(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_EVENT_PICK, 1);
	ev.addI(TF_PLAYER, iPlayer).addI(TF_CANDIDATES, (int)aWeights.size());
	tr_addContext(ev, kCarried);   // where the category was fired, so a pick that finds nothing is placeable
	int iPicked = -1;
	if (!aWeights.empty())
	{
		const int iDraw = (aWeights.size() == 1) ? 0 : GC.getGame().getSorenRandNum(iTotal, "Event category");
		for (size_t i = 0; i < aWeights.size() && iPicked < 0; ++i)
		{
			if (iDraw < aWeights[i].second)
			{
				iPicked = aWeights[i].first;
			}
		}
		ev.addI(TF_EVENT, iPicked);
	}
	eventSpine().emit(ev);
	return iPicked;
}

// THE EVENT FIRES (triggers.md, how an event is chosen, steps 3 and 4): the data never targets, so the engine finds
// the contexts the event's condition holds in and its action can land in -- the places it involves (tr_eventPlaces)
// and the other parts it reads (tr_placeContexts) -- and picks ONE off the synchronized stream. Its action applies there; an event offering `choices` leaves a record of where it
// fired and waits on the player's pick, which a human answers in the choice popup.
// An event set off by a `fires` carries the context it fired in -- the city and plot its fact names (iCarriedCity,
// iCarriedPlot), and the rest beside the fact (s_pFiredContext) -- and that is the one context searched: it happens
// there or nowhere. Set off by hand it carries none (-1), and every context is.
static void tr_setOffEvent(int iPlayer, int iEvent, int iCarriedCity, int iCarriedPlot)
{
	if (s_bSuppressed || iPlayer < 0 || iPlayer >= MAX_PLAYERS) return;
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	const CvInfo* pEvent = InfoRepo<CvEventInfo>::get().get(iEvent);
	if (pEvent == NULL || pEvent->getTriggers() == NULL) return;
	if (!tr_eventInGame(*pEvent))
	{
		eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_EVENT, 1)
			.addI(TF_PLAYER, iPlayer).addI(TF_EVENT, iEvent).addI(TF_SUPPRESSED, 1));
		return;
	}

	// the context a `fires` carried forward, taken here so a set-off nested inside this one carries its own
	const TrEventContext* pFired = s_pFiredContext;
	s_pFiredContext = NULL;

	// the candidate places: the carried one, whole -- a city or a plot it was carried without stays none, and one it
	// was carried with that is gone leaves nowhere -- or, per entry below, the places the entry involves
	std::vector<TrEventContext> aPlaces;
	const bool bCarried = pFired != NULL || iCarriedCity >= 0 || iCarriedPlot >= 0;
	if (bCarried)
	{
		CvCity* pCarriedCity = (iCarriedCity >= 0) ? player.getCity(iCarriedCity) : NULL;
		const CvPlot* pCarriedPlot = (iCarriedPlot >= 0) ? GC.getMap().plotByIndex(iCarriedPlot) : NULL;
		if ((iCarriedCity < 0 || pCarriedCity != NULL) && (iCarriedPlot < 0 || pCarriedPlot != NULL))
		{
			const bool bSamePlace = pFired != NULL && pFired->pCity == pCarriedCity && pFired->pPlot == pCarriedPlot;
			TrEventContext kCarried = bSamePlace ? *pFired : TrEventContext(pCarriedCity, pCarriedPlot);
			kCarried.eSetOffBy = (PlayerTypes)iPlayer;
			aPlaces.push_back(kCarried);
		}
	}

	const std::vector<CvTriggerEntry*>& entries = pEvent->getTriggers()->entries();
	for (size_t iEntry = 0; iEntry < entries.size(); ++iEntry)
	{
		const CvTriggerEntry* pEntry = entries[iEntry];
		// each candidate with the player it would happen to: the player it was set off for, or, for an entry that
		// asks who set it off, the counterpart with the roles swapped
		std::vector<std::pair<PlayerTypes, TrEventContext> > aCandidates;
		std::vector<TrEventContext> aPlaceContexts;
		if (!bCarried)
		{
			tr_eventPlaces(player, pEntry->contextNeeds, aPlaces);
		}
		for (size_t iPlace = 0; iPlace < aPlaces.size(); ++iPlace)
		{
			// a carried context is searched as it was carried: a `fires` happens there or nowhere
			if (bCarried)
			{
				aPlaceContexts.assign(1, aPlaces[iPlace]);
			}
			else
			{
				tr_placeContexts(player, aPlaces[iPlace], pEntry->contextNeeds, aPlaceContexts);
			}
			for (size_t iCandidate = 0; iCandidate < aPlaceContexts.size(); ++iCandidate)
			{
				aCandidates.push_back(std::make_pair((PlayerTypes)iPlayer, aPlaceContexts[iCandidate]));
			}
			TrEventContext kSwapped(NULL, NULL);
			if (bCarried && (pEntry->contextNeeds & TRIGGER_NEEDS_SET_OFF_BY) && tr_swappedContext(iPlayer, aPlaces[iPlace], kSwapped))
			{
				aCandidates.push_back(std::make_pair(aPlaces[iPlace].eCounterpart, kSwapped));
			}
		}

		std::vector<std::pair<PlayerTypes, TrEventContext> > aContexts;
		int iHeld = 0;   // the contexts its condition holds in, whether or not its action lands there
		for (size_t iCandidate = 0; iCandidate < aCandidates.size(); ++iCandidate)
		{
			const PlayerTypes eCandidatePlayer = aCandidates[iCandidate].first;
			const TrEventContext& kCandidate = aCandidates[iCandidate].second;
			CvCascadeEvalCtx ec;
			tr_fillEventCtx(GET_PLAYER(eCandidatePlayer), kCandidate, ec);
			if (!tr_entryHolds(*pEntry, ec)) continue;
			++iHeld;
			if (!tr_eventLands(*pEntry, tr_eventActionCtx(eCandidatePlayer, iEvent, kCandidate, ec), kCandidate)) continue;
			aContexts.push_back(aCandidates[iCandidate]);
		}

		if (aContexts.empty())
		{
			eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_EVENT, 1)
				.addI(TF_PLAYER, iPlayer).addI(TF_EVENT, iEvent).addI(TF_HELD, iHeld).addI(TF_CONTEXTS, 0));
			continue;
		}
		const int iPick = (aContexts.size() == 1) ? 0 : GC.getGame().getSorenRandNum((int)aContexts.size(), "Event Context");
		const int iPickedPlayer = aContexts[iPick].first;
		CvPlayer& pickedPlayer = GET_PLAYER((PlayerTypes)iPickedPlayer);
		const TrEventContext& kPicked = aContexts[iPick].second;
		CvSpineEvent ev(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_EVENT, 1);
		ev.addI(TF_PLAYER, iPickedPlayer).addI(TF_EVENT, iEvent).addI(TF_HELD, iHeld).addI(TF_CONTEXTS, (int)aContexts.size());
		tr_addContext(ev, kPicked);

		TrEventApplied kApplied;
		if (!pEntry->choices.empty())
		{
			ev.addI(TF_CHOICES, (int)pEntry->choices.size());
			eventSpine().emit(ev);
			tr_offerChoices(iPickedPlayer, *pEvent->getTriggers(), *pEntry, iEvent, kPicked);
			continue;
		}
		else if (s_iEventDepth >= TR_EVENT_MAX_DEPTH)
		{
			ev.addI(TF_SUPPRESSED, 1);
		}
		else
		{
			CvCascadeEvalCtx ec;
			tr_fillEventCtx(pickedPlayer, kPicked, ec);
			tr_applyEventAction(pEntry->action, iPickedPlayer, kPicked, tr_eventActionCtx(iPickedPlayer, iEvent, kPicked, ec), kApplied);
			tr_tellPlayer(pEntry->text, pickedPlayer, kPicked, ec);
			tr_announce(pEntry->announcement, pickedPlayer, kPicked, ec);
			pickedPlayer.addEventOccurrence((EventTypes)iEvent);
			tr_disbandSelfCity(kApplied);
		}
		ev.addI(TF_BUILDINGS, kApplied.iBuildings).addI(TF_UNITS, kApplied.iUnits).addI(TF_PLACED, kApplied.iPlaced)
		  .addI(TF_AMOUNTS, kApplied.iAmounts).addI(TF_FIRED, kApplied.iFired).addI(TF_DESTROYED, kApplied.iDestroyed).addI(TF_DEPOSITED, kApplied.iDeposited).addI(TF_GRANTED, kApplied.iGranted)
		  .addI(TF_RELATIONS, kApplied.iRelations).addI(TF_SPREAD, kApplied.iSpread).addI(TF_COLLATERAL, kApplied.iCollateral)
		  .addI(TF_TIMERS, kApplied.iTimers).addI(TF_OCCUPATION_REDUCED, kApplied.iOccupationReduced)
		  .addI(TF_UNAPPLIED, kApplied.iUnapplied);
		eventSpine().emit(ev);
	}
}

// THE GLOBAL TURN'S PLOT TRIGGERS (triggers.md): once per game turn, every plot's terrain and feature `onTurn`
// entries, each with its interval, its condition and its odds off the synchronized stream, applied through the action
// applier events use, so a `fires` sets off its event or its category's loop there. The plot's owner is its subject,
// or the barbarian player where no one owns it, and its owner's city when it lies in that city's vicinity. A property
// pulse is the property bridge's, never applied here; odds scaled by a `per` have no city property to scale by and
// are skipped, counted on the line.
static void tr_applyPlotTurn()
{
	if (s_bSuppressed) return;
	const int iGameTurn = GC.getGame().getGameTurn();
	int iAsked = 0;
	int iFired = 0;
	int iSkipped = 0;
	for (int iPlot = 0; iPlot < GC.getMap().numPlots(); ++iPlot)
	{
		CvPlot* pPlot = GC.getMap().plotByIndex(iPlot);
		const CvInfo* apCarriers[2] = {
			InfoRepo<CvTerrainInfo>::get().get((int)pPlot->getTerrainType()),
			(pPlot->getFeatureType() != NO_FEATURE) ? InfoRepo<CvFeatureInfo>::get().get((int)pPlot->getFeatureType()) : NULL
		};
		for (int iCarrier = 0; iCarrier < 2; ++iCarrier)
		{
			const CvInfo* pCarrier = apCarriers[iCarrier];
			if (pCarrier == NULL || pCarrier->getTriggers() == NULL)
			{
				continue;
			}
			const std::vector<CvTriggerEntry*>& entries = pCarrier->getTriggers()->entries();
			for (size_t iEntry = 0; iEntry < entries.size(); ++iEntry)
			{
				const CvTriggerEntry* pEntry = entries[iEntry];
				if (pEntry->happening != "onTurn" || pEntry->action.propertyId >= 0
				|| (pEntry->happeningInterval > 1 && (iGameTurn % pEntry->happeningInterval) != 0))
				{
					continue;
				}
				if (pEntry->chanceEntries.empty() && (pEntry->chancePerTypeId >= 0 || !pEntry->chancePerToken.empty()))
				{
					++iSkipped;
					continue;
				}
				const int iPlayer = (pPlot->getOwner() != NO_PLAYER) ? (int)pPlot->getOwner() : (int)BARBARIAN_PLAYER;
				// a plot in the vicinity of its owner's city is asked with that city, as an event's place is
				CvCity* pWorkingCity = pPlot->getWorkingCity();
				if (pWorkingCity != NULL && (int)pWorkingCity->getOwner() != iPlayer)
				{
					pWorkingCity = NULL;
				}
				const TrEventContext kContext(pWorkingCity, pPlot);
				CvCascadeEvalCtx ec;
				tr_fillEventCtx(GET_PLAYER((PlayerTypes)iPlayer), kContext, ec);
				++iAsked;
				if (!tr_entryHolds(*pEntry, ec))
				{
					continue;
				}
				const int iOdds = tr_entryOdds10000(*pEntry, NULL, ec);
				if (iOdds >= 0 && (iOdds == 0 || GC.getGame().getSorenRandNum(10000, "Plot Trigger Check") >= iOdds))
				{
					continue;
				}
				CvActionContext context = tr_eventActionCtx(iPlayer, -1, kContext, ec);
				if (iCarrier == 1)
				{
					context.selfFeature = pPlot;   // a feature's own `self`
				}
				TrEventApplied kApplied;
				tr_applyEventAction(pEntry->action, iPlayer, kContext, context, kApplied);
				++iFired;
			}
		}
	}
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_PLOT_TURN, 1)
		.addI(TF_CANDIDATES, iAsked).addI(TF_FIRED, iFired).addI(TF_SUPPRESSED, iSkipped));
}

// THE TURN'S RANDOM EVENT (triggers.md, how an event is chosen, steps 1 and 2): one draw against the era's
// `eventChance`, never on the game's first turn; on a hit, ONE event of the `randomEvent` category's loop, picked by
// its weight in the player's evaluation, which then takes steps 3 and 4 like any event set off. Every draw is off
// the synchronized stream; a weight is read with no draw of its own (a range counts as its middle).
static void tr_randomEvent(int iPlayer)
{
	if (s_bSuppressed || iPlayer < 0 || iPlayer >= MAX_PLAYERS) return;
	const CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	if (!player.isAlive() || player.isNPC() || GC.getGame().isOption(GAMEOPTION_NO_EVENTS)) return;
	if (GC.getGame().getElapsedGameTurns() <= 0) return;

	CvSpineEvent ev(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_EVENT_PICK, 1);
	const int iOdds = GC.getEraInfo(player.getCurrentEra()).getScalar(SCALAR_EVENT_CHANCE, CASC_SCOPE_WORLD, CASC_UNIT_FLAT) / 100;
	const int iRoll = GC.getGame().getSorenRandNum(GC.getDefineINT("EVENT_PROBABILITY_ROLL_SIDES"), "Global event check");
	ev.addI(TF_PLAYER, iPlayer).addI(TF_ROLL, iRoll).addI(TF_ODDS, iOdds);
	if (iRoll >= iOdds)
	{
		eventSpine().emit(ev);
		return;
	}

	CvCascadeEvalCtx ec;
	player.getEmpireContext().fillEvalCtx(ec);
	std::vector<std::pair<int, int> > aWeights;   // (event, running total)
	int iTotal = 0;
	for (int iEvent = 0; iEvent < GC.getNumEventInfos(); ++iEvent)
	{
		const CvInfo* pEvent = InfoRepo<CvEventInfo>::get().get(iEvent);
		if (pEvent == NULL || pEvent->getTriggers() == NULL || !tr_eventInGame(*pEvent)) continue;
		// the random event is the `randomEvent` category's loop: its candidates are the events carrying it
		if (!pEvent->hasEventCategory(CLS_CATEGORY_RANDOM_EVENT)) continue;
		const int iWeight = tr_eventWeight(*pEvent, ec);
		if (iWeight > 0)
		{
			iTotal += iWeight;
			aWeights.push_back(std::make_pair(iEvent, iTotal));
		}
	}
	ev.addI(TF_CANDIDATES, (int)aWeights.size());
	if (iTotal <= 0)
	{
		eventSpine().emit(ev);
		return;
	}
	const int iDraw = GC.getGame().getSorenRandNum(iTotal, "Event trigger");
	int iPicked = -1;
	for (size_t i = 0; i < aWeights.size() && iPicked < 0; ++i)
	{
		if (iDraw < aWeights[i].second)
		{
			iPicked = aWeights[i].first;
		}
	}
	ev.addI(TF_EVENT, iPicked);
	eventSpine().emit(ev);
	tr_setOffEvent(iPlayer, iPicked, -1, -1);
}

// THE PICK (triggers.md: the pick travels as the choice's INDEX and is checked against the list before it applies).
// The chosen action applies in the context the event fired in, and the record goes.
static void tr_applyEventChoice(int iPlayer, int iRecord, int iChoice)
{
	if (iPlayer < 0 || iPlayer >= MAX_PLAYERS) return;
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	const EventTriggeredData* pRecord = player.getEventTriggered(iRecord);
	if (pRecord == NULL) return;

	CvSpineEvent ev(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_EVENT, 1);
	ev.addI(TF_PLAYER, iPlayer);
	tr_addCarrier(ev, pRecord->m_szCarrier);
	ev.addI(TF_CHOICE, iChoice);

	const CvTriggerEntry* pEntry = tr_recordEntry(*pRecord);
	CvCascadeEvalCtx ec;
	TrEventContext kContext(NULL, NULL);
	TrEventApplied kApplied;
	// The pick is checked again where it lands: a choice that can no longer land there is not applied, and the
	// line says so rather than claiming it applied.
	if (pEntry != NULL && iChoice >= 0 && iChoice < (int)pEntry->choices.size()
	&&  tr_recordCtx(*pRecord, ec, kContext)
	&&  tr_eventChoiceOffered(*pEntry->choices[iChoice], tr_eventActionCtx(iPlayer, (int)pRecord->m_eEvent, kContext, ec), kContext))
	{
		tr_addContext(ev, kContext);
		tr_applyEventAction(pEntry->choices[iChoice]->action, iPlayer, kContext, tr_eventActionCtx(iPlayer, (int)pRecord->m_eEvent, kContext, ec), kApplied);
		tr_announce(pEntry->choices[iChoice]->announcement, player, kContext, ec);
		tr_disbandSelfCity(kApplied);
		ev.addI(TF_BUILDINGS, kApplied.iBuildings).addI(TF_UNITS, kApplied.iUnits).addI(TF_PLACED, kApplied.iPlaced)
		  .addI(TF_AMOUNTS, kApplied.iAmounts).addI(TF_FIRED, kApplied.iFired).addI(TF_DESTROYED, kApplied.iDestroyed).addI(TF_DEPOSITED, kApplied.iDeposited).addI(TF_GRANTED, kApplied.iGranted)
		  .addI(TF_RELATIONS, kApplied.iRelations).addI(TF_SPREAD, kApplied.iSpread).addI(TF_COLLATERAL, kApplied.iCollateral)
		  .addI(TF_TIMERS, kApplied.iTimers).addI(TF_OCCUPATION_REDUCED, kApplied.iOccupationReduced)
		  .addI(TF_UNAPPLIED, kApplied.iUnapplied);
	}
	else
	{
		ev.addI(TF_SUPPRESSED, 1);   // a pick the list does not offer, or a context that no longer stands: nothing applies
	}
	if (pRecord->m_eEvent != NO_EVENT)
	{
		player.addEventOccurrence(pRecord->m_eEvent);
	}
	player.deleteEventTriggered(iRecord);
	eventSpine().emit(ev);
}

// The safety net: a record whose choice went unanswered for TR_EVENT_CHOICE_TURNS turns goes, unapplied.
static void tr_expireEventChoices(int iPlayer)
{
	if (iPlayer < 0 || iPlayer >= MAX_PLAYERS) return;
	CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
	const int iTurn = GC.getGame().getGameTurn();
	std::vector<int> aExpired;
	int iIter = 0;
	for (const EventTriggeredData* pRecord = player.firstEventTriggered(&iIter); pRecord != NULL; pRecord = player.nextEventTriggered(&iIter))
	{
		if (iTurn - pRecord->m_iTurn >= TR_EVENT_CHOICE_TURNS)
		{
			aExpired.push_back(pRecord->getID());
		}
	}
	for (size_t i = 0; i < aExpired.size(); ++i)
	{
		const EventTriggeredData* pRecord = player.getEventTriggered(aExpired[i]);
		CvSpineEvent ev(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_EVENT, 1);
		ev.addI(TF_PLAYER, iPlayer);
		tr_addCarrier(ev, pRecord->m_szCarrier);
		ev.addI(TF_EXPIRED, 1);
		eventSpine().emit(ev);
		if (pRecord->m_eEvent != NO_EVENT)
		{
			player.addEventOccurrence(pRecord->m_eEvent);
		}
		player.deleteEventTriggered(aExpired[i]);
	}
}

// ===================== the choice popup's reads (CvDLLButtonPopup) =====================

CvWString triggerEventText(const EventTriggeredData& kRecord)
{
	const CvTriggerEntry* pEntry = tr_recordEntry(kRecord);
	CvCascadeEvalCtx ec;
	TrEventContext kContext(NULL, NULL);
	if (pEntry == NULL || !tr_recordCtx(kRecord, ec, kContext)) return CvWString();
	return tr_playerText(tr_pickText(pEntry->text, ec), GET_PLAYER(kRecord.m_ePlayer).getTeam(), kContext);
}

CvCity* triggerEventCity(const EventTriggeredData& kRecord)
{
	if (kRecord.m_iCityId < 0) return NULL;
	const PlayerTypes eCityOwner = (kRecord.m_eCityOwner != NO_PLAYER) ? kRecord.m_eCityOwner : kRecord.m_ePlayer;
	return GET_PLAYER(eCityOwner).getCity(kRecord.m_iCityId);
}

const char* triggerEventImage(const EventTriggeredData& kRecord)
{
	// the picture is its carrier's art (ui.art.image): an event's, or a building's whose trigger offers choices
	const CvInfo* pCarrier = tr_carrierInfo(kRecord.m_szCarrier);
	return (pCarrier != NULL) ? pCarrier->getImage() : "";
}

int triggerEventChoiceCount(const EventTriggeredData& kRecord)
{
	const CvTriggerEntry* pEntry = tr_recordEntry(kRecord);
	return (pEntry != NULL) ? (int)pEntry->choices.size() : 0;
}

CvWString triggerEventChoiceText(const EventTriggeredData& kRecord, int iChoice)
{
	const CvTriggerEntry* pEntry = tr_recordEntry(kRecord);
	CvCascadeEvalCtx ec;
	TrEventContext kContext(NULL, NULL);
	if (pEntry == NULL || iChoice < 0 || iChoice >= (int)pEntry->choices.size() || !tr_recordCtx(kRecord, ec, kContext))
	{
		return CvWString();
	}
	return tr_playerText(tr_pickText(pEntry->choices[iChoice]->text, ec), GET_PLAYER(kRecord.m_ePlayer).getTeam(), kContext);
}

bool triggerEventChoiceOffered(const EventTriggeredData& kRecord, int iChoice)
{
	const CvTriggerEntry* pEntry = tr_recordEntry(kRecord);
	CvCascadeEvalCtx ec;
	TrEventContext kContext(NULL, NULL);
	if (pEntry == NULL || iChoice < 0 || iChoice >= (int)pEntry->choices.size() || !tr_recordCtx(kRecord, ec, kContext))
	{
		return false;
	}
	return tr_eventChoiceOffered(*pEntry->choices[iChoice], tr_eventActionCtx(kRecord.m_ePlayer, (int)kRecord.m_eEvent, kContext, ec), kContext);
}

bool triggerEventChoiceAction(const EventTriggeredData& kRecord, int iChoice, const CvTriggerAction*& pAction,
	CvCascadeEvalCtx& ec, CvCity*& pCity, const CvPlot*& pPlot)
{
	const CvTriggerEntry* pEntry = tr_recordEntry(kRecord);
	TrEventContext kContext(NULL, NULL);
	if (pEntry == NULL || iChoice < 0 || iChoice >= (int)pEntry->choices.size() || !tr_recordCtx(kRecord, ec, kContext))
	{
		return false;
	}
	pAction = &pEntry->choices[iChoice]->action;
	pCity = kContext.pCity;
	pPlot = kContext.pPlot;
	return true;
}

const CvTriggerAction* triggerEventAction(int iEvent)
{
	const CvInfo* pEvent = InfoRepo<CvEventInfo>::get().get(iEvent);
	if (pEvent == NULL || pEvent->getTriggers() == NULL || pEvent->getTriggers()->entries().empty())
	{
		return NULL;
	}
	const CvTriggerEntry* pEntry = pEvent->getTriggers()->entries()[0];
	return pEntry->choices.empty() ? &pEntry->action : NULL;
}

void CvTriggerEngine::onEvent(const CvSpineEvent& e)
{
	if (e.eKind != EVENTKIND_DOMAIN) return;
	// ⛔ The machine's OPERATION is not gated on a log level. It used to return early below `gPlayerLogLevel < 1`,
	// which was harmless while it only observed -- but the instant it PLACES, that gate would mean grants fire only
	// when logging happens to be on. The gate belongs on the DIAGNOSTIC emit inside each resolver, never here.
	s_bSuppressed = spineGameLoadInProgress();
	switch (e.iEventId)
	{
	// BUILDING grants ride the presence ADD, not the player COUNT event. Three reasons, all load-bearing: the count
	// event is emitted only from CvPlayer::changeBuildingCount and so NEVER fires during the save read -- the machine
	// was blind to every building grant on load (0 lines, indistinguishable from "no grants"); the presence fact
	// fires on the genuine flip in play AND per building in the reseed read loop, which is exactly one resolve in
	// both worlds; and it is NOT the dormancy signal (that is the operate crossing, which also fires on every
	// disable/enable flip -- a CONSTRUCTED building granting there would re-grant each time it woke up).
	// ⚖ The SYSTEM-PLACED population is the deliberate exception: its considered action IS the activation (it is
	// placed dormant with bFirst=false), so the ACTIVATED case below fires its building-grant leg, which is
	// idempotent under re-wake by construction (enabler.md §3).
	// ⚑ The machine subscribes to the ARRIVAL and never sees a removal, so there is no direction to test: a payload
	// guard here was the fact's missing name, wearing an `if` (docs/spine.md §A FACT NAMES THE HAPPENING).
	// iC = owner, iSrcLoc = city.
	case SEVT_CITY_BUILDING_ADDED:
		// iA = bFirst. A conquest transfer / load restore resolves (so it is visible) but is WITHHELD --
		// the engine grants nothing in that case either (CvCity::setupBuilding's bFirst gate).
		s_bFirstAcquire = (e.iA != 0);
		if (!s_bFirstAcquire) s_bSuppressed = true;
		tr_resolveBuilding(e.iType, e.iC, e.iSrcLoc);   // iSrcLoc = the city the building landed in
		// ...and a building arriving here may complete a contested autoBuild's gate (the Sphinx joining the
		// Pyramid completes Valley of the Kings). Not during the load bracket: a loaded save already holds
		// whatever it earned, and the legacy one-turn award lag is its own semantics.
		if (!spineGameLoadInProgress() && e.iC >= 0)
		{
			tr_awardContestedAutoBuilds(GET_PLAYER((PlayerTypes)e.iC).getCity(e.iSrcLoc));
		}
		break;
	// The per-TYPE tally carries no instance, so it cannot apply -- the instance-aware SEVT_UNIT_CREATED does.
	case SEVT_UNIT_CREATED:
		tr_resolveUnit(e.iType, e.iC, e.iA);   // iA = the created unit's id
		// A unit TRAINED in a city takes that city's free promotions -- the same payload, through the same ONE
		// applier the entered-city and building-processed routes use. It rides the spine rather than a hook in
		// CvCity: the promote payload lives in the `triggers` entries, so a second walk beside this one would be
		// a duplicate implementation of it (docs/architecture/patterns.md §DRY (single implementation)).
		if (e.iC >= 0 && e.iA >= 0)
		{
			CvUnit* pNewUnit = GET_PLAYER((PlayerTypes)e.iC).getUnit(e.iA);
			if (pNewUnit != NULL && pNewUnit->plot() != NULL)
			{
				tr_promoteOneUnit(pNewUnit->plot()->getPlotCity(), pNewUnit);
			}
		}
		break;
	// iType = founding unit's type, iC = owner, iSrcLoc = the new city
	case SEVT_CITY_FOUNDED:
		tr_resolveCityFounded(e.iC, e.iSrcLoc, e.iType);
		// ...and the new city folds the empire-scoped buildings its owner already holds (the free building's
		// second leg -- "every city AFTERWARDS gets a free copy").
		tr_foldOwnerGrantedBuildings(e.iC, e.iSrcLoc);
		break;
	// A city ACQUIRED (conquest/trade) arrives under a new owner who may already hold granting sources, so it
	// folds them exactly as a founded city does. iC = the NEW owner (-1 on dispose -- the fold guards it).
	case SEVT_CITY_OWNER_ADDED:
		tr_foldOwnerGrantedBuildings(e.iC, e.iSrcLoc);
		// a city changing hands is a fact about its tile, which a quest on it as a target follows
		if (e.iC >= 0 && e.iC < MAX_PLAYERS)
		{
			const CvCity* pCity = GET_PLAYER((PlayerTypes)e.iC).getCity(e.iSrcLoc);
			if (pCity != NULL) tr_askQuestsOnTile(GC.getMap().plotNum(pCity->getX(), pCity->getY()));
		}
		break;
	// iC = owner, iSrcLoc = the capital that ARRIVED. A move is REMOVED beside ADDED, so "none left" is simply
// the absence of an ADDED fact rather than a -1 this case has to recognise.
	case SEVT_EMPIRE_CAPITAL_ADDED: tr_resolveCapitalChanged(e.iC, e.iSrcLoc); break;
	case SEVT_TECH_ACQUIRED:
		tr_resolveTech(e.iType, e.iC);   // first-discover only (iC = discoverer)
		// A tech can complete a contested autoBuild's gate (Sculpture for Valley of the Kings) -- check the
		// discoverer's cities. The contested census is one entity, so this is cities × 1 gate on a rare fact.
		if (!s_bSuppressed && e.iC >= 0 && !EnablerKernel::contestedAutoBuildings().empty())
		{
			foreach_(CvCity* pLoopCity, GET_PLAYER((PlayerTypes)e.iC).cities())
			{
				tr_awardContestedAutoBuilds(pLoopCity);
			}
		}
		break;
	// iType = chosen religion, iA = slot religion, iB = bAward, iC = founding player, iSrcLoc = holy city
	case SEVT_RELIGION_FOUNDED: tr_resolveReligion(e.iType, e.iA, e.iC, e.iSrcLoc, e.iB != 0); break;
	case SEVT_CIVIC_ADOPTED:    tr_resolveCivic(e.iType, e.iC);      break;  // iC = adopting player
	case SEVT_PLAYER_INIT:      tr_resolvePlayerInit(e.iC);          break;  // iC = player (game start)
	// iA = the new era, iC = the player whose era advanced (tech-driven -- CvTeam::setHasTech)
	case SEVT_EMPIRE_ERA_ADDED: if (e.iC >= 0) { tr_resolveEraChanged(e.iC); } break;
	// The per-turn provisions (increment 5). PLAYER-scoped only -- the GAME-scope boundary carries iC = -1 and is
	// the perf/observability fact, not a grant trigger. Legacy ran the per-turn spawn inside CvCity::doTurn within
	// CvPlayer::doTurn, so the player boundary is the ordering-faithful grain.
	case SEVT_TURN_STARTED:
		if (e.iC >= 0) { tr_applyPerTurn(e.iC); tr_expireEventChoices(e.iC); tr_randomEvent(e.iC); }
		else { tr_applyPlotTurn(); }   // the global turn: every plot's own triggers
		break;
	case SEVT_EVENT_SET_OFF:    tr_setOffEvent(e.iC, e.iType, e.iA, e.iB); break;
	// The facts a quest's goal reads (triggers.md: a stored quest is an ordinary consumer of the spine). iC = player.
	case SEVT_EMPIRE_BUILDING_COUNT_ADDED:
	case SEVT_EMPIRE_BUILDING_COUNT_REMOVED: tr_askQuests(e.iC, QUEST_FACT_BUILDINGS, -1); break;
	case SEVT_EMPIRE_UNIT_COUNT_ADDED:
	case SEVT_EMPIRE_UNIT_COUNT_REMOVED:     tr_askQuests(e.iC, QUEST_FACT_UNITS, -1); break;
	case SEVT_EMPIRE_TECH_ADDED:             tr_askQuests(e.iC, QUEST_FACT_TECHS, -1); break;
	// The facts about a quest's target tile: its owner and the city on it (iSrcLoc = plot); that city's new owner
	// rides SEVT_CITY_OWNER_ADDED above, and its REMOVED twin is not asked, since the ADDED one follows.
	case SEVT_PLOT_OWNER_ADDED:
	case SEVT_PLOT_OWNER_REMOVED:
	case SEVT_PLOT_CITY_ADDED:
	case SEVT_PLOT_CITY_REMOVED:             tr_askQuestsOnTile(e.iSrcLoc); break;
	case SEVT_EVENT_CHOICE_MADE: tr_applyEventChoice(e.iC, e.iA, e.iB); break;
	// The city GREW -- its own plot's feature may have a population threshold it has now crossed.
	// iC = owner, iSrcLoc = city. Withheld during the save read like every other apply: the saved plot already
	// carries whatever feature it should, and mutating the map mid-stream is not this machine's business.
	case SEVT_CITY_POPULATION_ADDED:
		if (!s_bSuppressed)
		{
			tr_resolveFeatureDestroy(e.iC, e.iSrcLoc);
			// ...and a contested autoBuild's gate may carry a population threshold this step crossed.
			if (e.iC >= 0) { tr_awardContestedAutoBuilds(GET_PLAYER((PlayerTypes)e.iC).getCity(e.iSrcLoc)); }
		}
		break;
	// Trigger (2) for free promotions: a building went ACTIVE in a city -- a fresh build OR a step out of
	// dormancy (the operate crossing covers both). Hand its promotions to everyone already standing there.
	// ⚑ The machine subscribes to the ACTIVATION alone, so there is no direction left to test
	// (docs/spine.md §A FACT NAMES THE HAPPENING). iType = building, iC = owner, iSrcLoc = city.
	case SEVT_CITY_BUILDING_ACTIVATED:
		if (!s_bSuppressed && e.iC >= 0)
		{
			CvCity* pC = GET_PLAYER((PlayerTypes)e.iC).getCity(e.iSrcLoc);
			const CvInfo* jB = InfoRepo<CvBuildingInfo>::get().get(e.iType);
			const int n = (pC != NULL) ? tr_promoteCityUnits(pC, jB) : 0;
			// A SYSTEM-PLACED building (band / autoBuild): its considered action is the ACTIVATION, never the
			// placement (placed dormant everywhere with bFirst=false, enabler.md §3), so the considered
			// BUILDING-GRANT leg fires here -- the C_AD adoption marker granting its C_AC access marker is the
			// live case. A re-activation re-fires it, and that is safe by construction: the place path skips a
			// held target and the empire-level choke point folds to held-once, so the grant is idempotent.
			// ⛔ The one-shot PULSE legs (population / goldenAge / freeTechs) deliberately do NOT fire here --
			// a building that can wake repeatedly gives them no defined moment, which is exactly why the
			// world-capped autoBuild that authors them (Valley of the Kings) is excluded from system placement.
			int nGranted = 0;
			if (pC != NULL && jB != NULL && EnablerKernel::isSystemPlacedBuilding(e.iType))
			{
				nGranted = tr_grantBuildingsFrom(jB, pC, GET_PLAYER((PlayerTypes)e.iC));
			}
			if (n > 0 || nGranted > 0)
			{
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_REPEAT, 1)
					.addI(TF_SUPPRESSED, 0).addI(TF_PLAYER, e.iC).addI(TF_CITY, e.iSrcLoc)
					.addI(TF_BUILDING, e.iType).addI(TF_FREEPROMOS, n).addI(TF_APPLIED, nGranted));
			}
		}
		break;
	// Trigger (2) for free promotions, TRAIT side: an empire GAINED a trait. iType = trait, iC = player.
	// Re-firing is safe by construction -- the applier skips a promotion the unit already holds.
	case SEVT_EMPIRE_TRAIT_ADDED:
		if (!s_bSuppressed && e.iC >= 0)
		{
			CvPlayer& p = GET_PLAYER((PlayerTypes)e.iC);
			const int n = tr_promoteTraitUnits(p, InfoRepo<CvTraitInfo>::get().get(e.iType));
			if (n > 0)
			{
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_REPEAT, 1)
					.addI(TF_SUPPRESSED, 0).addI(TF_PLAYER, e.iC)
					.addI(TF_TRAIT, e.iType).addI(TF_FREEPROMOS, n));
			}
		}
		break;
	// Trigger (1) for free promotions: a unit entered a friendly city. iA = unit id, iC = owner, iSrcLoc = city.
	case SEVT_UNIT_ENTERED_CITY:
		if (!s_bSuppressed && e.iC >= 0)
		{
			CvPlayer& p = GET_PLAYER((PlayerTypes)e.iC);
			CvCity* pC = p.getCity(e.iSrcLoc);
			CvUnit* pU = p.getUnit(e.iA);
			const int n = tr_promoteOneUnit(pC, pU);
			if (n > 0)
			{
				eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_TRIGGERS, TRE_REPEAT, 1)
					.addI(TF_SUPPRESSED, 0).addI(TF_PLAYER, e.iC).addI(TF_CITY, e.iSrcLoc)
					.addI(TF_UNIT, e.iType).addI(TF_FREEPROMOS, n));
			}
		}
		break;
	}
}

static CvTriggerEngine s_cascadeGrants;

void triggerRegisterConsumer()
{
	tr_registerDomain();
	eventSpine().registerConsumer(&s_cascadeGrants);
}
