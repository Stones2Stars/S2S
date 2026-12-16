#pragma once
#ifndef CV_TRIGGERS_H
#define CV_TRIGGERS_H

//
//	CvTriggers -- the `triggers` section as ONE composable unit (json.md §5): the happening-fired / rolled /
//	state-conditioned effects an entity carries. Each entry is the three-part anatomy in reading order --
//	`trigger` (WHEN/WHY: an on-token and/or a §3 state condition) -> `chance` (the odds, always on the trigger,
//	§3.7 per-scalable) -> `action` (the open verb object). Composed BY VALUE on the derived infos that author
//	triggers (buildings / features / improvements / traits / units -- the data-grounded table).
//	WRITE-ONCE AT LOAD. Owns its entries, their conditions, and any nested grant payload.
//
//	Scale: magnitudes are ×100 at parse (the one human->fixed-point boundary): the chance value, the heal
//	amount, the property amount. Counts stay raw (the heal unit cap, the happening interval, the spatial radius).
//

#include "CvCondition.h"
#include <string>
#include <vector>

namespace picojson { class value; }
class CvGrants;
class CvModEntry;
class CvModifiers;
class CvTriggerQuest;
class CvTriggers;

// The FREE-PROMOTION happening, in ONE place because three sites string-match it and a typo in any of them
// silently grants nothing. It is the unit ENTERING the city: the applier is targeted propagation off
// SEVT_UNIT_ENTERED_CITY, with a source going ACTIVE completing the same relation for units already present.
// ⛔ There is NO per-turn sweep on this plane and none is to be added: the rescan it replaced measured 42,336
// assign calls in ONE turn, nearly all of them re-checking promotions the units already held.
// ⚠ NOT to be confused with the genuine recurring trigger `onTurn`, which is a real happening and STAYS (the
// property-scaled criminal spawn, json.md §5).
extern const char* const TRIGGER_UNIT_ENTERED_CITY;

///<summary>The happening of a building's own construction (json.md §5): on a building, `onConstructed` fires when
/// that building arrives in a city -- built, granted or placed, which are one arrival -- and never for another
/// building.</summary>
extern const char* const TRIGGER_CONSTRUCTED;

///<summary>
/// One promotion inside an `action.promote.promotions` list, with the gate deciding WHICH UNITS may take it.
/// The gate is PER PROMOTION rather than per entry, which is the whole reason this is a type: one source hands
/// different promotions to different unit classes from a SINGLE entry (a Riding School's `mounted` promotion
/// beside an unconditional one), so an entry-level condition cannot express it and a parallel condition array
/// can drift out of step with its ids -- which is exactly how the gate came to be dropped.
///</summary>
class CvTriggerPromotion
{
public:
	explicit CvTriggerPromotion(int iPromotionId) : promotionId(iPromotionId), enabled(NULL) {}
	~CvTriggerPromotion() { delete enabled; }

	int promotionId;         // the PROMOTION_* FK id (always resolved -- an unresolvable one never gets here)
	CvCondition* enabled;    // owned; NULL = every unit present takes it

private:
	CvTriggerPromotion(const CvTriggerPromotion&);              // noncopyable -- owns the condition
	CvTriggerPromotion& operator=(const CvTriggerPromotion&);
};

///<summary>
/// One text an entry or a choice shows (triggers.md § Choices, fires and quests): a TXT key, gated by its own
/// optional condition. `text` and `announcement` each hold a list of these; one whose gate holds is shown.
///</summary>
class CvTriggerText
{
public:
	explicit CvTriggerText(const std::string& szKey) : key(szKey), enabled(NULL), disabled(NULL) {}
	~CvTriggerText() { delete enabled; delete disabled; }

	std::string key;         // the TXT key
	CvCondition* enabled;    // owned; NULL = always
	CvCondition* disabled;   // owned; NULL = never suppressed

private:
	CvTriggerText(const CvTriggerText&);              // noncopyable -- owns the conditions
	CvTriggerText& operator=(const CvTriggerText&);
};

