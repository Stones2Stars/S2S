//
//	CvGrants -- see the header. The json.md §5 grants shape, grounded in the curated data:
//	  lists      -- "techs":["TECH_X"] / single-id "shrine"-style strings append to their bucket; a list entry
//	                may be the conditioned object form ({"building": "BUILDING_PALACE", "enabled": <cond>})
//	  amounts    -- "population": { "city": { "flat": 1 } } -- every object-valued channel, a §6 address
//	  flags      -- "goldenAge": true
//	No §5 KEY is ever "unknown" -- the key axis is open, so every authored key interns through the LOCAL
//	load-minted table (CvGrants::key) and storage + the runtime readers are int-keyed
//	(docs/architecture/patterns.md §Materialize at mapFrom). What CAN be dropped is a VALUE: an id resolving to nothing, a malformed
//	array element, a conditioned entry naming nothing, a scope carrying a non-number. Every one of those goes
//	through the ONE census (jsonNoteUnconsumed) -- a grant is a trigger (json.md §5), so it answers to the same
//	contract the trigger side does: being fail-closed is right, being fail-closed AND SILENT is not.
//

#include "CvGameCoreDLL.h"          // PCH umbrella -- picojson
#include "CvGrants.h"
#include "CvJsonConditionParse.h"   // cascadeParseCondition -- the ONE condition boundary
#include "CvJsonParse.h"            // jsonResolveId / jsonX100
#include "CvModEntry.h"             // jsonParseEntryLeaf -- a count authored as an entry

// The ONE key table (function-local static: safe from any static-init order; single game thread).
static std::map<std::string, int>& grantKeyTable()
{
	static std::map<std::string, int> s_table;
	return s_table;
}

int CvGrants::key(const char* szKey)
{
	std::map<std::string, int>& table = grantKeyTable();
	const std::string keyString(szKey);
	std::map<std::string, int>::const_iterator keyIt = table.find(keyString);
	if (keyIt != table.end())
	{
		return keyIt->second;
	}
	const int iMinted = (int)table.size();
	table[keyString] = iMinted;
	return iMinted;
}

int CvGrants::findKey(const std::string& szKey)
{
	const std::map<std::string, int>& table = grantKeyTable();
	std::map<std::string, int>::const_iterator keyIt = table.find(szKey);
	return (keyIt != table.end()) ? keyIt->second : -1;
}

CvGrants::~CvGrants()
{
	clearParsed();
}

void CvGrants::clearParsed()
{
	for (std::map<int, std::vector<CvCondition*> >::iterator bucketIt = m_listConds.begin(); bucketIt != m_listConds.end(); ++bucketIt)
	{
		for (size_t i = 0; i < bucketIt->second.size(); ++i)
		{
			delete bucketIt->second[i];
		}
	}
	m_lists.clear();
	m_listConds.clear();
	m_listScopes.clear();
	m_listCounts.clear();
	m_amounts.clearParsed();
	m_amountChannels.clear();
	m_statuses.clear();
	for (size_t i = 0; i < m_picks.size(); ++i)
	{
		delete m_picks[i].tags;
		delete m_picks[i].enabled;
		for (size_t iEntry = 0; iEntry < m_picks[i].countEntries.size(); ++iEntry) delete m_picks[i].countEntries[iEntry];
	}
	m_picks.clear();
	for (std::map<int, std::map<size_t, std::vector<CvModEntry*> > >::iterator bucketIt = m_listCountEntries.begin();
		bucketIt != m_listCountEntries.end(); ++bucketIt)
	{
		for (std::map<size_t, std::vector<CvModEntry*> >::iterator entryIt = bucketIt->second.begin(); entryIt != bucketIt->second.end(); ++entryIt)
		{
			for (size_t iEntry = 0; iEntry < entryIt->second.size(); ++iEntry) delete entryIt->second[iEntry];
		}
	}
	m_listCountEntries.clear();
	m_flags.clear();
}

// The plain amount: what a holder receives with no context to evaluate -- unconditioned, untargeted, unranged.
static bool gr_isPlainAmount(const CvModEntry& kEntry)
{
	return !kEntry.isConditioned() && !kEntry.hasRange && kEntry.targetSeg < 0 && kEntry.targetFk < 0
		&& kEntry.unit == CASC_UNIT_FLAT;
}

int CvGrants::amount(int iChannelKey) const
{
	int iSum = 0;
	const std::vector<CvModEntry*>& entries = m_amounts.entries();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		if (m_amountChannels[i] == iChannelKey && !entries[i]->aiOnly && gr_isPlainAmount(*entries[i]))
		{
			iSum += entries[i]->value;
		}
	}
	return iSum;
}

