//
//	CvTriggers -- see the header. The parse is grounded in the authored data (the `triggers` arrays across
//	Assets/Data; every shape below is authored, verified against the live corpus):
//	  { "trigger": "onUnitEnteredCity", "action": { "promote": { "promotions": ["PROMOTION_X"], "units":"present" } } }
//	  { "trigger": "onTurn",    "action": { "heal": 5, "unitCombat": "UNITCOMBAT_X" } }
//	  { "trigger": "onTurn",    "action": { "heal": "full", "count": 1 } }
//	  { "trigger": "onTurn",    "action": { "PROPERTY_X": -3, "on": "plot", "relation": "near", "distance": 1 } }
//	  { "trigger": "onTurn",    "chance": { "per": "PROPERTY_CRIME" }, "action": { "grant": { "units": [...] } } }
//	  { "trigger": <condition>, "weight": 25, "text": "TXT_KEY_X", "announcement": "TXT_KEY_Y",
//	    "action": { "choices": [ { "text": "TXT_KEY_Z", "grant": {...}, "fires": "EVENT_W" }, ... ] } }
//	plus the spec'd trigger forms not yet authored (json.md §5): the {"on<Happening>": N} every-N-turns token
//	and a §3 state-condition trigger (the fire-band exemplar). Chance is a number or {value?, per?} -- the
//	authored per-only form carries no `value`. An unrecognized entry or action key surfaces via the unconsumed
//	census, never silently drops.
//

#include "CvGameCoreDLL.h"          // PCH umbrella -- picojson
#include "CvTriggers.h"
#include "CvGrants.h"           // the nested action.grant payload (the §5 vocabulary whole)
#include "CvJsonConditionParse.h"   // cascadeParseCondition -- the ONE condition boundary
#include "CvModEntry.h"         // jsonParsePer / jsonParseEntryLeaf -- the ONE §3.7 / §3.9 parsers
#include "CvJsonParse.h"            // jsonResolveId / jsonX100 / jsonNoteUnconsumed
#include "Engine/CvStatus.h"        // unitStatusOfName -- whether a granted status is a unit's (the context it needs)
#include "Engine/CvRankedSelection.h"   // hasMetric -- an ordering the one step can score
#include <ctype.h>

// The ONE spelling of the free-promotion happening (CvTriggers.h states what it means).
const char* const TRIGGER_UNIT_ENTERED_CITY = "onUnitEnteredCity";
const char* const TRIGGER_CONSTRUCTED = "onConstructed";

CvTriggerAction::CvTriggerAction()
	: destroySelf(false), reachMin(-1), reachMax(-1), grant(NULL),
	  heal(0), healFull(false), healUnitCombatId(-1),
	  propertyId(-1), propertyAmount(0), spatialDistance(0),
	  placesAny(false), found(false), consumes(false), war(false), forcePeace(false),
	  purge(false), purgeCorporation(false), purgeId(-1), discover(false), discoverBase(0), discoverMultiplier(0),
	  reduceOccupation(0), deposits(NULL), quest(NULL), unreadVerbs(0)
{
	collateral.damage = 0;
	collateral.limit = 0;
	collateral.maxUnits = 0;
}

CvTriggerAction::~CvTriggerAction()
{
	clear();
}

void CvTriggerAction::clear()
{
	delete grant;
	grant = NULL;
	delete deposits;
	deposits = NULL;
	delete quest;
	quest = NULL;
	for (size_t i = 0; i < promotePromotions.size(); ++i)
	{
		delete promotePromotions[i];
	}
	promotePromotions.clear();
	promoteUnits.clear();
	for (size_t i = 0; i < spawns.size(); ++i)
	{
		delete spawns[i];
	}
	spawns.clear();
	destroySelf = false;
	for (size_t i = 0; i < destroys.size(); ++i)
	{
		delete destroys[i];
	}
	destroys.clear();
	reachMin = -1;
	reachMax = -1;
	collateral.damage = 0;
	collateral.limit = 0;
	collateral.maxUnits = 0;
	heal = 0;
	healFull = false;
	healUnitCombatId = -1;
	propertyId = -1;
	propertyAmount = 0;
	spatialOn.clear();
	spatialRelation.clear();
	spatialDistance = 0;
	fires.clear();
	for (size_t i = 0; i < places.size(); ++i)
	{
		delete places[i];
	}
	places.clear();
	placesAny = false;
	for (size_t i = 0; i < terraforms.size(); ++i)
	{
		delete terraforms[i];
	}
	terraforms.clear();
	found = false;
	consumes = false;
	war = false;
	forcePeace = false;
	for (size_t i = 0; i < spreads.size(); ++i)
	{
		delete spreads[i].maxEntry;
		delete spreads[i].enabled;
	}
	spreads.clear();
	policies.clear();
	for (size_t i = 0; i < attitudes.size(); ++i)
	{
		delete attitudes[i];
	}
	attitudes.clear();
	purge = false;
	purgeCorporation = false;
	purgeId = -1;
	discover = false;
	discoverBase = 0;
	discoverMultiplier = 0;
	reduceOccupation = 0;
	for (size_t i = 0; i < durations.size(); ++i)
	{
		delete durations[i];
	}
	durations.clear();
	unreadVerbs = 0;
}

CvTriggerDuration::~CvTriggerDuration()
{
	delete entry;
	delete size;
}

int CvTriggerAction::durationTurns(CvTriggerTimer eTimer) const
{
	for (size_t i = 0; i < durations.size(); ++i)
	{
		const CvModEntry& entry = *durations[i]->entry;
		if (durations[i]->timer == eTimer && !entry.isConditioned() && !entry.hasPer)
		{
			return entry.value / 100;
		}
	}
	return 0;
}

int CvTriggerAction::durationSize(CvTriggerTimer eTimer) const
{
	for (size_t i = 0; i < durations.size(); ++i)
	{
		const CvModEntry& entry = *durations[i]->entry;
		if (durations[i]->timer == eTimer && !entry.isConditioned() && !entry.hasPer)
		{
			const CvModEntry* pSize = durations[i]->size;
			return (pSize != NULL && !pSize->isConditioned() && !pSize->hasPer) ? pSize->value / 100 : 0;
		}
	}
	return 0;
}

static void triggersDeleteTexts(std::vector<CvTriggerText*>& texts)
{
	for (size_t i = 0; i < texts.size(); ++i)
	{
		delete texts[i];
	}
	texts.clear();
}

CvTriggerChoice::~CvTriggerChoice()
{
	triggersDeleteTexts(text);
	triggersDeleteTexts(announcement);
	delete enabled;
	delete disabled;
}

CvTriggerEntry::CvTriggerEntry()
	: consideredAction(false), happeningInterval(1), condition(NULL),
	  chanceValue(0), chancePerTypeId(-1), chancePerEach(1), chancePerScope(-1), enabled(NULL), disabled(NULL),
	  contextNeeds(0)
{
}

CvTriggerEntry::~CvTriggerEntry()
{
	delete condition;
	delete enabled;
	delete disabled;
	for (size_t i = 0; i < weight.size(); ++i)
	{
		delete weight[i];
	}
	for (size_t i = 0; i < chanceEntries.size(); ++i)
	{
		delete chanceEntries[i];
	}
	triggersDeleteTexts(text);
	triggersDeleteTexts(announcement);
	for (size_t i = 0; i < choices.size(); ++i)
	{
		delete choices[i];
	}
}

CvTriggerSpawn::~CvTriggerSpawn()
{
	delete toCity;
	delete anywhere;
	delete enabled;
	for (size_t i = 0; i < count.size(); ++i)
	{
		delete count[i];
	}
}

CvTriggerQuest::~CvTriggerQuest()
{
	for (size_t i = 0; i < triggers.size(); ++i)
	{
		delete triggers[i];
	}
	delete success;
	delete fail;
}

CvTriggers::~CvTriggers()
{
	clearParsed();
}

void CvTriggers::clearParsed()
{
	for (size_t i = 0; i < m_entries.size(); ++i)
	{
		delete m_entries[i];
	}
	m_entries.clear();
	m_iConsidered = -1;
	m_index.clear();
	m_quests.clear();
}

const CvTriggerEntry* CvTriggers::entryAt(int iIndex) const
{
	return (iIndex >= 0 && iIndex < (int)m_index.size()) ? m_index[iIndex] : NULL;
}

int CvTriggers::entryIndex(const CvTriggerEntry* pEntry) const
{
	for (size_t i = 0; i < m_index.size(); ++i)
	{
		if (m_index[i] == pEntry)
		{
			return (int)i;
		}
	}
	return -1;
}

const CvTriggerQuest* CvTriggers::questAt(int iIndex) const
{
	return (iIndex >= 0 && iIndex < (int)m_quests.size()) ? m_quests[iIndex] : NULL;
}

// The flat list: the top-level entries first, so an entry's index is its authored place among them, then every
// quest's entries as the walk reaches them -- a quest inside a quest's `success` choice included.
static void triggersIndexQuest(CvTriggerQuest* pQuest, std::vector<const CvTriggerEntry*>& index,
	std::vector<CvTriggerQuest*>& quests)
{
	if (pQuest == NULL)
	{
		return;
	}
	quests.push_back(pQuest);
	for (size_t i = 0; i < pQuest->triggers.size(); ++i)
	{
		index.push_back(pQuest->triggers[i]);
	}
	if (pQuest->success != NULL)
	{
		index.push_back(pQuest->success);
	}
	if (pQuest->fail != NULL)
	{
		index.push_back(pQuest->fail);
	}
}

void CvTriggers::indexEntries()
{
	m_index.clear();
	m_quests.clear();
	for (size_t i = 0; i < m_entries.size(); ++i)
	{
		m_index.push_back(m_entries[i]);
	}
	for (size_t i = 0; i < m_index.size(); ++i)   // grows as the quests' own entries are reached
	{
		const CvTriggerEntry* pEntry = m_index[i];
		triggersIndexQuest(pEntry->action.quest, m_index, m_quests);
		for (size_t iChoice = 0; iChoice < pEntry->choices.size(); ++iChoice)
		{
			triggersIndexQuest(pEntry->choices[iChoice]->action.quest, m_index, m_quests);
		}
	}
	for (size_t i = 0; i < m_quests.size(); ++i)
	{
		m_quests[i]->index = (int)i;
		m_quests[i]->carrier = this;
	}
}

