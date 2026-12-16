//
//	CvEventSpine -- out-of-line parts of the #430 cascade front door + its first (logging) consumer.
//	See CvEventSpine.h for the architecture (KIND firewall, raw payloads, consumer appetites).
//

#include "CvGameCoreDLL.h"
#include "Enabler/CvEnablerConsumer.h"     // the enabler registers its OWN consumer (one per system)
#include "CvModifierConsumer.h"            // the modifier cascade's OWN consumer (one per system)
// Each context store registers its OWN consumer with its OWN declared interest set (docs/cascade.md §What a context STORES vs FORWARDS (a dictionary is a spine consumer));
// there is no central contexts router.
#include "Engine/PlotContext.h"            // the plot's CASC_PRED_* verdict bits
#include "Engine/CityContext.h"            // plotAttrs + the city-scope derived blocks
#include "Engine/AmenityContext.h"         // the amenity CONTEXT's own consumer
#include "Engine/PolicyContext.h"          // the enacted-policy dictionary's own consumer
#include "Engine/CapabilityContext.h"      // the empire-ability union's own consumer
#include "Engine/TraitContext.h"           // the held-trait set's own consumer
#include "Engine/DemographicsContext.h"    // the power and assets ledgers' own consumer
#include "Engine/CvStatusConsumer.h"       // the status stores' ticker
#include "CvCascadeChannelRegistry.h"      // the [CASCADE] mask decode (channel names per scope)
#include "Spine/CvEventSpine.h"
#include "Tools/CvHttpServer.h"   // the /events STREAM consumer (isEnabled + publishEvent)
#include "Infrastructure/CvLogWriter.h"   // the off-thread log file writer (the FILE consumer's sink)
#include <typeinfo>
#include "AI/BetterBTSAI.h"   // gPlayerLogLevel (reused as the slice-1 gate; dedicated gate/BUG option + the live
                           // CvHttpServer feed come next)
#include "Defines/CvGlobals.h"        // GC -- resolve raw Type indices to readable names in the (gated) consumer
#include "AI/CvPlayerAI.h"            // GET_PLAYER (the CvPlayerAI::getPlayer macro) + CvPlayer::getName() in the
                                      // SFT_PLAYER consumer render (line ~202) -- imported DIRECTLY (was a latent
                                      // missing include masked by a unity batch-mate until readJson stopped pulling
                                      // CvPlayer.h; unity builds hide missing includes -- structural-cleanup.md §2)
#include "CvBuildingInfo.h"
#include "CvUnitInfo.h"
#include "Triggers/CvTriggerEngine.h"   // the #430 GRANTS consumer -- registered at the composition root below
#include "UI/CvPlayerAlerts.h"          // the PLAYER-ALERT consumer -- likewise
// typeIndex name-resolution in the consumer: the Info headers for each SFT_ kind (so GC.getXInfo(i).getType() compiles).
// Imported DIRECTLY (no CvInfos.h umbrella -- owner 2026-06-18: that umbrella should be retired, import directly).
#include "Engine/CvStatus.h"   // the per-scope status name tables (SFT_*_STATUS)
#include "CvBonusInfo.h"
#include "CvImprovementInfo.h"
#include "CvPromotionInfo.h"
#include "CvReligionInfo.h"
#include "CvCorporationInfo.h"
#include "CvFeatureInfo.h"
#include "CvTerrainInfo.h"
#include "CvCivicInfo.h"
#include "CvProjectInfo.h"
#include "CvSpecialistInfo.h"
#include "CvTraitInfo.h"
#include "CvRouteInfo.h"
#include "CvCommerceInfo.h"   // SFT_COMMERCE render (the slider fact's channel) -- bounded by NUM_COMMERCE_TYPES
#include "CvTechInfo.h"   // SFT_TECH render (getTechInfo().getType()) -- imported directly (was a latent unity-transitive include)
#include "CvPropertyInfo.h"   // SFT_PROPERTY render (the property fact names PROPERTY_CRIME, not a raw int)
#include "CvUnitCombatInfo.h"   // SFT_UNITCOMBAT render (the unit plane's combat-class fact names its class)

// ===================== the spine =====================

void CvEventSpine::registerConsumer(IEventConsumer* pConsumer)
{
	if (pConsumer == NULL)
	{
		return;
	}
	m_consumers.push_back(pConsumer);
	m_iInterestMask |= pConsumer->wantedKinds();
}

namespace
{
	const int SPINE_PERF_MAX_CONSUMERS = 32;
	double s_adConsumerAccumMs[SPINE_PERF_MAX_CONSUMERS] = { 0.0 };
}

void CvEventSpine::emit(const CvSpineEvent& kEvent)
{
	const int iBit = 1 << kEvent.eKind;
	if ((m_iInterestMask & iBit) == 0)
	{
		return; // interest-guard: no registered consumer wants this kind -> skip entirely (the cheap path)
	}
	int iConsumerIndex = 0;
	for (std::vector<IEventConsumer*>::const_iterator it = m_consumers.begin(); it != m_consumers.end(); ++it, ++iConsumerIndex)
	{
		if (((*it)->wantedKinds() & iBit) != 0)
		{
			PerfAccumTimer timer(s_adConsumerAccumMs[iConsumerIndex < SPINE_PERF_MAX_CONSUMERS ? iConsumerIndex : SPINE_PERF_MAX_CONSUMERS - 1]);
			(*it)->onEvent(kEvent);
		}
	}
}

CvEventSpine& eventSpine()
{
	static CvEventSpine s_spine;
	return s_spine;
}

void spinePerfConsumerAccumReset()
{
	for (int iI = 0; iI < SPINE_PERF_MAX_CONSUMERS; iI++)
	{
		s_adConsumerAccumMs[iI] = 0.0;
	}
}

void spinePerfConsumerAccumLog(const char* szPhase, int iOwner)
{
	const std::vector<IEventConsumer*>& consumers = eventSpine().consumers();
	for (int iI = 0; iI < (int)consumers.size() && iI < SPINE_PERF_MAX_CONSUMERS; iI++)
	{
		logPerf(1, "[PERF/phase] turn=%d owner=%d phase=%s consumer=%s ms=%.3f",
			GC.getGame().getGameTurn(), iOwner, szPhase, typeid(*consumers[iI]).name(), s_adConsumerAccumMs[iI]);
	}
}

// ===================== slice-1 first consumer: the BROAD logging consumer =====================
// Outputs every event it sees to Cascade.log, gated by gPlayerLogLevel. It renders the RAW payload HERE -- only
// when the gate is on -- which is the whole point of the spine: call sites emit raw fields with no if(loglevel),
// and the costly formatting lives in the gated consumer. (The tally is the SELECTIVE consumer, registered + seeded below.)

// ===================== RAW field rendering (the logging consumer's formatter) =====================
// Field name/type knowledge lives PER DOMAIN (each domain registers a SpineFieldInfoFn) -- the spine holds no global
// field registry. (Constant labels stay in the event prefix, never here.)

// Per-domain registry -- a domain self-registers its prefix provider, destination file, AND field-info resolver
// (the spine never names a domain).
struct SpineDomainReg { SpineLinePrefixFn prefixFn; const char* szLogFile; SpineFieldInfoFn fieldFn; };
static SpineDomainReg g_domains[NUM_SPINE_DOMAINS] = { { 0, 0, 0 } };

void spineRegisterDomain(int iDomainTag, SpineLinePrefixFn prefixFn, const char* szLogFile, SpineFieldInfoFn fieldFn)
{
	if (iDomainTag >= 0 && iDomainTag < NUM_SPINE_DOMAINS)
	{
		g_domains[iDomainTag].prefixFn = prefixFn;
		g_domains[iDomainTag].szLogFile = szLogFile;
		g_domains[iDomainTag].fieldFn = fieldFn;
	}
}

// The constant line PREFIX for (domain, eventId): ask the domain's registered provider; until a domain registers, fall
// back to "[domain=<n>] evt=<id>" so a stray field event is still readable, never crashes.
static const char* spineLinePrefix(int iDomainTag, int iEventId, char* szTmp, int iTmpSize)
{
	if (iDomainTag >= 0 && iDomainTag < NUM_SPINE_DOMAINS && g_domains[iDomainTag].prefixFn != NULL)
	{
		const char* sz = g_domains[iDomainTag].prefixFn(iEventId);
		if (sz != NULL) return sz;
	}
	_snprintf(szTmp, iTmpSize, "[domain=%d] evt=%d", iDomainTag, iEventId);
	szTmp[iTmpSize - 1] = '\0';
	return szTmp;
}

// The destination .log file for a domain's field lines (R-2: per-domain files). Unregistered / NULL => Cascade.log.
static const char* spineDomainFile(int iDomainTag)
{
	if (iDomainTag >= 0 && iDomainTag < NUM_SPINE_DOMAINS && g_domains[iDomainTag].szLogFile != NULL)
	{
		return g_domains[iDomainTag].szLogFile;
	}
	return "Cascade.log";
}

void spineRenderEventLine(char* szBuf, int iBufSize, const CvSpineEvent& kEvent)
{
	char szPre[48];
	// Every spine line carries the game turn by default (owner 2026-07-16) -- first field after the tag, so
	// prefix-anchored greps keep working and any line is placeable in time without cross-referencing bursts.
	int n = _snprintf(szBuf, iBufSize, "%s t=%d", spineLinePrefix(kEvent.iDomainTag, kEvent.iEventId, szPre, sizeof(szPre)), GC.getGame().getGameTurn());
	if (n < 0 || n >= iBufSize) { szBuf[iBufSize - 1] = '\0'; return; }
	// Resolve each field's name + type via the domain's registered field-info resolver (per-domain isolation).
	SpineFieldInfoFn fieldFn = (kEvent.iDomainTag >= 0 && kEvent.iDomainTag < NUM_SPINE_DOMAINS)
		? g_domains[kEvent.iDomainTag].fieldFn : NULL;
	for (int k = 0; k < kEvent.iFieldCount && n < iBufSize - 1; ++k)
	{
		const CvSpineEventField& fld = kEvent.aFields[k];
		SpineFieldType eType = SFT_INT;
		const char* szName = (fieldFn != NULL) ? fieldFn(fld.eTag, &eType) : NULL;
		char szIdx[12];
		if (szName == NULL) { _snprintf(szIdx, sizeof(szIdx), "f%d", fld.eTag); szIdx[sizeof(szIdx)-1] = '\0'; szName = szIdx; eType = SFT_INT; } // fallback: fN=value
		int m = 0;
		switch (eType)
		{
		case SFT_FLOAT:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%g", szName, fld.v.f);
			break;
		case SFT_BUILDING:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumBuildingInfos()) ? GC.getBuildingInfo((BuildingTypes)fld.v.i).getType() : "?");
			break;
		case SFT_UNIT:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumUnitInfos()) ? GC.getUnitInfo((UnitTypes)fld.v.i).getType() : "?");
			break;
		case SFT_TECH:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumTechInfos()) ? GC.getTechInfo((TechTypes)fld.v.i).getType() : "?");
			break;
		case SFT_BONUS:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumBonusInfos()) ? GC.getBonusInfo((BonusTypes)fld.v.i).getType() : "?");
			break;
		case SFT_DENIAL:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumDenialInfos()) ? GC.getDenialInfo((DenialTypes)fld.v.i).getType() : "none");
			break;
		case SFT_EVENT:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumEventInfos()) ? GC.getEventInfo((EventTypes)fld.v.i).getType() : "?");
			break;
		case SFT_PLAYER_STATUS:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < NUM_PLAYER_STATUSES) ? PLAYER_STATUS_NAMES[fld.v.i] : "?");
			break;
		case SFT_CITY_STATUS:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < NUM_CITY_STATUSES) ? CITY_STATUS_NAMES[fld.v.i] : "?");
			break;
		case SFT_UNIT_STATUS:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < NUM_UNIT_STATUSES) ? UNIT_STATUS_NAMES[fld.v.i] : "?");
			break;
		case SFT_IMPROVEMENT:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumImprovementInfos()) ? GC.getImprovementInfo((ImprovementTypes)fld.v.i).getType() : "?");
			break;
		case SFT_PROMOTION:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumPromotionInfos()) ? GC.getPromotionInfo((PromotionTypes)fld.v.i).getType() : "?");
			break;
		case SFT_UNITCOMBAT:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumUnitCombatInfos()) ? GC.getUnitCombatInfo((UnitCombatTypes)fld.v.i).getType() : "?");
			break;
		case SFT_RELIGION:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumReligionInfos()) ? GC.getReligionInfo((ReligionTypes)fld.v.i).getType() : "?");
			break;
		case SFT_CORPORATION:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumCorporationInfos()) ? GC.getCorporationInfo((CorporationTypes)fld.v.i).getType() : "?");
			break;
		case SFT_FEATURE:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumFeatureInfos()) ? GC.getFeatureInfo((FeatureTypes)fld.v.i).getType() : "?");
			break;
		case SFT_TERRAIN:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumTerrainInfos()) ? GC.getTerrainInfo((TerrainTypes)fld.v.i).getType() : "?");
			break;
		case SFT_CIVIC:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumCivicInfos()) ? GC.getCivicInfo((CivicTypes)fld.v.i).getType() : "?");
			break;
		case SFT_PROJECT:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumProjectInfos()) ? GC.getProjectInfo((ProjectTypes)fld.v.i).getType() : "?");
			break;
		case SFT_SPECIALIST:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumSpecialistInfos()) ? GC.getSpecialistInfo((SpecialistTypes)fld.v.i).getType() : "?");
			break;
		case SFT_TRAIT:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumTraitInfos()) ? GC.getTraitInfo((TraitTypes)fld.v.i).getType() : "?");
			break;
		case SFT_ROUTE:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumRouteInfos()) ? GC.getRouteInfo((RouteTypes)fld.v.i).getType() : "?");
			break;
		case SFT_PROPERTY:
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < GC.getNumPropertyInfos()) ? GC.getPropertyInfo((PropertyTypes)fld.v.i).getType() : "?");
			break;
		case SFT_COMMERCE:
			// CommerceTypes is a FIXED engine enum, so its bound is NUM_COMMERCE_TYPES, not a getNumXInfos() count.
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName,
				(fld.v.i >= 0 && fld.v.i < NUM_COMMERCE_TYPES) ? GC.getCommerceInfo((CommerceTypes)fld.v.i).getType() : "?");
			break;
		case SFT_PLAYER:
			// Instance name + raw id, BOTH (owner 2026-06-19): name=human readability, (id)=stable machine join-key for the
			// primary consumers (AI agents during shadow-verify + StoneBase). Resolved LIVE here, which is exact + safe:
			// onEvent renders synchronously on the GAME thread, so this touches no live object off-thread and captures the
			// name as-of-emit. m_iID is serialized (stable across load), so keying on the id holds across a reload too.
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%S(%d)", szName,
				(fld.v.i >= 0 && fld.v.i < MAX_PLAYERS) ? GET_PLAYER((PlayerTypes)fld.v.i).getName() : L"?", fld.v.i);
			break;
		case SFT_STR:  // borrowed narrow string pointer (no copy); valid because render is synchronous at emit
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%s", szName, (fld.v.s != NULL) ? fld.v.s : "?");
			break;
		case SFT_WSTR: // borrowed wide string pointer (no copy)
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%S", szName, (fld.v.w != NULL) ? fld.v.w : L"?");
			break;
		default: // SFT_INT / SFT_BOOL -> the raw int
			m = _snprintf(szBuf + n, iBufSize - n, " %s=%d", szName, fld.v.i);
			break;
		}
		if (m <= 0) break;
		n += m;
	}
	szBuf[iBufSize - 1] = '\0';
}