///<summary>What one placed thing is: a bonus, a feature or an improvement (`places`, json §8), or a terrain
/// (`terraform`). An id resolves within its own registry, so the kind travels beside it.</summary>
enum CvTriggerPlaceKind
{
	TRIGGER_PLACE_BONUS,
	TRIGGER_PLACE_FEATURE,
	TRIGGER_PLACE_IMPROVEMENT,
	TRIGGER_PLACE_TERRAIN
};

///<summary>One thing an action places on its plot, while its condition holds.</summary>
class CvTriggerPlace
{
public:
	CvTriggerPlace(CvTriggerPlaceKind eKind, int iId) : kind(eKind), id(iId), enabled(NULL) {}
	~CvTriggerPlace() { delete enabled; }
	CvTriggerPlaceKind kind;
	int id;
	CvCondition* enabled;   // owned; NULL = always
private:
	CvTriggerPlace(const CvTriggerPlace&);              // noncopyable -- owns its condition
	CvTriggerPlace& operator=(const CvTriggerPlace&);
};

///<summary>One `spawns` entry (json §8): the unit, and where it arrives -- the action's plot by default, the city
/// (`toCity`, always or while a condition holds), the capital, or a random map plot where `anywhere` holds.</summary>
class CvTriggerSpawn
{
public:
	CvTriggerSpawn() : unit(-1), unitAI(-1), toCity(NULL), toCapital(false), anywhere(NULL), plural(false), enabled(NULL) {}
	~CvTriggerSpawn();
	int unit;               // the UNIT_ FK id
	int unitAI;             // the UNITAI_ FK id the unit is given; -1 = the unit's own default
	CvCondition* toCity;    // owned; NULL = not to the city, an empty group = always
	bool toCapital;
	CvCondition* anywhere;  // owned; NULL = not anywhere
	///<summary>How many units, as §3.9 entries summed (`{ "value": 8, "per": "WORLD_SIZE_MULTIPLIER" }`); owned.
	/// Empty = one.</summary>
	std::vector<CvModEntry*> count;
	///<summary>The PROMOTION_ ids each spawned unit is created holding.</summary>
	std::vector<int> promotions;
	///<summary>The plural address `{ "world": { "empires": { …, "enabled": … } } }`: the units spawn for every
	/// empire `enabled` holds for, asked of that empire (json §3.5: a predicate is evaluated against the target).
	/// False = for the action's own receiver.</summary>
	bool plural;
	CvCondition* enabled;   // owned; the plural address's filter (NULL = every empire)
private:
	CvTriggerSpawn(const CvTriggerSpawn&);              // noncopyable -- owns its conditions
	CvTriggerSpawn& operator=(const CvTriggerSpawn&);
};

///<summary>
/// One trigger an action sets off (`fires`, triggers.md): the EVENT_ it names, or one event of a category the
/// engine picks, after `delay` turns, with `chance` percent odds.
///</summary>
struct CvTriggerFire
{
	int eventId;   // the EVENT_ FK id; -1 for a category fire
	int delay;     // turns (0 = now)
	int chance;    // percent ×100 (0 = always)
	// A category fire's match, as authored `CATEGORY_` names: an event carrying every one of `categoryAll` and, when
	// `categoryAny` is not empty, one of those. Names, because categories mint only once every entity is read.
	std::vector<std::string> categoryAll;
	std::vector<std::string> categoryAny;
};

///<summary>What one `destroy` entry removes: a building of the city, or the improvement, bonus, feature or route of
/// a plot, or the empire's units a condition picks (the plural `{ "empire": { "units": { "enabled": … } } }`).</summary>
enum CvTriggerDestroyKind
{
	TRIGGER_DESTROY_BUILDING,
	TRIGGER_DESTROY_IMPROVEMENT,
	TRIGGER_DESTROY_BONUS,
	TRIGGER_DESTROY_FEATURE,
	TRIGGER_DESTROY_ROUTE,
	TRIGGER_DESTROY_UNITS
};