const CvGrants* CvTriggers::consideredGrant() const
{
	if (m_iConsidered < 0 || m_iConsidered >= (int)m_entries.size())
	{
		return NULL;
	}
	return m_entries[m_iConsidered]->action.grant;
}

// The `grants` AUTHORING shape -> ONE entry in the same list (json.md §5, the degenerate trigger): the happening
// is the source's own considered action, there is no condition and no roll, so the action simply applies.
// mapFrom is idempotent by contract and clearParsed() runs first, so this never accumulates a second entry.
void CvTriggers::parseGrants(const picojson::value& v)
{
	CvTriggerEntry* pEntry = new CvTriggerEntry();
	pEntry->consideredAction = true;
	pEntry->action.grant = new CvGrants();
	pEntry->action.grant->parse(v);
	m_iConsidered = (int)m_entries.size();
	m_entries.push_back(pEntry);
	indexEntries();
}

// An on-token is a spine happening in authoring form: "on" + a capitalized happening name (json.md §5).
static bool triggersIsOnToken(const std::string& szKey)
{
	return szKey.size() > 2 && szKey.compare(0, 2, "on") == 0 && isupper((unsigned char)szKey[2]) != 0;
}

// `trigger` -- the WHEN/WHY: a bare on-token string, an {"on<Happening>": N} interval token, or a §3 state
// condition (a bare predicate string / a condition object), per json.md §5.
static void triggersParseTrigger(CvTriggerEntry* pEntry, const picojson::value& v)
{
	if (v.is<std::string>())
	{
		const std::string szToken = v.get<std::string>();
		if (triggersIsOnToken(szToken))
		{
			pEntry->happening = szToken;
			return;
		}
		pEntry->condition = cascadeParseCondition(v);   // a bare §3 predicate string
		return;
	}
	if (v.is<picojson::object>())
	{
		const picojson::object& o = v.get<picojson::object>();
		if (o.size() == 1 && triggersIsOnToken(o.begin()->first) && o.begin()->second.is<double>())
		{
			pEntry->happening = o.begin()->first;
			const int iInterval = (int)o.begin()->second.get<double>();
			pEntry->happeningInterval = (iInterval > 1) ? iInterval : 1;
			return;
		}
		pEntry->condition = cascadeParseCondition(v);   // a §3 state-condition tree (atoms/predicates/combinators)
	}
}

// `chance` -- the odds, always on the trigger: a bare number, or {value?, per?} (the authored per-only form
// carries no value). The per parses through the ONE §3.7 parser and its fields copy onto the entry.
static void triggersParseChance(CvTriggerEntry* pEntry, const picojson::value& v)
{
	if (v.is<double>())
	{
		pEntry->chanceValue = jsonX100(v.get<double>());
		return;
	}
	if (!v.is<picojson::object>())
	{
		return;
	}
	const picojson::object& o = v.get<picojson::object>();
	picojson::object::const_iterator valueIt = o.find("value");
	if (valueIt != o.end() && valueIt->second.is<double>())
	{
		pEntry->chanceValue = jsonX100(valueIt->second.get<double>());
	}
	picojson::object::const_iterator perIt = o.find("per");
	if (perIt != o.end())
	{
		CvModEntry perEntry;
		jsonParsePer(&perEntry, perIt->second);
		pEntry->chancePerTypeId = perEntry.perTypeId;
		if (perEntry.perTypeId < 0)
		{
			pEntry->chancePerToken = perEntry.perType;   // a catch-all token survives (carry-only)
		}
		pEntry->chancePerEach = perEntry.perEach;
		pEntry->chancePerScope = perEntry.perScope;
		pEntry->chancePerAnyOf = perEntry.perAnyOf;
	}
}

// `text` / `announcement` -- one TXT key, or a list of entries, each a key or {value: <key>, enabled?, disabled?}
// (triggers.md: one of the entries whose condition holds is shown).
static void triggersParseTexts(std::vector<CvTriggerText*>& texts, const picojson::value& v, const char* szWhere)
{
	if (v.is<std::string>())
	{
		texts.push_back(new CvTriggerText(v.get<std::string>()));
		return;
	}
	if (!v.is<picojson::array>())
	{
		jsonNoteUnconsumed(szWhere, "textNotAStringOrList");   // never silent
		return;
	}
	const picojson::array& entries = v.get<picojson::array>();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		if (entries[i].is<std::string>())
		{
			texts.push_back(new CvTriggerText(entries[i].get<std::string>()));
			continue;
		}
		if (!entries[i].is<picojson::object>())
		{
			jsonNoteUnconsumed(szWhere, "textEntryNotAStringOrObject");
			continue;
		}
		const picojson::object& entryObj = entries[i].get<picojson::object>();
		picojson::object::const_iterator valueIt = entryObj.find("value");
		if (valueIt == entryObj.end() || !valueIt->second.is<std::string>())
		{
			jsonNoteUnconsumed(szWhere, "textEntryWithoutValue");
			continue;
		}
		CvTriggerText* pText = new CvTriggerText(valueIt->second.get<std::string>());
		for (picojson::object::const_iterator it = entryObj.begin(); it != entryObj.end(); ++it)
		{
			if (it->first == "enabled")
			{
				pText->enabled = cascadeParseCondition(it->second);
			}
			else if (it->first == "disabled")
			{
				pText->disabled = cascadeParseCondition(it->second);
			}
			else if (it->first != "value")
			{
				jsonNoteUnconsumed(szWhere, it->first);
			}
		}
		texts.push_back(pText);
	}
}

// ONE entry of `promote.promotions`, in either authored form: a bare "PROMOTION_X", or the §3.9 conditioned entry
// {"promotion": "PROMOTION_X", "enabled": <condition>} whose gate says WHICH UNITS the source can deal with.
// Reading only the bare form is not a narrower feature -- it drops the conditioned entry whole, so a targeted
// promotion reaches NOBODY (the sibling failure CvGrants' list already had to fix).
static void triggersParsePromotion(CvTriggerAction* pAction, const picojson::value& v)
{
	std::string szPromotion;
	const picojson::value* pEnabled = NULL;
	if (v.is<std::string>())
	{
		szPromotion = v.get<std::string>();
	}
	else if (v.is<picojson::object>())
	{
		const picojson::object& entryObj = v.get<picojson::object>();
		for (picojson::object::const_iterator entryIt = entryObj.begin(); entryIt != entryObj.end(); ++entryIt)
		{
			if (entryIt->first == "promotion" && entryIt->second.is<std::string>())
			{
				szPromotion = entryIt->second.get<std::string>();
			}
			else if (entryIt->first == "enabled")
			{
				pEnabled = &entryIt->second;
			}
			else
			{
				// A key this form does not model yet -- `disabled`, a `scope`, a qualifier. It must announce:
				// applying the entry while ignoring a gate it carries is the silent-wrong-grant this whole
				// parse exists to prevent.
				jsonNoteUnconsumed("triggers.action.promote", entryIt->first);
			}
		}
	}
	else
	{
		jsonNoteUnconsumed("triggers.action.promote", "promotionNotAStringOrObject");   // never silent
		return;
	}

	const int iPromotion = szPromotion.empty() ? -1 : jsonResolveId(szPromotion);
	if (iPromotion < 0)
	{
		// An authored promotion that names nothing, or resolves to nothing -- the entry keeps parsing, but this
		// promotion is GONE, so it has to announce rather than vanish into a shorter list.
		jsonNoteUnconsumed("triggers.action.promote", szPromotion.empty() ? "promotionMissing" : szPromotion);
		return;
	}
	CvTriggerPromotion* pPromotion = new CvTriggerPromotion(iPromotion);
	if (pEnabled != NULL)
	{
		pPromotion->enabled = cascadeParseCondition(*pEnabled);
	}
	pAction->promotePromotions.push_back(pPromotion);
}

// ONE `fires` entry: "EVENT_X", or {value: "EVENT_X" | category: <category>, delay?, chance?} (triggers.md).
// A `fires` category (triggers.md): one name, or `{ "all": [...] }` / `{ "any": [...] }` of names.
static bool triggersParseFireCategory(const picojson::value& v, CvTriggerFire& kFire)
{
	if (v.is<std::string>())
	{
		kFire.categoryAll.push_back(v.get<std::string>());
		return true;
	}
	if (!v.is<picojson::object>())
	{
		return false;
	}
	const picojson::object& o = v.get<picojson::object>();
	for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
	{
		std::vector<std::string>* pNames = (it->first == "all") ? &kFire.categoryAll : (it->first == "any") ? &kFire.categoryAny : NULL;
		if (pNames == NULL || !it->second.is<picojson::array>())
		{
			return false;
		}
		const picojson::array& names = it->second.get<picojson::array>();
		for (size_t i = 0; i < names.size(); ++i)
		{
			if (!names[i].is<std::string>())
			{
				return false;
			}
			pNames->push_back(names[i].get<std::string>());
		}
	}
	return !kFire.categoryAll.empty() || !kFire.categoryAny.empty();
}

static void triggersParseFire(CvTriggerAction* pAction, const picojson::value& v)
{
	std::string szEvent;
	int iDelay = 0;
	int iChance = 0;
	CvTriggerFire kFire;
	bool bCategory = false;
	if (v.is<std::string>())
	{
		szEvent = v.get<std::string>();
	}
	else if (v.is<picojson::object>())
	{
		const picojson::object& entryObj = v.get<picojson::object>();
		for (picojson::object::const_iterator it = entryObj.begin(); it != entryObj.end(); ++it)
		{
			if (it->first == "value" && it->second.is<std::string>())
			{
				szEvent = it->second.get<std::string>();
			}
			else if (it->first == "delay" && it->second.is<double>())
			{
				iDelay = (int)it->second.get<double>();
			}
			else if (it->first == "chance" && it->second.is<double>())
			{
				iChance = jsonX100(it->second.get<double>());
			}
			else if (it->first == "category")
			{
				bCategory = triggersParseFireCategory(it->second, kFire);
				if (!bCategory)
				{
					jsonNoteUnconsumed("triggers.action.fires", "category");
				}
			}
			else
			{
				jsonNoteUnconsumed("triggers.action.fires", it->first);
			}
		}
	}
	const int iEvent = szEvent.empty() ? -1 : jsonResolveId(szEvent);
	if (iEvent < 0 && !bCategory)
	{
		jsonNoteUnconsumed("triggers.action.fires", szEvent.empty() ? "eventMissing" : szEvent);
		return;
	}
	kFire.eventId = iEvent;
	kFire.delay = iDelay;
	kFire.chance = iChance;
	pAction->fires.push_back(kFire);
}