class CvSpineLogConsumer : public IEventConsumer
{
public:
	// BROAD: logging sees every kind (the tally is the SELECTIVE counterpart). SAVELOAD included -- the load record
	// is a LOG of loading, and logging is exactly the consumer it is for.
	int wantedKinds() const
	{
		return (1 << EVENTKIND_DOMAIN) | (1 << EVENTKIND_SAVELOAD)
			| (1 << EVENTKIND_DIAGNOSTIC) | (1 << EVENTKIND_TRACE);
	}

	void onEvent(const CvSpineEvent& kEvent)
	{
		// ONE render path, no per-event string here (event-spine.md the C++ shape). EVERY event -- the [SPINE] DOMAIN
		// state-changes + count/name + the load bracket, and the [HAI]/[MODIFIER]/... DIAGNOSTIC domains -- renders
		// through its domain's REGISTERED prefix + field-info resolvers via spineRenderEventLine. The costly index->text
		// formatting lives here, only when the gate is on. Gated by the event's OWN surveillance level (1 Telescreen ..
		// 4 Thought Police; the [SPINE] load bracket uses 0 so it always logs, since GAME_LOAD_STARTED fires before the
		// BUG log level is pushed). Every emit endpoint tags its domain, so an untagged (SD_NONE) event never occurs in
		// practice; spineRenderEventLine's generic prefix/field fallback keeps even that case readable, not crashing.
		if (gPlayerLogLevel < kEvent.iLevel) return;
		char szBuf[512];
		spineRenderEventLine(szBuf, sizeof(szBuf), kEvent);
		// Off-thread file write (owner 2026-07-16): render game-thread (live-object name resolution), enqueue,
		// the CvLogWriter thread does the disk I/O -- and its per-batch flush keeps the file READABLE while the
		// game runs. Per-domain file ([HAI] -> HunterAI.log; [SPINE] -> Cascade.log).
		CvLogWriter::write(spineDomainFile(kEvent.iDomainTag), szBuf);
	}
};

static CvSpineLogConsumer s_cascadeLogConsumer;

// ===================== the /events STREAM consumer =====================
// /events is its OWN spine consumer (owner ruling: never a tee inside the logging consumer -- that chained
// stream visibility to the FILE gate, so a quiet gPlayerLogLevel silently starved the stream). DOMAIN events --
// the FACTS the machine consumers see, and the out-of-process replay feed (event-spine.md) -- stream
// UNCONDITIONALLY whenever the HTTP server is up. DIAGNOSTIC/TRACE lines stream at the stream's OWN verbosity
// knob (gStreamLogLevel / Autolog__LogLevelStream), fully decoupled from file logging: streaming everything
// never requires opening the level-4 file firehose. The not-yet-spine BBAI helpers keep their own
// streamLogTee until each domain retires onto the spine (observability.md target consolidation).
class CvSpineStreamConsumer : public IEventConsumer
{
public:
	int wantedKinds() const
	{
		return (1 << EVENTKIND_DOMAIN) | (1 << EVENTKIND_SAVELOAD)
			| (1 << EVENTKIND_DIAGNOSTIC) | (1 << EVENTKIND_TRACE);
	}

	void onEvent(const CvSpineEvent& kEvent)
	{
		if (!CvHttpServer::isEnabled()) return;
		// Only DOMAIN streams unconditionally. SAVELOAD rides gStreamLogLevel like the trace kinds -- deliberately,
		// because the load record is the highest-volume stream in the engine and must not spend the bounded SSE
		// slots during ordinary play.
		if (kEvent.eKind != EVENTKIND_DOMAIN && gStreamLogLevel < kEvent.iLevel) return;
		char szBuf[512];
		spineRenderEventLine(szBuf, sizeof(szBuf), kEvent);
		CvHttpServer::publishEvent("log", szBuf);
	}
};

static CvSpineStreamConsumer s_cascadeStreamConsumer;

// ===================== the [SPINE] DOMAIN's own render registration =====================
// The spine's DOMAIN events (the per-source state-changes, the empire counts, name-change, the grant triggers, and
// the load bracket) all render through the SAME registered-prefix path every other domain uses (event-spine.md the
// C++ shape) -- a line PREFIX per eventId + a field-info resolver for its LOCAL field tags -- never an inline
// per-event string in the consumer. The DOMAIN ints (iType/iA/iB/iC) still ride for grants/cache; these fields are
// the readable render twin (the struct carries both payloads).

// The [SPINE] domain's LOCAL field tags (the eTag passed to addI). Domain-local per the per-domain isolation rule --
// the spine holds no global field registry; spineDomainFieldInfo below maps each to (name, render-type).
enum SpineDomainField
{
	SPF_BUILDING = 0, SPF_UNIT, SPF_RELIGION, SPF_CORPORATION, SPF_BONUS, SPF_SPECIALIST,
	SPF_TECH, SPF_TRAIT, SPF_CIVIC, SPF_PROJECT, SPF_IMPROVEMENT, SPF_TERRAIN, SPF_FEATURE, SPF_ROUTE,
	SPF_OWNER, SPF_OLD_OWNER, SPF_NEW_OWNER,
	SPF_CITY, SPF_PLOT, SPF_OLD_CITY, SPF_NEW_CITY,
	// the plot's derived verdict crossing: WHICH CASC_PRED_* bit moved (the direction is the event's own id)
	SPF_PREDICATE,
	SPF_DELTA, SPF_HAS, SPF_VALUE, SPF_COUNT, SPF_ON,
	// The generic old->new pair, for a fact whose value is a bare engine enum with no info table to resolve
	// (PlotTypes, LandmarkTypes): the event PREFIX already names WHICH value it is, so the field stays generic.
	SPF_OLD_VALUE, SPF_NEW_VALUE,
	SPF_NAME_KIND, SPF_ENTITY_ID, SPF_NAME,
	// the [CASCADE] invalidate observability fields
	SPF_SCOPE, SPF_ID, SPF_PKG, SPF_SRC,
	SPF_HERITAGE, SPF_ERA, SPF_TAGS, SPF_COMMERCE,
	// the property fact: WHAT changed + WHICH KIND of object carries it (the kind is what makes SPF_ID readable)
	SPF_PROPERTY, SPF_OBJECT_KIND,
	// the game-option fact: WHICH option + which id SPACE it speaks (the space is what makes the id readable),
	// and the difficulty fact's handicap
	SPF_OPTION, SPF_OPTION_SPACE, SPF_HANDICAP,
	// the global-define fact: the string KEY (a define has no id space, so the name IS the identity) + the
	// float/string value forms the DOMAIN ints cannot carry
	SPF_DEFINE, SPF_VALUE_F, SPF_VALUE_STR,
	// the unit plane's two dirty triggers + the scoped ids the non-city/plot facts hang on
	SPF_PROMOTION, SPF_UNITCOMBAT, SPF_UNIT_ID, SPF_TEAM, SPF_AREA, SPF_TIMER,
	// the combat fact's SECOND party: a resolved combat has two units, and the five DOMAIN ints hold the winner
	// plus the loser's id only, so the loser's type and owner ride here
	SPF_LOSER_UNIT, SPF_LOSER_UNIT_ID, SPF_LOSER_OWNER,
	//	The WINNER's health across the combat it just won. combatResult names who won and nothing about what it
	//	cost, so "did the winner take damage" was not answerable from any surface -- and a value not on the
	//	surface is not verifiable (validation.md). BEFORE is the pre-combat snapshot updateCombat takes just
	//	ahead of resolveCombat, so BEFORE == AFTER on a win means the winner took none.
	SPF_WINNER_DAMAGE_BEFORE, SPF_WINNER_DAMAGE_AFTER, SPF_WINNER_MAX_HP,
	// the event set off, and the pick among its choices
	SPF_EVENT, SPF_CHOICE,
	// the traded-item fact: WHAT moved and BETWEEN WHOM, plus the deal it belonged to (correlation only, so a
	// reader can see several items ending together because one agreement was cancelled).
	// ⚠ SPF_TRADE_DATA is SFT_INT deliberately: it is a BONUS only for TRADE_RESOURCES and a tech / city / unit
	// id for the other item types, so a typed declaration would render one registry's id out of another's table.
	SPF_TRADE_ITEM, SPF_TRADE_DATA, SPF_FROM_PLAYER, SPF_TO_PLAYER, SPF_DEAL,
	// The DEAL pair's two parties. Deliberately not SPF_FROM_/TO_PLAYER: an agreement has no direction, and a
	// demand is simply a deal whose items all flow one way.
	SPF_FIRST_PLAYER, SPF_SECOND_PLAYER,
	// The AMENITY_* classification id a city amenity crossing names. SFT_INT: it is a runtime-minted OPEN-registry
	// id with no SFT kind of its own, so the consumer resolves the name (event-spine.md: carry entity IDs).
	SPF_AMENITY,
	// The POLICY_* classification id an empire policy fact names, SFT_INT for the same reason as SPF_AMENITY.
	SPF_POLICY,
	// the SAVELOAD block fact: WHICH serialized block, and how many records it carried
	SPF_BLOCK,
	// the DIPLOMATIC REFUSAL an AI gave when asked whether it would still trade an item (SFT_DENIAL, NO_DENIAL = none)
	SPF_DENIAL,
	// WHICH leg of a multi-clause verdict fired, as its own name. A verdict reached through an OR of several
	// conditions is unattributable from the outcome alone -- the deal-verify cancel is the worked case: four
	// independent legs all end in one kill(), so "109 deals died" says nothing about WHY until the leg is named.
	SPF_REASON,
	// the load-pipeline diagnostic fields (SEVT_LOAD_PIPELINE)
	SPF_MS_REBUILD, SPF_MS_FIXPOINT, SPF_PASSES, SPF_MS_PLOTWARM, SPF_MS_PKGWARM,
	SPF_FLIPS, SPF_CONVERGED, SPF_VERIFY_CATCH, SPF_MS_FIX_ENSURE, SPF_MS_FIX_PROCESS,
	// WHICH status a status fact is about, per scope (each scope has its own status enum)
	SPF_PLAYER_STATUS, SPF_CITY_STATUS, SPF_UNIT_STATUS
};

