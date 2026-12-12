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

// The FREE-PROMOTION happening, in ONE place because three sites string-match it and a typo in any of them
// silently grants nothing. It is the unit ENTERING the city: the applier is targeted propagation off
// SEVT_UNIT_ENTERED_CITY, with a source going ACTIVE completing the same relation for units already present.
// ⛔ There is NO per-turn sweep on this plane and none is to be added: the rescan it replaced measured 42,336
// assign calls in ONE turn, nearly all of them re-checking promotions the units already held.
// ⚠ NOT to be confused with the genuine recurring trigger `onTurn`, which is a real happening and STAYS (the
// property-scaled criminal spawn, json.md §5).
extern const char* const TRIGGER_UNIT_ENTERED_CITY;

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
	CvTriggerSpawn() : unit(-1), unitAI(-1), toCity(NULL), toCapital(false), anywhere(NULL) {}
	~CvTriggerSpawn() { delete toCity; delete anywhere; }
	int unit;               // the UNIT_ FK id
	int unitAI;             // the UNITAI_ FK id the unit is given; -1 = the unit's own default
	CvCondition* toCity;    // owned; NULL = not to the city, an empty group = always
	bool toCapital;
	CvCondition* anywhere;  // owned; NULL = not anywhere
private:
	CvTriggerSpawn(const CvTriggerSpawn&);              // noncopyable -- owns its conditions
	CvTriggerSpawn& operator=(const CvTriggerSpawn&);
};

///<summary>
/// One trigger an action sets off (`fires`, triggers.md): the EVENT_ it names, after `delay` turns, with `chance`
/// percent odds.
///</summary>
struct CvTriggerFire
{
	int eventId;   // the EVENT_ FK id
	int delay;     // turns (0 = now)
	int chance;    // percent ×100 (0 = always)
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
	// --- promote (units in scope gain promotions) ---
	std::vector<CvTriggerPromotion*> promotePromotions;   // owned; promote.promotions, each with its gate
	std::string promoteUnits;             // promote.units target selector ("present")
	// --- grant (the §5 payload vocabulary nested whole) ---
	CvGrants* grant;           // owned (NULL = none)
	// --- heal ---
	int heal;                   // heal: N (×100; 0 = none)
	bool healFull;                 // heal: "full"
	int healUnitCombatId;          // unitCombat FK -- the healed class (-1 = any)
	int healCount;                 // count -- the full-heal unit cap (raw count)
	// --- property delta (+ the #429 spatial intent the distribution reads) ---
	int propertyId;                // PROPERTY_* FK (-1 = none)
	int propertyAmount;         // its per-fire amount (×100, signed)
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
	// --- the city verbs ---
	int reduceOccupation;                     // `revolution`: turns of unrest run down
	int happinessTurns;                       // `happiness: { city: { duration: N } }`: happy turns
	// --- what the parse could not read: authored, reported to the load census, and counted unapplied wherever
	// the action lands, so its line never claims more than happened ---
	int unreadVerbs;

	CvTriggerAction();
	~CvTriggerAction();
	///<summary>Back to no verbs, its owned parts freed -- the clear-first half of a re-map.</summary>
	void clear();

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
	// --- weight: an event's share of the one random pick (triggers.md § An event); empty = never a random
	// candidate. §3.9 entries, so a share can scale by `per` and an entry can be gated. Owned. ---
	std::vector<CvModEntry*> weight;
	// --- text: what the moment says to the player it happens to; announcement: what everyone else reads ---
	std::vector<CvTriggerText*> text;           // owned
	std::vector<CvTriggerText*> announcement;   // owned
	// --- action: what it does when it fires; or the `choices` the player picks one of ---
	CvTriggerAction action;
	std::vector<CvTriggerChoice*> choices;      // owned

	CvTriggerEntry();
	~CvTriggerEntry();

private:
	CvTriggerEntry(const CvTriggerEntry&);            // noncopyable -- owns its condition, texts, action and choices
	CvTriggerEntry& operator=(const CvTriggerEntry&);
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
	void parse(const picojson::value& v);
	// The OTHER authoring shape: the whole `grants` block -> ONE entry in this same list, implicit happening.
	void parseGrants(const picojson::value& v);
	void clearParsed();   // frees the owned entries + resets (the clear-first half of the section re-map)

	const std::vector<CvTriggerEntry*>& entries() const { return m_entries; }
	bool isEmpty() const { return m_entries.empty(); }

	// The considered-action entry's payload -- the `grants` block's compiled home (NULL when the entity authors
	// none). O(1): the entry's index is captured at parse, never searched for at read.
	const CvGrants* consideredGrant() const;

private:
	std::vector<CvTriggerEntry*> m_entries;   // owned
	int m_iConsidered;                        // index into m_entries of the considered-action entry (-1 = none)

	CvTriggers(const CvTriggers&);            // noncopyable -- owns its entries
	CvTriggers& operator=(const CvTriggers&);
};

///<summary>The ONE verb parser (json §1): one action verb into the action, for every plane that authors one -- a
/// trigger's action, an event's choice, a unit's outcome. False when the key is no verb, so the caller reports it.</summary>
bool triggersParseActionKey(CvTriggerAction* pAction, const std::string& szKey, const picojson::value& val);

#endif // CV_TRIGGERS_H