// One placed thing: an id, or `{ "<idKey>": id, "enabled": {...} }`. A `places` id names its own kind; a
// `terraform` entry is a terrain. False when the entry was dropped (reported).
static bool triggersParsePlace(std::vector<CvTriggerPlace*>& out, const picojson::value& v, const char* szVerb,
	const char* szIdKey, bool bTerrain)
{
	const picojson::value* pId = &v;
	const picojson::value* pEnabled = NULL;
	if (v.is<picojson::object>())
	{
		const picojson::object& o = v.get<picojson::object>();
		pId = NULL;
		for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
		{
			if (it->first == szIdKey)          pId = &it->second;
			else if (it->first == "enabled")   pEnabled = &it->second;
			else                               jsonNoteUnconsumed(szVerb, it->first);
		}
	}
	if (pId == NULL || !pId->is<std::string>())
	{
		jsonNoteUnconsumed(szVerb, "entryNotAnId");
		return false;
	}
	const std::string& szId = pId->get<std::string>();
	CvTriggerPlaceKind eKind;
	if (bTerrain)                                       eKind = TRIGGER_PLACE_TERRAIN;
	else if (szId.compare(0, 6, "BONUS_") == 0)         eKind = TRIGGER_PLACE_BONUS;
	else if (szId.compare(0, 8, "FEATURE_") == 0)       eKind = TRIGGER_PLACE_FEATURE;
	else if (szId.compare(0, 12, "IMPROVEMENT_") == 0)  eKind = TRIGGER_PLACE_IMPROVEMENT;
	else
	{
		jsonNoteUnconsumed(szVerb, szId);
		return false;
	}
	const int iId = jsonResolveId(szId);
	if (iId < 0)
	{
		return false;
	}
	CvTriggerPlace* pPlace = new CvTriggerPlace(eKind, iId);
	if (pEnabled != NULL)
	{
		pPlace->enabled = cascadeParseCondition(*pEnabled);
	}
	out.push_back(pPlace);
	return true;
}

// One entry or a list of them. Answers how many were dropped.
static int triggersParsePlaces(std::vector<CvTriggerPlace*>& out, const picojson::value& v, const char* szVerb,
	const char* szIdKey, bool bTerrain)
{
	if (!v.is<picojson::array>())
	{
		return triggersParsePlace(out, v, szVerb, szIdKey, bTerrain) ? 0 : 1;
	}
	int iDropped = 0;
	const picojson::array& list = v.get<picojson::array>();
	for (size_t i = 0; i < list.size(); ++i)
	{
		if (!triggersParsePlace(out, list[i], szVerb, szIdKey, bTerrain))
		{
			++iDropped;
		}
	}
	return iDropped;
}

// One `destroy` entry other than "self" (json §5): `{ <kind>: ID | "random", enabled?, min?, max? }`, an entry naming
// two kinds being one entry for each, or the plural `{ "empire": { "units": { "enabled": <which> } } }`. Answers how
// many of its parts were dropped, each reported.
static int triggersParseDestroy(CvTriggerAction* pAction, const picojson::value& v)
{
	static const char* const szVerb = "triggers.action.destroy";
	if (!v.is<picojson::object>())
	{
		jsonNoteUnconsumed(szVerb, "entryNotAnObject");
		return 1;
	}
	const picojson::object& o = v.get<picojson::object>();
	picojson::object::const_iterator empireIt = o.find("empire");
	if (empireIt != o.end())
	{
		const picojson::value* pWhich = NULL;
		if (empireIt->second.is<picojson::object>())
		{
			const picojson::object& empire = empireIt->second.get<picojson::object>();
			picojson::object::const_iterator unitsIt = empire.find("units");
			if (unitsIt != empire.end() && unitsIt->second.is<picojson::object>())
			{
				picojson::object::const_iterator whichIt = unitsIt->second.get<picojson::object>().find("enabled");
				if (whichIt != unitsIt->second.get<picojson::object>().end())
				{
					pWhich = &whichIt->second;
				}
			}
		}
		if (pWhich == NULL)
		{
			jsonNoteUnconsumed(szVerb, "empireNotUnits");
			return 1;
		}
		CvTriggerDestroy* pDestroy = new CvTriggerDestroy(TRIGGER_DESTROY_UNITS, -1);
		pDestroy->enabled = cascadeParseCondition(*pWhich);
		pAction->destroys.push_back(pDestroy);
		return 0;
	}
	struct DestroyKey
	{
		const char* szKey;
		CvTriggerDestroyKind eKind;
	};
	static const DestroyKey akKeys[] =
	{
		{ "building",    TRIGGER_DESTROY_BUILDING },
		{ "improvement", TRIGGER_DESTROY_IMPROVEMENT },
		{ "bonus",       TRIGGER_DESTROY_BONUS },
		{ "feature",     TRIGGER_DESTROY_FEATURE },
		{ "route",       TRIGGER_DESTROY_ROUTE },
	};
	int iDropped = 0;
	int iKinds = 0;
	for (int iKey = 0; iKey < (int)(sizeof(akKeys) / sizeof(akKeys[0])); ++iKey)
	{
		picojson::object::const_iterator kindIt = o.find(akKeys[iKey].szKey);
		if (kindIt == o.end())
		{
			continue;
		}
		++iKinds;
		if (!kindIt->second.is<std::string>())
		{
			jsonNoteUnconsumed(szVerb, "idNotAString");
			++iDropped;
			continue;
		}
		const std::string& szId = kindIt->second.get<std::string>();
		const int iId = (szId == "random") ? -1 : jsonResolveId(szId);
		if (szId != "random" && iId < 0)
		{
			++iDropped;   // jsonResolveId reported the unresolved id
			continue;
		}
		CvTriggerDestroy* pDestroy = new CvTriggerDestroy(akKeys[iKey].eKind, iId);
		picojson::object::const_iterator enabledIt = o.find("enabled");
		if (enabledIt != o.end())
		{
			pDestroy->enabled = cascadeParseCondition(enabledIt->second);
		}
		picojson::object::const_iterator minIt = o.find("min");
		picojson::object::const_iterator maxIt = o.find("max");
		if (minIt != o.end() && minIt->second.is<double>())
		{
			pDestroy->min = (int)minIt->second.get<double>();
		}
		if (maxIt != o.end() && maxIt->second.is<double>())
		{
			pDestroy->max = (int)maxIt->second.get<double>();
		}
		if (pDestroy->max < pDestroy->min)
		{
			pDestroy->max = pDestroy->min;
		}
		pAction->destroys.push_back(pDestroy);
	}
	for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
	{
		bool bKnown = (it->first == "enabled" || it->first == "min" || it->first == "max");
		for (int iKey = 0; !bKnown && iKey < (int)(sizeof(akKeys) / sizeof(akKeys[0])); ++iKey)
		{
			bKnown = (it->first == akKeys[iKey].szKey);
		}
		if (!bKnown)
		{
			jsonNoteUnconsumed(szVerb, it->first);
			++iDropped;
		}
	}
	if (iKinds == 0)
	{
		jsonNoteUnconsumed(szVerb, "entryNamesNoKind");
		++iDropped;
	}
	return iDropped;
}

// A family's value the action leaves where it lands (json §5): a deposit at its §6 address, compiled by the ONE §6
// parse a grant's amounts also go through.
static void triggersParseDeposit(CvTriggerAction* pAction, const std::string& szFamily, const picojson::object& scopes)
{
	if (scopes.empty())
	{
		return;
	}
	if (pAction->deposits == NULL)
	{
		pAction->deposits = new CvModifiers();
	}
	picojson::object channels;
	channels[szFamily] = picojson::value(scopes);
	pAction->deposits->parseChannels(channels);
}

// A leaf of a timed node with the node's own `enabled` / `disabled` folded in (§3.9: a qualifier on the node is
// shorthand for its entries').
static picojson::value triggersQualifiedLeaf(const picojson::value& value, const picojson::object& node)
{
	picojson::object::const_iterator enabledIt = node.find("enabled");
	picojson::object::const_iterator disabledIt = node.find("disabled");
	if (enabledIt == node.end() && disabledIt == node.end())
	{
		return value;
	}
	picojson::object entry;
	if (value.is<picojson::object>())
	{
		entry = value.get<picojson::object>();
	}
	else
	{
		entry["value"] = value;
	}
	if (enabledIt != node.end() && entry.count("enabled") == 0)
	{
		entry["enabled"] = enabledIt->second;
	}
	if (disabledIt != node.end() && entry.count("disabled") == 0)
	{
		entry["disabled"] = disabledIt->second;
	}
	return picojson::value(entry);
}