// The constant line PREFIX for each spine DOMAIN eventId ("[SPINE/<SCOPE>] <eventName>"). The variable fields
// follow as name=value (spineRenderEventLine).
// ⛔ THE TAG CARRIES THE FACT'S OWN SCOPE, and it is the filtering axis: the reseed announces every fact the save
// contains, so on a large save the spine is the overwhelming majority of the log and one flat [SPINE] tag cannot
// be narrowed to the plane under investigation. The scope is taken from the event's own name (cityBuildingAdded
// is CITY, plotTerrainAdded is PLOT), so a new event inherits its tag by being named for its subject.
// ⚠ An id with no mapping keeps the bare [SPINE] rather than being filed under a scope it does not have.
static const char* spineDomainPrefix(int iEventId)
{
	switch (iEventId)
	{
	case SEVT_GAME_LOAD_STARTED:                return "[SPINE/GAME] gameLoadStarted";
	case SEVT_GAME_LOAD_FINISHED:               return "[SPINE/GAME] gameLoadFinished";
	case SEVT_TURN_STARTED:                     return "[SPINE/GAME] turnStarted";
	case SEVT_TURN_ENDED:                       return "[SPINE/GAME] turnEnded";
	case SEVT_GAME_OPTION_ADDED:                return "[SPINE/GAME] gameOptionAdded";
	case SEVT_GAME_OPTION_REMOVED:              return "[SPINE/GAME] gameOptionRemoved";
	case SEVT_GAME_HANDICAP_ADDED:              return "[SPINE/GAME] gameHandicapAdded";
	case SEVT_GAME_HANDICAP_REMOVED:            return "[SPINE/GAME] gameHandicapRemoved";
	case SEVT_GAME_GLOBAL_DEFINE_ADDED:         return "[SPINE/GAME] gameGlobalDefineAdded";
	case SEVT_GAME_GLOBAL_DEFINE_REMOVED:       return "[SPINE/GAME] gameGlobalDefineRemoved";
	case SEVT_WORLD_UNIT_CREATED_COUNT_ADDED:   return "[SPINE/WORLD] worldUnitCreatedCountAdded";
	case SEVT_AREAS_RECALCULATED:               return "[SPINE/WORLD] areasRecalculated";
	case SEVT_TEAM_MEMBER_ADDED:                return "[SPINE/TEAM] teamMemberAdded";
	case SEVT_TEAM_MEMBER_REMOVED:              return "[SPINE/TEAM] teamMemberRemoved";
	case SEVT_TEAM_BONUS_REVEALED_ADDED:        return "[SPINE/TEAM] teamBonusRevealedAdded";
	case SEVT_TEAM_BONUS_REVEALED_REMOVED:      return "[SPINE/TEAM] teamBonusRevealedRemoved";
	case SEVT_EMPIRE_TECH_ADDED:                return "[SPINE/EMPIRE] empireTechAdded";
	case SEVT_EMPIRE_TECH_REMOVED:              return "[SPINE/EMPIRE] empireTechRemoved";
	case SEVT_EMPIRE_TRAIT_ADDED:               return "[SPINE/EMPIRE] empireTraitAdded";
	case SEVT_EMPIRE_TRAIT_REMOVED:             return "[SPINE/EMPIRE] empireTraitRemoved";
	case SEVT_EMPIRE_PROJECT_ADDED:             return "[SPINE/EMPIRE] empireProjectAdded";
	case SEVT_EMPIRE_PROJECT_REMOVED:           return "[SPINE/EMPIRE] empireProjectRemoved";
	case SEVT_EMPIRE_POLICY_ADDED:              return "[SPINE/EMPIRE] empirePolicyAdded";
	case SEVT_EMPIRE_POLICY_REMOVED:            return "[SPINE/EMPIRE] empirePolicyRemoved";
	case SEVT_EMPIRE_HERITAGE_ADDED:            return "[SPINE/EMPIRE] empireHeritageAdded";
	case SEVT_EMPIRE_HERITAGE_REMOVED:          return "[SPINE/EMPIRE] empireHeritageRemoved";
	case SEVT_EMPIRE_STATE_RELIGION_ADDED:      return "[SPINE/EMPIRE] empireStateReligionAdded";
	case SEVT_EMPIRE_STATE_RELIGION_REMOVED:    return "[SPINE/EMPIRE] empireStateReligionRemoved";
	case SEVT_EMPIRE_STATUS_ADDED:              return "[SPINE/EMPIRE] empireStatusAdded";
	case SEVT_EMPIRE_STATUS_REMOVED:            return "[SPINE/EMPIRE] empireStatusRemoved";
	case SEVT_EMPIRE_TURN_STARTED:              return "[SPINE/EMPIRE] empireTurnStarted";
	case SEVT_EMPIRE_TURN_ENDED:                return "[SPINE/EMPIRE] empireTurnEnded";
	case SEVT_CITIES_TURN_STARTED:              return "[SPINE/EMPIRE] citiesTurnStarted";
	case SEVT_CITIES_TURN_ENDED:                return "[SPINE/EMPIRE] citiesTurnEnded";
	case SEVT_UNITS_TURN_STARTED:               return "[SPINE/EMPIRE] unitsTurnStarted";
	case SEVT_UNITS_TURN_ENDED:                 return "[SPINE/EMPIRE] unitsTurnEnded";
	case SEVT_EMPIRE_REBEL_ADDED:               return "[SPINE/EMPIRE] empireRebelAdded";
	case SEVT_EMPIRE_REBEL_REMOVED:             return "[SPINE/EMPIRE] empireRebelRemoved";
	case SEVT_EMPIRE_MODDER_OPTION_ADDED:       return "[SPINE/EMPIRE] empireModderOptionAdded";
	case SEVT_EMPIRE_MODDER_OPTION_REMOVED:     return "[SPINE/EMPIRE] empireModderOptionRemoved";
	case SEVT_EMPIRE_ERA_ADDED:                 return "[SPINE/EMPIRE] empireEraAdded";
	case SEVT_EMPIRE_ERA_REMOVED:               return "[SPINE/EMPIRE] empireEraRemoved";
	case SEVT_EMPIRE_HANDICAP_ADDED:            return "[SPINE/EMPIRE] empireHandicapAdded";
	case SEVT_EMPIRE_HANDICAP_REMOVED:          return "[SPINE/EMPIRE] empireHandicapRemoved";
	case SEVT_EMPIRE_NUKES_ENABLED_ADDED:       return "[SPINE/EMPIRE] empireNukesEnabledAdded";
	case SEVT_EMPIRE_NUKES_ENABLED_REMOVED:     return "[SPINE/EMPIRE] empireNukesEnabledRemoved";
	case SEVT_EMPIRE_COMMERCE_PERCENT_ADDED:    return "[SPINE/EMPIRE] empireCommercePercentAdded";
	case SEVT_EMPIRE_COMMERCE_PERCENT_REMOVED:  return "[SPINE/EMPIRE] empireCommercePercentRemoved";
	case SEVT_EMPIRE_CAPITAL_ADDED:             return "[SPINE/EMPIRE] empireCapitalAdded";
	case SEVT_EMPIRE_CAPITAL_REMOVED:           return "[SPINE/EMPIRE] empireCapitalRemoved";
	case SEVT_EMPIRE_BUILDING_COUNT_ADDED:      return "[SPINE/EMPIRE] empireBuildingCountAdded";
	case SEVT_EMPIRE_BUILDING_COUNT_REMOVED:    return "[SPINE/EMPIRE] empireBuildingCountRemoved";
	case SEVT_EMPIRE_UNIT_COUNT_ADDED:          return "[SPINE/EMPIRE] empireUnitCountAdded";
	case SEVT_EMPIRE_UNIT_COUNT_REMOVED:        return "[SPINE/EMPIRE] empireUnitCountRemoved";
	case SEVT_EMPIRE_CITY_COUNT_ADDED:          return "[SPINE/EMPIRE] empireCityCountAdded";
	case SEVT_EMPIRE_CITY_COUNT_REMOVED:        return "[SPINE/EMPIRE] empireCityCountRemoved";
	case SEVT_CITY_GOVERNMENT_CENTER_DISTANCE_ADDED:   return "[SPINE/CITY] cityGovernmentCenterDistanceAdded";
	case SEVT_CITY_GOVERNMENT_CENTER_DISTANCE_REMOVED: return "[SPINE/CITY] cityGovernmentCenterDistanceRemoved";
	case SEVT_CITY_AREA_SIZE_ADDED:             return "[SPINE/CITY] cityAreaSizeAdded";
	case SEVT_CITY_AREA_SIZE_REMOVED:           return "[SPINE/CITY] cityAreaSizeRemoved";
	case SEVT_PLOT_EVENT_YIELD_ADDED:           return "[SPINE/PLOT] plotEventYieldAdded";
	case SEVT_PLOT_EVENT_YIELD_REMOVED:         return "[SPINE/PLOT] plotEventYieldRemoved";
	case SEVT_CITY_BUILDING_ADDED:              return "[SPINE/CITY] cityBuildingAdded";
	case SEVT_CITY_BUILDING_REMOVED:            return "[SPINE/CITY] cityBuildingRemoved";
	case SEVT_CITY_BUILDING_ACTIVATED:          return "[SPINE/CITY] cityBuildingActivated";
	case SEVT_CITY_BUILDING_DORMANTED:          return "[SPINE/CITY] cityBuildingDormanted";
	case SEVT_EMPIRE_BUILDING_ADDED:            return "[SPINE/EMPIRE] empireBuildingAdded";
	case SEVT_EMPIRE_BUILDING_REMOVED:          return "[SPINE/EMPIRE] empireBuildingRemoved";
	case SEVT_EMPIRE_BUILDING_ACTIVATED:        return "[SPINE/EMPIRE] empireBuildingActivated";
	case SEVT_EMPIRE_BUILDING_DORMANTED:        return "[SPINE/EMPIRE] empireBuildingDormanted";
	case SEVT_CITY_BUILDING_OBSOLETED_ADDED:    return "[SPINE/CITY] cityBuildingObsoletedAdded";
	case SEVT_CITY_BUILDING_OBSOLETED_REMOVED:  return "[SPINE/CITY] cityBuildingObsoletedRemoved";
	case SEVT_CITY_RELIGION_ADDED:              return "[SPINE/CITY] cityReligionAdded";
	case SEVT_CITY_RELIGION_REMOVED:            return "[SPINE/CITY] cityReligionRemoved";
	case SEVT_CITY_CORPORATION_ADDED:           return "[SPINE/CITY] cityCorporationAdded";
	case SEVT_CITY_CORPORATION_REMOVED:         return "[SPINE/CITY] cityCorporationRemoved";
	case SEVT_CITY_CORPORATION_ACTIVE_ADDED:    return "[SPINE/CITY] cityCorporationActiveAdded";
	case SEVT_CITY_CORPORATION_ACTIVE_REMOVED:  return "[SPINE/CITY] cityCorporationActiveRemoved";
	case SEVT_CITY_BONUS_ADDED:                 return "[SPINE/CITY] cityBonusAdded";
	case SEVT_CITY_BONUS_REMOVED:               return "[SPINE/CITY] cityBonusRemoved";
	case SEVT_CITY_VICINITY_BONUS_ADDED:        return "[SPINE/CITY] cityVicinityBonusAdded";
	case SEVT_CITY_VICINITY_BONUS_REMOVED:      return "[SPINE/CITY] cityVicinityBonusRemoved";
	case SEVT_CITY_POPULATION_ADDED:            return "[SPINE/CITY] cityPopulationAdded";
	case SEVT_CITY_POPULATION_REMOVED:          return "[SPINE/CITY] cityPopulationRemoved";
	case SEVT_CITY_SPECIALIST_ADDED:            return "[SPINE/CITY] citySpecialistAdded";
	case SEVT_CITY_SPECIALIST_REMOVED:          return "[SPINE/CITY] citySpecialistRemoved";
	case SEVT_CITY_POWER_ADDED:                 return "[SPINE/CITY] cityPowerAdded";
	case SEVT_CITY_POWER_REMOVED:               return "[SPINE/CITY] cityPowerRemoved";
	case SEVT_CITY_STATUS_ADDED:                return "[SPINE/CITY] cityStatusAdded";
	case SEVT_CITY_STATUS_REMOVED:              return "[SPINE/CITY] cityStatusRemoved";
	case SEVT_UNIT_STATUS_ADDED:                return "[SPINE/UNIT] unitStatusAdded";
	case SEVT_UNIT_STATUS_REMOVED:              return "[SPINE/UNIT] unitStatusRemoved";
	case SEVT_CITY_AMENITY_ADDED:               return "[SPINE/CITY] cityAmenityAdded";
	case SEVT_CITY_AMENITY_REMOVED:             return "[SPINE/CITY] cityAmenityRemoved";
	case SEVT_CITY_HOLY_CITY_ADDED:             return "[SPINE/CITY] cityHolyCityAdded";
	case SEVT_CITY_HOLY_CITY_REMOVED:           return "[SPINE/CITY] cityHolyCityRemoved";
	case SEVT_CITY_HEADQUARTERS_ADDED:          return "[SPINE/CITY] cityHeadquartersAdded";
	case SEVT_CITY_HEADQUARTERS_REMOVED:        return "[SPINE/CITY] cityHeadquartersRemoved";
	case SEVT_CITY_CULTURE_LEVEL_ADDED:         return "[SPINE/CITY] cityCultureLevelAdded";
	case SEVT_CITY_CULTURE_LEVEL_REMOVED:       return "[SPINE/CITY] cityCultureLevelRemoved";
	case SEVT_CITY_OWNER_ADDED:                 return "[SPINE/CITY] cityOwnerAdded";
	case SEVT_CITY_OWNER_REMOVED:               return "[SPINE/CITY] cityOwnerRemoved";
	case SEVT_CITY_NETWORK_ADDED:               return "[SPINE/CITY] cityNetworkAdded";
	case SEVT_CITY_NETWORK_REMOVED:             return "[SPINE/CITY] cityNetworkRemoved";
	case SEVT_CITY_ORDER_ADDED:                 return "[SPINE/CITY] cityOrderAdded";
	case SEVT_CITY_ORDER_REMOVED:               return "[SPINE/CITY] cityOrderRemoved";
	case SEVT_CITY_FOUNDED:                     return "[SPINE/CITY] cityFounded";
	case SEVT_PLOT_TERRAIN_ADDED:               return "[SPINE/PLOT] plotTerrainAdded";
	case SEVT_PLOT_TERRAIN_REMOVED:             return "[SPINE/PLOT] plotTerrainRemoved";
	case SEVT_PLOT_FEATURE_ADDED:               return "[SPINE/PLOT] plotFeatureAdded";
	case SEVT_PLOT_FEATURE_REMOVED:             return "[SPINE/PLOT] plotFeatureRemoved";
	case SEVT_PLOT_IMPROVEMENT_ADDED:           return "[SPINE/PLOT] plotImprovementAdded";
	case SEVT_PLOT_IMPROVEMENT_REMOVED:         return "[SPINE/PLOT] plotImprovementRemoved";
	case SEVT_PLOT_ROUTE_ADDED:                 return "[SPINE/PLOT] plotRouteAdded";
	case SEVT_PLOT_ROUTE_REMOVED:               return "[SPINE/PLOT] plotRouteRemoved";
	case SEVT_PLOT_BONUS_ADDED:                 return "[SPINE/PLOT] plotBonusAdded";
	case SEVT_PLOT_BONUS_REMOVED:               return "[SPINE/PLOT] plotBonusRemoved";
	case SEVT_PLOT_TYPE_ADDED:                  return "[SPINE/PLOT] plotTypeAdded";
	case SEVT_PLOT_TYPE_REMOVED:                return "[SPINE/PLOT] plotTypeRemoved";
	case SEVT_PLOT_LANDMARK_ADDED:              return "[SPINE/PLOT] plotLandmarkAdded";
	case SEVT_PLOT_LANDMARK_REMOVED:            return "[SPINE/PLOT] plotLandmarkRemoved";
	case SEVT_PLOT_RIVER_ADDED:                 return "[SPINE/PLOT] plotRiverAdded";
	case SEVT_PLOT_RIVER_REMOVED:               return "[SPINE/PLOT] plotRiverRemoved";
	case SEVT_PLOT_IRRIGATION_ADDED:            return "[SPINE/PLOT] plotIrrigationAdded";
	case SEVT_PLOT_IRRIGATION_REMOVED:          return "[SPINE/PLOT] plotIrrigationRemoved";
	case SEVT_PLOT_OWNER_ADDED:                 return "[SPINE/PLOT] plotOwnerAdded";
	case SEVT_PLOT_OWNER_REMOVED:               return "[SPINE/PLOT] plotOwnerRemoved";
	case SEVT_PLOT_WORKING_CITY_ADDED:          return "[SPINE/PLOT] plotWorkingCityAdded";
	case SEVT_PLOT_WORKING_CITY_REMOVED:        return "[SPINE/PLOT] plotWorkingCityRemoved";
	case SEVT_PLOT_WORKED_ADDED:                return "[SPINE/PLOT] plotWorkedAdded";
	case SEVT_PLOT_WORKED_REMOVED:              return "[SPINE/PLOT] plotWorkedRemoved";
	case SEVT_PLOT_CITY_ADDED:                  return "[SPINE/PLOT] plotCityAdded";
	case SEVT_PLOT_CITY_REMOVED:                return "[SPINE/PLOT] plotCityRemoved";
	case SEVT_PLOT_PREDICATE_ADDED:             return "[SPINE/PLOT] plotPredicateAdded";
	case SEVT_PLOT_PREDICATE_REMOVED:           return "[SPINE/PLOT] plotPredicateRemoved";
	case SEVT_PLOT_SERVED_BONUS_ADDED:          return "[SPINE/PLOT] plotServedBonusAdded";
	case SEVT_PLOT_SERVED_BONUS_REMOVED:        return "[SPINE/PLOT] plotServedBonusRemoved";
	case SEVT_PLOT_BONUS_REVEALED_ADDED:        return "[SPINE/PLOT] plotBonusRevealedAdded";
	case SEVT_PLOT_BONUS_REVEALED_REMOVED:      return "[SPINE/PLOT] plotBonusRevealedRemoved";
	case SEVT_PLOT_WORKABLE_BY_ADDED:           return "[SPINE/PLOT] plotWorkableByAdded";
	case SEVT_PLOT_WORKABLE_BY_REMOVED:         return "[SPINE/PLOT] plotWorkableByRemoved";
	case SEVT_PLOTGROUP_BONUS_ADDED:            return "[SPINE/PLOTGROUP] plotgroupBonusAdded";
	case SEVT_PLOTGROUP_BONUS_REMOVED:          return "[SPINE/PLOTGROUP] plotgroupBonusRemoved";
	case SEVT_AREA_TILE_ADDED:                  return "[SPINE/WORLD] areaTileAdded";
	case SEVT_AREA_TILE_REMOVED:                return "[SPINE/WORLD] areaTileRemoved";
	case SEVT_UNIT_CREATED:                     return "[SPINE/UNIT] unitCreated";
	case SEVT_UNIT_KILLED:                      return "[SPINE/UNIT] unitKilled";
	case SEVT_UNIT_AREA_ADDED:                  return "[SPINE/UNIT] unitAreaAdded";
	case SEVT_UNIT_AREA_REMOVED:                return "[SPINE/UNIT] unitAreaRemoved";
	case SEVT_UNIT_MILITARY_WORTH_ADDED:        return "[SPINE/UNIT] unitMilitaryWorthAdded";
	case SEVT_UNIT_MILITARY_WORTH_REMOVED:      return "[SPINE/UNIT] unitMilitaryWorthRemoved";
	case SEVT_UNIT_WORTH_ADDED:                 return "[SPINE/UNIT] unitWorthAdded";
	case SEVT_UNIT_WORTH_REMOVED:               return "[SPINE/UNIT] unitWorthRemoved";
	case SEVT_UNIT_DEATH_SCHEDULE_ADDED:        return "[SPINE/UNIT] unitDeathScheduleAdded";
	case SEVT_UNIT_DEATH_SCHEDULE_REMOVED:      return "[SPINE/UNIT] unitDeathScheduleRemoved";
	case SEVT_UNIT_ENTERED_CITY:                return "[SPINE/UNIT] unitEnteredCity";
	case SEVT_UNIT_LEFT_CITY:                   return "[SPINE/UNIT] unitLeftCity";
	case SEVT_COMBAT_RESULT:                    return "[SPINE/UNIT] combatResult";
	case SEVT_UNIT_PROMOTION_ADDED:             return "[SPINE/UNIT] unitPromotionAdded";
	case SEVT_UNIT_PROMOTION_REMOVED:           return "[SPINE/UNIT] unitPromotionRemoved";
	case SEVT_UNIT_COMBAT_ADDED:                return "[SPINE/UNIT] unitCombatAdded";
	case SEVT_UNIT_COMBAT_REMOVED:              return "[SPINE/UNIT] unitCombatRemoved";
	case SEVT_PROPERTY_ADDED:                   return "[SPINE/PROPERTY] propertyAdded";
	case SEVT_PROPERTY_REMOVED:                 return "[SPINE/PROPERTY] propertyRemoved";
	case SEVT_CITY_PROPERTY_BAND_ADDED:         return "[SPINE/CITY] cityPropertyBandAdded";
	case SEVT_CITY_PROPERTY_BAND_REMOVED:       return "[SPINE/CITY] cityPropertyBandRemoved";
	case SEVT_TECH_ACQUIRED:                    return "[SPINE/EMPIRE] techAcquired";
	case SEVT_RELIGION_FOUNDED:                 return "[SPINE/EMPIRE] religionFounded";
	case SEVT_CIVIC_ADOPTED:                    return "[SPINE/EMPIRE] civicAdopted";
	case SEVT_PLAYER_INIT:                      return "[SPINE/EMPIRE] playerInit";
	case SEVT_EVENT_SET_OFF:                    return "[SPINE/EMPIRE] eventSetOff";
	case SEVT_EVENT_CHOICE_MADE:                return "[SPINE/EMPIRE] eventChoiceMade";
	case SEVT_NAME_CHANGE:                      return "[SPINE/GAME] nameChange";
	case SEVT_CITY_BUILDING_PROCESSED:          return "[SPINE/CITY] cityBuildingProcessed";
	case SEVT_LOAD_PIPELINE:                    return "[SPINE/GAME] loadPipeline";
	case SEVT_GAME_LOAD_NEVER_FINISHED:         return "[SPINE/GAME] gameLoadNeverFinished";
	case SEVT_SAVELOAD_BLOCK:                   return "[SPINE/SAVELOAD] block";
	case SEVT_SAVELOAD_CENSUS:                  return "[SPINE/SAVELOAD] census";
	case SEVT_DEAL_VERIFY_CANCEL:               return "[SPINE/EMPIRE] dealVerifyCancel";
	case SEVT_DEAL_AI_EVALUATED:                return "[SPINE/EMPIRE] dealAiEvaluated";
	case SEVT_EMPIRE_TRADE_ADDED:               return "[SPINE/EMPIRE] empireTradeAdded";
	case SEVT_EMPIRE_TRADE_REMOVED:             return "[SPINE/EMPIRE] empireTradeRemoved";
	case SEVT_EMPIRE_DEAL_ADDED:                return "[SPINE/EMPIRE] empireDealAdded";
	case SEVT_EMPIRE_DEAL_REMOVED:              return "[SPINE/EMPIRE] empireDealRemoved";
	default:                                 return "[SPINE] ?";
	}
}