///<summary>One `destroy` entry (json §5): its kind, the id it names or -1 for `random` (the engine's pick among what
/// is there), the condition it lands under, and for a building how many (`min` / `max`).</summary>
class CvTriggerDestroy
{
public:
	CvTriggerDestroy(CvTriggerDestroyKind eKind, int iId) : kind(eKind), id(iId), enabled(NULL), min(1), max(1) {}
	~CvTriggerDestroy() { delete enabled; }
	CvTriggerDestroyKind kind;
	int id;                 // the FK id; -1 = random
	CvCondition* enabled;   // owned; NULL = always. For TRIGGER_DESTROY_UNITS, which units.
	int min;
	int max;
private:
	CvTriggerDestroy(const CvTriggerDestroy&);              // noncopyable -- owns its condition
	CvTriggerDestroy& operator=(const CvTriggerDestroy&);
};

///<summary>The timer a family's `duration` runs: a timed effect is one shape whatever its family (json §8), and the
/// family says which of the engine's timers it is.</summary>
enum CvTriggerTimer
{
	TRIGGER_TIMER_HAPPY,          // `happiness`: happy turns in a city
	TRIGGER_TIMER_HURRY_ANGER,    // `hurryAnger`
	TRIGGER_TIMER_OCCUPATION,     // `occupationTime`: turns of unrest
	TRIGGER_TIMER_ANARCHY,        // `anarchy`: the empire's anarchy turns
	NUM_TRIGGER_TIMERS
};

///<summary>One `<family>: { <scope>: { "duration": N } }` (json §8): the timer, whether it runs in the city in
/// context or in every city of the empire, and the turns as an ordinary §3.9 entry (its `enabled`, its `per`).</summary>
class CvTriggerDuration
{
public:
	CvTriggerDuration(CvTriggerTimer eTimer, bool bEveryCity, CvModEntry* pEntry, CvModEntry* pSize)
		: timer(eTimer), everyCity(bEveryCity), entry(pEntry), size(pSize) {}
	~CvTriggerDuration();
	CvTriggerTimer timer;
	bool everyCity;
	CvModEntry* entry;   // owned; the turns
	CvModEntry* size;    // owned; the status's size -- the `flat` beside the duration (json §8) -- or NULL when it has none
private:
	CvTriggerDuration(const CvTriggerDuration&);              // noncopyable -- owns its entry
	CvTriggerDuration& operator=(const CvTriggerDuration&);
};

///<summary>One `spread` (json §5): a religion or a corporation into cities, as a missionary spreads it -- the one
/// it names, or with -1 the religion in context -- at `strength` percent, into the city in context or, through
/// the plural target, into up to `max` cities of the empire or the world: `maxCities` as authored (0 = every city),
/// or `maxEntry` when `max` is a token or an entry (json §3.1; CvVerbs::spreadMaxCities reads either). The cities
/// its `enabled` admits are taken in the order of its `orderedBy`, or at random without one (json §3.3).</summary>
struct CvTriggerSpread
{
	bool corporation;
	int id;
	int strength;
	bool plural;
	bool world;
	int maxCities;
	CvModEntry* maxEntry;   // owned by the action; NULL = maxCities
	int orderedBySeg;       // the metric's interned id; -1 = unordered
	bool orderedDescending;
	CvCondition* enabled;   // owned by the action; NULL = every city
};

///<summary>One `attitude` (json §5): `value` for `duration` turns, with the text key of its reason, between the
/// empire in context and its counterpart -- both ways, or with `mutual: false` only the counterpart's toward the
/// empire -- or, through the plural `{ "world": { "empires": { … } } }`, with every empire its `enabled` holds
/// for, asked with that empire as the counterpart.</summary>
class CvTriggerAttitude
{
public:
	CvTriggerAttitude() : value(0), duration(0), mutual(true), plural(false), enabled(NULL) {}
	~CvTriggerAttitude() { delete enabled; }
	int value;
	int duration;
	std::string reasonKey;
	bool mutual;
	bool plural;
	CvCondition* enabled;   // owned; the plural form's filter (NULL = every empire)
private:
	CvTriggerAttitude(const CvTriggerAttitude&);              // noncopyable -- owns its condition
	CvTriggerAttitude& operator=(const CvTriggerAttitude&);
};