// The node a timed family's scope reaches (json §8): its `duration` is the turns, an ordinary §3.9 entry, and for a
// family whose status has a size, the `flat` beside it is that size -- always authored, so a sized family without
// one is reported. Any other key beside them is reported and counted unread.
static void triggersParseDurationNode(CvTriggerAction* pAction, CvTriggerTimer eTimer, bool bSized, bool bEveryCity,
	CvCascScope eScope, const picojson::value& node, const std::string& szPath)
{
	if (!node.is<picojson::object>())
	{
		jsonNoteUnconsumed(szPath, "nodeNotAnObject");
		++pAction->unreadVerbs;
		return;
	}
	const picojson::object& o = node.get<picojson::object>();
	picojson::object::const_iterator durationIt = o.find("duration");
	if (durationIt == o.end())
	{
		jsonNoteUnconsumed(szPath, "noDuration");
		++pAction->unreadVerbs;
		return;
	}
	picojson::object::const_iterator flatIt = o.find("flat");
	if (bSized && flatIt == o.end())
	{
		jsonNoteUnconsumed(szPath, "noSize");
		++pAction->unreadVerbs;
		return;
	}
	const picojson::value leaf = triggersQualifiedLeaf(durationIt->second, o);
	std::vector<CvModEntry*> entries;
	jsonParseEntryLeaf(leaf, CASC_UNIT_FLAT, eScope, entries);
	for (size_t i = 0; i < entries.size(); ++i)
	{
		CvModEntry* pSize = NULL;
		if (bSized)
		{
			std::vector<CvModEntry*> sizes;
			jsonParseEntryLeaf(triggersQualifiedLeaf(flatIt->second, o), CASC_UNIT_FLAT, eScope, sizes);
			for (size_t iSize = 0; iSize < sizes.size(); ++iSize)
			{
				if (pSize == NULL)
				{
					pSize = sizes[iSize];
				}
				else
				{
					delete sizes[iSize];
				}
			}
			if (sizes.size() != 1)
			{
				jsonNoteUnconsumed(szPath, "sizeNotOneEntry");
				++pAction->unreadVerbs;
			}
		}
		pAction->durations.push_back(new CvTriggerDuration(eTimer, bEveryCity, entries[i], pSize));
	}
	for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
	{
		if (it->first != "duration" && it->first != "enabled" && it->first != "disabled" && !(bSized && it->first == "flat"))
		{
			jsonNoteUnconsumed(szPath, it->first);
			++pAction->unreadVerbs;
		}
	}
}

// One `spawns` entry. A key the action does not hold yet drops the whole spawn, reported, rather than spawning
// something other than what was authored; that counts as an unread verb.
static void triggersParseSpawn(CvTriggerAction* pAction, const picojson::value& v)
{
	if (!v.is<picojson::object>())
	{
		jsonNoteUnconsumed("triggers.action.spawns", "entryNotAnObject");
		++pAction->unreadVerbs;
		return;
	}
	CvTriggerSpawn* pSpawn = new CvTriggerSpawn();
	const picojson::object* pEntry = &v.get<picojson::object>();
	// the plural address `{ "world": { "empires": { …, "enabled": … } } }`, as `attitude` takes it
	picojson::object::const_iterator worldIt = pEntry->find("world");
	if (worldIt != pEntry->end())
	{
		const picojson::value* pEmpires = (worldIt->second.is<picojson::object>()
			&& worldIt->second.get<picojson::object>().count("empires") != 0)
			? &worldIt->second.get<picojson::object>().find("empires")->second : NULL;
		if (pEntry->size() != 1 || pEmpires == NULL || !pEmpires->is<picojson::object>())
		{
			jsonNoteUnconsumed("triggers.action.spawns", "worldNotEmpires");
			delete pSpawn;
			++pAction->unreadVerbs;
			return;
		}
		pEntry = &pEmpires->get<picojson::object>();
		pSpawn->plural = true;
	}
	const picojson::object& o = *pEntry;
	for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
	{
		if (it->first == "enabled" && pSpawn->plural)
		{
			delete pSpawn->enabled;
			pSpawn->enabled = cascadeParseCondition(it->second);
		}
		else if (it->first == "count")
		{
			jsonParseEntryLeaf(it->second, CASC_UNIT_FLAT, CASC_SCOPE_EMPIRE, pSpawn->count);
		}
		else if (it->first == "promotions" && it->second.is<picojson::array>())
		{
			const picojson::array& promotions = it->second.get<picojson::array>();
			for (size_t i = 0; i < promotions.size(); ++i)
			{
				const int iPromotion = promotions[i].is<std::string>() ? jsonResolveId(promotions[i].get<std::string>()) : -1;
				if (iPromotion >= 0)
				{
					pSpawn->promotions.push_back(iPromotion);
				}
				else
				{
					jsonNoteUnconsumed("triggers.action.spawns.promotions", "unresolved");
				}
			}
		}
		else if (it->first == "unit" && it->second.is<std::string>())
		{
			pSpawn->unit = jsonResolveId(it->second.get<std::string>());
		}
		else if (it->first == "unitAI" && it->second.is<std::string>())
		{
			pSpawn->unitAI = jsonResolveId(it->second.get<std::string>());
		}
		else if (it->first == "toCity")
		{
			delete pSpawn->toCity;
			// a bare true is the empty AND group, which holds by construction
			pSpawn->toCity = it->second.is<bool>() ? (it->second.get<bool>() ? new CvCondition() : NULL)
			                                       : cascadeParseCondition(it->second);
		}
		else if (it->first == "toCapital" && it->second.is<bool>())
		{
			pSpawn->toCapital = it->second.get<bool>();
		}
		else if (it->first == "anywhere")
		{
			delete pSpawn->anywhere;
			pSpawn->anywhere = cascadeParseCondition(it->second);
		}
		else
		{
			jsonNoteUnconsumed("triggers.action.spawns", it->first);
			delete pSpawn;
			++pAction->unreadVerbs;
			return;
		}
	}
	if (pSpawn->unit < 0)
	{
		delete pSpawn;
		++pAction->unreadVerbs;
		return;
	}
	pAction->spawns.push_back(pSpawn);
}

static bool triggersParseVerb(CvTriggerAction* pAction, const std::string& szKey, const picojson::value& val);
static CvTriggerEntry* triggersParseEntry(const picojson::value& v);

// The kinds of fact a condition reads (CvQuestFact): a building, unit or tech count is answered by that count's
// fact; anything else is OTHER.
static int triggersFactsRead(const CvCondition* pCondition)
{
	if (pCondition == NULL)
	{
		return 0;
	}
	int iFacts = 0;
	if (pCondition->kind == CASC_COND_PRESENCE)
	{
		const std::string& szType = pCondition->type;
		if (szType.compare(0, 9, "BUILDING_") == 0 || szType.compare(0, 14, "BUILDINGGROUP_") == 0)
		{
			iFacts |= QUEST_FACT_BUILDINGS;
		}
		else if (szType.compare(0, 5, "UNIT_") == 0 || szType.compare(0, 4, "TAG_") == 0 || szType.compare(0, 11, "UNITCOMBAT_") == 0)
		{
			iFacts |= QUEST_FACT_UNITS;
		}
		else if (szType.compare(0, 5, "TECH_") == 0)
		{
			iFacts |= QUEST_FACT_TECHS;
		}
		else
		{
			iFacts |= QUEST_FACT_OTHER;
		}
	}
	else if (pCondition->kind == CASC_COND_PREDICATE)
	{
		iFacts |= QUEST_FACT_OTHER;
	}
	for (size_t i = 0; i < pCondition->all.size(); ++i)    iFacts |= triggersFactsRead(pCondition->all[i]);
	for (size_t i = 0; i < pCondition->anyOf.size(); ++i)  iFacts |= triggersFactsRead(pCondition->anyOf[i]);
	for (size_t i = 0; i < pCondition->noneOf.size(); ++i) iFacts |= triggersFactsRead(pCondition->noneOf[i]);
	iFacts |= triggersFactsRead(pCondition->enabled);
	iFacts |= triggersFactsRead(pCondition->disabled);
	return iFacts;
}

static int triggersEntryFactsRead(const CvTriggerEntry* pEntry)
{
	if (pEntry == NULL)
	{
		return 0;
	}
	return triggersFactsRead(pEntry->condition) | triggersFactsRead(pEntry->enabled) | triggersFactsRead(pEntry->disabled);
}

// `quest` (triggers.md): its `triggers`, `success` and `fail` are ordinary entries. A quest's entries are reached only
// by a unit entering one of the empire's cities, so an entry with any other happening is reported, never kept silent.
static void triggersParseQuest(CvTriggerAction* pAction, const picojson::value& v)
{
	if (!v.is<picojson::object>())
	{
		jsonNoteUnconsumed("triggers.action.quest", "questNotAnObject");
		++pAction->unreadVerbs;
		return;
	}
	CvTriggerQuest* pQuest = new CvTriggerQuest();
	const picojson::object& o = v.get<picojson::object>();
	for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
	{
		if (it->first == "triggers" && it->second.is<picojson::array>())
		{
			const picojson::array& entries = it->second.get<picojson::array>();
			for (size_t i = 0; i < entries.size(); ++i)
			{
				CvTriggerEntry* pEntry = triggersParseEntry(entries[i]);
				if (pEntry == NULL)
				{
					continue;
				}
				if (pEntry->happening != TRIGGER_UNIT_ENTERED_CITY)
				{
					jsonNoteUnconsumed("triggers.action.quest.triggers", pEntry->happening.empty() ? "stateOnly" : pEntry->happening);
				}
				pQuest->triggers.push_back(pEntry);
			}
		}
		else if (it->first == "success")
		{
			pQuest->success = triggersParseEntry(it->second);
		}
		else if (it->first == "fail")
		{
			pQuest->fail = triggersParseEntry(it->second);
		}
		else
		{
			jsonNoteUnconsumed("triggers.action.quest", it->first);
		}
	}
	pQuest->bearsOn = triggersEntryFactsRead(pQuest->success) | triggersEntryFactsRead(pQuest->fail);
	delete pAction->quest;
	pAction->quest = pQuest;
}

// ONE verb key of an action (json.md §5, the open registry). Answers false for a key no verb owns, so the
// caller -- an entry's `action`, one of its `choices`, a unit's outcome -- reports it; the action counts it unread.
bool triggersParseActionKey(CvTriggerAction* pAction, const std::string& szKey, const picojson::value& val)
{
	if (triggersParseVerb(pAction, szKey, val))
	{
		return true;
	}
	++pAction->unreadVerbs;
	return false;
}

