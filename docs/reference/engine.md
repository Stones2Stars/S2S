# Engine reference — the constraints the cascade runs on

> Lifted + condensed from the old `reference/engine/` set. The durable engine facts a fresh S2S engineer needs:
> the closed-`.exe` constraints, the systems the cascade reads or replaces, and the footguns. Behaviour **as it is
> today** — the cascade rework replaces each legacy maintainer ([spine.md § What to log](../spine.md)), verified live before cutting it.

## Toolchain — the locked closed-`.exe` stack

The closed Firaxis `.exe` (**VC7.1 / MSVC 7.1 / VC++ Toolkit 2003**) freezes the whole stack via ABI/STL sharing
across the process boundary — **not** style choices: **C++03, 32-bit, Python 2.4, Boost 1.32 + 1.55**.

- **Two Boosts coexist.** **1.32** (`boost::`) — general + the *only* compiled lib, `boost_python-vc71` (the
  C++↔Py2.4 bridge); can't be dropped (Boost.Python isn't header-only and no 1.55 Python lib can be built on this
  toolchain). **1.55** (`boost155::`, namespace-renamed, header-only) — used mainly via the `foreach_` /
  `reverse_foreach_` macros. 1.55 is the ceiling (post-1.55 Boost drops VC7.1).
- **PCH footgun:** never `using namespace boost*` — a bare `bind`/`function` can silently resolve to `boost::`
  through the PCH (bit `CvHttpServer`). The cascade event-spine deliberately names no Boost type.

## Is a symbol really EXE-bound? — the decisive test

"`DllExport` because the closed EXE calls it" is the standing justification for keeping a legacy name, and it is
**checkable**, so it is never taken on trust.

⛔ **An import-table check answers NOTHING here.** `Civ4BeyondSword.exe` has **no static import entry for the
game-core DLL** — it loads it dynamically. Concluding "the EXE does not import it, so it is free" from the import
table is therefore a false negative for every symbol.

**The decisive test:** the EXE resolves the DLL's functions at runtime **by mangled name**, so its lookup keys are
present in the binary as plain strings. Parse the DLL's export directory for the mangled names, then test each one
for literal presence in the EXE image:

- present  ⇒ the EXE resolves that symbol ⇒ **a real ABI obligation**: the name, signature and calling convention
  are fixed and the symbol cannot be renamed or removed.
- absent   ⇒ **no ABI obligation** ⇒ it is ordinary DLL-internal surface and may be renamed, re-homed, or deleted
  like anything else.

Measured against the deployed `Assets/CvGameCoreDLL.dll`: **1,205 of 1,302 exports are EXE-referenced; 97 are
not.** The 97 are the ones a cut may freely take. ⚠ The test needs a DEPLOYED DLL to read the export table from,
so run it against the last good build, not a red tree.

## ⛔ AN EXE-BOUND ENUM'S ORDINAL IS AN ABI OBLIGATION — never remove a member above one

