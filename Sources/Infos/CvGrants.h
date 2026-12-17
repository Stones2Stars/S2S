#pragma once
#ifndef CV_GRANTS_H
#define CV_GRANTS_H

//
//	CvGrants -- the §5 PAYLOAD VOCABULARY: what an action hands over ONCE. Shapes: id-list buckets (plain strings or
//	the conditioned `{<kind>: ID, enabled: <cond>}` object form), amounts (each channel a §6 address --
//	`gold: { empire: { flat: 40 } }` -- compiled through the one §6 walk), and bool flags.
//
//	⚖ It is a PAYLOAD, never a plane of its own. A grant is a TRIGGER WITH A NULL CONDITION (json.md §5), so the
//	`grants` authoring block compiles into the entity's ONE `CvTriggers` entry list -- as a single entry whose
//	happening is the implicit considered action (construct/research/adopt/found), with no condition and no roll.
//	This class is therefore reached in exactly TWO ways, both of them a trigger entry's `grant`: that folded
//	considered-action entry (CvTriggers::consideredGrant), and a `triggers` entry's explicit `action.grant`.
//	⛔ There is no `getGrants()` section and no per-info `m_grants` member -- the split is about AUTHORING, not
//	about two runtime mechanisms, and giving the payload its own section is what made it look like two.
//	WRITE-ONCE AT LOAD. Owns its entries/conditions.
//
//	Keys: the grants key axis (buckets / amount channels / flags) is OPEN in the data (authored buckets beyond
//	the named lists -- greatPeople, the starting* channels), so it is interned through a LOAD-MINTED key table (CvGrants::key -- the
//	ClassificationRegistry mechanic, LOCAL to grants): the authored strings exist on the parse surface only;
//	every runtime read is int-keyed (docs/architecture/patterns.md §Materialize at mapFrom).
//
//

#include "CvCondition.h"
#include "CvModifiers.h"   // the ONE §6 address parse a grant's amounts go through (json §1)
#include <string>
#include <vector>
#include <map>
#include <set>

namespace picojson { class value; }

///<summary>One `status` a grant applies (state.md): turns added to the status of that name, on the action's
/// subject or, with everyCity, on every city of the empire (`{ "empire": { "cities": { … } } }`). The grant
/// carries only the name: which status it is, and what it does, is the engine's to decide where it applies.</summary>
struct CvGrantStatus
{
	std::string name;
	int turns;
	bool everyCity;
};

///<summary>One `units` or `buildings` grant entry that names a combination of tags instead of an id (json §5): the
/// engine picks what it grants -- the best unit the empire can train that the tags describe, or the building they
/// describe whose requirements hold where it lands.</summary>
struct CvGrantPick
{
	int bucket;               // the grants key: units or buildings
	CvCondition* tags;        // owned; the combination
	CvCondition* enabled;     // owned; NULL = always
	int scope;                // the entry's scope key; -1 = unscoped
	int count;                // how many, when countEntries is empty
	std::vector<CvModEntry*> countEntries;   // owned; a count authored as entries (`{ "value": 5, "per": ... }`), summed
};

class CvGrants
{
public:
	CvGrants() {}
	~CvGrants();

	// The LOCAL load-minted key intern (authored string -> stable int id, minted on first ask -- the parse or
	// a consumer's one-time handle mint). Ids are run-local: never serialized, never compared across runs.
	static int key(const char* szKey);
	static int findKey(const std::string& szKey);   // const lookup; -1 = never minted (=> absent everywhere)

	// The unit's single load-time writer: parse the whole `grants` object (every §5 shape; no key is "unknown").
	void parse(const picojson::value& v);

	// --- runtime readers (const-only, int-keyed off CvGrants::key handles; the grants machine's query surface) ---
	const std::vector<int>* list(int iBucketKey) const
	{
		std::map<int, std::vector<int> >::const_iterator bucketIt = m_lists.find(iBucketKey);
		return (bucketIt != m_lists.end()) ? &bucketIt->second : NULL;
	}
	int firstListId(int iBucketKey) const
	{
		const std::vector<int>* pList = list(iBucketKey);
		return (pList != NULL && !pList->empty()) ? (*pList)[0] : -1;
	}
	///<summary>The amount a channel hands over, ×100: its unconditioned, untargeted, unranged flat entries summed
	/// over every scope, human audience.</summary>
	int amount(int iChannelKey) const;
	///<summary>The same at one scope, for one audience (the `ai` sibling is MOD_AUDIENCE_AI_ONLY).</summary>
	int amount(int iChannelKey, CvCascScope eScope, CvModAudience eAudience) const;
	///<summary>Every compiled entry of a channel -- conditioned, ranged and targeted ones included -- for an
	/// applier that evaluates them in a context.</summary>
	void amountEntries(int iChannelKey, std::vector<const CvModEntry*>& out) const;
	///<summary>Every compiled amount entry, and the channel key of entry i.</summary>
	const std::vector<CvModEntry*>& amounts() const { return m_amounts.entries(); }
	int amountChannel(size_t i) const { return (i < m_amountChannels.size()) ? m_amountChannels[i] : -1; }
	bool flag(int iFlagKey) const { return m_flags.count(iFlagKey) != 0; }
	int flagCount() const { return (int)m_flags.size(); }
	///<summary>The statuses the grant applies (`status`, state.md).</summary>
	const std::vector<CvGrantStatus>& statuses() const { return m_statuses; }
	///<summary>The `units` and `buildings` entries naming a combination of tags, which the engine picks from.</summary>
	const std::vector<CvGrantPick>& picks() const { return m_picks; }
	///<summary>How many of bucket[i] are handed over when the count is authored as entries, summed
	/// (`{ "value": 8, "per": "WORLD_SIZE_MULTIPLIER" }`); NULL when it is the number listCount answers.</summary>
	const std::vector<CvModEntry*>* listCountEntries(int iBucketKey, size_t i) const
	{
		std::map<int, std::map<size_t, std::vector<CvModEntry*> > >::const_iterator bucketIt = m_listCountEntries.find(iBucketKey);
		if (bucketIt == m_listCountEntries.end())
		{
			return NULL;
		}
		std::map<size_t, std::vector<CvModEntry*> >::const_iterator entryIt = bucketIt->second.find(i);
		return (entryIt != bucketIt->second.end()) ? &entryIt->second : NULL;
	}
	int amountCount() const { return (int)m_amounts.entries().size(); }   // census read
	void clearParsed();   // frees the owned entries + resets (the dtor body; the clear-first half of the section re-map)