///<summary>`collateral` as a one-shot (json §8): `damage` percent to the units on the plot, never past `limit`
/// percent, at most `maxUnits` of them (0 = all).</summary>
struct CvTriggerCollateral
{
	int damage;
	int limit;
	int maxUnits;
};

///<summary>
/// The verbs one action carries (json.md §5, the open verb registry). An entry's `action` is one; each of its
/// `choices` is another.
///</summary>
class CvTriggerAction
{
public:
	// --- destroy (the trigger's own SUBJECT is removed) ---
	// The subject is the entity the trigger is authored on, implicit exactly as a `grants` happening is
	// (json.md §5), so "self" needs no target vocabulary. Live carrier: a FEATURE dying as its city grows past
	// the authored population -- the containment chain is ordinary (a city knows its plot, the plot carries the
	// feature), so the feature reads the city's POPULATION fact and goes.
	bool destroySelf;
	std::vector<CvTriggerDestroy*> destroys;   // owned; every other `destroy` entry
	// --- how many the action reaches (json §5: `count` exactly, `min` at least, `max` up to; -1 = not authored):
	// the plots its address reaches, the units a full heal sets to full health ---
	int reachMin;
	int reachMax;
	// --- collateral (damage = 0: none) ---
	CvTriggerCollateral collateral;
	// --- promote (units in scope gain promotions) ---
	std::vector<CvTriggerPromotion*> promotePromotions;   // owned; promote.promotions, each with its gate
	std::string promoteUnits;             // promote.units target selector ("present")
	// --- grant (the §5 payload vocabulary nested whole) ---
	CvGrants* grant;           // owned (NULL = none)
	// --- heal ---
	int heal;                   // heal: N (×100; 0 = none)
	bool healFull;                 // heal: "full"
	int healUnitCombatId;          // unitCombat FK -- the healed class (-1 = any)
	// --- property delta (+ the #429 spatial intent the distribution reads) ---
	int propertyId;                // PROPERTY_* FK (-1 = none)
	int propertyAmount;         // its per-fire amount (×100, signed)
	// --- the plot address (json §5): every plot verb of the action lands on the plots it reaches -- and a property
	// pulse's spatial intent, which the property bridge reads ---
	std::string spatialOn;         // on ("plot" / "" = the emitting object)
	std::string spatialRelation;   // relation ("near" / "same" / "")
	int spatialDistance;           // distance -- the radius for "near"
	// --- fires (the triggers this action sets off) ---
	std::vector<CvTriggerFire> fires;
	// --- the plot verbs (json §8) ---
	std::vector<CvTriggerPlace*> places;      // owned; `places`: each lands, or with placesAny one of them
	bool placesAny;
	std::vector<CvTriggerPlace*> terraforms;  // owned; `terraform`: the terrain each entry sets
	bool found;                               // `found`: a city on the plot
	// --- the unit verbs ---
	std::vector<CvTriggerSpawn*> spawns;      // owned
	bool consumes;                            // `consumes`: the acting unit is spent
	// --- the relation verbs, between the empire in context and its counterpart (json §5) ---
	bool war;                                 // `war`: the empire declares war on the counterpart
	bool forcePeace;                          // `forcePeace`: the two make peace
	std::vector<CvTriggerAttitude*> attitudes;   // owned; `attitude`
	std::vector<CvTriggerSpread> spreads;     // `spread`
	bool purge;                               // `purge`: the inquisition, in the city in context
	bool purgeCorporation;                    // what it purges: corporations, else religions
	int purgeId;                              // the one it names; -1 = every one
	// --- discover (as a great person authors it): research into a tech the engine picks ---
	bool discover;
	int discoverBase;
	int discoverMultiplier;
	// --- `policies` (json §9): the policy keys the action sets on every empire, resolved when it applies ---
	std::vector<std::string> policies;
	// --- the city verbs ---
	int reduceOccupation;                     // `revolution`: turns of unrest run down
	std::vector<CvTriggerDuration*> durations;   // owned; every `<family>: { <scope>: { duration } }`
	// --- the values a family leaves behind (json §5: a deposit at its §6 address, never a grant) ---
	CvModifiers* deposits;                    // owned (NULL = none)
	// --- `quest`: the standing triggers this action places on the object it happens on (triggers.md) ---
	CvTriggerQuest* quest;                    // owned (NULL = none)
	// --- what the parse could not read: authored, reported to the load census, and counted unapplied wherever
	// the action lands, so its line never claims more than happened ---
	int unreadVerbs;