**Home of [a core enum entry is never removed](#-an-exe-bound-enums-ordinal-is-an-abi-obligation--never-remove-a-member-above-one).** The section above answers whether a SYMBOL is
EXE-bound. This is the other half, and it is the one that hides: some enum VALUES are hardcoded in the closed
executable, so the ordinal itself is the contract. **Removing any member ABOVE such an entry shifts it, and every
entry after it, by one** — the DLL then hands the EXE a number that means something else.

⛔ **So a dead member of a core enum is NOT ordinary dead code.** [Leave no evidence of the abandoned
path](../../AGENTS.md#design) governs code, comments and docs; it does not reach an ordinal an outside binary
counts on. **The slot stays, INERT** — never renumbered, never reused for something else, never
"tidied". Being unreferenced is exactly what makes it look safe to take.

⚠ **The failure mode is silent and total, which is why this earns a rule rather than care.** Nothing errors,
nothing logs, and the compiler cannot see an ordinal change at all — it compiles clean and the game runs. The
worked case: `WIDGET_HELP_LOS_BONUS` was removed from the middle of `WidgetTypes` as part of cutting the inert
water-sight capability. It sat above `WIDGET_CLOSE_SCREEN`, whose value the EXE hardcodes, shifting it 157 → 156
— and **every close button in the game stopped responding**: the Dawn of Man "Continue" and Exit on ten advisor
screens. ESC and ENTER kept working (the keyboard path, not the widget path), and the ONE screen that closes
itself in Python rather than through the widget kept working too, so the break presented as an incoherent
scattering of dead buttons rather than as one cut.

⇒ **PIN THE ORDINAL WHERE IT IS CONSUMED, so the next removal is a compile error** ([anything not enforced by
hard typing gets rollerskated](../../AGENTS.md#design) — a comment on the enum had already
existed for years, and failed). `STATIC_ASSERT(WIDGET_CLOSE_SCREEN == 157, …)` sits beside the case that reads
it in `CvDLLWidgetData.cpp`; `CvEnums.h` cannot see `FAssert.h` and must not gain the include. ⛔ If such an
assert fires, **restore the slot above it** — never update the number, or the same break simply moves to
whichever entry shifted next.

⚑ **Finding the others is an open audit, not a closed list.** `WIDGET_CLOSE_SCREEN` carries the only such pin
today, and it is known to be EXE-bound only because a comment recorded it. Treat any enum the EXE indexes into —
widgets, interface modes, control and mission types — as ordinal-bound until shown otherwise, and prefer adding
at the END over inserting anywhere.

## ⛔ AN EXE-BOUND CLASS'S VIRTUAL SLOT IS AN ABI OBLIGATION — never remove a virtual above one

The same obligation as an enum ordinal, one level up. The EXE calls the virtuals of the classes it holds
(`CvPlayer`, `CvCity`, `CvUnit`, `CvPlot`, `CvGame`, `CvTeam`, …) **by their POSITION in the vtable**, never by name, so
removing a virtual declaration shifts every virtual declared after it, and the EXE's call lands on a different
function. The export test above cannot see it: a virtual call uses no export. ⇒ **A dead virtual's slot stays,
inert,** with its signature unchanged, and the derived class answers it with nothing; a new virtual goes at the END.
⚑ The worked case: removing `CvPlayer::AI_chooseEvent` (a pure virtual) with the event machinery moved
`CvPlayerAI::write` into the slot the EXE calls as `read`, so every save load wrote to the read stream
(`ERR: Not a writable stream` in `app.log`), the EXE threw, and the game exited during the load, crashing in the
teardown. Nothing reached `SaveRead.log`, which is why it read as a save-migration fault and was not one.

## Patching the EXE in memory

A defect inside the closed EXE that no DLL call can avoid is fixed by changing its code or data in memory, in
`Infrastructure/CvEnginePatch`. The file on disk is never touched.

- **⛔ Every patch checks the EXE's own bytes first**, at the address it changes and at the code that depends on the
  result. On any mismatch it writes nothing: another EXE build has other code at that address.
- **Every patch reports itself** as `[GFX] enginePatch` in `Graphics.log`: `applied`, `unknownEngine`, `protectFailed`,
  or `nothingMapped` when the art packs were already unmapped.
- **Motion blur is switched off this way.** The EXE draws a blur trail behind a unit when the player option Quick Moves
  is on, or when the unit has to move faster than its `getAnimationMaxSpeed`. To build it, `0x004C4240` unpacks the
  unit's texture to a 24-bit copy and never releases the copy: 192 KiB plus smaller sizes for a 256x256 skin, once per
  trail built. The patch makes the trail builder `0x004C4D40` return at once. Its only caller, `0x00610410`, already
  handles a trail that was not built (the EXE does the same for a very short path): it deletes the empty holder.
  Quick Moves keeps its speed and loses the streaks.
- **The art packs are unmapped this way.** The EXE maps every `.fpk` whole when it opens it and keeps it mapped for the
  session. Once a game is loaded, `unmapArtPacks` unmaps the views and clears them in the EXE's own file objects; the
  EXE then takes the path it has for a pack that is not mapped, a seek and a read under the pack's lock.
  - ⛔ **An open packed file can hold a pointer straight into the mapping** (`0x0040FEC0`, used by `0x00688930`), so the
    packs are only unmapped on the game thread between loads. A file opened afterwards gets a copy in ordinary memory.
  - Raw offsets into the EXE's objects are bound to one build, so this patch checks the EXE's timestamp and image size
    as well as its code.

## Save / load

The name-keyed save format, the soft-add / soft-remove rules, the `Assets/savemigration.txt` drain, the two kinds of
`WRAPPER_SKIP_ELEMENT`, derived-serializes-nothing, and the changer-body side-effect audit now live in their own core
spec — **[../specs/save.md](../specs/save.md)** (home of [the soft-remove save discipline](../specs/save.md#3-removing-a-serialized-field--the-soft-remove-via-assetssavemigrationtxt-)
+ [derived data is never trusted from a save](../specs/save.md#5-derived-data-serializes-nothing-)). The one-line reminders that
matter for engine work: field removal is a soft `savemigration.txt` drain (**never** a `WRAPPER_SKIP_ELEMENT`, never a
save-break); derived data serializes nothing; deleting a changer means auditing its whole body for riders.

## ⛔ NO FLOAT WHERE IT CAN REACH SYNCHRONIZED STATE

**Home of [no float where it can reach synchronized state](#-no-float-where-it-can-reach-synchronized-state).**

> *"Using float in any calc that is used in any kind of multiplayer scenario sounds like a gigantic no."*

Civ4 multiplayer is deterministic lockstep: every client runs the same turn and must reach the same state.
CPU-dependent float math (`pow`, `exp`, x87-vs-SSE intermediates, compiler reassociation) can differ in the last
bits, and a **truncation to int turns that into a different answer** — which is an OOS, not a rounding wobble.

**⚖ THE DISCRIMINATOR IS SYNCHRONIZED STATE, NOT "GAMEPLAY": *"gameplay path does not always mean
multiplayer."*** The test is whether the value can reach state every client must agree on:

- **BANNED** — anything feeding a STATE MUTATION or a DECISION every client computes. **An AI decision counts**:
  the AI runs on all clients, so a divergent score picks a different target on one of them.
- **FINE** — anything that dies at the screen: symbol offsets, animation times, health-bar widths, map pixel
  dimensions, and the `*Float` combat-strength reads behind the odds display. ⚠ Display float is already ruled a
  non-OOS ([patterns.md](../architecture/patterns.md) § a composer does not convert for display) — that is a
  statement about *where the value ends*, never a licence to compute gameplay in float and print it.

⚑ **THE CONVERSION SHAPE, worked on `applyDistanceScoringFactor`** (an AI target-attractiveness decay that ran
`pow`/`exp` per call): a curve that factorizes into terms each depending on ONE input becomes **compile-time
integer tables in ×10000 fixed point**, multiplied in `int64_t` and reduced once. Two lookups and a multiply
replace two transcendental calls, and the result is bit-identical on every CPU.
⚠ **Acceptance is the ORDERING, not bit-equality with the float version** — the float answer was never
well-defined across clients, so it is not the baseline. Measured there: 87% of cases identical, worst absolute
difference 66 on a score of 1,000,000, and every ranking change confined to candidates whose scores differed by
≤ 1. A near-tie resolving differently is not a behaviour change; it is the tie being resolved *reproducibly*.

## ⛔ THE SYNCHRONIZED RNG IS SHARED SAVE STATE — do not touch the draws

**Home of [the synchronized RNG is shared state](#-the-synchronized-rng-is-shared-save-state--do-not-touch-the-draws).**

There are three random streams, and only the distinction between them is what keeps a game in sync:

| stream | where | serialized? | what it is for |
|---|---|---|---|
| **`CvGame::getSorenRand`** (`getSorenRandNum`, `CvGame::SorenRand`) | `CvGame::m_sorenRand` | **YES** — `CvGame::read`/`write` | **every gameplay decision.** The overwhelming majority of draws in the tree. |
| `CvGame::getMapRand` | `CvGame::m_mapRand` | **YES** | world generation |
| `GC.getASyncRand()` | `CvGlobals`, not `CvGame` | **NO** | UI / cosmetic only — never a gameplay outcome |

⛔ **The synchronized stream's seed rides the SAVE, and every client advances it in lockstep. So the NUMBER of
values drawn, their ORDER, and whether a draw happens at all are shared game state — not implementation detail.**
Adding, removing, reordering or short-circuiting a `getSorenRandNum` call changes the sequence every other client
and every later turn sees: the symptom is an out-of-sync in multiplayer and a save that no longer replays.
⚑ This is why *"it draws from `SorenRand`"* is a **live named reason** to leave a body's shape alone — one of the
few that [superseded-ideas #22](../architecture/superseded-ideas.md) accepts in place of the dead
"mirror the legacy behaviour" argument. It is a statement about shared state, never nostalgia for legacy code.
⚠ Beware the subtle form: a short-circuit (`bCheap && getSorenRandNum(...)`) skips the draw when the left side is
false, so a refactor that merely REORDERS a condition can desync the stream without touching a single draw.
⛔ **A PATH THAT RUNS ON ONE CLIENT MUST NEVER REACH THE SYNCHRONIZED STREAM, OR WRITE AI STATE.** Draws are never
transmitted: each client advances its own copy, so a screen, tooltip or hover that draws once on the viewing
machine puts that client permanently one step ahead, and the next shared draw answers differently. ⚑ Worked: the
city screen's unit recommendation called `AI_bestUnit` / `AI_bestUnitAI` with the default `bAsync = false`, so
opening a city with an empty queue drew `"AI Best UnitAI"` / `"AI Best Unit"` on the owner's machine only, and
also filled `m_bestUnits`, the city's memo that the next real production choice reads. ⇒ An AI chooser called
for DISPLAY passes `bAsync = true` (async stream, no memo write), and `bNoRand = true` where the answer should not
flicker between redraws.
⚑ **THE TRIPWIRE: `CvSyncedScope` marks the roots of synced execution, and a synchronized draw outside every root
is reported as `[SYNC/draw]` in `Sync.log`** — the stream (`soren` / `map`), the label, and the calling site's
`callerRva` (resolve with `ln CvGameCoreDLL+<rva>` against the PDB), once per site. The check lives in
`CvRandom::getFrom`, so it also sees draws that bypass `getSorenRandNum` (`shuffleArray`, `getInt`, Python's
`getSorenRand().get`); it identifies the two synced streams by address, because `CvRandom`'s layout is bound by the
EXE. Draws before `isFinalInitialized()` are setup that every client runs identically and are not checked.
The roots: the simulation block of `CvGame::update` (from `doTurn` through the turn-slice advance — the per-frame
`gameUpdate` event before it is NOT a root, its frequency is the local frame rate), the `onFinalInitialized` call,
every `CvNet*::Execute`, and the EXE's networked entry points `CvGame::implementDeal` and
`CvPlayer::handleDiploEvent`. ⛔ **A new synced entry point declares a `CvSyncedScope`; a `[SYNC/draw]` line is either
a one-client path to fix or a synced root that was missed — decide which, never silence it.** ⚠ It reports and
does not assert yet: it becomes an assert once a multiplayer session shows the root list complete.

## ⛔ SYNCED CODE READS NOTHING THAT DIFFERS PER MACHINE

Integer arithmetic and RNG discipline keep the computation identical; this keeps the INPUTS identical. Three
inputs differ between machines and must never decide synced code:
- **A user setting.** A BUG option or `.ini` value that changes synchronized state is a **networked per-player
  setting**: the owner's value lives in `CvPlayer`'s modder-option store, reaches every client as a message, and
  synced code reads it through the owner of the unit, city or group it is deciding for. A `getBugOption*` read in
  synced code is a desync. ⚠ The setting is applied when the message EXECUTES, on every client including the
  sender — never set locally beside the send, or the sender's state runs ahead of everyone else's.
  ⛔ **A GROUP'S owner is read through its HEAD UNIT (`getHeadOwner()`), never `CvSelectionGroup::getOwner()`.**
  The EXE's UI selection list is a group it constructs itself and never `init`s, so its owner is `NO_PLAYER`
  ([the ownerless UI selection group](unit-rendering/10-the-firaxis-reference-contract.md)), and it is the group
  the goto-hover pathfinder is handed. `GET_PLAYER(NO_PLAYER)` reads before the player array: an access violation
  at a small `faultAddr` (the option store's offset) the moment the player hovers a move target.
  ⚖ **A GAME-WIDE setting (`MODDERGAMEOPTION_*`) is the HOST's to decide**: only the host machine sends it
  (`CyGame.isRulesHost()` — the network host, the PitBoss server, or the only machine; each machine writes what
  it answered as `[SYNC/host]` in `Sync.log` once the game starts or loads), when it starts a game
  and when it changes one; every client applies it as the message executes. It is never re-pushed on load —
  the save carries the rules the host chose, so no player can change them by loading the game.
- **Local input or UI state** — the keyboard (`gDLL->altKey()`), the selection, a popup's registers, the active
  player. A player's choice travels **in the command's payload**, whole; the `Execute` that applies it reads the
  payload and nothing local.
- **Memory addresses.** A container keyed, hashed or ordered by pointer iterates in a different order on every
  machine, so a synced loop that draws, breaks ties or stops early over one diverges. Synced code iterates by id
  or plot index.

**⛔ THE RNG IS NOT DATA, AND NO JSON AUTHORS IT.** No seed, stream, or draw is curated, and neither the
cascade nor the curator owns any part of it — do not model it, do not migrate it, do not invent a `random`
vocabulary. ⚑ **The line to hold, because it is easy to blur:** what JSON authors is the **ODDS** — a plain number
(`chance`, a probability percent) that the engine's own roll compares against. The **ROLL** is engine mechanism on
the synchronized stream. Authoring the threshold is data; performing the draw is not.

## Pathfinding — two systems

- **`CvPathGenerator`** (`Sources/Infrastructure/`) is the **shipping unit pathfinder** (the legacy engine `FAStar`
  unit finder is compiled out). Fully pluggable via 5 typed callbacks (heuristic / cost / valid / terminus /
  turn-end); `generatePathForHypotheticalUnit` does distance probes with no live `CvUnit`. Shared via
  `CvSelectionGroup::getPathGenerator()`.
- **⚖ A SEARCH FOR AN UNREACHABLE PLOT IS THE EXPENSIVE ONE, SO THE TERMINUS TEST REFUSES WHAT IT CAN.** Nothing
  ends such a search but running out of plots, so it visits everything the group can reach. For an AI-controlled
  group `NewPathDestValid` therefore answers first: a land group is refused a plot that is neither in its area nor
  beside it, and a sea group one that no chain of water, cities and ship-carrying improvements joins to its own
  water (`isSeaRoutePossible`, which floods from the destination, the side that is small when it is cut off). ⛔ The
  area ids alone do not answer for a ship: a city or a canal joins two water areas. The test may only over-admit; a
  plot it refuses is never searched for.
- **⚖ THE NODE TREE SURVIVES BETWEEN CALLS, AND THE RESET CONDITION IS NARROW: `!bSameGroup || pFrom != m_pFrom`.**
  Re-pathing the SAME group from the SAME origin to a different destination keeps every allocated node, its
  `m_iCostTo`, and its flags; only a different group or a different origin resets the pool and the plot info.
  This is the [spatial carve-out](../cascade/06-spatial-and-contextdict.md) working as designed — but it means a
  node's recorded cost may belong to an EARLIER generation, which is why `m_iPathSeq` is compared against
  `m_iSeq` wherever freshness actually matters.
- **⛔ `m_bIsKnownRoute` MARKS A NODE OF A PREVIOUS WINNING PATH, AND IT IS CLEARED ONLY AT ALLOCATION — never at
  the start of a generation.** It is set on every node of the finalized path when a generation succeeds, so it
  survives into subsequent generations over the retained tree.
  ⛔ **So a node being a known route says NOTHING about its cost being current, and a cost-equality invariant
  keyed on the flag is not merely fragile — it is unsatisfiable.** The visited-previously branch reaches its
  relink two ways: the IMPROVEMENT test (`newNode->m_iCostTo > node->m_iCostTo + iEdgeCost`) is entered exactly
  when the two sides are UNEQUAL, and the `isBetterPath` path can only fall through when they are exactly EQUAL.
  An assert demanding equality after the two merge is therefore definitionally false on the first and a
  tautology on the second — it can never hold and can never catch anything. ⚑ The sibling loop in
  `generatePathForHypotheticalUnit` is the same code without it, which is the shape to match.
- **`FAStar`** still drives the **non-movement** queries: **step** (tile-hop distance), **route**, **border**,
  **area** (flood-fill), **plot-group** (trade net). Finders are **stateful + shared** — call `GetLastNode` on the
  *same* finder that ran `GeneratePath` (bug #73 read a stale global → wrong distance). `stepCost = 1` (a hop count,
  not turns or move-points). Quirk: `teamStepValid` checks diplomacy but **not** `isImpassable()` (team paths can
  cross impassable tiles). Finders are per-`MapTypes` (multimap).

## Properties — the generic attribute bag + its legacy auto-placement

> **⚖ The property engine is SELF-CONTAINED BY DESIGN** — what happens inside the property engine stays inside
> the property engine. Its internal semantics (e.g. the cascade property channel's own per-handling,
> `CvCascadeProperty`) are not unified with the generic modifier machinery, and the generic per-count resolver
> serves the ordinary modifier channels, never threads into the property engine.

- **`CvProperties`** is a generic `(PropertyTypes, int)` bag (values + per-turn rates) attachable to any object
  (game…plot). The mutating *rules* are **not** on it — they live in **`CvPropertyManipulators`** on info objects
  (buildings / handicaps / bonuses), run by the solver each turn. Every value change announces
  `SEVT_PROPERTY_ADDED / _REMOVED` from the bag's own mutation sites (+ the in-read reseed) —
  [spine.md](../spine.md). ⚠ The same class doubles as authored INFO data (`CvOutcome`,
  `CvEventInfo`, `CvEventTriggerInfo` prereqs); those instances are default-constructed with a NULL game object,
  which is exactly what keeps a data parse silent on both the notification hook and the spine.
- **`CvPropertySolver`** is a member of `CvGame` (**not** a singleton — `GC.getPropertySolver()` does NOT exist),
  run once per `doTurn` in fixed order **propagators → interactions → sources**, each a predict/compute/correct/apply
  pass (spread resolves against *pre-source* values, then production applies — counter-intuitive).
- **Band auto-placement** (the crime/disease/education/pollution buildings): legacy `CvPropertyInfo`
  `PropertyBuilding` bands silently granted/revoked buildings as a value crossed a threshold, re-derived per turn
  and skipped for NPCs. **That per-turn maintainer is CUT** — the band is now a `requires.operate` PROPERTY clause
  the enabler holds, and the building itself is placed once by `CvCity::placeSystemBuildings` (see
  [../specs/enabler.md](../specs/enabler.md)). Property values fold into the OOS/save checksum.

## Map generation — Python callbacks, DLL fallback

- The DLL drives mapscripts via **named Python callbacks**; undefined ones fall back to DLL / `CvMapGeneratorUtil.py`
  defaults — the contract is the **callback names**, not the impl. (`generatePlotTypes` returning a list, an
  `addLakes` no-op, bare-`return` `normalize*` all suppress the DLL default.)
- **Footguns:** renaming a `TERRAIN_*` tag → the script's `getInfoTypeForString` returns −1 → engine crash later. MP
  determinism needs `PySeed()` in `beforeGeneration` (else clients diverge — Python `random` isn't seeded from
  `MapRand`). File split (non-obvious): `CvMapGenerator` is in `Sources/Infrastructure/`, `CvMap`/`CvGame` in `Sources/Engine/`.

## Gamespeed & calendar — all derived, no stored table

- Pacing lives in **`CvEraInfo`** (per-era historical start/end year, normal-speed turns) + **`CvGameSpeedInfo`**
  (speed %, unit-yield-scale % — served as `getScalar` reads on the exemplar surface; no `100` suffix per the
  scale-naming ruling, [fixed-point-and-scales.md](../specs/curators/fixed-point-and-scales.md)). **No stored turn→date
  table** — `CvDate::getDate(turn, speed)` interpolates over the era year-span / turn-count. The legacy
  `GameTurnInfos` tables, `iStartPercent`, and the separate historical-range defines are GONE; both calendars now
  share the `CvEraInfo` year fields.
- **`<Adapt>` XML tags** dispatch by tag name to a channel (`<Adapt>`→the speed scalar, `<AdaptHammerCost>`,
  `<AdaptUnitYield>`), single evaluator `CvGameObject::adaptValueToGame()`. The option-composed hammer-cost
  derivation is a consuming-system calc (json.md §9 — never an info getter).
- **`CvGameSpeedScale` (`Sources/Engine/`) is the ONE consuming-system calc for "scale this by game speed"** —
  `speedPercent()` / `hammerCostPercent()` / `missionYieldPercent()`, each returning a HUMAN percent
  ([the DRY single-implementation law](../architecture/patterns/03-dry-one-implementation-per.md#dry--one-implementation-per-calculation--evaluation-the-single-source-law)). It exists because the
  info deliberately cannot serve two of them: `hammerCostPercent` composes `GAMEOPTION_EXP_UPSCALED_BUILDING_AND_UNIT_COSTS`
  with `UPSCALED_HAMMER_COST_MODIFIER`, and **an info never reads game state** (json.md §9 — a game option gates
  at the CONSUMING system). ⚠ It converts NOTHING: `CvGameSpeedInfo` serves `speed.world.percent` /
  `missionYieldMultiplier.world.percent` as straggler scalars (`getScalar(SCALAR_SPEED, CASC_SCOPE_WORLD,
  CASC_UNIT_PERCENT)`), and a **percent is not scaled**
  ([the ×100 fixed-point model](../specs/curators/fixed-point-and-scales.md#1-the-model--integer-100-for-amounts-human-only-at-the-in-and-out-boundaries)), so the value is already what every
  caller wants. ⛔ Do not re-derive either percent at a call site, and do not add a `/100` to "correct" it.

## Consuming-system calcs — where an option-composed verdict lives

**⚖ An info never reads game state, so a value composing a GAME OPTION gets its own consuming-system calc — one
place, never re-derived per call site** (json.md §9 +
[the DRY single-implementation law](../architecture/patterns/03-dry-one-implementation-per.md#dry--one-implementation-per-calculation--evaluation-the-single-source-law)). This generalizes the
`CvGameSpeedScale` note above, and is the shape any future one copies: a purely-organizational static-methods
class (no data members, never instantiated — a namespace risks VC7.1/Boost name-mangling) holding the
composition the info structurally cannot.

| calc | composes | replaces |
|---|---|---|
| **`CvGameSpeedScale`** (`Sources/Engine/`) | `GAMEOPTION_EXP_UPSCALED_BUILDING_AND_UNIT_COSTS` × `UPSCALED_HAMMER_COST_MODIFIER` over the gamespeed scalars | per-call-site re-derivation of the hammer-cost percent |
| **`CvTraitSelection`** (`Sources/Engine/`) | `GAMEOPTION_LEADER_NO_NEGATIVE_TRAITS` / `START_NO_POSITIVE_TRAITS` / `LEADER_DEVELOPING` against a trait's alignment + succession rank | the archived `CvTraitInfo::isValidTrait` (an info getter reading game state — the boundary violation itself), **and** the hand-inlined copies of its composition that had spread across `CvPlayer` and `CvGameTextMgr` |
| **`CvBuildCostScale`** (`Sources/Engine/`) | the two BUILD-cost option verdicts: a building's authored cost BANDS under `GAMEOPTION_REALISTIC_BUILDING_COST`, and a unit's training PACE (`UNIT_PRODUCTION_PERCENT` vs `…_SM`) under `GAMEOPTION_COMBAT_SIZE_MATTERS` | the inline derivations in `CvPlayer::getProductionNeeded(BuildingTypes)` / `getBaseUnitCost` — the building half additionally carried a `float` multiplier on a path every build decision runs (an OOS hazard; the bands are whole percent points, so the integer form is exact) |

⚑ **The tell that one is needed: the same option composition appearing at more than one call site.** Those copies
DRIFT — the `CvGameTextMgr` inlines had already lost two legs of the rule (the negative-trait
`START_NO_POSITIVE × DEVELOPING` clause, and the barbarian-selection carve-out), so the set of traits the UI
showed as selectable disagreed with the set the engine allowed. Consolidating adopts the fuller rule.
⚠ **Not every use of these options is that verdict:** the leader level-up valuation reads
`START_NO_POSITIVE_TRAITS` as a level/weighting modifier, which is a different question and correctly stays
where it is. Read what the option is being ASKED, never match on the option name.

## Handicaps — two "handicaps", asymmetric

- **Per-player** (`m_aeHandicap`, saved) vs **game** (`m_eHandicap`, NOT saved — recomputed as the integer average
  of alive *human* players). **The asymmetry:** human-facing economic fields read the *owner's own* per-player
  handicap; **every `getAI*` advantage reads the GAME handicap** — so AI research/production/cost advantages scale
  with the *human's* difficulty, never the AI's own (all AIs default `NOBLE`). To make AIs economically stronger,
  raise the human difficulty. Sole exception: `getAIAdvancedStartPercent` reads the AI's own.
- Traps: score multiplies by the raw handicap **enum index** (reordering XML rows silently shifts score); barb spawn
  is **inverted** (a *lower* `getBarbarianCityCreationProb` = a *higher* spawn chance).

## Info loading — `readJson` (the ONE JSON reader) + `CvInfoUtil` (XML residue)

- **The ONE JSON reader ([exactly one JSON reader](../architecture/patterns/08-the-one-reader-the-load-pipeline.md#the-one-reader--the-load-pipeline-law)) is the load pipeline in `Sources/Data/CvReadJson.{h,cpp}`, entry
  point `loadJson()`.** `Assets/Data` is walked, read, and parsed exactly ONCE per process, on first use, into a
  RETAINED in-memory store (~21 MB of JSON text → ~70 MB of picojson structures on the 32-bit heap); every
  downstream step reads the store, never the disk:
  - **Per-category registration** — `CvXMLLoadUtility::LoadGlobalClassInfoJson` is a thin registration against
    the pipeline: at each category's load point in `LoadPreMenuGlobals`/`LoadPostMenuGlobals`,
    `loadJsonCategory` serves the folder's parsed entities in `_order.json` manifest order, and the
    registration assigns ids two-pass (below), dedup-first-wins on colliding types (the trait simple/complex
    share), creates the pocos, and `mapFrom`s each.
  - **The full pass** — `loadJson(JSON_LOAD_PREMENU)` / `loadJson(JSON_LOAD_POSTMENU)` at the END of each XML
    phase: clears the repos, re-registers every store entity (REUSE-ONLY ids — a type is mapped only after its
    registration has landed; pre-registering a postmenu type crashed the load), re-runs the idempotent
    `mapFrom` on EVERY entity against the complete registry, mints + resolves the classification registries,
    runs the FK/reverse passes — whose closing `rp_derive*` sub-passes are the ONE home for a member derived
    from ANOTHER info's edges (`deriveAtRegistryComplete`; the reverse view is final there, so such a member
    materializes once and its getter is a bare read, [materialize at mapFrom](../architecture/patterns/07-materialize-at-mapfrom-no-runtime.md#materialize-at-mapfrom--no-runtime-string-reads-in-info-getters-the-single-source-laws-load-time-sibling)) — and compiles the
    DepositIndex. The premenu/postmenu PHASING is load-bearing:
    premenu consumers need premenu categories mapped before the menu; the postmenu types
    (processes/votes/espionage-missions/spawns) register late, so the postmenu re-run is what completes every
    cross-category FK edge. The postmenu pass ends by FREEING the store — after load, no JSON-shaped object
    survives.
  - **Fail-loud coverage** — the four failure counts print UNCONDITIONALLY to `Loading.log` on every pass
    (`[READJSON] coverage unresolvedFk=N unconsumedSections=N unknownKeys=N missingKeys=N`), plus one
    `[READJSON] ERROR unknown-key` line per non-reserved object key outside the CLOSED family vocabulary
    (`CvJsonParse.cpp` `CJK_FAMILY_KEYS`, mirrored from `Tools/Migration/family_census.py`) and one
    `[READJSON] ERROR missing-key` line per REQUIRED key no entity authored; the per-item
    detail rides the `SD_READJSON` spine events.
  - **⛔ `jsonIdFk` ANSWERS `-1` FOR TWO DIFFERENT FAILURES, AND THE CALL SITE CANNOT TELL THEM APART.** A key
    that is PRESENT with an id that does not resolve routes through `jsonResolveId`, so it lands on the
    `unresolvedFk` census; a key that is simply ABSENT returns `-1` having touched no census at all. Both reach
    the reader as the same `< 0`, so for years the reported half and the silent half were indistinguishable at
    every fallback in the tree.
    ⚑ **The absent half is the QUIETEST miss the reader has**, and that is structural rather than a matter of
    degree: an unknown key is data the reader cannot place, an unconsumed section is data that reaches no getter,
    an unresolved FK is an id that names nothing — all three leave a TRACE IN THE DATA. A missing key leaves
    none. The file parses, every key present is known, every section is consumed, and the substituted default is
    indistinguishable from an authored value. *(Worked: `UNIT_TRIBAL_GUARDIAN` ran on a `UNITAI_UNKNOWN` default
    its own `identity.unitAIs` forbade, and nothing anywhere said so.)*
    ⇒ **So a fallback substituting a SEMANTIC default records it** — `jsonNoteMissingKey(type, key, fallback)`,
    naming the value actually in effect. ⚖ Only where the default can be WRONG: a role, a domain, a category. A
    numeric zero or an empty list is not recorded, and neither is a default the CURATOR deliberately elides
    (`identity.aggression` omits its 5) — there, absence and the default mean the same thing and a report would
    be noise that buries the real ones.
  - **⛔ A DROPPED ROW ANNOUNCES THROUGH THE EXISTING CENSUS, never a new one** ([a dropped trigger
    announces](../specs/triggers.md)). A malformed or id-less element inside a consumed
    section is `jsonNoteUnconsumed(type, "<section>/<why>")` — the shape `CvGrants` already uses
    (`entryHasNoResolvableId`) and `CvBuildInfo`'s `produces.features` / `produces.terraform` rows now match.
- **`CvInfoUtil`** is the XML loader for the not-yet-replaced info types: one `getDataMembers()` declaration
  derives read/copyNonDefaults/checkSum/init (`CvBuildInfo` is the reference). **The forward direction is
  top-down JSON via `readJson`, which bypasses `CvInfoUtil` entirely** — do NOT chase the old "migrate remaining
  infos to declarative XML" goal.
- The asset **checksum** is serialized and nothing consumes it: it does NOT gate MP OOS, does NOT block loading,
  and no code compares the savegame's value against the current one — so checksum parity is irrelevant when
  restructuring data, at zero cost to an existing save.
  ⚖ **It is WRITE-ONLY state, and it is cut in a FOCUSED PURGE PASS at the end** — not piecemeal here.
  Removing it is a serialized-member soft-remove ([save.md §3](../specs/save.md): full-delete the read + write,
  name the tag in `Assets/savemigration.txt`), and that discipline is done once, deliberately, across every
  orphaned serialized member together rather than one at a time as each is noticed. ⛔ This is owner-ruled
  SEQUENCING, not a deferral to hide behind: the pass is a named piece of work, and any other write-only or
  consumer-less serialized state found on the way belongs to it — record it here rather than cutting it alone.
  Recorded so far for that pass: `CvPlayer::m_iCompatCheckCount` and `CvPlayer::m_iMotherPlayer` (both
  round-trip the save and are read by nothing).
- **Category id ORDER comes from the `_order.json` manifest** (`Assets/Data/<cat>/_order.json`): `loadJsonCategory` sorts a category's entities by manifest position before
  the registration assigns ids, so the engine ids reproduce the LEGACY id order (base XML document order, then
  module additions) and every id-ordered UI surface keeps its familiar layout (the level-up promotion popup groups
  each line's tiers adjacently because the XML did). A type absent from the manifest (synthetic `TECH_GAME_START`,
  future additions, a manifest-less category) sorts AFTER every listed one, alphabetically — the legacy
  new-stuff-appends-last behaviour. A manifest is authored JSON like the rest: a new entity is appended to its
  category's manifest, and a removed one leaves it.
- **⛔ `TECH_GAME_START` IS AN ORDINARY TECH RECORD — one object, registered and mapped like every other tech,
  never a second object beside the registry's ([superseded-ideas #43](../architecture/superseded-ideas.md)).** It is
  never researchable (`identity.disable`, the tech domain's static exclusion), every civilization grants it, and
  an old save that lacks it gets it from the `CvTeam::read` backfill
  ([enabler.md §2](../specs/enabler/02-pass-1-generate-the-frontier-the.md)). The cascade, the enabler and the
  capability context read it through the tech registry and its own tech fact, like any held tech.
- **The per-category registration is TWO-PASS by requirement, never one.** Each JSON category loads by (1) registering
  **every** type→id (`setInfoTypeFromString`), then (2) running `mapFrom` on each entity. `mapFrom` resolves its FKs
  at parse time (`jsonResolveId` → `getInfoTypeForString(id, /*bHideAssert*/true)`), so a single register-then-map
  pass silently DROPS any **same-category forward reference** — an id naming a sibling that sorts *after* its owner.
  The miss is invisible (`bHideAssert` writes no `Xml_MissingTypes.log` line);
  it only shows in the FK census (`jsonUnresolvedIds`). This severed ~47% of unit
  `requires.build.dormant`/`replacedBy.units` edges — the entire upgrade/dormancy chain
  (machete→musketman→rifleman→trench_infantry, every trigger sorted after its owner), so no old unit went
  dormant/replaced and the build list showed everything. The two-pass load is the fix; **do NOT collapse it back**.
  Cross-category forward refs (an earlier-loaded category naming a later one — specialist→UNIT, building/unit→
  CIVILIZATION, …) are resolved by the SAME principle one level up: `loadJson`'s full pass re-runs
  the complete `mapFrom` on every entity once ALL categories are registered — `mapFrom` is idempotent by
  contract (`CvInfo.h`), and `/state/info?type=X` is the standing loaded≡authored verification.

## Player and team slots — civs 0..39, NPCs 40..50

- **The layout is fixed by `CvDefines.h`:** civ players and teams are slots 0..`MAX_PC_PLAYERS`-1 (0..39); the NPCs
  are slots 40..50, each on the team with its own id (`BEAST_PLAYER` 40 … `BARBARIAN_PLAYER` 50, which the EXE
  expects last). Of the NPC slots, 40-43, 49 and 50 are in use (`CvGame::init` adds 40-43 and 49); 44-48
  (`NPC4`..`NPC0`) stay unused but still exist, each on its own team.
- **⛔ THE EXE COUNTS SLOTS 0..49 AS CIVS** (`CvGlobals::getMaxCivPlayers` answers `MAX_PLAYERS-1`) **and
  renumbers teams over all of them.** When a Custom Game puts two players on one team, the EXE closes the gap by
  moving every later slot down one team through `CvInitCore::setTeam`, NPC slots included. Such a move would put
  the unused NPC slots on their neighbours' teams (slot 44 on the insect team) and leave `NPC0_TEAM` (48) with no
  player, which `CvGame::initDiplomacy` cannot handle (a team with no leader). ⇒ **`CvInitCore::setTeam` holds the
  layout:** an NPC slot always stays on its own team, and a civ slot never joins an NPC team. The EXE's renumbering
  of the civ slots stands. `CvTeam::addTeam` and `CvPlayer::setTeam` refuse a merge or move across the boundary
  before any team counter moves.

## UnitCombat — the fat info class + the cascade-migration note

> Ties directly into the [unit-classification](../specs/skills.md) work — `tags` like `gunpowder`/`mounted` come
> from unitcombats (post-migration).

- **What a UnitCombat IS:** a definition of a unit's **strengths and weaknesses** — the good/bad-against
  column (a shared vs-tag stat bundle), NOT a definition of the unit's TYPE (that is the [tag](../specs/skills.md))
  nor its ABILITIES (those are skills). Three concerns, three homes. This is what it originally was in BTS (a
  vs-based combat grouping); the S2S distillation below restores it.
- Vanilla: a thin label. **S2S/C2C:** a fat `CvUnitCombatInfo` (~150 fields, near-mirror of `CvPromotionInfo` — a
  combat class ≈ a free promotion for every member), many-to-many membership, proliferated to **~981 classes (~77%
  attached to no unit — vestigial)**; ~96% of live classes are inert tags (size/species/motility taxonomies crammed
  into the combat-role enum). **The proliferation came largely from the killed EQUIPMENT mod** — it minted a
  combat class per equipment permutation, which is why the enum bloated into a size/species/weapon taxonomy far
  beyond the strengths/weaknesses role. ⛔ **The `UNITCOMBAT_WEAPON_*` classes are relics of that mod and are never
  used** — not as a group a condition or count names, not as a modifier target, not as the home of a new
  membership; they go in the full unitcombat pass ([group consolidation](../plans/parked/group-consolidation.md)).
- Combat resolution: **additive-accumulate, multiply-once** — ~40 signed-% layers sum into one `iModifier`, applied
  multiplicatively once; "vs X" folds into the *defender's* number. **Four overlapping "vs" channels** add into the
  same `iModifier` with no precedence (silent stacking; a known live bug swaps the vs-class / vs-unit help labels).
- **"Unreferenced ≠ dead"** — two purge blind spots: inactive-module classes that *look* orphaned (Cultures /
  Alt_Timelines / Ideas / ExoticAnimals module XML holds the assignments), and engine runtime-attachment. The ONLY
  runtime-attach selector is `getEra()`: `doSetUnitCombats` (`CvUnit.cpp:26140`) attaches the first combat class whose
  `getEra()` matches the unit's era, on top of the unit's primary/sub `combatClass`es, promotion grants, and heal-as
  types. `identity.religion` is read FROM already-attached combats (`CvUnit::getReligion`, `:30868`), NOT an attach
  selector; `identity.culture` has no attach path at all. A blunt 2026-06-14 purge over-reached on the module blind
  spot and was fully reverted.
- **The 344 `UNITCOMBAT_CULTURE_*` classes were deleted outright, not distilled to a tag** — each was a redundant
  `{description, culture: BONUS_X}` shell duplicating data already owned by `BONUS_X.enables.units` +
  `identity.bonusClassType: BONUSCLASS_CULTURE`, and `CvUnitCombatInfo::getCulture()` had zero engine consumers
  (unlike `getReligion()`, which is live — hence religion classes stay). This is why `identity.culture` has no
  attach path: there is nothing left to attach.
- **Cascade migration:** a UnitCombat is a modifier SOURCE — its vs-tag stats deposit onto the units that carry it,
  sharing Promotion's modifier-family vocabulary (**do UnitCombat + Promotion together**). Its non-stat content
  distills out: identity → tags, abilities → skills, leaving the pure strengths/weaknesses list. Verify live, then
  purge only vestigial/duplicate classes.
- **⚖ THE LOAD-BEARING DISTINCTION: a TAG is what a unit IS; a UNITCOMBAT is the good/bad-AGAINST column,
  and its "vs" modifiers key on TAGS — never on another unit-combat id.** The canonical pair: **`anti-mounted` is a
  UnitCombat** (the modifier group carrying the bonuses), **`mounted` is a TAG** (the identity of the unit it
  fights). So a vs-modifier authors as `strength.unit.percent {unit: IS_MOUNTED}` **ON** the anti-mounted
  unit-combat — and **the UnitCombat id stops being a modifier TARGET entirely.** Its reason to exist is DRY: author
  "these stats vs these tags" once and attach it to every unit of a kind, instead of duplicating them per unit.
  ⛔ **Promotion prereqs/grants likewise key off the TAG**, not `UNITCOMBAT_*`.
  ⚑ **A unit carries BOTH, permanently — the mapping is ADDITIVE, not a replacement:** a mounted unit keeps its
  unit-combat (the vs-tag stat bundle) *and* has the `mounted` tag (its queryable type), because they answer
  different questions — *how does it fight?* vs *what is it?* A unit's effective tags are its own ∪ its combat
  classes'.
  ⚑ **The payoff is a LARGE purge, and it is GATED, not opportunistic: Hundreds of unitcombat files are expected to be purged eventually, once they stop being used** That names the dependency exactly — the proliferation exists because the combat-class enum doubles as an
  IDENTIFIER (the size/species/weapon/motility taxonomy). Once TAGS carry identity, every class that existed only to
  identify becomes dead weight and goes. ⛔ So the purge follows the tag re-expression; purging ahead of it removes
  classes still doing identifier duty (the blunt purge that over-reached and was reverted).
  ⚖ **This is the GOAL, not the now — and TAGS AND UNITCOMBATS LIVING SIDE BY SIDE IS SANCTIONED, not a
  half-state to fix.** The shipped data still keys vs-entries by `UNITCOMBAT_*` ([skills.md](../specs/skills.md) §1
  documents that current shape) and that is FINE: *"there is nothing stopping us from letting tags and unitcombats
  live side by side."* Actually solving the re-expression needs its own **post-rework dedicated pass**, so the two
  shapes coexist until then. ⛔ Do not read the coexistence as drift, and do not "converge" them opportunistically
  mid-rework — the additive model above is exactly why coexistence costs nothing.
  ⚠ **Meeting the gate is NOT a green light, and this is the trap to name explicitly.** Tags taking over the
  identifier role was the purge's stated precondition, so as identity tags land it starts to *read* as permission
  to begin purging — it is not. The purge is a separate, owner-scheduled piece of work, never a live worklist to
  act on now.

## See also

- [../specs/](../specs/) — the cascade model the engine feeds. [../spine.md](../spine.md) — the
  map-before-delete + observability bar that gates cutting any legacy maintainer above.