// Resolve a [SPINE]-LOCAL field tag to its name + render-type (event-spine.md: field knowledge lives in the domain).
static const char* spineDomainFieldInfo(int iFieldTag, SpineFieldType* peType)
{
	switch (iFieldTag)
	{
	case SPF_BUILDING:    *peType = SFT_BUILDING;    return "building";
	case SPF_UNIT:        *peType = SFT_UNIT;        return "unit";
	case SPF_RELIGION:    *peType = SFT_RELIGION;    return "religion";
	case SPF_CORPORATION: *peType = SFT_CORPORATION; return "corporation";
	case SPF_BONUS:       *peType = SFT_BONUS;       return "bonus";
	case SPF_SPECIALIST:  *peType = SFT_SPECIALIST;  return "specialist";
	case SPF_TECH:        *peType = SFT_TECH;        return "tech";
	case SPF_TRAIT:       *peType = SFT_TRAIT;       return "trait";
	case SPF_CIVIC:       *peType = SFT_CIVIC;       return "civic";
	case SPF_PROJECT:     *peType = SFT_PROJECT;     return "project";
	case SPF_IMPROVEMENT: *peType = SFT_IMPROVEMENT; return "improvement";
	case SPF_TERRAIN:     *peType = SFT_TERRAIN;     return "terrain";
	case SPF_FEATURE:     *peType = SFT_FEATURE;     return "feature";
	case SPF_ROUTE:       *peType = SFT_ROUTE;       return "route";
	case SPF_OWNER:       *peType = SFT_PLAYER;      return "owner";
	case SPF_OLD_OWNER:   *peType = SFT_PLAYER;      return "oldOwner";
	case SPF_NEW_OWNER:   *peType = SFT_PLAYER;      return "newOwner";
	case SPF_CITY:        *peType = SFT_INT;         return "city";
	case SPF_PLOT:        *peType = SFT_INT;         return "plot";
	case SPF_PREDICATE:   *peType = SFT_INT;         return "predicate";
	case SPF_OLD_CITY:    *peType = SFT_INT;         return "oldCity";
	case SPF_NEW_CITY:    *peType = SFT_INT;         return "newCity";
	case SPF_DELTA:       *peType = SFT_INT;         return "delta";
	case SPF_HAS:         *peType = SFT_INT;         return "has";
	case SPF_VALUE:       *peType = SFT_INT;         return "value";
	case SPF_COUNT:       *peType = SFT_INT;         return "count";
	case SPF_ON:          *peType = SFT_INT;         return "on";
	case SPF_DEFINE:        *peType = SFT_STR;       return "define";
	case SPF_VALUE_F:       *peType = SFT_FLOAT;     return "valueF";
	case SPF_VALUE_STR:     *peType = SFT_STR;       return "valueStr";
	case SPF_OPTION:        *peType = SFT_INT;       return "option";
	case SPF_OPTION_SPACE:  *peType = SFT_INT;       return "optionSpace";
	case SPF_HANDICAP:      *peType = SFT_INT;       return "handicap";
	case SPF_OLD_VALUE:   *peType = SFT_INT;         return "oldValue";
	case SPF_NEW_VALUE:   *peType = SFT_INT;         return "newValue";
	case SPF_NAME_KIND:   *peType = SFT_STR;         return "kind";
	case SPF_ENTITY_ID:   *peType = SFT_INT;         return "id";
	case SPF_NAME:        *peType = SFT_WSTR;        return "name";
	case SPF_SCOPE:       *peType = SFT_STR;         return "scope";
	case SPF_ID:          *peType = SFT_INT;         return "id";
	case SPF_PKG:         *peType = SFT_STR;         return "pkg";
	case SPF_SRC:         *peType = SFT_STR;         return "src";
	case SPF_HERITAGE:    *peType = SFT_INT;         return "heritage";
	case SPF_ERA:         *peType = SFT_INT;         return "era";
	case SPF_COMMERCE:    *peType = SFT_COMMERCE;    return "commerce";
	case SPF_PROPERTY:    *peType = SFT_PROPERTY;    return "property";
	case SPF_OBJECT_KIND: *peType = SFT_INT;         return "objectKind";
	case SPF_PROMOTION:   *peType = SFT_PROMOTION;   return "promotion";
	case SPF_UNITCOMBAT:  *peType = SFT_UNITCOMBAT;  return "unitCombat";
	case SPF_UNIT_ID:     *peType = SFT_INT;         return "unitId";
	case SPF_LOSER_UNIT:    *peType = SFT_UNIT;      return "loserUnit";
	case SPF_LOSER_UNIT_ID: *peType = SFT_INT;       return "loserUnitId";
	case SPF_LOSER_OWNER:   *peType = SFT_PLAYER;    return "loserOwner";
	case SPF_WINNER_DAMAGE_BEFORE: *peType = SFT_INT; return "winnerDmgBefore";
	case SPF_WINNER_DAMAGE_AFTER:  *peType = SFT_INT; return "winnerDmgAfter";
	case SPF_WINNER_MAX_HP:        *peType = SFT_INT; return "winnerMaxHP";
	case SPF_EVENT:       *peType = SFT_EVENT;       return "event";
	case SPF_CHOICE:      *peType = SFT_INT;         return "choice";
	case SPF_TRADE_ITEM:  *peType = SFT_INT;         return "item";
	case SPF_TRADE_DATA:  *peType = SFT_INT;         return "data";
	case SPF_FROM_PLAYER: *peType = SFT_PLAYER;      return "fromPlayer";
	case SPF_TO_PLAYER:   *peType = SFT_PLAYER;      return "toPlayer";
	case SPF_DEAL:        *peType = SFT_INT;         return "deal";
	case SPF_FIRST_PLAYER:  *peType = SFT_PLAYER;    return "firstPlayer";
	case SPF_SECOND_PLAYER: *peType = SFT_PLAYER;    return "secondPlayer";
	case SPF_AMENITY:     *peType = SFT_INT;         return "amenity";
	case SPF_POLICY:      *peType = SFT_INT;         return "policy";
	case SPF_BLOCK:       *peType = SFT_STR;         return "block";
	case SPF_REASON:      *peType = SFT_STR;         return "reason";
	case SPF_DENIAL:      *peType = SFT_DENIAL;      return "denial";
	case SPF_TEAM:        *peType = SFT_INT;         return "team";
	case SPF_AREA:        *peType = SFT_INT;         return "area";
	case SPF_TIMER:       *peType = SFT_INT;         return "timer";
	case SPF_TAGS:        *peType = SFT_STR;         return "tags";
	case SPF_MS_REBUILD:  *peType = SFT_INT;         return "networkRebuildMs";
	case SPF_MS_FIXPOINT: *peType = SFT_INT;         return "dormancyFixpointMs";
	case SPF_PASSES:      *peType = SFT_INT;         return "passes";
	case SPF_MS_PLOTWARM: *peType = SFT_INT;         return "plotYieldWarmMs";
	case SPF_MS_PKGWARM:  *peType = SFT_INT;         return "packageWarmMs";
	case SPF_FLIPS:       *peType = SFT_INT;         return "flips";
	case SPF_CONVERGED:   *peType = SFT_INT;         return "converged";
	case SPF_VERIFY_CATCH:*peType = SFT_INT;         return "verifyCatches";
	case SPF_MS_FIX_ENSURE:  *peType = SFT_INT;      return "fixEnsureMs";
	case SPF_MS_FIX_PROCESS: *peType = SFT_INT;      return "fixProcessMs";
	case SPF_PLAYER_STATUS: *peType = SFT_PLAYER_STATUS; return "status";
	case SPF_CITY_STATUS:   *peType = SFT_CITY_STATUS;   return "status";
	case SPF_UNIT_STATUS:   *peType = SFT_UNIT_STATUS;   return "status";
	default:              *peType = SFT_INT;         return NULL;
	}
}

// The short name of a spine event id (strips the "[SPINE/<SCOPE>] " render prefix) -- the invalidate
// observability's `src`.
// ⛔ The strip is GENERIC, not a fixed width: the prefix carries the fact's own scope ([SPINE/CITY],
// [SPINE/PLOT], ...), so a `szPrefix + 8` would return the tail of the tag rather than the event name, and the
// `src` field would silently render as garbage for every scope whose tag is not exactly eight characters.
const char* spineEventName(int iEventId)
{
	const char* szPrefix = spineDomainPrefix(iEventId);
	if (szPrefix != NULL && szPrefix[0] == '[')
	{
		const char* szClose = strchr(szPrefix, ']');
		if (szClose != NULL && szClose[1] == ' ') return szClose + 2;
	}
	return (szPrefix != NULL) ? szPrefix : "?";
}