	CvTriggerAction();
	~CvTriggerAction();
	///<summary>Back to no verbs, its owned parts freed -- the clear-first half of a re-map.</summary>
	void clear();
	///<summary>The turns a timer runs as authored, for a text or a valuation: its first entry with no condition and
	/// no `per`, 0 when there is none.</summary>
	int durationTurns(CvTriggerTimer eTimer) const;
	///<summary>The size of that same timed status as authored (json §8), 0 when it has none.</summary>
	int durationSize(CvTriggerTimer eTimer) const;

private:
	CvTriggerAction(const CvTriggerAction&);            // noncopyable -- owns the promotions + the nested grant
	CvTriggerAction& operator=(const CvTriggerAction&);
};

///<summary>
/// One of an entry's `choices` (triggers.md): an ordinary action the player picks, with its own text and an
/// optional true precondition. The pick travels as the choice's INDEX in its entry's list.
///</summary>
class CvTriggerChoice
{
public:
	std::vector<CvTriggerText*> text;           // owned
	std::vector<CvTriggerText*> announcement;   // owned
	CvCondition* enabled;                       // owned; NULL = offered whenever its action can land
	CvCondition* disabled;                      // owned; NULL = never withheld
	CvTriggerAction action;

	CvTriggerChoice() : enabled(NULL), disabled(NULL) {}
	~CvTriggerChoice();

private:
	CvTriggerChoice(const CvTriggerChoice&);            // noncopyable -- owns its texts, conditions and action
	CvTriggerChoice& operator=(const CvTriggerChoice&);
};

///<summary>A part of an event's context an entry reads, read off its conditions and verbs: a counterpart (a relation
/// predicate, a `counterpart` node, a relation verb), the counterpart's city (a city fact asked of the counterpart),
/// a religion (a religion-in-context predicate, a `spread` naming none), a unit (a unit predicate, a `promote`
/// of the unit in context), who set the event off (IS_SET_OFF_BY_COUNTERPART: the entry is asked with the roles
/// swapped as well), and a city and a plot (a fact read of one, a verb landing on one). A context holds only what
/// the entry involves (triggers.md); a condition or verb whose place is not known needs both.</summary>
enum CvTriggerContextNeed
{
	TRIGGER_NEEDS_COUNTERPART = 1,
	TRIGGER_NEEDS_COUNTERPART_CITY = 2,
	TRIGGER_NEEDS_RELIGION = 4,
	TRIGGER_NEEDS_UNIT = 8,
	TRIGGER_NEEDS_SET_OFF_BY = 16,
	TRIGGER_NEEDS_CITY = 32,
	TRIGGER_NEEDS_PLOT = 64,
	// the parts searched beside the place: the counterpart, its city, the religion, the unit, who set it off
	TRIGGER_NEEDS_BESIDE_PLACE = TRIGGER_NEEDS_COUNTERPART | TRIGGER_NEEDS_COUNTERPART_CITY | TRIGGER_NEEDS_RELIGION
		| TRIGGER_NEEDS_UNIT | TRIGGER_NEEDS_SET_OFF_BY
};

