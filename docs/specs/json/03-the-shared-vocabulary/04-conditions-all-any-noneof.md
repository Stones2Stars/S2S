# 3.4 Conditions — `all` / `any` / `noneOf`

> Part of the **[03-the-shared-vocabulary](../03-the-shared-vocabulary.md)** spec.

A **recursive boolean tree**, identical wherever a condition is needed (`requires`, and a deposit's `enabled`/`disabled`). Three combinators;
each holds a list of **children**, and a child is **either a leaf** (a count/presence atom or a predicate, §3.5)
**or another combinator node** — nesting is allowed to any depth:

- **`all`** = **AND** (`&&`) — every child must hold.
- **`any`** = **OR** (`||`) — at least one child must hold. A plain OR over its **direct children** — *not*
  "OR-groups AND-ed together".
- **`noneOf`** = **NONE** — no child may hold.
- **`!` prefix** = **NOT** on a single leaf-string — `"!IS_STATE_RELIGION"` negates the
  predicate inline, so `all: [{ "IS_HOLY_CITY": "religion" }, "!IS_STATE_RELIGION"]` reads naturally ("the holy
  city of a religion that is NOT the state religion"). It is pure **shorthand for `noneOf:[X]`** on one leaf (the parser rewrites `"!X"` → `noneOf:[X]`),
  reusing the boolean tree — for negating a *group*, use `noneOf` with a nested node. (Less obvious at a glance than
  `noneOf`, but the standardized terse form; documented here.)

```jsonc
{ "all": [ leafA, { "any": [ leafB, leafC ] }, { "noneOf": [ leafD ] } ] }
//  ≡  leafA && (leafB || leafC) && !leafD
{ "all": [ { "IS_HOLY_CITY": "religion" }, "!IS_STATE_RELIGION" ] }   // ≡ all:[ { "IS_HOLY_CITY": "religion" }, {noneOf:["IS_STATE_RELIGION"]} ]
```

- **`counterpart`** = the condition it holds is asked of the **counterpart** ([§3.5](05-predicates-a-systems-runtime-state.md)),
  the other empire in context, as if it were the empire in context: `{ "counterpart": "TECH_ASTRONOMY" }` holds when
  the other player has Astronomy, `{ "counterpart": "!IS_HUMAN" }` when it is an AI. It answers FALSE with no
  counterpart in hand. Where the engine picks the counterpart (an event's), it picks one for which the whole
  condition holds.

So `any` is exactly `||` on what is directly below it:

- `any: [BONUS_COPPER, BONUS_IRON]` = `copper || iron`.
- `any: [ {all:[STONE,IRON]}, {any:[COPPER,WOOD]} ]` = `(stone && iron) || (copper || wood)`.

To require BOTH "(copper or iron)" AND "(forge or foundry)", **nest two `any` nodes under an `all`** —
`all: [ {any:[COPPER,IRON]}, {any:[FORGE,FOUNDRY]} ]`. `any` never means AND — it is a plain recursive boolean
tree (`all`/`any`/`noneOf`, nestable to any depth).
Each leaf is **either** a count/presence **atom** or a **predicate** (§3.5):

```jsonc
{ "type": "BONUS_IRON", "scope": "city", "connection": "trade" }   // an atom
```

An **atom** is `{ type, scope?, min?, max?, connection? }`. **Scope is IMPLIED from the type's domain** (derived from
the ID prefix) — TECH→`team`, civic/heritage→`empire`, building/bonus/religion/corporation→`city`. One data-driven
override: a building carrying `identity.empireLevel` (§7) has EMPIRE as its domain, so an atom naming one implies
`empire` — the player-held set is the only place its presence exists
([enabler.md §2](../../enabler.md), [empire-level buildings](../../enabler/02-pass-1-generate-the-frontier-the.md#2-pass-1--generate-the-frontier-the-enables-family)).
State `scope` explicitly ONLY when it differs from that default (e.g. a `world`-scope victory, a `player`-scope tech).
So a **plain default-scope presence collapses to a bare type-string** — author the common case as a simple string
array: `"all": ["BUILDING_FORGE", "TECH_ASTRONOMY"]` ≡ `[{type:"BUILDING_FORGE"},{type:"TECH_ASTRONOMY",scope:"team"}]`.
Keep the object form only when a special case forces it: a `connection`, a count (`min`/`max`), or a non-default
scope. **Forcing a redundant `{type, scope}` only invites authoring bugs.** *(Plot-substrate
`{type:"TERRAIN_…"/"FEATURE_…"/"IMPROVEMENT_…"/"ROUTE_…"}` and `{type:"MAPCATEGORY_…"}` stay object-form — they are plot predicates, §3.5.)*

⛔ **A bare `BUILDING_X` prerequisite means "in THIS city", so X must be able to stand on the same tile.** A
building gated to one `MAPCATEGORY_` that names, bare, a prerequisite gated to a category no terrain shares with
it can never be built: the prerequisite cannot exist in that city. Such a dependency is an EMPIRE one —
`{type: "BUILDING_X", scope: "empire", min: 1}`. *(The cislunar stations needing the Earth-built Cislunar Factory
were the worked case.)* ⚑ A tile may carry SEVERAL categories, so the test is whether any terrain carries both,
never whether the two category lists differ.

- **presence** = `min: 1` ("have ≥ 1"). Authoring presence this way keeps it future-proof if a resource later
  gains amounts.
- **count thresholds** — `min: N` (≥ N) and/or `max: N` (≤ N), both inclusive. Exact-N = `min` and `max` together.
- `connection` (resources only) ∈ `"onSite"` | `"trade"` — WHERE THE RESOURCE COMES FROM. **The two are MUTUALLY
  EXCLUSIVE** — a gate wanting either states TWO atoms under an `any`, never one combined selector. More:
  [bonuses.md](../../../reference/bonuses.md).
  - `"onSite"` = **this city itself provides the resource to the network**: a tile it improves and serves, the
    tile the city itself stands on (which serves its resource with no improvement), or an active building in the
    city producing it (a herd, a factory — `provides.bonuses`, §5a). Those are the SAME act; only what the city
    provides counts, never how.
  - `"trade"` = the resource **reaches the city from the network** (its plot group).
- **⛔ A RESOURCE ATOM HAS NO `vicinity`.** Vicinity is what surrounds the city — coast, terrain, features, peaks —
  and is asked through the plot predicates (§3.5, `HAS_COAST`, the `TERRAIN_`/`FEATURE_` atoms over the city's
  culture-grown radius). "A resource in vicinity" is an `onSite` question. The parser asserts on a `vicinity` key
  on a `BONUS_` atom, and `CvCondition` carries no field for it.
  ⚑ The ambiguity of "vicinity" is why `onSite` exists: a resource merely lying on an owned tile, unimproved, is
  neither provided by the city nor on the network, and satisfies nothing.
    > **⛔ IT IS NAMED `onSite` BECAUSE "vicinity" AND "connected" BOTH MISLEAD.** The two sets are
    > ORTHOGONAL: **onSite** = the city provides it; **`connection:"trade"`** = the plot group reaches it. A
    > resource can be either without the other — a mounted unit needs horses ON SITE, a swordsman only needs
    > iron wares in the NETWORK.
    >
    > **⛔⛔ `onSite` IS AN ENABLER-SIDE CONCEPT ONLY. NO MODIFIER GATES ON IT — NOT ONE.** A DEPOSIT
    > conditioned on a resource asks whether the CITY HAS IT, which is the TRADED question and is spelled as the
    > bare `{type, scope:"city", min:1}` atom. `onSite` belongs to `requires` GATES and is *"almost purely a
    > concept that creating mounted units have to deal with, very little else"* — horses must be physically here;
    > the mine building is the other explicit case. Both are enabler-side.
    > ⚠ **This has been stated repeatedly and re-derived wrongly anyway**, because `connection` reads as a menu any
    > atom may pick from. It is not: a modifier picks the bare atom, full stop. The measured cost of
    > getting it wrong is silent and total — the curator mapped legacy `VicinityBonusYieldChanges` to
    > `vicinity:"onSite"` on the strength of its XML name (its engine read, `hasVicinityBonus`, actually means
    > *obtained* in vicinity, i.e. connected), and every one of those deposits then refused against a resource the
    > city demonstrably held: London carried 96 resources in trade and 14 on site, so Cannery's apple, crab,
    > lemons and olives were each refused while the city was trading all four.
    > ⚑ The refusal is invisible in every total — a deposit that never applies leaves no trace — which is why this
    > survives review and why `/computed/city/yield` lists the refused deposits WITH the atom that refused them.
    > ⛔ The city's yield TOOLTIP does not: it is a breakdown of what the city gets, and a deposit that is not
    > applying is not part of that
    > ([a breakdown itemises what the object has](../../../architecture/patterns/04-the-info-data-out-contract-what-an/03-the-coherent-surface-grouped.md#the-coherent-surface--grouped-storage-parameterized-getters-clarity-and-predictability-is-king)).

  ```jsonc
  { "type": "BONUS_MUREX",    "scope": "city", "connection": "onSite" }   // this city provides it (improved here, or produced here)
  { "type": "BONUS_IRON_ORE", "scope": "city", "connection": "trade" }    // it reaches this city from the network
  ```

- **`PROPERTY_*` band atom** `{type:PROPERTY_X, scope, min?, max?}` — its "count" is the city's property value;
  **absent `min` = no lower bound** (a max-only band), the one exception to the presence=`min:1` convention.
  Authored in `requires.operate`. The signed `NET_HAPPINESS` / `NET_HEALTH` counts ([§3.1](01-types-tokens-self.md))
  read their bounds the same way: a bound applies because it is authored, whatever its sign.

- **`BUILDINGGROUP_X` and `UNITCOMBAT_X` count atoms** — a group counts what it contains, at `empire` (the implied
  scope), `team` or `world`. A building group counts the member buildings **held** at the scope (a member in
  production is not held), and also at `city`: the city's own held buildings in the group. A unitcombat counts the
  units whose type authors it as primary or sub class — a unit in several unitcombats counts once in each; a
  class granted at runtime does not count. A `UNITCOMBAT_X` count is `empire`/`team`/`world` only; authored at
  `city` it is reported at load. A bare atom with no `min` is presence (count ≥ 1).
  Both read maintained counts, never a registry walk.

  ```jsonc
  { "type": "BUILDINGGROUP_CATHEDRAL", "scope": "empire", "min": 2 }   // at least two cathedral-group buildings held
  { "type": "UNITCOMBAT_SIEGE",        "scope": "empire", "min": 3 }   // at least three units with the siege class
  ```

- **`TAG_X` count atom** — the units carrying a classification tag ([tags.md](../../tags.md)), counted at `empire`
  (the implied scope), `team` or `world` through the per-tag tally. A set of unit types is counted by the tag they
  share, never as a list of `UNIT_` atoms: `{ "type": "TAG_NAVAL", "scope": "empire", "max": 3 }` is "at most three
  naval units".

- **`CIVILIZATION_X` atom** — the empire is this civilization; the implied scope is `empire`. ⛔ **Only an NPC
  civilization may be named** (`CIVILIZATION_NPC_BARBARIAN`, `CIVILIZATION_NPC_BEAST`, …): those are static data
  present in every game, while a playable civilization is in a game only if someone picked it. An atom naming a
  civilization whose `identity.isNpc` is not set reads false. A trigger meant for one playable civilization is
  authored in that civilization's own `triggers`, so it exists exactly when the civilization is in the game
  ([triggers.md](../../triggers.md#-the-scope-rule--what-the-machine-is-for)). A deposit or
  an action for the barbarians addresses the plural empire target filtered to that civilization
  (`{ "world": { "empires": { "enabled": "CIVILIZATION_NPC_BARBARIAN", … } } }`,
  [§6.1](../07-effects-modifier-families.md#61-two-ways-a-deposit-picks-what-it-lands-on)), with no
  barbarian-specific key.

> **Counts vs caps.** `min`/`max` express what you **need** (a count of *some other* type, e.g. "≥12 Barracks").
> "How many of THIS may exist" is **not** a condition — it is the [`allowed`](../04-availability.md#44-allowed--caps) cap.