int CvGrants::amount(int iChannelKey, CvCascScope eScope, CvModAudience eAudience) const
{
	int iSum = 0;
	const std::vector<CvModEntry*>& entries = m_amounts.entries();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		const CvModEntry& kEntry = *entries[i];
		const bool bAudience = (eAudience == MOD_AUDIENCE_INCLUSIVE)
			|| (eAudience == MOD_AUDIENCE_AI_ONLY ? kEntry.aiOnly : !kEntry.aiOnly);
		if (m_amountChannels[i] == iChannelKey && kEntry.scope == eScope && bAudience && gr_isPlainAmount(kEntry))
		{
			iSum += kEntry.value;
		}
	}
	return iSum;
}

void CvGrants::amountEntries(int iChannelKey, std::vector<const CvModEntry*>& out) const
{
	const std::vector<CvModEntry*>& entries = m_amounts.entries();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		if (m_amountChannels[i] == iChannelKey)
		{
			out.push_back(entries[i]);
		}
	}
}

// `status` (state.md): `{ <name>: turns }` on the action's subject, or `{ "empire": { "cities": { <name>: turns } } }`
// on every city of the empire. Each name is kept as authored; a shape not one of these is reported.
static void gr_parseStatuses(const picojson::value& v, std::vector<CvGrantStatus>& statuses)
{
	if (!v.is<picojson::object>())
	{
		jsonNoteUnconsumed("grants.status", "notAnObject");
		return;
	}
	const picojson::object& o = v.get<picojson::object>();
	for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
	{
		if (it->first == "empire")
		{
			const picojson::value* pCities = (it->second.is<picojson::object>()
				&& it->second.get<picojson::object>().count("cities") != 0)
				? &it->second.get<picojson::object>().find("cities")->second : NULL;
			if (pCities == NULL || !pCities->is<picojson::object>())
			{
				jsonNoteUnconsumed("grants.status.empire", "notCities");
				continue;
			}
			const picojson::object& cities = pCities->get<picojson::object>();
			for (picojson::object::const_iterator cityIt = cities.begin(); cityIt != cities.end(); ++cityIt)
			{
				if (!cityIt->second.is<double>())
				{
					jsonNoteUnconsumed("grants.status.empire.cities", cityIt->first);
					continue;
				}
				CvGrantStatus kStatus;
				kStatus.name = cityIt->first;
				kStatus.turns = (int)cityIt->second.get<double>();
				kStatus.everyCity = true;
				statuses.push_back(kStatus);
			}
			continue;
		}
		if (!it->second.is<double>())
		{
			jsonNoteUnconsumed("grants.status", it->first);
			continue;
		}
		CvGrantStatus kStatus;
		kStatus.name = it->first;
		kStatus.turns = (int)it->second.get<double>();
		kStatus.everyCity = false;
		statuses.push_back(kStatus);
	}
}