static bool triggersParseVerb(CvTriggerAction* pAction, const std::string& szKey, const picojson::value& val)
{
	if (szKey == "quest")
	{
		triggersParseQuest(pAction, val);
		return true;
	}
	if (szKey == "places")
	{
		// `{ "any": [...] }` places one of them, the engine's choice
		const bool bAny = val.is<picojson::object>() && val.get<picojson::object>().count("any") != 0;
		pAction->unreadVerbs += triggersParsePlaces(pAction->places,
			bAny ? val.get<picojson::object>().find("any")->second : val, "triggers.action.places", "value", false);
		pAction->placesAny = bAny;
		return true;
	}
	if (szKey == "spawns")
	{
		if (val.is<picojson::array>())
		{
			const picojson::array& list = val.get<picojson::array>();
			for (size_t i = 0; i < list.size(); ++i)
			{
				triggersParseSpawn(pAction, list[i]);
			}
		}
		else
		{
			triggersParseSpawn(pAction, val);
		}
		return true;
	}
	if (szKey == "terraform")
	{
		pAction->unreadVerbs += triggersParsePlaces(pAction->terraforms, val, "triggers.action.terraform", "terrain", true);
		return true;
	}
	if (szKey == "found" && val.is<bool>())
	{
		pAction->found = val.get<bool>();
		return true;
	}
	if (szKey == "consumes" && val.is<bool>())
	{
		pAction->consumes = val.get<bool>();
		return true;
	}
	// `spread` (json §5): `{ <religion | corporation | RELIGION_X | CORPORATION_X>: <strength> }` into the city in
	// context, or `{ <kind>: { <empire | world>: { "cities": { "value": <strength>, "max": N, "orderedBy"?,
	// "enabled"? } } } }` into several.
	// `religion` / `corporation` name the one in context; a keyed id names one.
	if (szKey == "spread" && val.is<picojson::object>())
	{
		const picojson::object& kinds = val.get<picojson::object>();
		for (picojson::object::const_iterator kindIt = kinds.begin(); kindIt != kinds.end(); ++kindIt)
		{
			CvTriggerSpread kSpread;
			kSpread.corporation = (kindIt->first == "corporation" || kindIt->first.compare(0, 12, "CORPORATION_") == 0);
			kSpread.id = (kindIt->first == "religion" || kindIt->first == "corporation") ? -1 : jsonResolveId(kindIt->first);
			kSpread.strength = 100;
			kSpread.plural = false;
			kSpread.world = false;
			kSpread.maxCities = 0;
			kSpread.maxEntry = NULL;
			kSpread.orderedBySeg = -1;
			kSpread.orderedDescending = false;
			kSpread.enabled = NULL;
			if (kSpread.id < 0 && kindIt->first != "religion" && kindIt->first != "corporation")
			{
				++pAction->unreadVerbs;   // jsonResolveId reported the unresolved id
				continue;
			}
			bool bRead = true;
			if (kindIt->second.is<double>())
			{
				kSpread.strength = (int)kindIt->second.get<double>();
			}
			else if (kindIt->second.is<picojson::object>())
			{
				const picojson::object& scopes = kindIt->second.get<picojson::object>();
				picojson::object::const_iterator scopeIt = scopes.begin();
				const picojson::object* pCities = NULL;
				if (scopes.size() == 1 && (scopeIt->first == "empire" || scopeIt->first == "world")
				&& scopeIt->second.is<picojson::object>() && scopeIt->second.get<picojson::object>().count("cities") != 0
				&& scopeIt->second.get<picojson::object>().find("cities")->second.is<picojson::object>())
				{
					pCities = &scopeIt->second.get<picojson::object>().find("cities")->second.get<picojson::object>();
					kSpread.world = (scopeIt->first == "world");
					kSpread.plural = true;
				}
				if (pCities == NULL)
				{
					jsonNoteUnconsumed("triggers.action.spread", "notACityTarget");
					bRead = false;
				}
				else
				{
					for (picojson::object::const_iterator leafIt = pCities->begin(); leafIt != pCities->end(); ++leafIt)
					{
						if (leafIt->first == "value" && leafIt->second.is<double>())
						{
							kSpread.strength = (int)leafIt->second.get<double>();
						}
						else if (leafIt->first == "max" && leafIt->second.is<double>())
						{
							kSpread.maxCities = (int)leafIt->second.get<double>();
						}
						else if (leafIt->first == "max")
						{
							// a token or an entry (json §3.1): `"DEFAULT_PLAYER_COUNT"` is one city per player
							delete kSpread.maxEntry;
							kSpread.maxEntry = jsonParseCountBound(leafIt->second, CASC_SCOPE_EMPIRE, "triggers.action.spread.cities", "max");
							bRead = bRead && kSpread.maxEntry != NULL;
						}
						else if ((leafIt->first == "orderedBy" || leafIt->first == "orderedByDescending")
						&& leafIt->second.is<std::string>()
						&& CvRankedSelection::hasMetric(modSegmentIntern(leafIt->second.get<std::string>())))
						{
							kSpread.orderedBySeg = modSegmentIntern(leafIt->second.get<std::string>());
							kSpread.orderedDescending = (leafIt->first == "orderedByDescending");
						}
						else if (leafIt->first == "enabled")
						{
							delete kSpread.enabled;
							kSpread.enabled = cascadeParseCondition(leafIt->second);
							bRead = bRead && kSpread.enabled != NULL;
						}
						else
						{
							jsonNoteUnconsumed("triggers.action.spread.cities", leafIt->first);
							bRead = false;
						}
					}
				}
			}
			else
			{
				jsonNoteUnconsumed("triggers.action.spread", kindIt->first);
				bRead = false;
			}
			if (bRead)
			{
				pAction->spreads.push_back(kSpread);
			}
			else
			{
				delete kSpread.maxEntry;
				delete kSpread.enabled;
				++pAction->unreadVerbs;
			}
		}
		return true;
	}
	// `attitude` (json §5): `{ "value", "duration", "reason"?, "mutual"? }`, or that entry under the plural
	// `{ "world": { "empires": { …, "enabled": <which> } } }`
	if (szKey == "attitude" && val.is<picojson::object>())
	{
		const picojson::object* pEntry = &val.get<picojson::object>();
		CvTriggerAttitude* pAttitude = new CvTriggerAttitude();
		picojson::object::const_iterator worldIt = pEntry->find("world");
		if (worldIt != pEntry->end())
		{
			const picojson::value* pEmpires = (worldIt->second.is<picojson::object>()
				&& worldIt->second.get<picojson::object>().count("empires") != 0)
				? &worldIt->second.get<picojson::object>().find("empires")->second : NULL;
			if (pEmpires == NULL || !pEmpires->is<picojson::object>())
			{
				jsonNoteUnconsumed("triggers.action.attitude", "worldNotEmpires");
				++pAction->unreadVerbs;
				delete pAttitude;
				return true;
			}
			pEntry = &pEmpires->get<picojson::object>();
			pAttitude->plural = true;
		}
		for (picojson::object::const_iterator it = pEntry->begin(); it != pEntry->end(); ++it)
		{
			if (it->first == "value" && it->second.is<double>())          pAttitude->value = (int)it->second.get<double>();
			else if (it->first == "duration" && it->second.is<double>())  pAttitude->duration = (int)it->second.get<double>();
			else if (it->first == "reason" && it->second.is<std::string>()) pAttitude->reasonKey = it->second.get<std::string>();
			else if (it->first == "mutual" && it->second.is<bool>())      pAttitude->mutual = it->second.get<bool>();
			else if (it->first == "enabled" && pAttitude->plural)
			{
				delete pAttitude->enabled;
				pAttitude->enabled = cascadeParseCondition(it->second);
			}
			else
			{
				jsonNoteUnconsumed("triggers.action.attitude", it->first);
				++pAction->unreadVerbs;
			}
		}
		pAction->attitudes.push_back(pAttitude);
		return true;
	}
	// `discover` (as a great person authors it): `{ "base": N, "multiplier": M }`
	if (szKey == "discover" && val.is<picojson::object>())
	{
		const picojson::object& o = val.get<picojson::object>();
		for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
		{
			if (it->first == "base" && it->second.is<double>())
			{
				pAction->discoverBase = (int)it->second.get<double>();
			}
			else if (it->first == "multiplier" && it->second.is<double>())
			{
				pAction->discoverMultiplier = (int)it->second.get<double>();
			}
			else
			{
				jsonNoteUnconsumed("triggers.action.discover", it->first);
				++pAction->unreadVerbs;
			}
		}
		pAction->discover = true;
		return true;
	}
	// `purge` (json §5): "religion" or "corporation" -- every one but the state religion, or every corporation -- or
	// the RELIGION_ / CORPORATION_ id of one
	if (szKey == "purge" && val.is<std::string>())
	{
		const std::string& szWhat = val.get<std::string>();
		pAction->purgeCorporation = (szWhat == "corporation" || szWhat.compare(0, 12, "CORPORATION_") == 0);
		pAction->purgeId = (szWhat == "religion" || szWhat == "corporation") ? -1 : jsonResolveId(szWhat);
		if (szWhat != "religion" && szWhat != "corporation" && pAction->purgeId < 0)
		{
			++pAction->unreadVerbs;   // jsonResolveId reported the unresolved id
			return true;
		}
		pAction->purge = true;
		return true;
	}
	if (szKey == "war" && val.is<bool>())
	{
		pAction->war = val.get<bool>();
		return true;
	}
	if (szKey == "forcePeace" && val.is<bool>())
	{
		pAction->forcePeace = val.get<bool>();
		return true;
	}
	// `policies` (json §9): `{ "noNukes": true }` sets the policy on every empire
	if (szKey == "policies" && val.is<picojson::object>())
	{
		const picojson::object& keys = val.get<picojson::object>();
		for (picojson::object::const_iterator keyIt = keys.begin(); keyIt != keys.end(); ++keyIt)
		{
			if (keyIt->second.is<bool>() && keyIt->second.get<bool>())
			{
				pAction->policies.push_back(keyIt->first);
			}
			else
			{
				jsonNoteUnconsumed("triggers.action.policies", keyIt->first.c_str());
				++pAction->unreadVerbs;
			}
		}
		return true;
	}
	if (szKey == "revolution" && val.is<double>())
	{
		pAction->reduceOccupation = (int)val.get<double>();
		return true;
	}
	// A timed family (json §8): `<family>: { <scope>: { "duration": N } }` is one shape whatever the family, and the
	// family names the engine timer it runs. A family is a value, never a verb (triggers.md), so this is the one
	// duration parse over them all, never a branch per family.
	struct TimedFamily
	{
		const char* szFamily;
		CvTriggerTimer eTimer;
		bool bSized;   // the status it lands carries a size, authored as the `flat` beside the duration (json §8)
	};
	static const TimedFamily akTimed[] =
	{
		{ "happiness",      TRIGGER_TIMER_HAPPY,       true },
		{ "hurryAnger",     TRIGGER_TIMER_HURRY_ANGER, false },
		{ "occupationTime", TRIGGER_TIMER_OCCUPATION,  false },
		{ "anarchy",        TRIGGER_TIMER_ANARCHY,     false },
	};
	for (int iTimed = 0; iTimed < (int)(sizeof(akTimed) / sizeof(akTimed[0])); ++iTimed)
	{
		if (szKey != akTimed[iTimed].szFamily)
		{
			continue;
		}
		const std::string szPath = std::string("triggers.action.") + szKey;
		if (!val.is<picojson::object>())
		{
			jsonNoteUnconsumed(szPath, "notAnAddress");
			++pAction->unreadVerbs;
			return true;
		}
		const picojson::object& scopes = val.get<picojson::object>();
		picojson::object depositScopes;
		for (picojson::object::const_iterator scopeIt = scopes.begin(); scopeIt != scopes.end(); ++scopeIt)
		{
			const picojson::value& node = scopeIt->second;
			// the scope's leaf: the node itself, or the empire's `cities`
			const picojson::value* pLeaf = &node;
			if (scopeIt->first == "empire" && node.is<picojson::object>() && node.get<picojson::object>().count("cities") != 0)
			{
				pLeaf = &node.get<picojson::object>().find("cities")->second;
			}
			if (!pLeaf->is<picojson::object>() || pLeaf->get<picojson::object>().count("duration") == 0)
			{
				depositScopes[scopeIt->first] = node;   // no turns: a value the action leaves, not a timer
				continue;
			}
			if (scopeIt->first == "city")
			{
				triggersParseDurationNode(pAction, akTimed[iTimed].eTimer, akTimed[iTimed].bSized, false, CASC_SCOPE_CITY, node,
					szPath + ".city");
			}
			else if (scopeIt->first == "empire" && node.is<picojson::object>() && node.get<picojson::object>().count("cities") != 0)
			{
				triggersParseDurationNode(pAction, akTimed[iTimed].eTimer, akTimed[iTimed].bSized, true, CASC_SCOPE_CITY,
					node.get<picojson::object>().find("cities")->second, szPath + ".empire.cities");
			}
			else if (scopeIt->first == "empire")
			{
				triggersParseDurationNode(pAction, akTimed[iTimed].eTimer, akTimed[iTimed].bSized, false, CASC_SCOPE_EMPIRE, node,
					szPath + ".empire");
			}
			else
			{
				jsonNoteUnconsumed(szPath, scopeIt->first);
				++pAction->unreadVerbs;
			}
		}
		triggersParseDeposit(pAction, szKey, depositScopes);
		return true;
	}
	if (szKey == "promote" && val.is<picojson::object>())
	{
		const picojson::object& promoteObj = val.get<picojson::object>();
		picojson::object::const_iterator promosIt = promoteObj.find("promotions");
		if (promosIt != promoteObj.end() && promosIt->second.is<picojson::array>())
		{
			const picojson::array& promos = promosIt->second.get<picojson::array>();
			for (size_t i = 0; i < promos.size(); ++i)
			{
				triggersParsePromotion(pAction, promos[i]);
			}
		}
		picojson::object::const_iterator unitsIt = promoteObj.find("units");
		if (unitsIt != promoteObj.end() && unitsIt->second.is<std::string>())
		{
			pAction->promoteUnits = unitsIt->second.get<std::string>();
		}
		return true;
	}
	if (szKey == "grant")
	{
		delete pAction->grant;
		pAction->grant = new CvGrants();
		pAction->grant->parse(val);   // the §5 payload vocabulary nested whole
		return true;
	}
	if (szKey == "heal")
	{
		if (val.is<std::string>() && val.get<std::string>() == "full")
		{
			pAction->healFull = true;
		}
		else if (val.is<double>())
		{
			pAction->heal = jsonX100(val.get<double>());
		}
		return true;
	}
	if (szKey == "unitCombat" && val.is<std::string>())
	{
		pAction->healUnitCombatId = jsonResolveId(val.get<std::string>());
		return true;
	}
	// how many the action reaches (json §5): `count` exactly, `min` at least, `max` up to
	if (szKey == "count" && val.is<double>())
	{
		pAction->reachMin = (int)val.get<double>();
		pAction->reachMax = pAction->reachMin;
		return true;
	}
	if (szKey == "min" && val.is<double>())
	{
		pAction->reachMin = (int)val.get<double>();
		return true;
	}
	if (szKey == "max" && val.is<double>())
	{
		pAction->reachMax = (int)val.get<double>();
		return true;
	}
	if (szKey == "destroy")
	{
		if (val.is<std::string>())
		{
			// "self" is the only string subject: the action's subject is the entity the entry is authored on.
			pAction->destroySelf = (val.get<std::string>() == "self");
			if (!pAction->destroySelf)
			{
				jsonNoteUnconsumed("triggers.action.destroy", val.get<std::string>());
				++pAction->unreadVerbs;
			}
		}
		else if (val.is<picojson::array>())
		{
			const picojson::array& list = val.get<picojson::array>();
			for (size_t i = 0; i < list.size(); ++i)
			{
				pAction->unreadVerbs += triggersParseDestroy(pAction, list[i]);
			}
		}
		else
		{
			pAction->unreadVerbs += triggersParseDestroy(pAction, val);
		}
		return true;
	}
	if (szKey == "collateral" && val.is<picojson::object>())
	{
		const picojson::object& o = val.get<picojson::object>();
		for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
		{
			if (it->first == "damage" && it->second.is<double>())        pAction->collateral.damage = (int)it->second.get<double>();
			else if (it->first == "limit" && it->second.is<double>())    pAction->collateral.limit = (int)it->second.get<double>();
			else if (it->first == "maxUnits" && it->second.is<double>()) pAction->collateral.maxUnits = (int)it->second.get<double>();
			else
			{
				jsonNoteUnconsumed("triggers.action.collateral", it->first);
				++pAction->unreadVerbs;
			}
		}
		return true;
	}
	if (szKey == "on" && val.is<std::string>())
	{
		pAction->spatialOn = val.get<std::string>();
		return true;
	}
	if (szKey == "relation" && val.is<std::string>())
	{
		pAction->spatialRelation = val.get<std::string>();
		return true;
	}
	if (szKey == "distance" && val.is<double>())
	{
		pAction->spatialDistance = (int)val.get<double>();
		return true;
	}
	if (szKey == "fires")
	{
		if (val.is<picojson::array>())
		{
			const picojson::array& fires = val.get<picojson::array>();
			for (size_t i = 0; i < fires.size(); ++i)
			{
				triggersParseFire(pAction, fires[i]);
			}
		}
		else
		{
			triggersParseFire(pAction, val);
		}
		return true;
	}
	if (szKey.compare(0, 9, "PROPERTY_") == 0 && val.is<double>())
	{
		pAction->propertyId = jsonResolveId(szKey);
		pAction->propertyAmount = jsonX100(val.get<double>());
		return true;
	}
	// any other family is a value the action leaves where it lands (json §5), never a verb
	if (infoFamilyFromKey(szKey) != MODFAM_NONE && val.is<picojson::object>())
	{
		triggersParseDeposit(pAction, szKey, val.get<picojson::object>());
		return true;
	}
	return false;
}

