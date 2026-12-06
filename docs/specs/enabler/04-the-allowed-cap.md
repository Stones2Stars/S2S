# 4. The `allowed` cap

> Part of the **[enabler](../enabler.md)** spec.

`allowed` ([json](../json.md) §4.4) is a separate gate from `requires` — "how many of **me** may exist," not "what
I need." A build is permitted while **`count(me, scope) < allowed`**; the count comes from the [tally](../tally.md).
The engine owns ignoring caps under game options / era-scaling — the machine just compares.

⚖ **A UNIT'S CAP COUNTS TWO DIFFERENT THINGS, AND KEEPS THEM APART: WHAT IS ON THE MAP, AND WHAT WAS EVER
COMPLETED.** On the map is the living units of that type — the player's for `empire`, every player's for `world` —
plus the orders for it in the owner's production queues (`CvPlayer::getUnitMaking`), so a cap of 1 is reached the
moment one is queued anywhere. The cap's `rebuildable` decides whether the ever-completed count is added: `false`
adds it, so a slot never frees after a death; `true` does not. A `world` cap defaults to `false`, so a hero is
produced once in the game; every other cap defaults to `true`, so a dead unit frees its slot; an authored
`rebuildable` overrides either default ([json §4.4](../json/04-availability.md)).

- ⚖ **A UNITCOMBAT'S CAP COUNTS THE SAME WAY OVER ITS MEMBERS** ([json §4.4](../json/04-availability.md#44-allowed--caps)).
  A change in a member's count re-gates every member of each capped class it is in
  (`UnitEnabler::onUnitCountChanged`).
- **The queue is therefore a cap INPUT, and it re-gates.** `SEVT_CITY_ORDER_ADDED / _REMOVED` carrying
  `ORDER_TRAIN` re-checks that unit's cap across the cap's own scope (`UnitEnabler::onUnitCountChanged`, the
  route the live-count fact already takes). An order whose unit TYPE is swapped in place announces the old type
  leaving and the new one arriving.
- ⛔ **AN ORDER ALREADY IN THE QUEUE IS ASKED WITH ITSELF LEFT OUT.** The stored verdict answers "may another be
  started"; a queued order is one of the units being counted, so asking it that question makes a capped unit
  refuse its own order and the production check cancels it. `CvCity::canContinueProduction` asks
  `UnitEnabler::canContinueQueuedOrder` instead — the same gate, with that one order left out of the cap.
  ⚠ Units carry no queued overlay ([§7.1](07-recompute-cadence-the-runtime.md)), so this is the only place the
  two questions separate.

⚖ **A BUILDING'S CAP COUNTS WHAT EXISTS PLUS WHAT IS *ACTIVELY BUILT* — NEVER WHAT IS MERELY QUEUED.** A city
actively builds a capped building when it is the city's CURRENT production, the head of its queue. A building
sitting further down a queue, or one with production already sunk into it but not being worked, is not actively
built. The active scope is the owner's TEAM for a world or team cap and the owner alone for an empire cap, so a
rival still races for a world wonder. This is what keeps one empire's cities from building the same wonder at
once — the AI's cities coordinate nothing else.
⚖ **An `identity.empireLevel` building takes part with NO authored cap:** the empire holds it once
([the empire-level building](02-pass-1-generate-the-frontier-the.md)), so it is one per empire from its identity alone — the holding, or another of the owner's
cities actively building it, fills it. Its active scope is the owner.

- **The fresh OFFER withholds it** while the existing copies plus the OTHER cities actively building it reach
  the cap: the ACTIVE-ELSEWHERE overlay, a sibling of the QUEUED one
  ([the read surface](08-the-machines-shape-components-host/04-the-availability-read-surface.md)). The continue
  verdict reads past it, so a copy already queued elsewhere is never cancelled. Any order added to or removed
  from a city can move its head, so it re-gates each capped building that city queues across the active scope
  (`BuildingEnabler::onCityActiveBuildMayHaveChanged`).
- ⚖ **A building group's cap counts the same way** ([json §4.4](../json/04-availability.md)): the members held at the
  cap's scope plus the members any city in the active scope is actively building, through the same overlay and the
  same ranking (cities are ranked on their progress on what each is building). A building in several groups answers
  to each capped one, and a scope the building authors itself is its own cap's. A city's active-build change
  re-gates every member of each capped group the building is in.
- **Moving it is a CONSCIOUS decision.** Taking it off the head in the city building it — removing it, or putting
  another order ahead of it — frees it for the others; nothing moves it on its own.
- ⚖ **Of several cities working it at once, the ones ranked first build** (`BuildingEnabler::mayActivelyBuild`):
  more production invested, then the lower owner, then the lower city id, as many as the cap leaves room for. A
  city outranked works its first other order it can work and keeps the building queued behind it
  (`CvCity::skipBlockedActiveBuild`); with nothing else to work, its hammers wait as overflow, as for an idle
  order, and an AI city chooses something meanwhile.

**The two cap shapes gate in DIFFERENT places, because they have different scopes.** A **self-cap**
(`world`/`team`/`empire`) is player-scoped and gates in `allowedOk`. A **category count-cap** — how many
world/team/national wonders one CITY may hold, set by its `CultureLevel` — is per-CITY, which `allowedOk` cannot
see, so it gates in the building domain's own gate beside the building group cap. A building's CATEGORY is
derived from **WHICH self-cap it authors** ([json.md §4.4](../json.md): the cap's scope is what makes it a world /
team / national wonder), never from an `isWorldWonder` mirror, and the comparison uses the city's RAW category
counts — never the engine's `isWorldWondersMaxed()` verdict, which is a computed output a gate must not ride in on
([the pollution guardrail](../validation.md#the-pollution-guardrail--engine-computed-data-never-rides-in)).

⚠ **Its two gate INPUTS name the candidate NOWHERE, so neither is reachable through the candidate's own
`EDGEF_REQUIRED_BY` set** — the city's CULTURE LEVEL (which sets the max) and another wonder of the same category
ARRIVING here (which moves the count). Both therefore re-gate the whole capped set: on the culture-level fact, and
in this city on the building-changed fact beside the existing cap-scope fan. An unrouted gate input is a
permanently stale verdict ([self-heal is not a backstop](../../cascade/03-no-staleness-no-selfheal.md#-a-self-heal-is-the-fossil-of-a-missing-emit--so-it-is-a-search-not-just-a-ban)).

⚖ **TWO GAME OPTIONS REMOVE THE CATEGORY CAP OUTRIGHT, and the gate must honour BOTH.**
**`GAMEOPTION_NO_WONDER_LIMIT`** is the player asking for no limit — removing it is the whole point of the option —
and **`GAMEOPTION_CHALLENGE_ONE_CITY`** = NO wonder limits; OCC remains an UNSUPPORTED mode, but it is an
ordinary game option like any other and needs no special machinery. While either is on, the category cap simply
does not apply.
⛔ There is deliberately **no curated cap variant** for either — neither RESCALES the limit, they REMOVE it, so the
legacy per-culture-level OCC cap field is not migrated. The gate reads the options at the CONSUMING system (here,
the enabler) while the info keeps serving ungated data ([json.md §9](../json.md)).
⚠ **The enabler computes this verdict itself and must therefore carry the carve-outs itself.** Reading
`CvCity::isWorldWondersMaxed()` is banned for the same reason as the raw-count rule above
([the pollution guardrail](../validation.md#the-pollution-guardrail--engine-computed-data-never-rides-in)), so the option checks stay with the
count — an omitted one silently enforces a limit the player switched off. Re-deriving a verdict means re-deriving
every carve-out on it, not just its arithmetic.

---