class CvTriggerEntry
{
public:
	// --- trigger: the WHEN/WHY, in one of THREE forms ---
	std::string happening;         // the on-token ("onTurn" / "onUnitEnteredCity" / ... -- the spine's DOMAIN
	                               // happenings in authoring form, an OPEN registry); "" = state-conditioned only
	// The IMPLICIT happening: this entry came from the entity's own `grants` block, so it fires on the source's
	// own CONSIDERED ACTION -- a building's construction, a tech's research, a civic's adoption, a settler's
	// founding (json.md §5). It is never AUTHORED (a modder writes a plain `grants` block and no trigger field),
	// which is exactly why it is a compiled flag rather than an on-token: there is no token to collide with, and
	// the dispatcher's own event already names which considered action it is.
	bool consideredAction;
	int happeningInterval;         // {"onTurn": N} = every N turns (1 = every turn)
	CvCondition* condition;    // a §3 state condition (NULL = none); a state-only trigger evaluates each turn
	// --- chance: the odds (0 = no roll -> the action always lands when the trigger fires) ---
	int chanceValue;            // percent ×100
	int chancePerTypeId;           // the §3.7 per count-scaler type FK (-1 = none/token)
	std::string chancePerToken;    // the catch-all token when the per type is no FK (POPULATION / ...)
	int chancePerEach;             // the per quantum (default 1)
	int chancePerScope;            // the AUTHORED per scope (a CvCascScope value; -1 = the entry's own scope)
	std::vector<int> chancePerAnyOf;   // per.anyOf summed-count FK ids (json §3.7)
	// The odds as §3.9 entries, for odds that change with the game's state -- an `ERA` band per era (json §6). The
	// entries whose condition holds are summed, percent ×100. Owned; empty when the odds are the plain forms above.
	std::vector<CvModEntry*> chanceEntries;
	// --- weight: an event's share of its categories' loops' picks (triggers.md § An event); empty counts one.
	// §3.9 entries, so a share can scale by `per` and an entry can be gated. Owned. ---
	std::vector<CvModEntry*> weight;
	// --- the entry's own `enabled` / `disabled` (the one entry shape, json §3.9): whether it is in play at all ---
	CvCondition* enabled;    // owned; NULL = always
	CvCondition* disabled;   // owned; NULL = never
	// --- text: what the moment says to the player it happens to; announcement: what everyone else reads ---
	std::vector<CvTriggerText*> text;           // owned
	std::vector<CvTriggerText*> announcement;   // owned
	// --- action: what it does when it fires; or the `choices` the player picks one of ---
	CvTriggerAction action;
	std::vector<CvTriggerChoice*> choices;      // owned
	///<summary>The parts of an event's context this entry reads beyond its city and plot (CvTriggerContextNeed
	/// bits): the engine searches only those, picking one of each (triggers.md, the data never targets).</summary>
	int contextNeeds;

	CvTriggerEntry();
	~CvTriggerEntry();

private:
	CvTriggerEntry(const CvTriggerEntry&);            // noncopyable -- owns its condition, texts, action and choices
	CvTriggerEntry& operator=(const CvTriggerEntry&);
};

///<summary>The kinds of fact a quest's `success` and `fail` conditions read, so a quest is asked again only when one
/// of them arrives (triggers.md: a stored quest is an ordinary consumer of the spine). OTHER is a condition no
/// count fact answers, asked again on every fact a quest listens to.</summary>
enum CvQuestFact
{
	QUEST_FACT_BUILDINGS = 1,
	QUEST_FACT_UNITS     = 2,
	QUEST_FACT_TECHS     = 4,
	QUEST_FACT_OTHER     = 8
};