	const std::map<int, std::vector<int> >& lists() const { return m_lists; }
	// The per-entry condition for bucket[i] (NULL = unconditional). Index-parallel to list(bucket).
	const CvCondition* listCond(int iBucketKey, size_t i) const
	{
		std::map<int, std::vector<CvCondition*> >::const_iterator bucketIt = m_listConds.find(iBucketKey);
		if (bucketIt == m_listConds.end() || i >= bucketIt->second.size())
		{
			return NULL;
		}
		return bucketIt->second[i];
	}
	///<summary>How many of bucket[i] are handed over: the entry's `count`, 1 when it authors none.</summary>
	int listCount(int iBucketKey, size_t i) const
	{
		std::map<int, std::vector<int> >::const_iterator bucketIt = m_listCounts.find(iBucketKey);
		if (bucketIt == m_listCounts.end() || i >= bucketIt->second.size())
		{
			return 1;
		}
		return bucketIt->second[i];
	}
	// The per-entry SCOPE key for bucket[i] (-1 = unscoped). Index-parallel to list(bucket).
	// ⚖ `scope` is part of the UNIVERSAL entry grammar (json §3.9), so a list entry carries it exactly as it
	// carries `enabled`: it says WHERE the provision lands, not merely WHAT is handed over. Absent means the
	// source's own considered-action target (a settler's founding city, the constructing city) -- which is why
	// the founder-buildings and the civ capital list need no scope and are unaffected.
	int listScope(int iBucketKey, size_t i) const
	{
		std::map<int, std::vector<int> >::const_iterator bucketIt = m_listScopes.find(iBucketKey);
		if (bucketIt == m_listScopes.end() || i >= bucketIt->second.size())
		{
			return -1;
		}
		return bucketIt->second[i];
	}

	// --- PARSE-SURFACE readers (LOAD-ONLY): the mapFrom materializations speak the authored vocabulary once
	// per load ("the parse surface alone touches strings"). A runtime read takes the int-keyed surface above
	// with a minted handle -- never these. ---
	const std::vector<int>* list(const std::string& szBucket) const { return list(findKey(szBucket)); }
	int firstListId(const std::string& szBucket) const { return firstListId(findKey(szBucket)); }
	int amount(const std::string& szChannel) const { return amount(findKey(szChannel)); }
	int amount(const std::string& szChannel, CvCascScope eScope, CvModAudience eAudience) const
	{
		return amount(findKey(szChannel), eScope, eAudience);
	}

	bool isEmpty() const
	{
		return m_lists.empty() && m_amounts.empty() && m_flags.empty() && m_statuses.empty() && m_picks.empty();
	}

private:
	std::map<int, std::vector<int> > m_lists;              // bucket key -> FK ids (techs/units/buildings/…)
	// A list entry may be the CONDITIONED object form ({building: X, enabled: <cond>}, json §3.9 -- every grant
	// entry takes `enabled`). Its id still lands in m_lists (so every count/consumer keeps working); the condition
	// rides here, keyed by bucket, parallel to the ids. Empty = the plain always-on string form.
	std::map<int, std::vector<CvCondition*> > m_listConds;
	// The per-entry scope key, index-parallel to m_lists (-1 = unscoped). See listScope().
	std::map<int, std::vector<int> > m_listScopes;
	// The per-entry count, index-parallel to m_lists (1 = the entry authors none). See listCount().
	std::map<int, std::vector<int> > m_listCounts;
	CvModifiers m_amounts;                // the amount channels, each a §6 address (gold.empire.flat, population.city.flat)
	std::vector<int> m_amountChannels;    // the grant channel key of m_amounts.entries()[i], index-parallel
	std::set<int> m_flags;                                 // bool flags ("goldenAge")
	std::vector<CvGrantStatus> m_statuses;                 // `status`
	std::vector<CvGrantPick> m_picks;                      // owned parts; the tag-combination entries
	std::map<int, std::map<size_t, std::vector<CvModEntry*> > > m_listCountEntries;   // owned; bucket -> index -> count entries

	CvGrants(const CvGrants&);              // noncopyable -- owns its entries
	CvGrants& operator=(const CvGrants&);
};

#endif // CV_GRANTS_H
