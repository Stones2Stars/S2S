# 3.5 Predicates — a system's runtime-state query

> Part of the **[03-the-shared-vocabulary](../03-the-shared-vocabulary.md)** spec.

A predicate asks the game state a yes/no question a static file can't hold ("is this the capital? a river?"). It
is **evaluated against the deposit's target** and so carries **no `_PLOT`/`_UNIT` suffix** — the target supplies
context: `IS_WATER` on `plots` = a water tile, on `units` = a sea unit. An **unknown/missing predicate is
IGNORED**, never treated as false — retiring a system never spuriously disables unrelated data.

⛔ **A predicate is never specific to one mechanic.** It states a fact about what it is evaluated against, and
every mechanic that asks it supplies that; a data modder reads the predicate, never the code behind it, so one
that answers in one mechanic and silently reads false in another is a trap. A relation is asked between the empire
in context and its **counterpart**, the other empire the question is about, and whatever asks supplies the
counterpart: a trade route its partner, an event the other player it involves.

> **The predicate registry is EXTENSIBLE — and a condition is ALWAYS a predicate, never a bespoke member
> ([conditions are predicates, never bespoke members](#35-predicates--a-systems-runtime-state-query)).** When a deposit's condition has no predicate named verbatim
> below yet, **define a new predicate** (add it here, wire it in the evaluator, and emit the state fact it reads).
> Adding a predicate *extends* the model within the structure. What you must NOT do is encode the condition as a new
> sub-scope **member** (`{family}.empire.capital.percent`, `perMilitaryUnit`) — that changes the core structure (the
> kraken way; see [modifier.md §3](../../../cascade.md), which also notes the **golden-age exception**: `empire.goldenAge`
> is a PERMANENT engine member-mirror (effect-only), because the yield effect is engine-core and not data-defined;
> golden-age length + grant ARE curated JSON (`goldenAge.empire.percent`, `grants.goldenAge`)).
>
> **`IS_*` vs `HAS_*` — literal English.** Plain English picks the prefix: `IS_*` = whether the
> target **is** something (a plot `IS_WATER`, a city `IS_CAPITAL`); `HAS_*` = whether it **has** something (a plot
> `HAS_RIVER`, `HAS_PEAK`, `HAS_COAST`). These semantics span **every target group**, not just plots — a *unit*
> `IS_MILITARY` (defined by the `military` [tag](../../tags.md)), a *city* `IS_CAPITAL` — so a **tag-backed predicate
> reads its tag** (that is how a [tag](../../tags.md) is queried inside a condition). The `HAS_*` set is the
> `<scope>.<target>` filter layer, so `HAS_COAST`
> matches **any** coastal-adjacent plot (water *or* land). The **target is the plot**:
> `HAS_PEAK` = the plot has a peak (a special case — a peak behaves as *both* a feature and a terrain, so a plot
> could *in theory* carry a terrain **and** a peak, e.g. grassland+peak; it just doesn't happen in practice). The
> `HAS_COAST`/`HAS_RIVER`/`HAS_PEAK`/`HAS_HILLS` target-filters follow the §3.5 predicate semantics; `MAPCATEGORY_`
> is an XML-only Type referenced from `requires.build` ([naming.md](../../naming.md)). Their space-map extensions are
> defined by the space-map work.

> **⛔ A GENERALIZED PLOT PREDICATE RESOLVES THROUGH A `foldTargets` INFO — WE NEVER FOLD ONTO A BOOLEAN
>.** A fold can never land on a boolean predicate; it needs a target to fold onto. A deposit lands on a
> concrete substrate ENTITY (a terrain, an improvement), so a predicate that names a CATEGORY rather than an
> entity — `IS_WATER`, `IS_LAND`, `HAS_HILLS`, `HAS_PEAK`, `IS_FLATLANDS`, and the space/planet domains — has
> nothing to attach to and silently delivers NOTHING. ⚑ **The failure is total and silent, which is why this is a
> hard rule:** every `IS_WATER`-conditioned plot deposit in the shipped data (Lighthouse, Pier, Seawalls,
> Fisherman's Hut, the Seafaring achievement) resolved on ZERO plots, while the river/irrigation deposits beside
> them — whose plots carry an improvement to fold onto — applied normally. Nothing errored and no value looked
> wrong; the yield was simply absent.
> ⇒ **Each generalized plot type is a PREDETERMINED INFO** under `Assets/Data/foldtargets/`, one object per file,
> naming the concrete substrate entities it means (`IS_WATER` → the ocean / sea / coast / trench / lake terrains),
> as `terrains` and `features` (`IS_IMPASSABLE` → the impassable terrains and `FEATURE_ICE`); a plot whose terrain
> or feature is named holds it.
> The evaluator resolves the predicate against that set, so the fold always has a real target.
> ⚑ **The point is MODDER LEGIBILITY, not engine convenience: *"this gives understandable options for the
> modders going forward."*** It is §1's one promise applied to the plot plane — the data reads cold, so what
> `IS_WATER` MEANS is readable in a file instead of being a hidden engine table. ⛔ So it is DATA, never a
> hardcoded id list in C++: a new water terrain joins by being named there, with no engine change.
> ⚠ **A relief predicate needs no carve-out** — `TERRAIN_HILL` and `TERRAIN_PEAK` are real authored terrains, so
> `HAS_HILLS`/`HAS_PEAK` fold exactly like the rest and nothing special-cases them.
> ⚑ **A file exists for a predicate the DATA authors, never speculatively** — the registry is open like its
> siblings (§8), so `IS_LAND` / `IS_FLATLANDS` / `HAS_HILLS` get one the moment a deposit names them.
> ⚖ **THE GRANULAR DIFFERENTIATION IS THE SECOND STEP, DELIBERATELY: it works first, and the capability is only then used to differentiate similar types, the**
> The fold set is what makes that reachable — once a predicate resolves to a NAMED set, distinguishing coast from
> ocean from deep-sea is authoring another set rather than an engine change. ⛔ Do not build the granular split
> ahead of the plain one working; this is an owner-ruled ORDERING, so
> ["deferred" is banned](../../../../AGENTS.md#design) does not reach it.

- **bare** (parameter-free string), four groups:
  - **environment / domain** `IS_<where>` (target-relative): `IS_WATER` · `IS_LAND` · `IS_AIR` · `IS_SPACE` · `IS_LUNAR` · `IS_MARS`
    (extensible) — each a `foldTargets` info per the ruling above.
  - **relief form** `IS_FLATLANDS`: a plot with **no relief** — neither hills nor peak.
    It is relief-only (water is also relief-free), so **flat land** composes it with the domain: `{all:["IS_LAND","IS_FLATLANDS"]}`.
    The engine's per-plot-TYPE `PLOT_LAND` accumulator maps to exactly that pair.
  - **plot attributes** `HAS_<attr>` (relief & adjacency a plot carries, orthogonal to environment so they
    compose): `HAS_PEAK` · `HAS_HILLS` · `HAS_COAST` (adjacent to water) · `HAS_RIVER` · `HAS_FRESHWATER` ·
    `HAS_IRRIGATION` · `HAS_FEATURE` ("has *any* feature") · `HAS_IMPROVEMENT` · `HAS_ROUTE` (has
    *any* improvement, route — `"!HAS_IMPROVEMENT"` is an empty plot for one). ⛔ A bonus is always named:
    `HAS_BONUS` takes a `BONUS_` id and has no bare form. That a plot holds at most one bonus is the placement's own
    rule (`CvVerbs::canPlaceBonus`), never a condition. · `HAS_LANDMARK` (the plot is an auto-detected geographic
    **landmark** — `getLandmarkType() != NO_LANDMARK`, i.e. bay/forest/jungle/peak/mountain-range/desert/lake; used by
    landmark-yield, which is also `GAMEOPTION_MAP_PERSONALIZED`-gated. NOT a natural wonder).
  - **plot city-relative state** (nested `VICINITY ⊇ WORKABLE ⊇ IS_WORKED`): `VICINITY` (in the city's workable
    radius) · `WORKABLE` (in radius and eligible to be worked) · `IS_WORKED` (a citizen works it this turn).
  - **empire ability:** **`{ "CAN_TRAIN": "UNIT_X" }`** (the empire in context can train that unit — the
    enabler's own verdict, `EnablerKernel::requiresMetForPlayer` over the unit's `requires`, never the unit's
    requirements restated in the condition).
  - **plot empire-relative state:** **`{ "BORDERS": "self" }`** (the plot is adjacent to a plot the empire in context
    owns — it touches that empire's culture borders; owned or not, so "just outside the borders" is
    `all: [ { "BORDERS": "self" }, "!IS_OWNED" ]`). The parameter is `self` only.
  - **empire policy:** `NO_NUKES` (the empire in context holds the `noNukes` policy — nukes are banned for it).
    A nuke-enabling building (Manhattan) carries `requires.build.disabled: "NO_NUKES"`
    — it can't be built while nukes are forbidden. ⚖ **It is the `noNukes` policy, never the game option.**
    A UN resolution or an event that bans nukes sets the policy on every empire ([§9](../10-auxiliary-bespoke-sections.md)),
    so the predicate asks the empire in context. `GAMEOPTION_NO_NUKES` bans nukes from ever being built in that game,
    each nuke entity's own game-option gate; the two are different things and one never answers for the other.
  - **city / player:** `IS_CAPITAL` · `IS_GOVERNMENT_CENTER` · `HAS_POWER` · `HAS_STATE_RELIGION` · `STATE_RELIGION_IN_CITY` ·
    `IS_GOLDEN_AGE` (the player is in a golden age) · **`IS_HUMAN`** (the empire is played by a human; an AI-only
    entry is `"!IS_HUMAN"`. ⛔ It is the player and nothing else; a unit's species is at most a tag, named for what it
    is -- `speciesHuman`, read `IS_SPECIES_HUMAN`) · **`IS_STATE_RELIGION`** (the religion in context is the empire's state religion — a
    source-slot predicate, FALSE with no religion in hand) ·
    **`IS_HOME_AREA`** (the city's area is the player's capital's area — the home-continent test; "other areas" is
    the plain negation `"!IS_HOME_AREA"`, never a second predicate. Retires the `homeArea`/`otherArea`
    condition-as-member authoring on `maintenance` — a maintenance modifier scoped to home/other areas authors as an
    ordinary conditioned deposit on this predicate) ·
    **`IS_REBEL`** (the city's owner is in revolt against a parent civ — the empire-state gate the rebel
    maintenance discount authors on, replacing four hardcoded halvings with one conditioned deposit) ·
    **`IS_HOLY_CITY`** (the *bare* form = the city is a holy city of **any** religion — `CvCity::isHolyCity()`; the
    parameterized `{IS_HOLY_CITY: RELIGION_X}` below keys a specific religion; **`{ "IS_HOLY_CITY": "religion" }`**
    is the holy city of the religion in context, a source-slot form, FALSE with no religion in hand). *(The holy city
    of the state religion is `all: [{ "IS_HOLY_CITY": "religion" }, "IS_STATE_RELIGION"]`, and of a NON-state
    religion `all: [{ "IS_HOLY_CITY": "religion" }, "!IS_STATE_RELIGION"]` — the religion bound by the engine, never
    one predicate for the pair.)*
    The first two are **DISTINCT**: `IS_CAPITAL` = the city is the player's capital; `IS_GOVERNMENT_CENTER` = the city
    holds a government-center building (Palace or a pseudo-palace), runtime-evaluated. Government-center buildings gate
    on `requires.build.disabled: "IS_GOVERNMENT_CENTER"` (one can't be built where a government center already exists —
    a gov-center test, not an `IS_CAPITAL` one).
  - **outcome gates** (evaluated for a UNIT acting on a plot — an outcome's `requires.plot`): `IS_OWNED` (the plot lies
    in owned territory; **`{ "IS_OWNED": "self" }`** — the plot or city belongs to the empire in context, `self` as
    the relations name it; the parameter is `self` only) · `IS_ANARCHY` (the unit's owner is in anarchy) · `CAN_FOUND` (the unit's owner may found a
    city on the plot — `CvPlayer::canFound`, the same verdict the found mission asks). The ACTOR is the unit, so
    every empire atom in an outcome gate (`TECH_X`, `IS_ANARCHY`) asks about the **unit's owner**, never the plot's —
    which is nobody on an unowned tile. That is how one unit carries a region per tech (the space settler's
    `{all: ["TECH_LUNAR_COLONIZATION", {terrain: [...]}]}` rows).
  - **relation** (between the empire in context and its counterpart,
    [the counterpart slot](../../../cascade/12-eval-ctx-and-counts.md)): **`IS_FOREIGN`** (the counterpart is
    another player than `self`; **`{ "IS_FOREIGN": "team" }`** another team, which is the engine's foreign-trade
    gate, `CvCity::totalTradeModifier`. Bare `"IS_FOREIGN"` is `{ "IS_FOREIGN": "self" }`, and the parameter is
    `self` or `team` only. The same side is the plain negation, never a second predicate) · **`SHARES_CIVIC`** (the
    counterpart runs the deposit's SOURCE civic — the shared-civic trade bonus; only meaningful on a deposit a civic
    authors) · **`{ "IS_AT_WAR": "self" }`** (the counterpart is at war with `self`; bare `"IS_AT_WAR"` asks the
    empire in context whether it is at war with anyone) · **`{ "HAS_MET": "self" }`** (the counterpart has met
    `self`) · **`{ "SHARES_BORDER": "self" }`** (the counterpart's territory touches `self`'s). Each answers FALSE
    with no counterpart in hand. A trade route supplies its partner route by route, so no package holds a deposit
    gated on them; the route's own modifier adds each one per route.
    ⚖ **A relation that is two facts is COMPOSED, never one predicate.** A shared state religion is "the religion
    in context is our state religion AND the counterpart's": `all: ["IS_STATE_RELIGION", { "counterpart":
    "IS_STATE_RELIGION" }]`, the engine picking the religion as it picks the counterpart. Its negation pins the
    religion to ours and asks the other side — `all: ["IS_STATE_RELIGION", { "counterpart": "!IS_STATE_RELIGION" }]`
    — never a `noneOf` over the shared form, which the engine would satisfy by picking a religion neither holds.
- **parameterized** `{ PREDICATE: param }`. ⛔ **The key states what kind of thing its parameter is, and takes
  that kind only**: a bonus is `HAS_BONUS`, a bonus class is `HAS_BONUSCLASS`, never one key reading its
  parameter's prefix to decide. The data says explicitly what it means; ambiguity in the structure is the defect.
  `{HAS_FEATURE: FEATURE_X}` · `{HAS_TERRAIN: TERRAIN_X}` ·
  `{HAS_IMPROVEMENT: IMPROVEMENT_X}` (the plot carries that improvement — the plots-filter twin of terrain/feature) ·
  `{HAS_BONUS: BONUS_X}` (a `BONUS_` id only) · `{HAS_BONUSCLASS: BONUSCLASS_X}` (the plot's bonus is one whose
  `bonusClassType` is that class — the category a list of bonuses would otherwise spell out; read at load into the
  class's member bonuses) ·
  `{HAS_RELIGION: RELIGION_X}` · **`{ "HAS_RELIGION": "religion" }`** (the city has the religion in context, a
  source-slot form, FALSE with no religion in hand) · `{STATE_RELIGION: RELIGION_X}` · `{IS_HOLY_CITY: RELIGION_X}` ·
  `{IS_HEADQUARTERS: CORPORATION_X}` (the city is that corporation's HQ — the corp analog of `{IS_HOLY_CITY: …}`;
  carries the corp-HQ revenue condition) ·
  `{HAS_CORPORATION: CORPORATION_X}` ·
  **`{CIVIC_CATEGORY: CIVICOPTION_X}`** (the CIVIC whose value is being resolved sits in that category — the gate a
  trait's *"religion civics cost no upkeep"* authors, as `upkeep.empire.civic.percent: -100` conditioned on it).
  ⛔ It carries the **FULL `CIVICOPTION_` id**, never a bare `RELIGION`, so it can never be read as a `RELIGION_`
  type. ⚑ It is a SOURCE-SLOT predicate ([contexts.md](../../../cascade.md) § THE SOURCE SLOTS): the walk
  resolving a civic sets the slot, and with no civic in hand it answers **FALSE** — resolving it against whichever
  civic a walk reached last would be worse than declining. ⚠ The legacy shape was a target-keyed
  `upkeep.civicOptions.{CIVICOPTION_X}` member, which is the condition-as-member rollerskate
  ([conditions are predicates, never bespoke members](#35-predicates--a-systems-runtime-state-query)) AND matched no kind
  row, so it parsed, reported `unkinded-member` and produced nothing ·
  `{latitude:{min,max}}` · `{existedFor:{min:N}}` (GAME YEARS since built -- what the player has always been told: *"doubles in 1000 years"*. The city stores the build YEAR (`getGameTurnYear`) and every authored threshold is a year count; a turn's year is derived, never stored ([engine.md](../../../reference/engine.md)), so nothing needs converting) ·
  `{HAS_COAST:{minArea:N}}` (the city is adjacent to a water body of **≥ N tiles**; a bare `HAS_COAST` is coastal at
  the default threshold, so an entity needing a *larger* sea body carries the size here).
- **⚖ `HAS_TERRAIN` / `HAS_FEATURE` / `HAS_IMPROVEMENT` ARE TARGET-RELATIVE, and so are the bare
  `TERRAIN_` / `FEATURE_` / `IMPROVEMENT_` / `ROUTE_` atoms.** A **plot** target (a plot deposit, the plot an event
  happens on) asks about **that plot**; a **unit** target (an outcome or promotion gate) asks about the **tile the
  unit stands on**; a **city** target asks about its worked radius. The evaluation names its target — a city
  evaluation binds its own tile as the plot, so the bound plot alone cannot tell them apart.
  `{HAS_BONUS: B}` is always the plot's own bonus.
- **membership sugar** `{ terrain|feature|improvement: [TYPE,…] }` = an `any` of the matching `HAS_*` predicate, so
  it is target-relative exactly as above. ⚠ `{ bonus: [TYPE,…] }` is **not** the plot's bonus: it is the city
  PRESENCE test (an `any` of bare `BONUS_X` atoms, honouring `connection`/`vicinity`). A plot's own bonus is
  `{HAS_BONUS: B}`, composed with `any` for a set.
- **composition is the win:** a Martian peak is `{all:["IS_MARS","HAS_PEAK"]}`; coastal land
  `{all:["IS_LAND","HAS_COAST"]}`; flat land = `{all:["IS_LAND","IS_FLATLANDS"]}` (domain + relief). No bespoke
  "mars-peak"/"coastal-land" type.
- **negation** uses the `disabled` twin (§3.9) or `noneOf` — never a `false` value.
- **defined predicates** — a condition written once and used by name, so the same logic is never spelled out
  twice. One file per predicate under `Assets/Data/predicates/`, holding an ordinary condition:
  ```jsonc
  { "type": "PREDICATE_MET_AT_PEACE",
    "condition": { "all": [ { "IS_FOREIGN": "team" }, { "HAS_MET": "self" }, { "noneOf": [ { "IS_AT_WAR": "self" } ] } ] } }
  ```
  Any condition names it as a bare string, `"PREDICATE_MET_AT_PEACE"`, and it reads as that condition against the
  same target. The `PREDICATE_` prefix ([naming.md](../../naming.md)) is what keeps a name from ever meaning
  anything else.
  - **It is expanded into the condition at load**, so every machine sees the ordinary atoms it holds — the
    enabler's re-gating index included — and nothing evaluates a reference.
  - **A defined predicate may name another; one that reaches itself is refused** and reported in the load
    census, and the name it was used under reads as an unknown predicate.
  - **An undefined name is an unresolved id** in the load census, like any other.
  - A file exists for a predicate the data names, never speculatively.
- (a `PROPERTY_*` band atom is the one exception to presence=`min:1` — absent `min` = no lower bound; §3.4.)