///<summary>
/// A quest (triggers.md, choices, `fires` and quests): the standing triggers an action places on the object it happens
/// on, open until its `success` or `fail` fires. Its entries are ordinary trigger entries; the quest is only their
/// holder.
///</summary>
class CvTriggerQuest
{
public:
	std::vector<CvTriggerEntry*> triggers;   // owned; each applies whenever its trigger holds, while the quest stands
	CvTriggerEntry* success;                 // owned; NULL = none
	CvTriggerEntry* fail;                    // owned; NULL = none
	int bearsOn;                             // the CvQuestFact kinds its success and fail read
	int index;                               // its place in its carrier's quest list
	const CvTriggers* carrier;               // the payload plane it was authored in

	CvTriggerQuest() : success(NULL), fail(NULL), bearsOn(0), index(-1), carrier(NULL) {}
	~CvTriggerQuest();

private:
	CvTriggerQuest(const CvTriggerQuest&);            // noncopyable -- owns its entries
	CvTriggerQuest& operator=(const CvTriggerQuest&);
};

// The ONE payload plane an entity carries. `triggers` and `grants` are TWO AUTHORING SHAPES that compile into
// THIS ONE ENTRY LIST -- json.md §5: "the split is about AUTHORING, not about two runtime mechanisms". A
// `grants` block becomes a single entry with the implicit considered-action happening, no condition and no roll
// (the degenerate case), so nothing about a grant has machinery of its own.
class CvTriggers
{
public:
	CvTriggers() : m_iConsidered(-1) {}
	~CvTriggers();

	// The unit's single load-time writer: parse the whole `triggers` array (every §5 entry shape; an
	// unrecognized entry/action key surfaces via the unconsumed census, never silently drops).
	// szCarrier is the type of the entity authoring it, which a record or a placed quest names it by.
	void parse(const picojson::value& v, const char* szCarrier);
	// The OTHER authoring shape: the whole `grants` block -> ONE entry in this same list, implicit happening.
	void parseGrants(const picojson::value& v);
	void clearParsed();   // frees the owned entries + resets (the clear-first half of the section re-map)

	const std::vector<CvTriggerEntry*>& entries() const { return m_entries; }
	bool isEmpty() const { return m_entries.empty(); }

	// The considered-action entry's payload -- the `grants` block's compiled home (NULL when the entity authors
	// none). O(1): the entry's index is captured at parse, never searched for at read.
	const CvGrants* consideredGrant() const;

	///<summary>The type of the entity authoring this plane (EVENT_X, BUILDING_X, ...).</summary>
	const std::string& carrier() const { return m_szCarrier; }
	///<summary>Every entry of the plane, a quest's included, by its place in one flat list: the top-level entries
	/// first, in authored order, then each quest's. A record and a placed quest name an entry by this index.</summary>
	const CvTriggerEntry* entryAt(int iIndex) const;
	///<summary>The flat index of an entry of this plane, -1 when it is not one.</summary>
	int entryIndex(const CvTriggerEntry* pEntry) const;
	///<summary>A quest of this plane by its index (CvTriggerQuest::index), NULL past the end.</summary>
	const CvTriggerQuest* questAt(int iIndex) const;

private:
	///<summary>Builds the flat entry list and numbers the quests, after a parse.</summary>
	void indexEntries();

	std::vector<CvTriggerEntry*> m_entries;   // owned
	int m_iConsidered;                        // index into m_entries of the considered-action entry (-1 = none)
	std::string m_szCarrier;
	std::vector<const CvTriggerEntry*> m_index;   // every entry, a quest's included (borrowed)
	std::vector<CvTriggerQuest*> m_quests;        // every quest (borrowed; each owned by its action)

	CvTriggers(const CvTriggers&);            // noncopyable -- owns its entries
	CvTriggers& operator=(const CvTriggers&);
};

///<summary>The ONE verb parser (json §1): one action verb into the action, for every plane that authors one -- a
/// trigger's action, an event's choice, a unit's outcome. False when the key is no verb, so the caller reports it.</summary>
bool triggersParseActionKey(CvTriggerAction* pAction, const std::string& szKey, const picojson::value& val);

#endif // CV_TRIGGERS_H
