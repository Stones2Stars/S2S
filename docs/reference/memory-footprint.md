# Memory footprint — where the RAM goes (the 32-bit ceiling)

> **Reference — how the running DLL uses memory today.** The `CvGameCoreDLL.dll` is 32-bit and shares the
> process address space with the closed Firaxis EXE, so it lives under a **4 GB address-space ceiling** (the EXE is large-address-aware; a `bad_alloc`
> exit near it is the failure mode — [engine.md](engine.md), [validation.md §Turn time](../specs/validation.md)).
> Measured anchor: a late-game save (era 3, **185 cities / ~9,200 units / ~9,600 plots / 17 live players+teams**)
> sits at **~2.2–2.4 GB working set**. ⛔ **The ceiling is ADDRESS SPACE, not working set**: a mapped file takes its
> full size whether or not its pages are in RAM. `python Tools/measure-address-space.py` reads it from outside the
> running game. Measured on the 9,600-plot test save, graphics paging OFF, one session, art packs still mapped:
>
> | Moment | In use | Free |
> |---|--:|--:|
> | loaded, before any turn (paging ON: 2,661 / 1,422) | 3,214 MiB | 869 MiB |
> | after turn 1 | 3,541 MiB | 542 MiB |
> | after turn 2 | 3,603 MiB | 480 MiB |
>
> ⇒ **The first turn after a load is a large one-off (~+330 MiB); later turns add far less, and less each time:** private
> memory rose ~15 MiB a turn over turns 3-8 and ~6 MiB a turn over turns 9-10. An idle game does not grow. ⛔ Never
> multiply the first-turn figure by a turn count. The art packs held **1,215 MiB** of that total (the
> mod's 889, the base game's 326); the DLL unmaps them once a game has loaded
> ([engine.md](engine.md#patching-the-exe-in-memory)), which leaves 3,111 MiB free at that point instead of ~1,900.
> This doc attributes that number to structures, and answers "are textures loaded once or per-instance?".
> ⛔ The only EXE-side window was the `workingSetMB`/`peakWorkingSetMB`/`pagefileMB` gauge (`GetProcessMemoryInfo`),
> and **its route went with the route-table purge**; the script above is the way to read the process.

## The big picture — three FLAT static clusters (~126 MB), and growth outside them

| Cluster | ~MB (late-game) | Grows per turn? | What it is |
|---|--:|:--:|---|
| Resident **info classes** | ~55 | **No** — immutable after load | the boot-loaded `CvJson<X>Info` tables (§1) |
| Per-object **info-sized arrays** | ~31 | **No** (at fixed object/player count) | `CvCity`/`CvTeam`/`CvPlayer` arrays dimensioned by info counts (§2) |
| **Cascade/enabler/property** derived state | ~40 | **No** — recomputed in place | the derived caches (§3) |
| **Art / textures / icons** | ~0 in the DLL | **No** | loaded ONCE, shared; the DLL holds no pixels (§4) |
| **Turn growth** | — | **YES** — ~+330 MiB on the first turn after a load, then ~+15 MiB a turn and falling | memory still in use, mostly on the EXE side, and free space inside its heaps (§5) |

> **⚠ SCOPE CAVEAT — this doc sizes the DLL's OWN data structures, NOT the whole process.** `workingSetMB` is
> **process-wide**; the DLL structures below are a *small slice* of it (~126 MB of ~2 GB). "The DLL uses little" and
> "the process is 2 GB" do **not** contradict — the bulk lives in surfaces static code analysis **cannot see**:
> (1) the **EXE-side Gamebryo scene/graphics** (the biggest; grows as the map is revealed early→late — §5),
> (2) the **Python 2.4 heap** (Revolution/events/UI — entirely uncounted here), (3) **save/serialization buffers**,
> (4) **heap fragmentation**. The vast majority is (1), the actual assets on the map, which is why graphics paging
> works.

**Headline:** none of the big *DLL* structures is where the memory goes. The three static clusters sum to **~126 MB
(~5 % of the working set)** and are flat. The useful conclusion is the *inverse* of what it looks like: **DLL-side
trimming (the unitcombat purge, flattening the 2D arrays) buys single-digit MB — it is NOT the lever.** The
~800 MB→2 GB is overwhelmingly the assets on the map (§5), so the lever is how many plots hold graphics (§4).

---

## 1. Resident info classes — ~55 MB (~2 %)

Boot-loaded once, immutable after load (`CvInfo.h` "write-once-at-load"), so they **cannot** grow during play.

| Category | Count | ~total MB | Notes |
|---|--:|--:|---|
| **buildings** | 5,202 | **~28** | ~half the info footprint — the largest count AND the fattest struct (~2.8 KB inline) |
| units | 2,073 | ~9 | |
| promotions | 1,229 | ~4 | ~150-field near-mirror of unitcombat |
| techs | 943 | ~3.4 | heap-heavy (rich requires/enables trees) |
| bonuses / traits / unitcombats / … (rest) | ~4,400 | ~10 | unitcombats now 470 (was 814) |
| **TOTAL** | ~12,800 | **~55** (range ~44–74) | estimate; method below |

**Key structural fact (corrects a common assumption):** the `CvJson<X>Info` pocos do **not** hold dense arrays
sized by other-info counts. Keyed data uses **`IDValueMap` = an inline `vector<pair<id,value>>`** (sparse, heap
only for authored entries). The dense `int**`-sized-by-`NUM_<other>_TYPES` arrays are in the **archived legacy**
classes (`SourceArchive/Infos/CvBuildingInfo.h`) — the JSON migration replaced them with sparse maps, so the pocos
are *leaner* than what they replace. The per-instance tax that remains is the **materialized modifier scalar block
(~130 ints) + ~50 empty container heads** carried on every building whether authored or not.

*Method: `A` inline-struct floor (member counts × count, 32-bit widths) + `B` authored-heap (on-disk JSON bytes ×
~0.55). The soft part is `B`'s factor; counts and on-disk bytes are exact. A live `sizeof`/heap-walk probe would tighten it.*

---

## 2. Per-object info-sized arrays — ~45 MB, and the fragmentation problem

Every `CvCity`/`CvTeam`/`CvPlayer`/`CvUnit` allocates arrays dimensioned by info counts (`new T[GC.getNum*Infos()]`)
in its `reset()`/`init()`. At the live counts this is **~26 MB data + ~5 MB tiny-block overhead ≈ 31 MB (~1.5 %)**.

| # | Array | Class | Dimension | Total | Note |
|--:|---|---|---|--:|---|
| 1 | Bonus family (`…ExtraBonusAidModifier` …) | CvCity | Bonus 902 (one ×Property) | 7.7 MB | largest survivor; 902 tiny `int[7]` allocs per city (`CvCity.cpp:712`) |
| 2 | `m_paiUnitProduction` + 2 GP-rate | CvCity | Unit 2073 ×3 | 4.6 MB | |
| 3 | `m_ppiBuildingCommerceModifier` | CvTeam + CvPlayer | Building×Commerce 5202×4 | 3.5 MB | the one remaining Building-outer 2D array |
| 4 | 6× UnitCombat arrays | CvCity | UnitCombat 470 ×6 | 2.1 MB | the unitcombat 814→470 drop reclaimed ~1.55 MB here |

**The real cost is fragmentation, not bytes.** A Building-outer 2D array (`int**` with 5,202 rows) allocates
**~5,200 tiny heap blocks per owner** — so `m_ppiBuildingCommerceModifier` alone is ~177k blocks across 17 teams +
17 players — heavy allocator overhead and address-space fragmentation, disproportionate on a 32-bit heap, over data
that is almost entirely zero. Flattening it to one contiguous block (or sparse storage) would reclaim the overhead
and cut fragmentation. **This cluster also scales with PLAYER/TEAM count:** the 2D arrays attach to every
*initialized* slot, so the figures above roughly triple at the full 51 `MAX_PLAYERS`/`MAX_TEAMS`.

⚑ **The accumulator cut is what shrinks this cluster, and it is the lever that actually works here** — a
Building×Specialist array on `CvTeam` was on its own the single largest entry in this table, and cutting the
accumulator took its ~88k tiny blocks with it ([the uniform legacy-accumulator cut](../cascade/03-no-staleness-no-selfheal.md#-the-legacy-accumulator-cut--every-accumulator-one-uniform-mechanism)).
Each further accumulator dimensioned by an info count pays back the same way, which is worth knowing while
weighing a cut — though §5 still holds: this whole cluster is not where the process memory goes.

---

## 3. Cascade / enabler / property derived state — ~40 MB, flat

Maintained in place by the facts, into fixed-width storage; never grows per turn.

| Structure | Per object | ~total | Note |
|---|---|--:|---|
| **CityEnabler** tri-state arrays | ~42.6 KB/city | ~14.6 MB | (5202+2073 ids × 6 B). **~5× the spec's stale "8.5 KB/city" estimate** — the shipped `EnablerDomain` adds two `short` refcount planes + a flags byte per id ([enabler.md §7.1](../specs/enabler.md) budget predates this) |
| **a dense per-building/per-unit keyed ledger** | ~30.4 KB/city + /player | ~10.4 MB | the shape to AVOID re-growing: a full-width `assign(5202,0)+assign(2073,0)` per touch is mostly-zero. Measured here so the space-for-time trade is made deliberately, under the [KEYS ONLY WHERE NEEDED](../cascade.md) ruling, not by default |
| Operating-building sets | ~6–10 KB/city | ~2.8 MB | scales with buildings-present |
| Plot yield cache + plot properties | ~150 B/plot | ~2.2 MB | |
| CvPlayer 8 history hash_maps | ~257 KB/player @T1338 | ~3.9 MB | **GROWING + serialized** (see §5) |

The whole derived surface is ~40 MB and **flat** — not the grower.

---

## 4. Textures & icons — LOADED ONCE (shared), not per-instance

**Verdict: once-shared.** The DLL holds **no per-unit or per-building texture/mesh copy** — only a tag string on
the (shared) Info, and per instance an index into the shared Info array.

- **Art defines (id→file map) load once** into the `ARTFILEMGR` singleton (`CvArtFileMgr::GetInstance`), one
  `vector<CvArtInfo*>` + `map<tag,ptr>` per art type, populated once at load.
- **A `CvArtInfo*` holds only path strings** (`m_szKFM`, `m_szNIF`, button path) — never pixel/mesh bytes. The EXE
  loads the referenced `.nif`/`.kfm`/`.dds`.
- **An Info stores only a tag** (`m_szArtDefineTag`); `getArtInfo()` → `ARTFILEMGR.get<X>ArtInfo(tag)` returns the
  **shared** pointer. `CvUnit::getArtInfo()`/`getButton()` delegate straight to the shared Info.
- **Button icons (DDS) are once** — one shared path per art-define (each button is its own DDS file, loaded once
  by the EXE, not a per-widget copy).
- **The one genuinely per-instance art object** is the DLL-side scene-entity handle `CvUnitEntity`, and it is
  **pooled/dynamic**: `ENABLE_DYNAMIC_UNIT_ENTITIES=1` gives a real entity only to on-screen units (plot center /
  active player), otherwise a shared `g_dummyEntity`; even a real entity references shared assets by path. It is
  counted + probed (`[PERF/entity]`).
- **⛔ EXE render side (Gamebryo): TEXTURES ARE SHARED, UNIT GEOMETRY IS SHARED, PLOT GEOMETRY IS COPIED.** Every
  model loads the same way (`0x0069A880`: a cached original plus a clone that shares its vertex data). Plot and city
  graphics then pass through `CvGeometryJoiner` (`0x004632C0`), which merges the pieces into NEW vertex buffers; no
  unit code calls it. Counted in the live process, whole map loaded (paging OFF):

  | | Objects | Distinct vertex sets | Used by one object only |
  |---|--:|--:|--:|
  | skinned (units) | 6,252 | 248 (1.8 MiB) | 22 |
  | static (plots, cities, terrain) | 146,331 | 34,187 (187 MiB) | 31,662 (180 MiB) |

  Of 2,313 named textures, 2,301 had distinct paths: one load per file, however many objects use it.
  ⇒ Loading the whole map cost ~556 MiB of address space over paging ON, **at least ~60 KB per plot** (cities and units
  included). Paging saves the plot's own geometry and scene objects, plus textures nothing else on screen needs.
  ⚑ **A piece of plot geometry costs about twice its vertices.** The process heap holds ~69,000 blocks of ~3 KB each
  (214 MiB) beside ~36,000 static vertex sets (187 MiB): nearly two blocks per set, so most likely a fixed cost of each
  graphics buffer. The library that allocates them is not identified.
- **⛔ FPK IS A RESIDENCY QUESTION, NOT A LOAD-TIME ONE — AND THE ART PATH IS NOT WHERE THE LOAD TIME GOES.**
  Packed, the whole art set takes address space until the DLL unmaps the packs (its pages enter RAM only when read);
  unpacked, assets load on demand and the working set
  climbs toward the same ceiling as the map is revealed. ⇒ **The memory difference is REAL AT LOAD and ERODES
  AS YOU PLAY**, which is why a mid-session comparison shows packed and unpacked as near-identical while a
  measurement taken at the loading screen shows a large saving. Both readings are true of different moments;
  neither is the other's refutation.
  ⚑ **MEASURED, unpacked (31,716 loose files, 1,113 MB, 5,210 dirs):** the engine **indexes every art file in
  ~5 seconds** (30,162 reads, ~90 MB — a ~3 KB header per file) and then **issues ZERO further file reads for
  the entire remainder of the load.** ⛔ So no art-packing change can move load time: after indexing, nothing
  is being fetched from disk at all. The filesystem is not the constraint either — traversing all 31,418 files
  costs 0.13 s and reading all 887 MB costs 1.7 s, against 0.35 s packed.
  ⚠ **The load time that remains is DLL/EXE compute, not art.** One named hot path, sampled repeatedly:
  `CvGame::onFinalInitialized → CvCity::placeSystemBuildings → setHasBuilding → processBuilding →
  CvPlayer::updateTradeRoutes`, which recomputes **every** city's trade routes for **each** system building
  placed, each walking plot groups via `isConnectedToCapital`.
  ⛔ **The "load faster without FPKs" framing that stood here is RETIRED** — it named a target that the
  measurements do not support.

- **⛔ THE DLL CANNOT MAKE TWO PLOTS SHARE ONE ASSET — THERE IS NO SHARING PRIMITIVE TO REACH FOR.** Plot
  graphics are requested by COORDINATE (`RebuildPlot(x,y)`, `RebuildTileArt(x,y)`, `RebuildRiverPlotTile`,
  `ForceTreeOffsets`); an asset handle never crosses the boundary. A census of both EXE-side interfaces
  (`CvDLLEngineIFaceBase` 71 virtuals, `CvDLLEntityIFaceBase` 26) finds **no instancing / sharing / clone /
  reuse vocabulary anywhere**. ⇒ Whatever copying happens between `(x,y)` and the finished scene node is
  EXE-internal and unreachable. **The only two quantities we control are HOW MANY objects have graphics
  (residency) and WHAT ONE COPY COSTS (art payload).**
  ⚑ **MEASURED, paging on, fog of war, no units visible: panning alone took the process 1.1 GB → 1.8 GB.**
  That is ~70–190 KB per plot against a **68 KB mean NIF** — asset-scale, not pointer-scale, which is the per-plot
  geometry copy above plus first-time texture loads. ⚠ It is bounded at roughly ONE copy per plot (~9,600), never a
  large multiple: the 32-bit ceiling would not hold otherwise.
- **The plot-graphics residency configuration is what makes that growth permanent.** `ENABLE_VIEWPORTS = 0`, so
  `CvPlot::shouldHaveGraphics()` (= `IsGraphicsInitialized() && isInViewport()`) passes for **every** plot; its
  `&& isRevealed(...)` clause is commented out, so panning over unexplored fog still builds graphics.
  `ECvPlotGraphics` annotates its own costs — **`FEATURE` (improvements + resources + terrain features) is the
  ONLY High-memory plot component**; `SYMBOLS`/`RIVER`/`ROUTE` are Low, which is why their `PAGE_IN_DIST_* = 999`
  (whole-map) values are deliberate and not a misconfiguration. ⛔ **But `PAGING_RESIDENT_SOFT_CAP = 3000000` is
  compared against `g_iNumPagedInPlots`, a PLOT COUNT bounded by map size (~9,600) — so the proactive evictor
  can never fire** (code default is `6000`), and `MAX_DESIRED_MEMORY_USED = 3500000` KB (~3.58 GB) is compared
  with the WORKING SET, which stays far below it when address space runs out, so the safety net does not fire either. ⇒ `FEATURE` graphics page IN within 15 tiles and are
  never given back: a ratchet, which is exactly the measured climb.

**Implication:** the **DLL art surface is flat after load** (shared once — tag strings only), so
working-set growth during play is not DLL art re-instantiation. But on the **EXE side** plot geometry
and scene objects **do** scale with the plots that hold graphics — so residency IS a memory lever *there*, which is
exactly §5's ⭐ grower.

---

## 5. Where the growth actually goes

The static clusters (§1–§4) are flat, so the growth is elsewhere. There are TWO distinct questions — the
**early→late baseline growth** (~800 MB→2 GB) and the **turn growth** (large on the first turn after a load, small after).
Grounded candidates, biggest first:

- **⭐ EXE-side revealed-map scene + city/unit models — the prime early→late grower (black box, gauge-only).**
  Early game most of the 9,600 tiles are *unexplored* and not in the Gamebryo scene; late game the whole map is
  revealed → the EXE holds terrain/feature/improvement/route/river scene nodes for all 9,600 tiles **plus** the 3D
  models for 185 cities (each with hundreds of buildings) and thousands of unit models. This scales exactly with
  exploration + city/unit count and is the vast majority of the 800 MB→2 GB. Only observable via the
  `workingSetMB` process gauge (currently un-emitted) — the DLL cannot see inside the EXE scene.
- **Motion blur textures, leaked by the EXE** — about 12 MiB of one ~19 MiB turn with Quick Moves on, 1.6 MiB in a turn
  with it off. The DLL switches the blur off ([engine.md](engine.md#patching-the-exe-in-memory)).
- **Memory still in use, mostly EXE graphics.** With the blur off, six turns added ~88 MiB: ~40 MiB in blocks still in
  use, ~26 MiB of free space inside the heaps, ~11 MiB in the pathfinder's node pool (kept and reused).
- **True leaks: ~40 KiB a turn.** Following every pointer from the modules, stacks and non-heap memory leaves 0.7 MiB
  unreachable after ten turns, nearly all of it texture path strings the EXE never frees; the DLL's share is ~70 KiB,
  once, during loading. Every loaded unit model belonged to a living unit.
- **Python 2.4 heap: not a grower.** About 223,000 live objects, and the number stayed level over the turns counted.
- **Turn-processing allocation churn + heap fragmentation.** Pathfinding vectors
  (`CvReachablePlotSet`/path vectors alloc+free every pathfind), the property-solver full rebuild each `doTurn`, the
  a full-width keyed-ledger `.assign(getNumBuildingInfos())` realloc per touch. **Churn, not net accumulation**: the
  first turn after a load is the first to allocate these working buffers, which makes them a candidate for the
  first-turn jump. Not attributed by measurement.
- **Save/serialization buffers** — the whole game state serialized each autosave (large, transient).
- **True never-released DLL accumulators (small, ruled out as the big mover):** `CvPlayer`'s 8 history `hash_map`s
  (~3.9 MB @T1338, survive reload); `CvContractBroker::m_workRequests` (measured-bounded). Too small to be the growth.

Plot geometry stays at ~187 MiB from turn to turn. Named textures and unit models rise as art is seen for the first
time, so newly seen art is part of the later growth; how much is not measured.

**Conclusion for the ceiling hunt:** the main lever is plot-graphics residency (§4). The DLL-side levers are minor:
(a) **flatten the remaining Building-outer 2D array** (§2 — kills ~177k tiny blocks + their fragmentation), (b) the
dense buildRate ledger (§3), (c) the allocation-churn pooling in turn processing.

---

## 6. Finding what grows — the `MemTrack` build

The `MemTrack` config records the call stack behind every live block the DLL allocates. From `Sources/`, with the
game closed:

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File ../Tools/_Build.ps1 MemTrack rebuild deploy
```

`Logs/MemTrack.log` gets one report when a game has loaded or started and one after every turn, each listing the call
stacks whose live memory moved by 1 KiB or more since they were last listed. `python Tools/memtrack-report.py` names the
functions, using `Build/MemTrack/CvGameCoreDLL.map`, so the map must come from the build that wrote the log.

- **It sees the DLL's own `new` and nothing else.** Each report also prints the whole process's private memory: growth
  there that is missing from the DLL total belongs to the EXE, to Python, or to memory the DLL gets some other way.
- **⛔ A tracker must never move or enlarge a block.** The EXE frees memory the DLL allocated (the lists filled by
  `CvGame::getPlotUnits` and `getGlobeLayers`), so it must receive the allocator's own address; a header in front of
  the block corrupts the heap. All records are kept beside the heap.
- ⚠ **A block the EXE frees stays listed until its address is used again**, so growth in a function the EXE calls is
  not a leak until checked.
- It writes its own file and not a spine event, because rendering and queueing one allocates through the `new` being measured.

## See also
- [engine.md](engine.md) — the 32-bit/VC7.1 toolchain + the closed-EXE ABI that fixes the ceiling.
- [spine.md](../spine.md) — the memory gauge and why its route is gone.
- [../architecture/state-repositories.md](../cascade.md) — the derived-cache model (§3).
- [../specs/validation.md](../specs/validation.md) — turn time and memory as acceptance signals.