// ONE of an entry's `choices`: its own text, announcement and precondition beside the verbs of its action.
static void triggersParseChoice(CvTriggerEntry* pEntry, const picojson::value& v)
{
	if (!v.is<picojson::object>())
	{
		jsonNoteUnconsumed("triggers.action.choices", "choiceNotAnObject");   // a malformed choice is DROPPED -- say so
		return;
	}
	CvTriggerChoice* pChoice = new CvTriggerChoice();
	const picojson::object& o = v.get<picojson::object>();
	for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
	{
		if (it->first == "text")
		{
			triggersParseTexts(pChoice->text, it->second, "triggers.action.choices.text");
		}
		else if (it->first == "announcement")
		{
			triggersParseTexts(pChoice->announcement, it->second, "triggers.action.choices.announcement");
		}
		else if (it->first == "enabled")
		{
			pChoice->enabled = cascadeParseCondition(it->second);
		}
		else if (it->first == "disabled")
		{
			pChoice->disabled = cascadeParseCondition(it->second);
		}
		else if (!triggersParseActionKey(&pChoice->action, it->first, it->second))
		{
			jsonNoteUnconsumed("triggers.action.choices", it->first);   // an unknown verb -> the census, never silent
		}
	}
	pEntry->choices.push_back(pChoice);
}

// `action` -- the verb object (an OPEN registry; json.md §5), or the `choices` the player picks one of.
static void triggersParseAction(CvTriggerEntry* pEntry, const picojson::value& v)
{
	if (!v.is<picojson::object>())
	{
		return;
	}
	const picojson::object& o = v.get<picojson::object>();
	for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
	{
		if (it->first == "choices")
		{
			if (!it->second.is<picojson::array>())
			{
				jsonNoteUnconsumed("triggers.action.choices", "choicesNotAList");
				continue;
			}
			const picojson::array& choices = it->second.get<picojson::array>();
			for (size_t i = 0; i < choices.size(); ++i)
			{
				triggersParseChoice(pEntry, choices[i]);
			}
		}
		else if (!triggersParseActionKey(&pEntry->action, it->first, it->second))
		{
			jsonNoteUnconsumed("triggers.action", it->first);   // an unknown verb -> the census, never silent
		}
	}
}