// The load-end pipeline diagnostic (once per load): stage timings + fixpoint depth, through the ONE registered
// render path -- never an inline log call at the site.
void emitLoadPipeline(int iRebuildMs, int iFixpointMs, int iFixEnsureMs, int iFixProcessMs, int iPasses, int iFlips, int iConverged, int iVerifyCatches, int iPlotWarmMs, int iPackageWarmMs)
{
	CvSpineEvent kEvent(EVENTKIND_DIAGNOSTIC, SD_SPINE, SEVT_LOAD_PIPELINE, 1);
	kEvent.addI(SPF_MS_REBUILD, iRebuildMs).addI(SPF_MS_FIXPOINT, iFixpointMs)
	      .addI(SPF_MS_FIX_ENSURE, iFixEnsureMs).addI(SPF_MS_FIX_PROCESS, iFixProcessMs).addI(SPF_PASSES, iPasses)
	      .addI(SPF_FLIPS, iFlips).addI(SPF_CONVERGED, iConverged).addI(SPF_VERIFY_CATCH, iVerifyCatches)
	      .addI(SPF_MS_PLOTWARM, iPlotWarmMs).addI(SPF_MS_PKGWARM, iPackageWarmMs);
	eventSpine().emit(kEvent);
}


void spineRegisterConsumers()
{
	static bool s_bRegistered = false;
	if (s_bRegistered)
	{
		return;
	}
	s_bRegistered = true;
	// The poor-man's-DI composition root: the BROAD logging consumer. The tally is NOT a consumer -- it READS the
	// object-owned counts on demand (CvCascadeTally.h), so it neither registers here nor needs a load-time seed. The
	// DOMAIN count events still flow to logging (observability) + the future invalidation/offline consumers.
	eventSpine().registerConsumer(&s_cascadeLogConsumer);
	// The /events STREAM consumer -- DOMAIN facts unconditionally, DIAGNOSTIC/TRACE at gStreamLogLevel (its own
	// knob, decoupled from the file gate).
	eventSpine().registerConsumer(&s_cascadeStreamConsumer);
	// The [SPINE] DOMAIN: register its prefix + field-info resolvers so EVERY spine event (state-changes, counts,
	// name-change, grant triggers, the load bracket) renders through the consumer's structured path
	// (spineRenderEventLine), never an inline string. NULL log file => Cascade.log.
	spineRegisterDomain(SD_SPINE, spineDomainPrefix, NULL, spineDomainFieldInfo);
	// ONE consumer PER SYSTEM (docs/specs/enabler.md (enabler and cascade are two separate systems)): the ENABLER's own consumer (load-active -- the
	// reseed's in-read emits BUILD its domains) and the MODIFIER cascade's own consumer (load-active for
	// cache building -- the reseed's emits derive the dirty marks; the first reads after load recompute from
	// current state). Both derive their reactions from their own compiled surfaces; no shared consumer, no
	// hand-wired mutation-site marks.
	// ⛔ REGISTRATION ORDER IS A CONTRACT HERE, not tidiness, and it binds BOTH state-building machines.
	// Consumers are dispatched in registration order, and GAME_LOAD_FINISHED is where the dependency bites:
	//   - the CONTEXT stores BUILD themselves on that event (CityContext buffers the load bracket's membership
	//     facts and drains them through CvCity::onCityPlotChanged -- the plotAttrs reseed), so they go FIRST;
	//   - the ENABLER's load-end pass gates every city, and each gate evaluates its conditions THROUGH those
	//     stores (BuildingEnabler -> getCityContext().fillEvalCtx). Gating ahead of the contexts would evaluate
	//     against EMPTY plotAttrs and empty vicinity sets -- every verdict silently wrong, with nothing to
	//     re-derive it later because a read is a bare fetch and no self-heal exists;
	//   - the MODIFIER's drain rebuilds every package the reseed marked, and a package rebuild evaluates its
	//     conditions against the same stores, so it goes LAST.
	// Contexts -> enabler -> modifier. Anything reading a context store registers AFTER the contexts.
	// ⚖ THE CONTEXTS BAND, and that is a contract rather than a placement: every context store is its own consumer
	// with its own declared interest set (docs/cascade.md §What a context STORES vs FORWARDS (a dictionary is a spine consumer)), so this file carries one line per store -- but
	// every one of them lands HERE, ahead of the enabler, because the enabler's load-end gate pass evaluates
	// through these stores. Order is a property of the band, never of which translation unit happened to
	// initialize first.
	// ⚑ WITHIN the band, PLOT precedes CITY: a plot's bit crossing is what the city folds, so the store that owns
	// the bits sees the substrate fact before the store that counts them.
	plotContextRegisterConsumer();
	cityContextRegisterConsumer();
	amenityContextRegisterConsumer();
	policyContextRegisterConsumer();
	capabilityContextRegisterConsumer();
	traitContextRegisterConsumer();
	demographicsContextRegisterConsumer();
	enablerRegisterConsumer();
	modifierRegisterConsumer();
	// The STATUS ticker reduces every status store on the steps of a player's turn (docs/specs/state.md). It builds
	// no state the machines read; each reduction announces through its scope's status fact, which they consume.
	statusRegisterConsumer();
	// The TRIGGER machine (json.md §5: a grant is a trigger with a null condition) registers LAST, and that is the
	// same contract one line up rather than a separate rule: it READS both of the state-building machines' output --
	// the per-scope CONTEXTS (every entry condition evaluates through getCityContext().fillEvalCtx /
	// getEmpireContext().fillEvalCtx) and the ENABLER's operating-building set (a DORMANT building grants nothing).
	// Registered ahead of them it would evaluate a trigger against stores that have not yet seen the very fact that
	// fired it -- and since the trigger APPLIES (places buildings, spawns units, promotes), a stale read is a wrong
	// grant handed out, not merely a wrong number, with nothing to re-derive it afterwards.
	triggerRegisterConsumer();
	// The PLAYER-ALERT consumer registers LAST, and for the plainest reason on this list: it is a pure OUTPUT.
	// It builds no state, so nothing downstream reads it and its position binds nobody -- but it RENDERS the
	// state the machines above have settled, so running it after them means an alert can never describe a
	// half-applied world ([event-spine.md] § PLAYER ALERTS ARE A SPINE CONSUMER).
	playerAlertsRegisterConsumer();
}

void emitNameChange(int iKind, int iOwner, int iEntityId)
{
	// DOMAIN kind: a rename is synced state an observer must track (Orwell bar). Resolve the NEW name + kind LIVE and
	// pass them as render fields -- the emit() render is synchronous on the game thread, so the CvWString + the literal
	// kind both outlive it (SFT_WSTR/SFT_STR carry a borrowed pointer, event-spine.md §3). iType/iA/iB keep the raw
	// payload (NameChangeKind, owner, entity id) an out-of-process consumer can key on.
	const char* szKind = "?";
	CvWString szName = L"?";
	if (iOwner >= 0 && iOwner < MAX_PLAYERS)
	{
		const CvPlayer& kP = GET_PLAYER((PlayerTypes)iOwner);
		switch (iKind)
		{
		case NAMECHANGE_PLAYER: szKind = "player"; szName = kP.getName(); break;
		case NAMECHANGE_CIV:    szKind = "civ";    szName = kP.getCivilizationShortDescription(); break;
		case NAMECHANGE_CITY:   szKind = "city";   { const CvCity* pCity = kP.getCity(iEntityId); if (pCity != NULL) szName = pCity->getName(); } break;
		case NAMECHANGE_UNIT:   szKind = "unit";   { const CvUnit* pUnit = kP.getUnit(iEntityId); if (pUnit != NULL) szName = pUnit->getName(); } break;
		}
	}
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_NAME_CHANGE, iKind, iOwner, iEntityId, 0);
	e.iDomainTag = SD_SPINE;
	e.addStr(SPF_NAME_KIND, szKind).addI(SPF_OWNER, iOwner).addI(SPF_ENTITY_ID, iEntityId).addWStr(SPF_NAME, szName.GetCString());
	eventSpine().emit(e);   // synchronous render -> szName / szKind still in scope
}

// ===== the DOMAIN emit ENDPOINTS. ONE per happening; the CALLER picks the endpoint that names what it just
// did, so no endpoint takes a direction argument and no payload carries a sign (docs/spine.md §A FACT NAMES THE HAPPENING).
// A SLOT REPLACEMENT calls REMOVED then ADDED -- emit() is synchronous, so that ordering is what makes the
// withdrawal resolve against the state it was computed against ([state-repositories.md] THE INVARIANT). =====

// iA = bFirst -- whether the first-build payload is OWED, never how the building arrived.
void emitCityBuildingAdded(int iCity, int iOwner, int iBuilding, bool bFirst)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_BUILDING_ADDED, iBuilding, bFirst ? 1 : 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_HAS, bFirst ? 1 : 0);
	eventSpine().emit(e);
}

void emitCityBuildingRemoved(int iCity, int iOwner, int iBuilding)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_BUILDING_REMOVED, iBuilding, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

// DIAGNOSTIC -- says WHAT CODE DID, never what the state IS. No consumer may build state from it.
void emitCityBuildingProcessed(int iCity, int iOwner, int iBuilding, int iCount)
{
	CvSpineEvent e(EVENTKIND_DIAGNOSTIC, SEVT_CITY_BUILDING_PROCESSED, iBuilding, iCount, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitCityBuildingActivated(int iCity, int iOwner, int iBuilding)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_BUILDING_ACTIVATED, iBuilding, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityBuildingDormanted(int iCity, int iOwner, int iBuilding)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_BUILDING_DORMANTED, iBuilding, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

// The EMPIRE-LEVEL building facts (docs/specs/enabler.md §2 (empire-level buildings)): held once by the PLAYER, no city to name, so
// iSrcLoc is -1 throughout. iA on ADDED = bFirst -- whether the first-build payload is owed (a load RESTORES).
void emitEmpireBuildingAdded(int iOwner, int iBuilding, bool bFirst)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_BUILDING_ADDED, iBuilding, bFirst ? 1 : 0, 0, iOwner, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner).addI(SPF_HAS, bFirst ? 1 : 0);
	eventSpine().emit(e);
}

void emitEmpireBuildingRemoved(int iOwner, int iBuilding)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_BUILDING_REMOVED, iBuilding, 0, 0, iOwner, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner);
	eventSpine().emit(e);
}

void emitEmpireBuildingActivated(int iOwner, int iBuilding)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_BUILDING_ACTIVATED, iBuilding, 0, 0, iOwner, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner);
	eventSpine().emit(e);
}

void emitEmpireBuildingDormanted(int iOwner, int iBuilding)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_BUILDING_DORMANTED, iBuilding, 0, 0, iOwner, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner);
	eventSpine().emit(e);
}

void emitCityBuildingObsoletedAdded(int iCity, int iOwner, int iBuilding)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_BUILDING_OBSOLETED_ADDED, iBuilding, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityBuildingObsoletedRemoved(int iCity, int iOwner, int iBuilding)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_BUILDING_OBSOLETED_REMOVED, iBuilding, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityReligionAdded(int iCity, int iOwner, int iReligion)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_RELIGION_ADDED, iReligion, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_RELIGION, iReligion).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityReligionRemoved(int iCity, int iOwner, int iReligion)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_RELIGION_REMOVED, iReligion, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_RELIGION, iReligion).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityCorporationAdded(int iCity, int iOwner, int iCorporation)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_CORPORATION_ADDED, iCorporation, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_CORPORATION, iCorporation).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityCorporationActiveAdded(int iCity, int iOwner, int iCorporation)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_CORPORATION_ACTIVE_ADDED, iCorporation, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_CORPORATION, iCorporation).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityCorporationActiveRemoved(int iCity, int iOwner, int iCorporation)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_CORPORATION_ACTIVE_REMOVED, iCorporation, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_CORPORATION, iCorporation).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityCorporationRemoved(int iCity, int iOwner, int iCorporation)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_CORPORATION_REMOVED, iCorporation, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_CORPORATION, iCorporation).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

// The NETWORK supply PRESENCE CROSSING (0 <-> non-zero), not a count move.
void emitCityBonusAdded(int iCity, int iOwner, int iBonus)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_BONUS_ADDED, iBonus, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BONUS, iBonus).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityBonusRemoved(int iCity, int iOwner, int iBonus)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_BONUS_REMOVED, iBonus, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BONUS, iBonus).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

// iCount = HOW MANY, unsigned -- a city can hold several of a bonus locally.
void emitCityVicinityBonusAdded(int iCity, int iOwner, int iBonus, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_VICINITY_BONUS_ADDED, iBonus, iCount, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BONUS, iBonus).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitCityVicinityBonusRemoved(int iCity, int iOwner, int iBonus, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_VICINITY_BONUS_REMOVED, iBonus, iCount, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BONUS, iBonus).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

// iCount = HOW MANY population MOVED, never the new total. The save read calls this with the stored amount.
void emitCityPopulationAdded(int iCity, int iOwner, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_POPULATION_ADDED, -1, iCount, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitCityPopulationRemoved(int iCity, int iOwner, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_POPULATION_REMOVED, -1, iCount, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitCitySpecialistAdded(int iCity, int iOwner, int iSpecialist, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_SPECIALIST_ADDED, iSpecialist, iCount, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_SPECIALIST, iSpecialist).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitCitySpecialistRemoved(int iCity, int iOwner, int iSpecialist, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_SPECIALIST_REMOVED, iSpecialist, iCount, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_SPECIALIST, iSpecialist).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitCityPowerAdded(int iCity, int iOwner)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_POWER_ADDED, -1, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityPowerRemoved(int iCity, int iOwner)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_POWER_REMOVED, -1, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

// The derived 0-CROSSING only -- a status ticks down every turn and a per-decrement emit would announce
// a fact that did not change. The general rule for every timer-backed fact.
void emitCityStatusAdded(int iCity, int iOwner, int iStatus, int iSize, int iTurns)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_STATUS_ADDED, iStatus, iSize, iTurns, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_CITY_STATUS, iStatus).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_VALUE, iSize).addI(SPF_TIMER, iTurns);
	eventSpine().emit(e);
}

void emitCityStatusRemoved(int iCity, int iOwner, int iStatus, int iSize, int iTurns)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_STATUS_REMOVED, iStatus, iSize, iTurns, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_CITY_STATUS, iStatus).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_VALUE, iSize).addI(SPF_TIMER, iTurns);
	eventSpine().emit(e);
}