void CvGrants::parse(const picojson::value& v)
{
	if (!v.is<picojson::object>())
	{
		jsonNoteUnconsumed("grants", "sectionNotAnObject");   // a malformed section is DROPPED WHOLE -- say so
		return;
	}
	const picojson::object& o = v.get<picojson::object>();
	picojson::object amountChannels;
	for (picojson::object::const_iterator it = o.begin(); it != o.end(); ++it)
	{
		if (it->first == "status")
		{
			gr_parseStatuses(it->second, m_statuses);
			continue;
		}
		const int iKey = key(it->first.c_str());   // the one string->id boundary (parse-time intern)
		const std::string szBucket = "grants." + it->first;   // the census path for anything this key drops
		const picojson::value& val = it->second;
		if (val.is<picojson::array>())
		{
			const picojson::array& a = val.get<picojson::array>();
			for (size_t i = 0; i < a.size(); ++i)
			{
				if (a[i].is<std::string>())
				{
					const int id = jsonResolveId(a[i].get<std::string>());
					if (id >= 0)
					{
						m_lists[iKey].push_back(id);
						m_listConds[iKey].push_back(NULL);
						m_listScopes[iKey].push_back(-1);   // unscoped: the considered action's own target
						m_listCounts[iKey].push_back(1);
					}
					else
					{
						// An authored id that resolves to nothing: the grant is GONE. It has to announce rather
						// than vanish into a shorter list -- the same reason the trigger side announces it.
						jsonNoteUnconsumed(szBucket, a[i].get<std::string>());
					}
				}
				else if (a[i].is<picojson::object>())
				{
					// The CONDITIONED entry form ({<kind>: ID, enabled: <cond>}, json §3.9). Skipping it -- which a
					// string-only reader does SILENTLY -- drops the grant entirely, so a targeted provision reaches
					// nobody. The id goes into m_lists as usual; the condition rides index-parallel.
					const picojson::object& entryObj = a[i].get<picojson::object>();
					int id = -1;
					int iScopeKey = -1;
					int iCount = 1;
					std::vector<CvModEntry*> countEntries;   // owned until handed to the grant
					CvCondition* pCond = NULL;
					CvCondition* pTags = NULL;
					for (picojson::object::const_iterator entryIt = entryObj.begin(); entryIt != entryObj.end(); ++entryIt)
					{
						if (entryIt->first == "enabled")
						{
							delete pCond;
							pCond = cascadeParseCondition(entryIt->second);
						}
						else if (entryIt->first == "count")
						{
							// how many are handed over (json §5): a number, or an entry that scales
							// (`{ "value": 8, "per": "WORLD_SIZE_MULTIPLIER" }`)
							if (entryIt->second.is<double>())
							{
								iCount = (int)entryIt->second.get<double>();
							}
							else
							{
								jsonParseEntryLeaf(entryIt->second, CASC_UNIT_FLAT, CASC_SCOPE_EMPIRE, countEntries);
								if (countEntries.empty())
								{
									jsonNoteUnconsumed(szBucket, "countNotANumberOrEntry");
								}
							}
						}
						// a unit or building named by a combination of tags instead of an id (json §5): the
						// engine picks it
						else if ((entryIt->first == "unit" || entryIt->first == "building")
							&& (entryIt->second.is<picojson::object>()
								|| (entryIt->second.is<std::string>() && entryIt->second.get<std::string>().compare(0, 3, "IS_") == 0)))
						{
							delete pTags;
							pTags = cascadeParseCondition(entryIt->second);
						}
						else if (entryIt->first == "scope")
						{
							// WHERE the provision lands (json §3.9's universal entry field). Interned like any
							// other grants key; the applier decides what each scope means.
							if (entryIt->second.is<std::string>())
							{
								iScopeKey = key(entryIt->second.get<std::string>().c_str());
							}
							else
							{
								jsonNoteUnconsumed(szBucket, "scopeNotAString");
							}
						}
						// ⛔ `scope` is EXCLUDED by name, never by ordering. The id is taken from the first
						// string-valued key, and picojson::object is a sorted map -- so a payload key sorting
						// after "scope" (`unit`, `tech`) would otherwise have its entry's SCOPE resolved as the
						// id, and jsonResolveId would drop the grant against a bucket that never named one.
						else if (entryIt->second.is<std::string>() && id < 0)
						{
							id = jsonResolveId(entryIt->second.get<std::string>());
						}
					}
					if (pTags != NULL)
					{
						CvGrantPick kPick;
						kPick.bucket = iKey;
						kPick.tags = pTags;
						kPick.enabled = pCond;
						kPick.scope = iScopeKey;
						kPick.count = iCount;
						kPick.countEntries = countEntries;
						m_picks.push_back(kPick);
					}
					else if (id >= 0)
					{
						if (!countEntries.empty())
						{
							m_listCountEntries[iKey][m_lists[iKey].size()] = countEntries;
						}
						m_lists[iKey].push_back(id);
						m_listConds[iKey].push_back(pCond);
						m_listScopes[iKey].push_back(iScopeKey);
						m_listCounts[iKey].push_back(iCount);
					}
					else
					{
						// A conditioned entry naming nothing resolvable and carrying no value -- dropped WITH its
						// condition, so a targeted provision reaches nobody. Never silent.
						jsonNoteUnconsumed(szBucket, "entryHasNoResolvableId");
						delete pCond;
						for (size_t iEntry = 0; iEntry < countEntries.size(); ++iEntry) delete countEntries[iEntry];
					}
				}
				else
				{
					jsonNoteUnconsumed(szBucket, "entryNotAStringOrObject");
				}
			}
		}
		else if (val.is<double>())
		{
			jsonNoteUnconsumed(szBucket, "amountNotAnAddress");   // an amount is a §6 address, never a bare number
		}
		else if (val.is<std::string>())
		{
			const int id = jsonResolveId(val.get<std::string>());
			if (id >= 0)
			{
				// The three vectors stay index-parallel BY CONSTRUCTION, not by every reader tolerating a short
				// one: the bare-string form pushes its defaults like the array forms above.
				m_lists[iKey].push_back(id);
				m_listConds[iKey].push_back(NULL);
				m_listScopes[iKey].push_back(-1);
				m_listCounts[iKey].push_back(1);
			}
			else
			{
				jsonNoteUnconsumed(szBucket, val.get<std::string>());
			}
		}
		else if (val.is<bool>())
		{
			if (val.get<bool>())
			{
				m_flags.insert(iKey);
			}
		}
		else if (val.is<picojson::object>())
		{
			amountChannels[it->first] = val;
		}
	}

	// The amounts compile through the ONE §6 walk; each entry's channel is its first address segment.
	m_amounts.parseChannels(amountChannels);
	const std::vector<CvModEntry*>& entries = m_amounts.entries();
	std::set<int> compiledChannels;
	m_amountChannels.clear();
	for (size_t i = 0; i < entries.size(); ++i)
	{
		const int iChannelKey = key(modSegmentSpell(entries[i]->seg[0]));
		m_amountChannels.push_back(iChannelKey);
		compiledChannels.insert(iChannelKey);
	}
	for (picojson::object::const_iterator channelIt = amountChannels.begin(); channelIt != amountChannels.end(); ++channelIt)
	{
		if (compiledChannels.count(key(channelIt->first.c_str())) == 0)
		{
			jsonNoteUnconsumed("grants." + channelIt->first, "amountNotAnAddress");   // the channel yielded nothing
		}
	}
}