// The place a condition leaf reads: the city, the plot, both, or neither (an empire, team or world fact, a game
// option). A leaf whose place is not known reads both, which is the context every event had before.
static int triggersLeafPlace(const CvCondition& kLeaf)
{
	const int iBoth = TRIGGER_NEEDS_CITY | TRIGGER_NEEDS_PLOT;
	if (kLeaf.kind == CASC_COND_PRESENCE)
	{
		const std::string& szType = kLeaf.type;
		if (szType.compare(0, 11, "GAMEOPTION_") == 0 || szType.compare(0, 13, "CIVILIZATION_") == 0) return 0;
		if (szType == "TREASURY" || szType == "ERA" || szType == "CITY" || szType == "TEAM" || szType == "TURN"
			|| szType == "GOLD_RATE" || szType == "RESEARCH_RATE" || szType == "CULTURE_RATE" || szType == "ESPIONAGE_RATE"
			|| szType == "DEFAULT_PLAYER_COUNT" || szType == "TARGET_NUM_CITIES" || szType == "WORLD_SIZE_MULTIPLIER")
		{
			return 0;
		}
		if (szType == "EXPERIENCE" || szType == "UNIT_LEVEL" || szType.compare(0, 10, "PROMOTION_") == 0)
		{
			return TRIGGER_NEEDS_PLOT;   // the unit stands on the plot
		}
		if (szType.compare(0, 8, "TERRAIN_") == 0 || szType.compare(0, 8, "FEATURE_") == 0
			|| szType.compare(0, 12, "IMPROVEMENT_") == 0 || szType.compare(0, 6, "ROUTE_") == 0
			|| szType.compare(0, 12, "MAPCATEGORY_") == 0)
		{
			return TRIGGER_NEEDS_PLOT;
		}
		switch (kLeaf.scope)
		{
		case CASC_SCOPE_EMPIRE:
		case CASC_SCOPE_TEAM:
		case CASC_SCOPE_WORLD:
			return 0;
		case CASC_SCOPE_PLOT:
		case CASC_SCOPE_UNIT:
			return TRIGGER_NEEDS_PLOT;
		case CASC_SCOPE_CITY:
			return TRIGGER_NEEDS_CITY;
		default:
			return iBoth;
		}
	}
	if (kLeaf.kind != CASC_COND_PREDICATE)
	{
		return 0;
	}
	switch (kLeaf.predKind)
	{
	case CASC_PRED_NO_NUKES:
	case CASC_PRED_HAS_STATE_RELIGION:
	case CASC_PRED_IS_GOLDEN_AGE:
	case CASC_PRED_IS_ANARCHY:
	case CASC_PRED_IS_REBEL:
	case CASC_PRED_IS_STATE_RELIGION:
	case CASC_PRED_STATE_RELIGION:
	case CASC_PRED_CIVIC_CATEGORY:
	case CASC_PRED_IS_FOREIGN:
	case CASC_PRED_SHARES_CIVIC:
	case CASC_PRED_IS_HUMAN:
	case CASC_PRED_IS_AT_WAR:
	case CASC_PRED_HAS_MET:
	case CASC_PRED_SHARES_BORDER:
	case CASC_PRED_CAN_TRAIN:
	case CASC_PRED_IS_SET_OFF_BY_COUNTERPART:
		return 0;
	case CASC_PRED_IS_TAG:
	case CASC_PRED_IS_AIR:
	case CASC_PRED_CAN_FOUND:
	case CASC_PRED_IS_WATER:
	case CASC_PRED_IS_LAND:
	case CASC_PRED_IS_FLATLANDS:
	case CASC_PRED_IS_IMPASSABLE:
	case CASC_PRED_HAS_PEAK:
	case CASC_PRED_HAS_HILLS:
	case CASC_PRED_HAS_RIVER:
	case CASC_PRED_HAS_IRRIGATION:
	case CASC_PRED_HAS_FEATURE:
	case CASC_PRED_HAS_LANDMARK:
	case CASC_PRED_HAS_TERRAIN:
	case CASC_PRED_HAS_IMPROVEMENT:
	case CASC_PRED_HAS_BONUS:
	case CASC_PRED_HAS_ROUTE:
	case CASC_PRED_IS_OWNED:
	case CASC_PRED_IS_WORKED:
	case CASC_PRED_BORDERS:
	case CASC_PRED_LATITUDE:
	case CASC_PRED_NATURE_YIELD:
		return TRIGGER_NEEDS_PLOT;
	case CASC_PRED_IS_CAPITAL:
	case CASC_PRED_IS_GOVERNMENT_CENTER:
	case CASC_PRED_HAS_POWER:
	case CASC_PRED_STATE_RELIGION_IN_CITY:
	case CASC_PRED_IS_STATE_RELIGION_HOLY_CITY:
	case CASC_PRED_HAS_RELIGION:
	case CASC_PRED_IS_HOLY_CITY:
	case CASC_PRED_HAS_CORPORATION:
	case CASC_PRED_IS_HEADQUARTERS:
	case CASC_PRED_IS_HOME_AREA:
	case CASC_PRED_EXISTED_FOR:
		return TRIGGER_NEEDS_CITY;
	default:
		return iBoth;   // in a city's vicinity, target-relative, or not known
	}
}

// The place an action's verbs land on: the city (its buildings, its religion, its stores), the plot (what stands on
// it, what is placed or spawned there), both, or neither (the empire's own amounts, relations, other empires).
// A verb whose place is not known lands on both.
static int triggersActionPlace(const CvTriggerAction& kAction)
{
	const int iBoth = TRIGGER_NEEDS_CITY | TRIGGER_NEEDS_PLOT;
	int iPlace = 0;
	// `destroy: self` adds no place: it lands on the unit or city the context already holds (triggers.md)
	if (kAction.propertyId >= 0 || kAction.deposits != NULL) iPlace |= iBoth;
	for (size_t i = 0; i < kAction.destroys.size(); ++i)
	{
		const CvTriggerDestroyKind eKind = kAction.destroys[i]->kind;
		if (eKind == TRIGGER_DESTROY_BUILDING) iPlace |= TRIGGER_NEEDS_CITY;
		else if (eKind != TRIGGER_DESTROY_UNITS) iPlace |= TRIGGER_NEEDS_PLOT;
	}
	if (kAction.collateral.damage > 0 || !kAction.spatialOn.empty()) iPlace |= TRIGGER_NEEDS_PLOT;
	if (kAction.heal > 0 || kAction.healFull) iPlace |= TRIGGER_NEEDS_CITY;
	if (!kAction.places.empty() || !kAction.terraforms.empty() || kAction.found) iPlace |= TRIGGER_NEEDS_PLOT;
	for (size_t i = 0; i < kAction.spawns.size(); ++i)
	{
		const CvTriggerSpawn& kSpawn = *kAction.spawns[i];
		if (kSpawn.plural || kSpawn.toCapital || kSpawn.anywhere != NULL) continue;
		iPlace |= (kSpawn.toCity != NULL) ? TRIGGER_NEEDS_CITY : TRIGGER_NEEDS_PLOT;
	}
	for (size_t i = 0; i < kAction.spreads.size(); ++i)
	{
		if (!kAction.spreads[i].plural) iPlace |= TRIGGER_NEEDS_CITY;
	}
	if (kAction.purge || kAction.reduceOccupation > 0) iPlace |= TRIGGER_NEEDS_CITY;
	for (size_t i = 0; i < kAction.durations.size(); ++i)
	{
		const CvTriggerDuration& kDuration = *kAction.durations[i];
		if (kDuration.timer != TRIGGER_TIMER_ANARCHY && !kDuration.everyCity) iPlace |= TRIGGER_NEEDS_CITY;
	}
	if (kAction.grant != NULL)
	{
		const CvGrants& kGrant = *kAction.grant;
		for (size_t i = 0; i < kGrant.amounts().size(); ++i)
		{
			// an empire-scope amount lands on the player, or with `cities` on every city of the empire
			const CvModEntry& kEntry = *kGrant.amounts()[i];
			switch (kEntry.scope)
			{
			case CASC_SCOPE_EMPIRE: break;
			case CASC_SCOPE_CITY:   iPlace |= TRIGGER_NEEDS_CITY; break;
			case CASC_SCOPE_UNIT:
			case CASC_SCOPE_PLOT:   iPlace |= TRIGGER_NEEDS_PLOT; break;
			default:                iPlace |= iBoth; break;
			}
		}
		static const int iKeyBuildings = CvGrants::key("buildings");
		static const int iKeyCivics = CvGrants::key("civics");
		static const int iKeyTechs = CvGrants::key("techs");
		static const int iKeyEmpire = CvGrants::key("empire");
		const std::map<int, std::vector<int> >& lists = kGrant.lists();
		for (std::map<int, std::vector<int> >::const_iterator it = lists.begin(); it != lists.end(); ++it)
		{
			if (it->first == iKeyCivics || it->first == iKeyTechs) continue;
			for (size_t i = 0; i < it->second.size(); ++i)
			{
				if (it->first == iKeyBuildings && kGrant.listScope(it->first, i) == iKeyEmpire) continue;
				iPlace |= (it->first == iKeyBuildings) ? TRIGGER_NEEDS_CITY : iBoth;
			}
		}
		// an entry naming a combination of tags lands where its named form would
		const std::vector<CvGrantPick>& picks = kGrant.picks();
		for (size_t i = 0; i < picks.size(); ++i)
		{
			if (picks[i].bucket == iKeyBuildings && picks[i].scope == iKeyEmpire) continue;
			iPlace |= (picks[i].bucket == iKeyBuildings) ? TRIGGER_NEEDS_CITY : iBoth;
		}
		const std::vector<CvGrantStatus>& statuses = kGrant.statuses();
		for (size_t i = 0; i < statuses.size(); ++i)
		{
			if (statuses[i].everyCity) continue;
			if (unitStatusOfName(statuses[i].name.c_str()) >= 0) iPlace |= TRIGGER_NEEDS_PLOT;
			else if (cityStatusOfName(statuses[i].name.c_str()) >= 0) iPlace |= TRIGGER_NEEDS_CITY;
			else iPlace |= iBoth;
		}
	}
	return iPlace;
}