void emitUnitStatusAdded(int iUnit, int iOwner, int iStatus, int iSize, int iTurns, int iPlot)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_STATUS_ADDED, iStatus, iUnit, iTurns, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT_STATUS, iStatus).addI(SPF_OWNER, iOwner).addI(SPF_UNIT, iUnit).addI(SPF_VALUE, iSize).addI(SPF_TIMER, iTurns);
	eventSpine().emit(e);
}

void emitUnitStatusRemoved(int iUnit, int iOwner, int iStatus, int iSize, int iTurns, int iPlot)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_STATUS_REMOVED, iStatus, iUnit, iTurns, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT_STATUS, iStatus).addI(SPF_OWNER, iOwner).addI(SPF_UNIT, iUnit).addI(SPF_VALUE, iSize).addI(SPF_TIMER, iTurns);
	eventSpine().emit(e);
}

// iType = the AMENITY_* classification id, iB = the new refcount, iC = owner, iSrcLoc = cityId.
void emitCityAmenityAdded(int iCity, int iOwner, int iAmenity, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_AMENITY_ADDED, iAmenity, 0, iCount, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_AMENITY, iAmenity).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitCityAmenityRemoved(int iCity, int iOwner, int iAmenity, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_AMENITY_REMOVED, iAmenity, 0, iCount, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_AMENITY, iAmenity).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitCityHolyCityAdded(int iCity, int iOwner, int iReligion)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_HOLY_CITY_ADDED, iReligion, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_RELIGION, iReligion).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityHolyCityRemoved(int iCity, int iOwner, int iReligion)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_HOLY_CITY_REMOVED, iReligion, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_RELIGION, iReligion).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityHeadquartersAdded(int iCity, int iOwner, int iCorporation)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_HEADQUARTERS_ADDED, iCorporation, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_CORPORATION, iCorporation).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityHeadquartersRemoved(int iCity, int iOwner, int iCorporation)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_HEADQUARTERS_REMOVED, iCorporation, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_CORPORATION, iCorporation).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityCultureLevelAdded(int iCity, int iOwner, int iLevel)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_CULTURE_LEVEL_ADDED, -1, iLevel, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_VALUE, iLevel);
	eventSpine().emit(e);
}

void emitCityCultureLevelRemoved(int iCity, int iOwner, int iLevel)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_CULTURE_LEVEL_REMOVED, -1, iLevel, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_VALUE, iLevel);
	eventSpine().emit(e);
}

void emitCityOwnerAdded(int iCity, int iOwner, int iPlot)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_OWNER_ADDED, -1, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitCityOwnerRemoved(int iCity, int iOwner)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_OWNER_REMOVED, -1, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitCityNetworkAdded(int iOwner, int iCity, int iPlotGroup)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_NETWORK_ADDED, -1, iPlotGroup, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_ID, iPlotGroup);
	eventSpine().emit(e);
}

void emitCityNetworkRemoved(int iOwner, int iCity, int iPlotGroup)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_NETWORK_REMOVED, -1, iPlotGroup, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_ID, iPlotGroup);
	eventSpine().emit(e);
}

void emitCityOrderAdded(int iCity, int iOwner, int iOrderType, int iItem)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_ORDER_ADDED, iItem, iOrderType, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_ID, iItem).addI(SPF_VALUE, iOrderType);
	eventSpine().emit(e);
}

void emitCityOrderRemoved(int iCity, int iOwner, int iOrderType, int iItem)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_ORDER_REMOVED, iItem, iOrderType, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_ID, iItem).addI(SPF_VALUE, iOrderType);
	eventSpine().emit(e);
}

void emitPlotTerrainAdded(int iPlot, int iOwner, int iTerrain)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_TERRAIN_ADDED, iTerrain, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TERRAIN, iTerrain).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotTerrainRemoved(int iPlot, int iOwner, int iTerrain)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_TERRAIN_REMOVED, iTerrain, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TERRAIN, iTerrain).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotFeatureAdded(int iPlot, int iOwner, int iFeature)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_FEATURE_ADDED, iFeature, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_FEATURE, iFeature).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotFeatureRemoved(int iPlot, int iOwner, int iFeature)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_FEATURE_REMOVED, iFeature, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_FEATURE, iFeature).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotImprovementAdded(int iPlot, int iOwner, int iImprovement)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_IMPROVEMENT_ADDED, iImprovement, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_IMPROVEMENT, iImprovement).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotImprovementRemoved(int iPlot, int iOwner, int iImprovement)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_IMPROVEMENT_REMOVED, iImprovement, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_IMPROVEMENT, iImprovement).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotRouteAdded(int iPlot, int iOwner, int iRoute)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_ROUTE_ADDED, iRoute, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_ROUTE, iRoute).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotRouteRemoved(int iPlot, int iOwner, int iRoute)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_ROUTE_REMOVED, iRoute, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_ROUTE, iRoute).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotBonusAdded(int iPlot, int iOwner, int iBonus)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_BONUS_ADDED, iBonus, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BONUS, iBonus).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotBonusRemoved(int iPlot, int iOwner, int iBonus)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_BONUS_REMOVED, iBonus, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BONUS, iBonus).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotTypeAdded(int iPlot, int iOwner, int iPlotType)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_TYPE_ADDED, iPlotType, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_VALUE, iPlotType);
	eventSpine().emit(e);
}

void emitPlotTypeRemoved(int iPlot, int iOwner, int iPlotType)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_TYPE_REMOVED, iPlotType, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_VALUE, iPlotType);
	eventSpine().emit(e);
}

void emitPlotLandmarkAdded(int iPlot, int iOwner, int iLandmark)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_LANDMARK_ADDED, iLandmark, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_VALUE, iLandmark);
	eventSpine().emit(e);
}

void emitPlotLandmarkRemoved(int iPlot, int iOwner, int iLandmark)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_LANDMARK_REMOVED, iLandmark, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_VALUE, iLandmark);
	eventSpine().emit(e);
}

void emitPlotEventYieldAdded(int iPlot, int iOwner, int iYield, int iAmount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_EVENT_YIELD_ADDED, iYield, iAmount, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_VALUE, iYield).addI(SPF_COUNT, iAmount);
	eventSpine().emit(e);
}

void emitPlotEventYieldRemoved(int iPlot, int iOwner, int iYield, int iAmount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_EVENT_YIELD_REMOVED, iYield, iAmount, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_VALUE, iYield).addI(SPF_COUNT, iAmount);
	eventSpine().emit(e);
}

void emitPlotRiverAdded(int iPlot, int iOwner, int iCrossingCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_RIVER_ADDED, -1, 0, iCrossingCount, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_COUNT, iCrossingCount);
	eventSpine().emit(e);
}

void emitPlotRiverRemoved(int iPlot, int iOwner, int iCrossingCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_RIVER_REMOVED, -1, 0, iCrossingCount, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_COUNT, iCrossingCount);
	eventSpine().emit(e);
}

void emitPlotIrrigationAdded(int iPlot, int iOwner)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_IRRIGATION_ADDED, -1, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotIrrigationRemoved(int iPlot, int iOwner)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_IRRIGATION_REMOVED, -1, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotOwnerAdded(int iPlot, int iOwner)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_OWNER_ADDED, -1, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotOwnerRemoved(int iPlot, int iOwner)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_OWNER_REMOVED, -1, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitPlotWorkingCityAdded(int iPlot, int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_WORKING_CITY_ADDED, -1, iCity, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitPlotWorkingCityRemoved(int iPlot, int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_WORKING_CITY_REMOVED, -1, iCity, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitPlotWorkedAdded(int iPlot, int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_WORKED_ADDED, -1, 0, iCity, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitPlotWorkedRemoved(int iPlot, int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_WORKED_REMOVED, -1, 0, iCity, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitPlotCityAdded(int iPlot, int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_CITY_ADDED, -1, iCity, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitPlotCityRemoved(int iPlot, int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_CITY_REMOVED, -1, iCity, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

// The plot's own derived verdict crossed. iType carries the CASC_PRED_* id -- WHICH bit; the event id carries the
// DIRECTION, so no payload sign, presence bool or old/new pair is needed (docs/spine.md §A FACT NAMES THE HAPPENING).
void emitPlotPredicateAdded(int iPlot, int iOwner, int iPredicate)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_PREDICATE_ADDED, iPredicate, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_PREDICATE, iPredicate);
	eventSpine().emit(e);
}

void emitPlotPredicateRemoved(int iPlot, int iOwner, int iPredicate)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_PREDICATE_REMOVED, iPredicate, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_PREDICATE, iPredicate);
	eventSpine().emit(e);
}

// The plot's SERVED-RESOURCE verdict crossed: this tile now makes (or no longer makes) that bonus available on site
// to a city that can work it. iType carries WHICH bonus; the event id carries the DIRECTION.
void emitPlotServedBonusAdded(int iPlot, int iOwner, int iBonus)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_SERVED_BONUS_ADDED, iBonus, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_BONUS, iBonus);
	eventSpine().emit(e);
}

void emitPlotServedBonusRemoved(int iPlot, int iOwner, int iBonus)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_SERVED_BONUS_REMOVED, iBonus, 0, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_BONUS, iBonus);
	eventSpine().emit(e);
}

void emitPlotBonusRevealedAdded(int iPlot, int iOwner, int iTeam, int iBonus)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_BONUS_REVEALED_ADDED, iBonus, iTeam, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_TEAM, iTeam).addI(SPF_BONUS, iBonus);
	eventSpine().emit(e);
}

void emitPlotBonusRevealedRemoved(int iPlot, int iOwner, int iTeam, int iBonus)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_BONUS_REVEALED_REMOVED, iBonus, iTeam, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_TEAM, iTeam).addI(SPF_BONUS, iBonus);
	eventSpine().emit(e);
}

void emitPlotWorkableByAdded(int iPlot, int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_WORKABLE_BY_ADDED, -1, iCity, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitPlotWorkableByRemoved(int iPlot, int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOT_WORKABLE_BY_REMOVED, -1, iCity, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitEmpireTechAdded(int iPlayer, int iTech)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_TECH_ADDED, iTech, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TECH, iTech).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireTechRemoved(int iPlayer, int iTech)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_TECH_REMOVED, iTech, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TECH, iTech).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireTraitAdded(int iPlayer, int iTrait)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_TRAIT_ADDED, iTrait, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TRAIT, iTrait).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireTraitRemoved(int iPlayer, int iTrait)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_TRAIT_REMOVED, iTrait, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TRAIT, iTrait).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpirePolicyAdded(int iPlayer, int iPolicy)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_POLICY_ADDED, iPolicy, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_POLICY, iPolicy).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpirePolicyRemoved(int iPlayer, int iPolicy)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_POLICY_REMOVED, iPolicy, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_POLICY, iPolicy).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireProjectAdded(int iPlayer, int iProject, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_PROJECT_ADDED, iProject, iCount, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_PROJECT, iProject).addI(SPF_OWNER, iPlayer).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitEmpireProjectRemoved(int iPlayer, int iProject, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_PROJECT_REMOVED, iProject, iCount, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_PROJECT, iProject).addI(SPF_OWNER, iPlayer).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitEmpireHeritageAdded(int iPlayer, int iHeritage)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_HERITAGE_ADDED, iHeritage, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_HERITAGE, iHeritage).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireHeritageRemoved(int iPlayer, int iHeritage)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_HERITAGE_REMOVED, iHeritage, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_HERITAGE, iHeritage).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireStateReligionAdded(int iPlayer, int iReligion)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_STATE_RELIGION_ADDED, iReligion, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_RELIGION, iReligion).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireStateReligionRemoved(int iPlayer, int iReligion)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_STATE_RELIGION_REMOVED, iReligion, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_RELIGION, iReligion).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireStatusAdded(int iPlayer, int iStatus, int iSize, int iTurns)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_STATUS_ADDED, iStatus, iSize, iTurns, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_PLAYER_STATUS, iStatus).addI(SPF_OWNER, iPlayer).addI(SPF_VALUE, iSize).addI(SPF_TIMER, iTurns);
	eventSpine().emit(e);
}

void emitEmpireStatusRemoved(int iPlayer, int iStatus, int iSize, int iTurns)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_STATUS_REMOVED, iStatus, iSize, iTurns, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_PLAYER_STATUS, iStatus).addI(SPF_OWNER, iPlayer).addI(SPF_VALUE, iSize).addI(SPF_TIMER, iTurns);
	eventSpine().emit(e);
}

void emitEmpireRebelAdded(int iPlayer)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_REBEL_ADDED, -1, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireRebelRemoved(int iPlayer)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_REBEL_REMOVED, -1, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireModderOptionAdded(int iPlayer, int iOption, int iValue)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_MODDER_OPTION_ADDED, iOption, iValue, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer).addI(SPF_OPTION, iOption).addI(SPF_VALUE, iValue);
	eventSpine().emit(e);
}

void emitEmpireModderOptionRemoved(int iPlayer, int iOption, int iValue)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_MODDER_OPTION_REMOVED, iOption, iValue, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer).addI(SPF_OPTION, iOption).addI(SPF_VALUE, iValue);
	eventSpine().emit(e);
}

void emitEmpireEraAdded(int iPlayer, int iEra)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_ERA_ADDED, iEra, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_ERA, iEra).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireEraRemoved(int iPlayer, int iEra)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_ERA_REMOVED, iEra, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_ERA, iEra).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireHandicapAdded(int iPlayer, int iHandicap)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_HANDICAP_ADDED, iHandicap, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_HANDICAP, iHandicap).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireHandicapRemoved(int iPlayer, int iHandicap)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_HANDICAP_REMOVED, iHandicap, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_HANDICAP, iHandicap).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireNukesEnabledAdded(int iPlayer)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_NUKES_ENABLED_ADDED, -1, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitEmpireNukesEnabledRemoved(int iPlayer)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_NUKES_ENABLED_REMOVED, -1, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

// iPoints = HOW MANY percent points moved, unsigned. ONE slider move emits SEVERAL of these -- the setter
// rebalances the other channels in place, and each channel it moves is its own state change.
void emitEmpireCommercePercentAdded(int iPlayer, int iCommerce, int iPoints)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_COMMERCE_PERCENT_ADDED, iCommerce, iPoints, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_COMMERCE, iCommerce).addI(SPF_OWNER, iPlayer).addI(SPF_COUNT, iPoints);
	eventSpine().emit(e);
}

void emitEmpireCommercePercentRemoved(int iPlayer, int iCommerce, int iPoints)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_COMMERCE_PERCENT_REMOVED, iCommerce, iPoints, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_COMMERCE, iCommerce).addI(SPF_OWNER, iPlayer).addI(SPF_COUNT, iPoints);
	eventSpine().emit(e);
}

void emitEmpireCapitalAdded(int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_CAPITAL_ADDED, -1, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitEmpireCapitalRemoved(int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_CAPITAL_REMOVED, -1, 0, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitEmpireBuildingCountAdded(int iPlayer, int iBuilding, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_BUILDING_COUNT_ADDED, iBuilding, iCount, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iPlayer).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitEmpireBuildingCountRemoved(int iPlayer, int iBuilding, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_BUILDING_COUNT_REMOVED, iBuilding, iCount, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BUILDING, iBuilding).addI(SPF_OWNER, iPlayer).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitEmpireUnitCountAdded(int iPlayer, int iUnit, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_UNIT_COUNT_ADDED, iUnit, iCount, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT, iUnit).addI(SPF_OWNER, iPlayer).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitEmpireUnitCountRemoved(int iPlayer, int iUnit, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_UNIT_COUNT_REMOVED, iUnit, iCount, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT, iUnit).addI(SPF_OWNER, iPlayer).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitEmpireCityCountAdded(int iPlayer, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_CITY_COUNT_ADDED, -1, iCount, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitEmpireCityCountRemoved(int iPlayer, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_CITY_COUNT_REMOVED, -1, iCount, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

namespace
{
	///<summary>Announce one of the city's stored counters moving by iCount.</summary>
	void es_emitCityCount(int iEvent, int iCity, int iOwner, int iCount)
	{
		CvSpineEvent kEvent(EVENTKIND_DOMAIN, iEvent, -1, iCount, 0, iOwner, iCity);
		kEvent.iDomainTag = SD_SPINE;
		kEvent.addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity).addI(SPF_COUNT, iCount);
		eventSpine().emit(kEvent);
	}
}

void emitCityGovernmentCenterDistanceAdded(int iCity, int iOwner, int iCount)
{
	es_emitCityCount(SEVT_CITY_GOVERNMENT_CENTER_DISTANCE_ADDED, iCity, iOwner, iCount);
}

void emitCityGovernmentCenterDistanceRemoved(int iCity, int iOwner, int iCount)
{
	es_emitCityCount(SEVT_CITY_GOVERNMENT_CENTER_DISTANCE_REMOVED, iCity, iOwner, iCount);
}

void emitCityAreaSizeAdded(int iCity, int iOwner, int iCount)
{
	es_emitCityCount(SEVT_CITY_AREA_SIZE_ADDED, iCity, iOwner, iCount);
}

void emitCityAreaSizeRemoved(int iCity, int iOwner, int iCount)
{
	es_emitCityCount(SEVT_CITY_AREA_SIZE_REMOVED, iCity, iOwner, iCount);
}

void emitPlotGroupBonusAdded(int iOwner, int iPlotGroupId, int iBonus, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOTGROUP_BONUS_ADDED, iBonus, iCount, 0, iOwner, iPlotGroupId);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BONUS, iBonus).addI(SPF_OWNER, iOwner).addI(SPF_ID, iPlotGroupId).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitPlotGroupBonusRemoved(int iOwner, int iPlotGroupId, int iBonus, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLOTGROUP_BONUS_REMOVED, iBonus, iCount, 0, iOwner, iPlotGroupId);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_BONUS, iBonus).addI(SPF_OWNER, iOwner).addI(SPF_ID, iPlotGroupId).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitAreaTileAdded(int iArea, int iCount, int iPlot)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_AREA_TILE_ADDED, -1, iCount, iPlot, -1, iArea);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_AREA, iArea).addI(SPF_COUNT, iCount).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitAreaTileRemoved(int iArea, int iCount, int iPlot)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_AREA_TILE_REMOVED, -1, iCount, iPlot, -1, iArea);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_AREA, iArea).addI(SPF_COUNT, iCount).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitTeamMemberAdded(int iTeam, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_TEAM_MEMBER_ADDED, -1, iCount, 0, -1, iTeam);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TEAM, iTeam).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitTeamMemberRemoved(int iTeam, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_TEAM_MEMBER_REMOVED, -1, iCount, 0, -1, iTeam);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TEAM, iTeam).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitTeamBonusRevealedAdded(int iTeam, int iBonus)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_TEAM_BONUS_REVEALED_ADDED, iBonus, 0, 0, -1, iTeam);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TEAM, iTeam).addI(SPF_BONUS, iBonus);
	eventSpine().emit(e);
}

void emitTeamBonusRevealedRemoved(int iTeam, int iBonus)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_TEAM_BONUS_REVEALED_REMOVED, iBonus, 0, 0, -1, iTeam);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TEAM, iTeam).addI(SPF_BONUS, iBonus);
	eventSpine().emit(e);
}

void emitUnitDeathScheduleAdded(int iUnitType, int iUnitId, int iOwner, int iPlot)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_DEATH_SCHEDULE_ADDED, iUnitType, iUnitId, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT, iUnitType).addI(SPF_UNIT_ID, iUnitId).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitUnitDeathScheduleRemoved(int iUnitType, int iUnitId, int iOwner, int iPlot)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_DEATH_SCHEDULE_REMOVED, iUnitType, iUnitId, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT, iUnitType).addI(SPF_UNIT_ID, iUnitId).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitUnitPromotionAdded(int iUnitId, int iOwner, int iPromotion)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_PROMOTION_ADDED, iPromotion, iUnitId, 0, iOwner, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_PROMOTION, iPromotion).addI(SPF_UNIT_ID, iUnitId).addI(SPF_OWNER, iOwner);
	eventSpine().emit(e);
}

void emitUnitPromotionRemoved(int iUnitId, int iOwner, int iPromotion)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_PROMOTION_REMOVED, iPromotion, iUnitId, 0, iOwner, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_PROMOTION, iPromotion).addI(SPF_UNIT_ID, iUnitId).addI(SPF_OWNER, iOwner);
	eventSpine().emit(e);
}

void emitUnitCombatAdded(int iUnitId, int iOwner, int iUnitCombat)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_COMBAT_ADDED, iUnitCombat, iUnitId, 0, iOwner, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNITCOMBAT, iUnitCombat).addI(SPF_UNIT_ID, iUnitId).addI(SPF_OWNER, iOwner);
	eventSpine().emit(e);
}

void emitUnitCombatRemoved(int iUnitId, int iOwner, int iUnitCombat)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_COMBAT_REMOVED, iUnitCombat, iUnitId, 0, iOwner, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNITCOMBAT, iUnitCombat).addI(SPF_UNIT_ID, iUnitId).addI(SPF_OWNER, iOwner);
	eventSpine().emit(e);
}

// MONOTONIC -- the counter only ever grows, so there is no REMOVED half.
void emitWorldUnitCreatedCountAdded(int iUnitType, int iCount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_WORLD_UNIT_CREATED_COUNT_ADDED, iUnitType, iCount, 0, -1, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT, iUnitType).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitGameOptionAdded(int iOption, int iValue, int eSpace)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_GAME_OPTION_ADDED, iOption, iValue, eSpace, -1, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OPTION, iOption).addI(SPF_VALUE, iValue).addI(SPF_OPTION_SPACE, eSpace);
	eventSpine().emit(e);
}

void emitGameOptionRemoved(int iOption, int iValue, int eSpace)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_GAME_OPTION_REMOVED, iOption, iValue, eSpace, -1, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OPTION, iOption).addI(SPF_VALUE, iValue).addI(SPF_OPTION_SPACE, eSpace);
	eventSpine().emit(e);
}

void emitGameHandicapAdded(int iHandicap)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_GAME_HANDICAP_ADDED, iHandicap, 0, 0, -1, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_HANDICAP, iHandicap);
	eventSpine().emit(e);
}

void emitGameHandicapRemoved(int iHandicap)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_GAME_HANDICAP_REMOVED, iHandicap, 0, 0, -1, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_HANDICAP, iHandicap);
	eventSpine().emit(e);
}

// iAmount = HOW MUCH the value moved, unsigned. Emitted at the three CvProperties mutation choke points.
void emitPropertyAdded(int iObjectKind, int iObjectId, int iOwner, int iProperty, int iAmount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PROPERTY_ADDED, iProperty, iAmount, iObjectKind, iOwner, iObjectId);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_PROPERTY, iProperty).addI(SPF_COUNT, iAmount).addI(SPF_OBJECT_KIND, iObjectKind).addI(SPF_OWNER, iOwner).addI(SPF_ID, iObjectId);
	eventSpine().emit(e);
}

void emitEmpireTradeAdded(int iItem, int iData, int iFromPlayer, int iToPlayer, int iDeal)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_TRADE_ADDED, iItem, iData, iFromPlayer, iToPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TRADE_ITEM, iItem).addI(SPF_TRADE_DATA, iData).addI(SPF_FROM_PLAYER, iFromPlayer).addI(SPF_TO_PLAYER, iToPlayer).addI(SPF_DEAL, iDeal);
	eventSpine().emit(e);
}

void emitEmpireTradeRemoved(int iItem, int iData, int iFromPlayer, int iToPlayer, int iDeal)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_TRADE_REMOVED, iItem, iData, iFromPlayer, iToPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TRADE_ITEM, iItem).addI(SPF_TRADE_DATA, iData).addI(SPF_FROM_PLAYER, iFromPlayer).addI(SPF_TO_PLAYER, iToPlayer).addI(SPF_DEAL, iDeal);
	eventSpine().emit(e);
}

// iType = the deal id, iB = first player, iC = second player -- the same iB/iC party layout the per-ITEM pair
// uses for from/to, so a consumer reads the two sides out of the same slots on either fact.
// SAVELOAD: what a serialized block CONTAINED. Logging-only by kind -- nothing may fold on it.
void emitSaveLoadBlock(const char* szBlock, int iCount)
{
	CvSpineEvent e(EVENTKIND_SAVELOAD, SEVT_SAVELOAD_BLOCK, iCount, 0, 0, -1, -1);
	e.iDomainTag = SD_SPINE;
	e.addStr(SPF_BLOCK, szBlock).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

// WHICH leg of CvDeal::verify's OR cancelled a deal, with the operands that decided it. See the id's own note:
// four conditions end in one kill(), so the removal fact alone cannot attribute a mass cancellation.
void emitDealVerifyCancel(int iDeal, int iBonus, int iTradeable, const char* szReason)
{
	CvSpineEvent e(EVENTKIND_DIAGNOSTIC, SD_SPINE, SEVT_DEAL_VERIFY_CANCEL, 1);
	e.addI(SPF_DEAL, iDeal).addI(SPF_BONUS, iBonus).addI(SPF_COUNT, iTradeable).addStr(SPF_REASON, szReason);
	eventSpine().emit(e);
}

// The AI's per-turn verdict on a deal it COULD cancel. See the id's own note: it fires on the keep as well as
// the drop, because "why did this continue" is as much the question as "why did it stop".
void emitDealAiEvaluated(int iDeal, int iPlayer, int iOtherPlayer, int iDenial, const char* szVerdict)
{
	CvSpineEvent e(EVENTKIND_DIAGNOSTIC, SD_SPINE, SEVT_DEAL_AI_EVALUATED, 2);
	e.addI(SPF_DEAL, iDeal).addI(SPF_FIRST_PLAYER, iPlayer).addI(SPF_SECOND_PLAYER, iOtherPlayer)
	 .addI(SPF_DENIAL, iDenial).addStr(SPF_REASON, szVerdict);
	eventSpine().emit(e);
}

// The load-END twin of the line above, emitted where the log level is up. See the id's own note: a block read
// inside CvGame::read's body cannot be SEEN, so its count is re-stated from a live point.
void emitSaveLoadCensus(const char* szBlock, int iCount)
{
	CvSpineEvent e(EVENTKIND_DIAGNOSTIC, SD_SPINE, SEVT_SAVELOAD_CENSUS, 1);
	e.addStr(SPF_BLOCK, szBlock).addI(SPF_COUNT, iCount);
	eventSpine().emit(e);
}

void emitEmpireDealAdded(int iDeal, int iFirstPlayer, int iSecondPlayer)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_DEAL_ADDED, iDeal, -1, iFirstPlayer, iSecondPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_DEAL, iDeal).addI(SPF_FIRST_PLAYER, iFirstPlayer).addI(SPF_SECOND_PLAYER, iSecondPlayer);
	eventSpine().emit(e);
}
void emitEmpireDealRemoved(int iDeal, int iFirstPlayer, int iSecondPlayer)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EMPIRE_DEAL_REMOVED, iDeal, -1, iFirstPlayer, iSecondPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_DEAL, iDeal).addI(SPF_FIRST_PLAYER, iFirstPlayer).addI(SPF_SECOND_PLAYER, iSecondPlayer);
	eventSpine().emit(e);
}

void emitPropertyRemoved(int iObjectKind, int iObjectId, int iOwner, int iProperty, int iAmount)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PROPERTY_REMOVED, iProperty, iAmount, iObjectKind, iOwner, iObjectId);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_PROPERTY, iProperty).addI(SPF_COUNT, iAmount).addI(SPF_OBJECT_KIND, iObjectKind).addI(SPF_OWNER, iOwner).addI(SPF_ID, iObjectId);
	eventSpine().emit(e);
}

// The BAND-BOUNDARY crossing, announced by the value's own holder beside the value fact above -- the amenity
// fold's shape (a verdict crossing is announced, a move between two values on the same side of it is not).
// ⚑ A consumer routes on THIS and does no arithmetic; the raw value fact is far too frequent to gate on.
void emitCityPropertyBandAdded(int iCityId, int iOwner, int iProperty)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_PROPERTY_BAND_ADDED, iProperty, 0, 0, iOwner, iCityId);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_PROPERTY, iProperty).addI(SPF_OWNER, iOwner).addI(SPF_ID, iCityId);
	eventSpine().emit(e);
}

void emitCityPropertyBandRemoved(int iCityId, int iOwner, int iProperty)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_PROPERTY_BAND_REMOVED, iProperty, 0, 0, iOwner, iCityId);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_PROPERTY, iProperty).addI(SPF_OWNER, iOwner).addI(SPF_ID, iCityId);
	eventSpine().emit(e);
}