// The parts of an event's context a condition reads (CvTriggerContextNeed); bAsCounterpart is set inside a
// `counterpart` node, where a city fact is the counterpart's city and the unit in context is not its.
static int triggersConditionNeeds(const CvCondition* pCondition, bool bAsCounterpart)
{
	if (pCondition == NULL)
	{
		return 0;
	}
	int iNeeds = 0;
	// the place a leaf reads; asked of the counterpart, a city fact is its city's, while a plot fact is still ours
	if (pCondition->kind == CASC_COND_PRESENCE || pCondition->kind == CASC_COND_PREDICATE)
	{
		const int iPlace = triggersLeafPlace(*pCondition);
		if (!bAsCounterpart)
		{
			iNeeds |= iPlace;
		}
		else
		{
			if (iPlace & TRIGGER_NEEDS_CITY) iNeeds |= TRIGGER_NEEDS_COUNTERPART_CITY;
			if (iPlace & TRIGGER_NEEDS_PLOT) iNeeds |= TRIGGER_NEEDS_PLOT;
		}
	}
	if (pCondition->kind == CASC_COND_PRESENCE)
	{
		if (bAsCounterpart && pCondition->scope == CASC_SCOPE_CITY)
		{
			iNeeds |= TRIGGER_NEEDS_COUNTERPART_CITY;
		}
		else if (!bAsCounterpart && (pCondition->type.compare(0, 10, "PROMOTION_") == 0
			|| pCondition->type == "EXPERIENCE" || pCondition->type == "UNIT_LEVEL" || pCondition->scope == CASC_SCOPE_UNIT))
		{
			iNeeds |= TRIGGER_NEEDS_UNIT;
		}
	}
	else if (pCondition->kind == CASC_COND_PREDICATE)
	{
		switch (pCondition->predKind)
		{
		case CASC_PRED_IS_FOREIGN:
		case CASC_PRED_SHARES_CIVIC:
		case CASC_PRED_HAS_MET:
		case CASC_PRED_SHARES_BORDER:
			iNeeds |= TRIGGER_NEEDS_COUNTERPART;
			break;
		case CASC_PRED_IS_AT_WAR:
			if (pCondition->scope == CASC_SCOPE_SELF)
			{
				iNeeds |= TRIGGER_NEEDS_COUNTERPART;
			}
			break;
		case CASC_PRED_IS_STATE_RELIGION:
			iNeeds |= TRIGGER_NEEDS_RELIGION;
			break;
		case CASC_PRED_IS_SET_OFF_BY_COUNTERPART:
			iNeeds |= TRIGGER_NEEDS_COUNTERPART | TRIGGER_NEEDS_SET_OFF_BY;
			break;
		case CASC_PRED_HAS_RELIGION:
		case CASC_PRED_IS_HOLY_CITY:
			if (pCondition->id == CASC_ID_SOURCE_SLOT)
			{
				iNeeds |= TRIGGER_NEEDS_RELIGION;
			}
			break;
		case CASC_PRED_IS_TAG:
		case CASC_PRED_IS_AIR:
		case CASC_PRED_CAN_FOUND:
			if (!bAsCounterpart)
			{
				iNeeds |= TRIGGER_NEEDS_UNIT;
			}
			break;
		default:
			break;
		}
	}
	if (pCondition->asCounterpart)
	{
		iNeeds |= TRIGGER_NEEDS_COUNTERPART;
	}
	const bool bChildrenAsCounterpart = bAsCounterpart || pCondition->asCounterpart;
	for (size_t i = 0; i < pCondition->all.size(); ++i)    iNeeds |= triggersConditionNeeds(pCondition->all[i], bChildrenAsCounterpart);
	for (size_t i = 0; i < pCondition->anyOf.size(); ++i)  iNeeds |= triggersConditionNeeds(pCondition->anyOf[i], bChildrenAsCounterpart);
	for (size_t i = 0; i < pCondition->noneOf.size(); ++i) iNeeds |= triggersConditionNeeds(pCondition->noneOf[i], bChildrenAsCounterpart);
	iNeeds |= triggersConditionNeeds(pCondition->enabled, bChildrenAsCounterpart);
	iNeeds |= triggersConditionNeeds(pCondition->disabled, bChildrenAsCounterpart);
	return iNeeds;
}

static int triggersTextsNeeds(const std::vector<CvTriggerText*>& texts)
{
	int iNeeds = 0;
	for (size_t i = 0; i < texts.size(); ++i)
	{
		iNeeds |= triggersConditionNeeds(texts[i]->enabled, false) | triggersConditionNeeds(texts[i]->disabled, false);
	}
	return iNeeds;
}

// The parts of an event's context an action's verbs act on: the relation verbs act between the empire and its
// counterpart, a `spread` naming no religion spreads the one in context, and a `promote` with no target promotes the
// unit in context. A quest keeps the context it is placed in, so what its entries read is the action's too.
static int triggersActionNeeds(const CvTriggerAction& kAction)
{
	int iNeeds = triggersActionPlace(kAction);
	if (kAction.war || kAction.forcePeace)
	{
		iNeeds |= TRIGGER_NEEDS_COUNTERPART;
	}
	for (size_t i = 0; i < kAction.attitudes.size(); ++i)
	{
		if (!kAction.attitudes[i]->plural)
		{
			iNeeds |= TRIGGER_NEEDS_COUNTERPART;
		}
	}
	for (size_t i = 0; i < kAction.spreads.size(); ++i)
	{
		if (!kAction.spreads[i].corporation && kAction.spreads[i].id < 0)
		{
			iNeeds |= TRIGGER_NEEDS_RELIGION;
		}
	}
	if (!kAction.promotePromotions.empty() && kAction.promoteUnits.empty())
	{
		iNeeds |= TRIGGER_NEEDS_UNIT;
	}
	// a grant's espionage lands against the counterpart, its experience and a unit's status on the unit in context
	if (kAction.grant != NULL)
	{
		static const int iKeyEspionage = CvGrants::key("espionage");
		static const int iKeyExperience = CvGrants::key("experience");
		for (size_t i = 0; i < kAction.grant->amounts().size(); ++i)
		{
			const int iChannel = kAction.grant->amountChannel(i);
			if (iChannel == iKeyEspionage) iNeeds |= TRIGGER_NEEDS_COUNTERPART;
			if (iChannel == iKeyExperience) iNeeds |= TRIGGER_NEEDS_UNIT;
		}
		const std::vector<CvGrantStatus>& statuses = kAction.grant->statuses();
		for (size_t i = 0; i < statuses.size(); ++i)
		{
			if (!statuses[i].everyCity && unitStatusOfName(statuses[i].name.c_str()) >= 0) iNeeds |= TRIGGER_NEEDS_UNIT;
		}
	}
	if (kAction.quest != NULL)
	{
		if (kAction.quest->success != NULL) iNeeds |= kAction.quest->success->contextNeeds;
		if (kAction.quest->fail != NULL)    iNeeds |= kAction.quest->fail->contextNeeds;
	}
	return iNeeds;
}

static int triggersEntryNeeds(const CvTriggerEntry& kEntry)
{
	int iNeeds = triggersConditionNeeds(kEntry.condition, false) | triggersConditionNeeds(kEntry.enabled, false)
		| triggersConditionNeeds(kEntry.disabled, false) | triggersTextsNeeds(kEntry.text)
		| triggersTextsNeeds(kEntry.announcement) | triggersActionNeeds(kEntry.action);
	for (size_t i = 0; i < kEntry.choices.size(); ++i)
	{
		const CvTriggerChoice& kChoice = *kEntry.choices[i];
		iNeeds |= triggersConditionNeeds(kChoice.enabled, false) | triggersConditionNeeds(kChoice.disabled, false)
			| triggersTextsNeeds(kChoice.text) | triggersTextsNeeds(kChoice.announcement) | triggersActionNeeds(kChoice.action);
	}
	// a unit in context is one standing on the plot
	if (iNeeds & TRIGGER_NEEDS_UNIT)
	{
		iNeeds |= TRIGGER_NEEDS_PLOT;
	}
	return iNeeds;
}

static CvTriggerEntry* triggersParseEntry(const picojson::value& v)
{
	if (!v.is<picojson::object>())
	{
		jsonNoteUnconsumed("triggers", "entryNotAnObject");   // a malformed entry is DROPPED -- say so
		return NULL;
	}
	const picojson::object& entryObj = v.get<picojson::object>();
	CvTriggerEntry* pEntry = new CvTriggerEntry();
	for (picojson::object::const_iterator it = entryObj.begin(); it != entryObj.end(); ++it)
	{
		if (it->first == "trigger")
		{
			triggersParseTrigger(pEntry, it->second);
		}
		else if (it->first == "chance")
		{
			if (it->second.is<picojson::array>())
			{
				jsonParseEntryLeaf(it->second, CASC_UNIT_FLAT, CASC_SCOPE_EMPIRE, pEntry->chanceEntries);
			}
			else
			{
				triggersParseChance(pEntry, it->second);
			}
		}
		else if (it->first == "weight")
		{
			jsonParseEntryLeaf(it->second, CASC_UNIT_FLAT, CASC_SCOPE_EMPIRE, pEntry->weight);
		}
		else if (it->first == "enabled")
		{
			pEntry->enabled = cascadeParseCondition(it->second);
		}
		else if (it->first == "disabled")
		{
			pEntry->disabled = cascadeParseCondition(it->second);
		}
		else if (it->first == "text")
		{
			triggersParseTexts(pEntry->text, it->second, "triggers.text");
		}
		else if (it->first == "announcement")
		{
			triggersParseTexts(pEntry->announcement, it->second, "triggers.announcement");
		}
		else if (it->first == "action")
		{
			triggersParseAction(pEntry, it->second);
		}
		else
		{
			jsonNoteUnconsumed("triggers", it->first);   // an unknown entry key -> the census, never silent
		}
	}
	pEntry->contextNeeds = triggersEntryNeeds(*pEntry);
	return pEntry;
}

void CvTriggers::parse(const picojson::value& v, const char* szCarrier)
{
	m_szCarrier = szCarrier;
	if (!v.is<picojson::array>())
	{
		return;
	}
	const picojson::array& entries = v.get<picojson::array>();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		CvTriggerEntry* pEntry = triggersParseEntry(entries[i]);
		if (pEntry != NULL)
		{
			m_entries.push_back(pEntry);
		}
	}
	indexEntries();
}