void emitGameGlobalDefineAdded(const char* szName, int eKind, int iValue, float fValue, const char* szValue)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_GAME_GLOBAL_DEFINE_ADDED, -1, iValue, eKind, -1, -1);
	e.iDomainTag = SD_SPINE;
	// The NAME is the define's whole identity (it has no id space), so it always rides; the value goes in
	// whichever field its KIND can actually carry.
	e.addStr(SPF_DEFINE, szName).addI(SPF_OPTION_SPACE, eKind);
	if (eKind == GLOBALDEFINE_FLOAT)
	{
		e.addF(SPF_VALUE_F, fValue);
	}
	else if (eKind == GLOBALDEFINE_STRING)
	{
		e.addStr(SPF_VALUE_STR, szValue != NULL ? szValue : "");
	}
	else
	{
		e.addI(SPF_VALUE, iValue);
	}
	eventSpine().emit(e);
}

const char* spineGlobalDefineName(const CvSpineEvent& kEvent)
{
	if (kEvent.iEventId != SEVT_GAME_GLOBAL_DEFINE_ADDED && kEvent.iEventId != SEVT_GAME_GLOBAL_DEFINE_REMOVED)
	{
		return NULL;
	}
	for (int iField = 0; iField < kEvent.iFieldCount; ++iField)
	{
		if (kEvent.aFields[iField].eTag == SPF_DEFINE)
		{
			return kEvent.aFields[iField].v.s;
		}
	}
	return NULL;
}

void emitGameGlobalDefineRemoved(const char* szName, int eKind, int iValue, float fValue, const char* szValue)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_GAME_GLOBAL_DEFINE_REMOVED, -1, iValue, eKind, -1, -1);
	e.iDomainTag = SD_SPINE;
	// The NAME is the define's whole identity (it has no id space), so it always rides; the value goes in
	// whichever field its KIND can actually carry.
	e.addStr(SPF_DEFINE, szName).addI(SPF_OPTION_SPACE, eKind);
	if (eKind == GLOBALDEFINE_FLOAT)
	{
		e.addF(SPF_VALUE_F, fValue);
	}
	else if (eKind == GLOBALDEFINE_STRING)
	{
		e.addStr(SPF_VALUE_STR, szValue != NULL ? szValue : "");
	}
	else
	{
		e.addI(SPF_VALUE, iValue);
	}
	eventSpine().emit(e);
}

void emitCivicAdopted(int iPlayer, int iCivic, int iOldCivic)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CIVIC_ADOPTED, iCivic, 0, iOldCivic, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_CIVIC, iCivic).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitUnitKilled(int iUnitType, int iUnitId, int iOwner, int iPlot)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_KILLED, iUnitType, iUnitId, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT, iUnitType).addI(SPF_UNIT_ID, iUnitId).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

namespace
{
	void es_emitUnitArea(int iEvent, int iUnitType, int iUnitId, int iOwner, int iCount, int iArea, int iPlot)
	{
		CvSpineEvent kEvent(EVENTKIND_DOMAIN, iEvent, iUnitType, iCount, iArea, iOwner, iPlot);
		kEvent.iDomainTag = SD_SPINE;
		kEvent.addI(SPF_UNIT, iUnitType).addI(SPF_UNIT_ID, iUnitId).addI(SPF_OWNER, iOwner).addI(SPF_COUNT, iCount)
			.addI(SPF_AREA, iArea).addI(SPF_PLOT, iPlot);
		eventSpine().emit(kEvent);
	}

	void es_emitUnitValue(int iEvent, int iUnitType, int iUnitId, int iOwner, int iCount, int iPlot)
	{
		CvSpineEvent kEvent(EVENTKIND_DOMAIN, iEvent, iUnitType, iCount, iUnitId, iOwner, iPlot);
		kEvent.iDomainTag = SD_SPINE;
		kEvent.addI(SPF_UNIT, iUnitType).addI(SPF_UNIT_ID, iUnitId).addI(SPF_OWNER, iOwner).addI(SPF_COUNT, iCount)
			.addI(SPF_PLOT, iPlot);
		eventSpine().emit(kEvent);
	}
}

void emitUnitAreaAdded(int iUnitType, int iUnitId, int iOwner, int iCount, int iArea, int iPlot)
{
	es_emitUnitArea(SEVT_UNIT_AREA_ADDED, iUnitType, iUnitId, iOwner, iCount, iArea, iPlot);
}

void emitUnitAreaRemoved(int iUnitType, int iUnitId, int iOwner, int iCount, int iArea, int iPlot)
{
	es_emitUnitArea(SEVT_UNIT_AREA_REMOVED, iUnitType, iUnitId, iOwner, iCount, iArea, iPlot);
}

void emitUnitMilitaryWorthAdded(int iUnitType, int iUnitId, int iOwner, int iCount, int iPlot)
{
	es_emitUnitValue(SEVT_UNIT_MILITARY_WORTH_ADDED, iUnitType, iUnitId, iOwner, iCount, iPlot);
}

void emitUnitMilitaryWorthRemoved(int iUnitType, int iUnitId, int iOwner, int iCount, int iPlot)
{
	es_emitUnitValue(SEVT_UNIT_MILITARY_WORTH_REMOVED, iUnitType, iUnitId, iOwner, iCount, iPlot);
}

void emitUnitWorthAdded(int iUnitType, int iUnitId, int iOwner, int iCount, int iPlot)
{
	es_emitUnitValue(SEVT_UNIT_WORTH_ADDED, iUnitType, iUnitId, iOwner, iCount, iPlot);
}

void emitUnitWorthRemoved(int iUnitType, int iUnitId, int iOwner, int iCount, int iPlot)
{
	es_emitUnitValue(SEVT_UNIT_WORTH_REMOVED, iUnitType, iUnitId, iOwner, iCount, iPlot);
}

// A resolved combat, emitted beside CvEventReporter's Python callback. The payload is the reporter's own
// arguments and nothing more -- what a combat event MEANS is formalized when the event system moves to C++.
void emitCombatResult(int iWinnerUnitType, int iWinnerUnitId, int iWinnerOwner,
					  int iLoserUnitType, int iLoserUnitId, int iLoserOwner, int iPlot,
					  int iWinnerDamageBefore, int iWinnerDamageAfter, int iWinnerMaxHP)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_COMBAT_RESULT,
				   iWinnerUnitType, iWinnerUnitId, iLoserUnitId, iWinnerOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	//	⚑ The three health fields are RENDER-ONLY: the DOMAIN ints above are untouched, so every machine consumer
	//	sees exactly what it saw before and this stays a diagnostic read of the reporter's own arguments rather
	//	than a designed payload (spine.md -- the reporter facts invent nothing).
	e.addI(SPF_UNIT, iWinnerUnitType).addI(SPF_UNIT_ID, iWinnerUnitId).addI(SPF_OWNER, iWinnerOwner)
	 .addI(SPF_LOSER_UNIT, iLoserUnitType).addI(SPF_LOSER_UNIT_ID, iLoserUnitId)
	 .addI(SPF_LOSER_OWNER, iLoserOwner).addI(SPF_PLOT, iPlot)
	 .addI(SPF_WINNER_DAMAGE_BEFORE, iWinnerDamageBefore)
	 .addI(SPF_WINNER_DAMAGE_AFTER, iWinnerDamageAfter)
	 .addI(SPF_WINNER_MAX_HP, iWinnerMaxHP);
	eventSpine().emit(e);
}

void emitUnitLeftCity(int iUnitType, int iUnitId, int iOwner, int iCity)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_LEFT_CITY, iUnitType, iUnitId, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT, iUnitType).addI(SPF_UNIT_ID, iUnitId).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

//	The turn boundaries. The rendered line already carries the game turn as its first field, so the VALUE field
//	is the turn the boundary belongs to (identical on the game pair, and the turn a player's phase sat in).
void emitTurnStarted(int iTurn, int iPlayer)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_TURN_STARTED, iTurn, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer).addI(SPF_VALUE, iTurn);
	eventSpine().emit(e);
}

void emitTurnEnded(int iTurn, int iPlayer)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_TURN_ENDED, iTurn, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer).addI(SPF_VALUE, iTurn);
	eventSpine().emit(e);
}

//	The steps of a player's turn: one fact per step, carrying the turn and the player, the turn-boundary shape.
void emitTurnStep(SpineDomainEvent eStep, int iTurn, int iPlayer)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, eStep, iTurn, 0, 0, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer).addI(SPF_VALUE, iTurn);
	eventSpine().emit(e);
}

void emitUnitEnteredCity(int iUnitType, int iUnitId, int iOwner, int iCity)
{
	// The unit's TAGS ride the event (json §8 -- immutable, type-derived membership). A consumer can then act on
	// WHAT ENTERED without a second lookup: a Riding School only cares about `mounted`, so it filters on the tag
	// instead of probing every arrival. Resolved LIVE and passed as a render field -- the emit renders
	// synchronously on the game thread, so the local string outlives it (the emitNameChange precedent).
	std::string szTags;
	if (iUnitType >= 0 && iUnitType < GC.getNumUnitInfos())
	{
		const CvClassificationBlock* pTags = GC.getUnitInfo((UnitTypes)iUnitType).getTags();
		if (pTags != NULL)
		{
			const std::set<std::string>& names = pTags->all();
			for (std::set<std::string>::const_iterator it = names.begin(); it != names.end(); ++it)
			{
				if (!szTags.empty()) szTags += ",";
				szTags += *it;
			}
		}
	}
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_ENTERED_CITY, iUnitType, iUnitId, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT, iUnitType).addI(SPF_OWNER, iOwner).addI(SPF_CITY, iCity)
	 .addStr(SPF_TAGS, szTags.c_str());
	eventSpine().emit(e);   // synchronous render -> szTags still in scope
}

void emitUnitCreated(int iUnitType, int iUnitId, int iOwner, int iPlot)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_UNIT_CREATED, iUnitType, iUnitId, 0, iOwner, iPlot);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_UNIT, iUnitType).addI(SPF_OWNER, iOwner).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitCityFounded(int iOwner, int iCity, int iFounderType, int iFounderId)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_CITY_FOUNDED, iFounderType, iFounderId, 0, iOwner, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_CITY, iCity).addI(SPF_OWNER, iOwner).addI(SPF_UNIT, iFounderType);
	eventSpine().emit(e);
}

// The wholesale area-identity reassignment. No payload and no owner: every area id in the game is replaced at once,
// so the fact cannot be attributed to a source and every holder re-reads.
void emitAreasRecalculated()
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_AREAS_RECALCULATED, -1, 0, 0, -1, -1);
	e.iDomainTag = SD_SPINE;
	eventSpine().emit(e);
}

void emitTechAcquired(int iPlayer, int iTech)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_TECH_ACQUIRED, iTech, 1, 0, iPlayer);   // iA = 1 (first-discoverer)
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_TECH, iTech).addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

void emitReligionFounded(int iPlayer, int iReligion, int iSlotReligion, int iCity, bool bAward)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_RELIGION_FOUNDED, iReligion, iSlotReligion, bAward ? 1 : 0, iPlayer, iCity);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_RELIGION, iReligion).addI(SPF_OWNER, iPlayer).addI(SPF_CITY, iCity);
	eventSpine().emit(e);
}

void emitEventSetOff(int iPlayer, int iEvent, int iCity, int iPlot)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EVENT_SET_OFF, iEvent, iCity, iPlot, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_EVENT, iEvent).addI(SPF_OWNER, iPlayer).addI(SPF_CITY, iCity).addI(SPF_PLOT, iPlot);
	eventSpine().emit(e);
}

void emitEventChoiceMade(int iPlayer, int iEvent, int iRecord, int iChoice)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_EVENT_CHOICE_MADE, iEvent, iRecord, iChoice, iPlayer, -1);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_EVENT, iEvent).addI(SPF_OWNER, iPlayer).addI(SPF_ENTITY_ID, iRecord).addI(SPF_CHOICE, iChoice);
	eventSpine().emit(e);
}

void emitPlayerInit(int iPlayer)
{
	CvSpineEvent e(EVENTKIND_DOMAIN, SEVT_PLAYER_INIT, iPlayer, 0, 0, iPlayer);
	e.iDomainTag = SD_SPINE;
	e.addI(SPF_OWNER, iPlayer);
	eventSpine().emit(e);
}

// The load-lifecycle bracket (event-spine.md the load-RESEED). Paired via a static flag so a FINISHED fires ONLY
// when a load actually STARTED: onFinalInitialized calls emitGameLoadFinished() for new game too, where it no-ops
// (no matching STARTED). Result-producers (grants) will gate on these -- that is the grant engine's own job, later.
static bool s_bGameLoadInProgress = false;
static bool s_bGameLoadNeverFinishedReported = false;
// DOMAIN-kind (so the grant engine will see the bracket) but tagged with the [SPINE] domain so the logging consumer
// renders it through the registered prefix; iLevel 0 = a lifecycle signal that ALWAYS logs (STARTED fires before the
// BUG log level is pushed).
void emitGameLoadStarted()
{
	s_bGameLoadInProgress = true;
	s_bGameLoadNeverFinishedReported = false;
	CvSpineEvent kEvt(EVENTKIND_DOMAIN, SEVT_GAME_LOAD_STARTED);
	kEvt.iDomainTag = SD_SPINE;
	kEvt.iLevel = 0;
	eventSpine().emit(kEvt);
}
void emitGameLoadFinished()
{
	if (!s_bGameLoadInProgress) { return; }   // new game: no STARTED fired -> no FINISHED
	CvSpineEvent kEvt(EVENTKIND_DOMAIN, SEVT_GAME_LOAD_FINISHED);
	kEvt.iDomainTag = SD_SPINE;
	kEvt.iLevel = 0;
	eventSpine().emit(kEvt);
	s_bGameLoadInProgress = false;
}

// True in the load-active window (between GAME_LOAD_STARTED and GAME_LOAD_FINISHED). The R3 consumer's MODIFIER-MARK
// half reads this to SKIP the play-time targeted ripples during the reseed -- the frontier/operating-building
// reverse indices are not built until onFinalInitialized (buildFrontierIndices), so a mid-reseed ripple is invalid.
// (Its ENABLER half stays load-active -- the reseed events BUILD the enabler domains, docs/spine.md §5 (the load reseed).)
bool spineGameLoadInProgress() { return s_bGameLoadInProgress; }

void emitGameLoadNeverFinished()
{
	if (!s_bGameLoadInProgress || s_bGameLoadNeverFinishedReported)
	{
		return;
	}
	s_bGameLoadNeverFinishedReported = true;
	CvSpineEvent kEvent(EVENTKIND_DIAGNOSTIC, SD_SPINE, SEVT_GAME_LOAD_NEVER_FINISHED, 0);
	eventSpine().emit(kEvent);
}
