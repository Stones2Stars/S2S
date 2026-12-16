# 5. `grants` — pure payload on the considered action · `triggers` — when/why → odds → effect

> Part of the **[json](../json.md)** spec.

> **⚖ TRIGGER IS THE TOP-LEVEL CONCEPT — A GRANT IS A TRIGGER WITH A NULL CONDITION.** The two are one
> plane in the MACHINE: `triggers` is the general form (a happening, odds, an action) and `grants` is its
> **degenerate case** — the happening is implicit (the source's own considered action), there is no condition and
> no roll, so the action simply applies. That is why one engine and one spine domain (`SD_TRIGGERS`, the
> `[TRIGGERS/*]` tags) serve both, and why nothing about a grant needs its own machinery.
> ⚑ **`grants` remains a first-class AUTHORING shape** — *"we allow grants directly, but it works out of
> triggers"*. A modder writes the plain `grants` block below for the overwhelmingly common "acquiring me gives
> this" case and never spells out a trigger; the split that follows is therefore about AUTHORING, not about two
> runtime mechanisms.
>
> **The split.** **`grants` holds ONLY what is given on the CONSIDERED ACTION** — the source's own
> realization moment, whatever that is: a building's construction, a tech's research, a civic's adoption, a
> settler's FOUNDING, a mission's execution. No trigger field, no odds, no recurrence — "acquiring/doing me
> gives this," full stop. **Everything that fires on anything ELSE is a `triggers` entry**: the WHEN/WHY comes
> FIRST (`per` — the cadence/happening: a turn, a population growth, …— plus `chance`, the odds), THEN what it
> does if successful — and the effect plane is wider than granting (burn down a building, spawn a unit, move a
> property, grant something). Odds live on the trigger, never inside a payload.
>
> **The entry anatomy is three named parts, in reading order: `trigger` → `chance` → `action`.**
>
> ```jsonc
> "triggers": [
>   { "trigger": { "type": "PROPERTY_FLAMMABILITY", "min": 200 },      // WHEN/WHY -- the shared §3 vocabulary
>     "chance": 5,                                                      // the odds (percent; may carry a per-scaler)
>     "action": { "destroy": { "building": "random" } } },              // WHAT IT DOES if successful
>   { "trigger": "onTurn",
>     "chance": { "value": 5, "per": { "type": "PROPERTY_CRIME", "scope": "city" } },
>     "action": { "spawns": { "unit": "UNIT_PROPERTY_CRIMINAL", "unitAI": "UNITAI_BARB_CRIMINAL" } } }
> ]
> ```
>
> - **`trigger`** — the when/why, two composable forms and no bespoke dialect: an **`on<Happening>` token** —
>   the spine's DOMAIN events in authoring form (`onCreation`, `onFound`, `onTurn`, `onPopulationGrowth`, … an
>   OPEN registry, one name per spine fact) — and/or a **state condition** in the shared §3 vocabulary
>   (atoms/predicates/combinators — the fire band above); a state-only trigger is evaluated each turn. An
>   `on*` happening may be ANOTHER entity's moment in scope (a building acting `onCreation` of a unit in its
>   city; a trait acting `onFound` of each new city) — that is exactly what distinguishes a trigger from a
>   grant (the source's OWN considered action, implicit, never written).
>   ⚖ **`onConstructed` is a building's OWN arrival, for an effect beyond what a grant hands over.** On a building it
>   fires when that building arrives in a city — built, granted or placed, which are one arrival — and never for
>   another building, with the entry's `enabled` and `chance` asked like any trigger's. It is withheld wherever the
>   first-build's provisions are (a conquest, a load, WorldBuilder). The worked case is an achievement:
>   `{ "trigger": "onConstructed", "enabled": { "type": "BUILDING_ACHIEVEMENT_X", "scope": "world", "max": 1 },
>   "action": { "happiness": { "empire": { "cities": { "duration": 10, "flat": 1 } } } } }`.
> - **`chance`** — the odds, always here on the trigger, never inside a payload; scalable by the §3.7 `per`. A
>   `chance` carrying ONLY a `per` (no `value`) means the scaled count IS the odds — the roll is
>   per-count-derived (the property-spawn shape the data authors). Odds that change with the game's state are a list
>   of §3.9 entries, summed where their conditions hold: an `ERA` band per era (§6) is
>   `"chance": [ { "value": 8.33, "enabled": { "type": "ERA", "max": 1 } }, … ]`. An event authors **`weight`** in
>   its place, its share of its categories' picks ([triggers.md](../triggers.md#an-event--event_namejson)).
> - **`action`** — an OPEN verb registry: **`destroy`** · **`grant`** (the §5 payload vocabulary nested whole) ·
>   `promote` / `heal` / property deltas / **`attitude`** (`"attitude": { "value": -1, "duration": 50, "reason":
>   <text key> }` changes the attitude between the carrier and its counterpart
>   ([§3.5](03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)), both ways, for `duration` turns, each
>   change a record its holder keeps -- the amount, the turns left and the reason -- never folded into the AI's
>   memory counts;
>   `"mutual": false` changes only the counterpart's attitude toward the carrier; the reason is the text the
>   diplomacy list shows; addressed to the plural target `{ "world": { "empires": { … } } }`, it changes the
>   attitude with each empire its `enabled` holds for, asked of that empire (the target is the empire in context
>   and the carrier its counterpart, [§3.5](03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)) ([§6.1](07-effects-modifier-families.md#61-two-ways-a-deposit-picks-what-it-lands-on))) / **`war`** (`"war": true` — the carrier declares war on its counterpart; it can land only
>   where that declaration is allowed) / **`forcePeace`** (`"forcePeace": true` — the carrier and its counterpart
>   make peace, the vote effect's own name; it can land only where that peace is allowed) /
>   **`spread`** (`"spread": { "religion": 100 }` — the unit's [§9 `spread`](10-auxiliary-bespoke-sections.md) block
>   as an action: the religion or corporation in context spreads into the city with that strength, as a missionary
>   spreads it; a keyed `{ "RELIGION_X": 100 }` names one, and a plural target spreads it into several cities,
>   `{ "empire": { "cities": { "value": 100, "max": 3 } } }`) / **`purge`** (`"purge": "religion"` or
>   `"purge": "corporation"` — the inquisition as an action, the opposite of `spread`: the city loses every religion
>   but the owner's state religion, or every corporation, with the buildings that require them, at the
>   inquisition's odds; a holy city lowers them for a religion as a headquarters does for a corporation, because
>   religions and corporations leave a city the same way -- a removed holy city moves to the player with most of
>   that religion, while a headquarters keeps its own corporation, having nowhere to move to; a keyed `"RELIGION_X"` or `"CORPORATION_X"` names one) /
>   **`fires`** (sets off another trigger) /
>   **`discover`** (`{ "base": N, "multiplier": M }`, a great person's discovery as an action: `base` research
>   plus `multiplier` per citizen of the team, into the tech the engine picks for the player) /
>   **`policies`** (`"policies": { "noNukes": true }` — the [§9 `policies`](10-auxiliary-bespoke-sections.md) block as
>   an action: each policy is set on every empire) /
>   **`quest`** (places a quest — the one object holding triggers open across turns) — one verb vocabulary shared with the §8 outcome plane, so a verb that plane already reads (`spawns`,
>   `places`, `terraform`, `found`, `consumes`) is used as spelled there and never re-coined. Two outcome keys are
>   replaced: `promotes` by `promote: { "promotions": [ … ] }`, which came first, and `triggers` by `fires`, which
>   clears this section's name. An entry may instead carry **`choices`**, a list of actions the player picks one
>   of. What `fires`, `quest` and `choices` do at runtime is [triggers.md](../triggers.md#choices-fires-and-quests).
>   ⚖ **HOW MANY AN ACTION REACHES IS `count`, `min` AND `max`.** On whatever an action selects — the plots its
>   address reaches, the objects of a plural target, the things a verb destroys or places — `count: N` is exactly
>   N, `max: N` is up to N and `min: N` is at least N; `min` and `max` together are a range the engine picks a
>   number within (`{ "building": "random", "min": 1, "max": 2 }` destroys one or two buildings). A legacy random
>   range is authored as that range, never as a fixed number standing in for it.
>   ⚖ **WHAT A `destroy` TAKES.** A named thing must be there, or the action does not land there. `random` on a
>   plot takes whatever of its kind the plot holds, and on a plot holding none it takes nothing. A `random` building
>   is one the city holds that is neither a wonder nor placed by the engine, and the city must hold as many as its
>   `min`. An action's `destroy` and `terraform` apply before its `places`, and its `places` apply in order, so
>   whether a placed thing can stand is asked of the plot as they and the places before it leave it (a forest, then
>   the apple that grows only under one).
>   ⚖ **The action's SUBJECT defaults to the entity the trigger is authored on — `"destroy": "self"`.**
>   A verb needs no way to name its own carrier, exactly as a `grants` happening never names the source whose
>   considered action it is. ⛔ So do NOT extend the `SELF` count-token (§3.1) into a target vocabulary; the
>   off-spine `self` scope (§3.2) is the word, and the carrier is implicit everywhere else.
> - **`text`** and **`announcement`** — optional, on an entry and on a choice: the text key the player reads, and
>   the one every other player reads ([triggers.md](../triggers.md#choices-fires-and-quests)).
>
> ⚖ **A trigger may read an event from UP the containment spine — the plot hears its city.** The spine
> (§3.2) puts `plot` directly under `city`, so a city's happening reaching the plot beneath it is an ordinary
> downward flow, not a special case: *"the city knows what plot it's on, so the plot can handle the events from
> the city — if a feature is on the plot, it reads the pop-increase event from the city, and voila"*. The worked
> case is a feature destroyed as its city grows: `trigger: {type: POPULATION, scope: city, min: N}` +
> `action: {destroy: self}`, off the `SEVT_CITY_POPULATION_ADDED / _REMOVED` fact the spine already carries.
> ⚑ This is what lets ONE condition replace a legacy special case: the engine destroyed such a feature at
> FOUNDING when its threshold was 0 or 1 and at `newPop >= N` thereafter — two code paths that are uniformly
> "city population ≥ N", since a founded city always has population ≥ 1.
> - The OUTCOME plane already conforms — a mission's roll (`chance` + the per-promotion `odds` table) is the
>   trigger, its verbs the action; nothing re-homes there.
>
> ⚖ **DIRECTION: a future `removes` verb, mirroring `grants`, belongs on the PAYLOAD plane, never the
> enabler's.** The take-away side today exists only as scattered partial verbs (the `destroy` action verb here,
> `consumes` on the §8 outcome plane) while the give side has a whole named vocabulary. The enabler's
> `disables`/`obsoletes`/`replaces` are **availability RULES** — standing edges, evaluated continuously
> ([enabler.md §2](../enabler.md)), where repealing the law brings the building back — while `removes` would be a
> **one-shot PAYLOAD**: this action, now, takes this away, with nothing to re-evaluate, exactly as `grants` is a
> payload rather than an availability edge. Building it as an enabler edge would make a momentary effect into a
> permanent rule. If it lands: curator + regen ride in the same work item
> ([recurate on every decision](../../../AGENTS.md#git--delivery)), with the scattered
> `destroy`/`consumes` verbs as migration input.

> **`grants` is ONLY genuine provisions handed out on the considered action.** A unit's MISSION_CONSTRUCT
> repertoire — the buildings it can hand over by consuming itself — IS `grants.buildings` (the construct mission
> reads exactly that surface; the founder's list and the hero's are one grammar, distinguished only by the
> considered action that delivers them: founding vs the mission).
> ⛔ **A UNIT HAS ONE CONSIDERED ACTION, SO A FOUNDER HAS NO CONSTRUCT REPERTOIRE.** A unit holding the `found`
> skill delivers its `grants.buildings` by founding and by nothing else, so `CvUnitInfo::getGrantedBuildings()`
> — the repertoire the construct mission, the auto-spread automation, the unit AI and the pedia all read — is
> EMPTY for it; the trigger engine places the founder list from its own compiled plane. ⚑ Filling the
> repertoire from a founder's list is silent and looks like a feature: the settler gains a construct mission
> for every founder building in any standing city, a second palace included.
> What does NOT belong here (and where it lives
> instead): `greatPersonAction` / `goldenAge` → **`missions`** (§8 — the rest of
> the mission-CONCEPT unification is a PERMANENT carve-out: missions/CvOutcome ground-up rework);
> `builds` → the **`builds`** block (§8); promotion `unitCombats`/`removesUnitCombats` → **`skills`**; project
> `grantsSpecialBuilding` → **`enables.buildingGroups`** (flips BuildingGroupValid — unlocks, hands out nothing);
> corp `bonusProduced` → **`provides.bonuses`** (continuous supply, §5a); building `holyCity` → **`requires.build`**
> (a read-only "only in RELIGION_X's holy city" gate — `canConstruct`, `CvCity.cpp:2728`; the holy city is set by
> religion FOUNDING, never a building); building `traits` → **`enables.traits`** (held-trait, §8).
> **`freePromotions`** (building-list + trait-dict) is a **`triggers`** entry (`onUnitEnteredCity` → promote the
> units present; the callout below). And a
> **mission carries its `grants`** as its outcome (§8), so `grants` is both an entity-level handout and a
> mission's outcome payload.

```jsonc
"grants": {
  "techs": ["TECH_POTTERY"], "units": ["UNIT_WARRIOR"],   // entity lists
  "population": { "city": { "flat": 1 } },                 // amounts: each channel a §6 address
  "buildings": [ { "building": "BUILDING_PALACE" } ]       // on a SETTLER: the considered action IS founding
}
```

- **lists** — `buildings · units · techs · civics · promotions · traits · bonuses · specialists`.
  A `units` entry names a `UNIT_` id, or a tag combination ([tags.md](../tags.md)) the engine picks from:
  `{ "unit": { "all": ["IS_MILITARY", "IS_LAND_UNIT"] }, "count": 3 }` grants the best unit the empire can train
  that carries those tags. A `buildings` entry takes the same form, and the engine grants the building carrying
  those tags whose requirements hold where it lands: `{ "building": "IS_SHRINE" }` in a holy city is that religion's
  shrine. The data describes the thing; which one is the engine's choice.
  ⛔ **`specialists` is a NARROW carve-out, and the test is the LIFETIME — never the payload.** Free specialists
  are ordinarily the `freeSpecialists` MODIFIER family ([modifier.md §6](../../cascade.md)): alive-with-source, dying
  with the building or civic that pays for them, on the two-part amount/placement seam. Authoring THOSE as a
  grant is the retired shape ([superseded-ideas #10](../../architecture/superseded-ideas.md)) and stays retired.
  A specialist is a GRANT in exactly one case: a **persisted PULSE that outlives its source** — handed over
  once, never reclaimed. ⚑ The live instance is the trait's ERA-ADVANCE specialist: it fires on the era
  advancing (`onEraChanged`, §5's trigger plane — not the trait's own considered action) and lands in the
  city's **UNATTRIBUTED** typed-free ledger, so losing the trait does not take it back. ⛔ So the question to
  ask is never "is this a specialist?" but "does removing the source remove it?" — if it does, it is the
  modifier family and belongs nowhere near `grants`.
- **amounts** — every amount a grant hands over is its channel's full §6 address (§6), never a bare number:
  `"gold": { "empire": { "flat": 40 } }`, `"population": { "city": { "flat": 1 } }`; a random amount is the §3.9
  range, `"food": { "city": { "flat": { "min": 10, "max": 19 } } }`. The same holds on every plane that hands
  something over -- an entity's `grants`, an action's `grant`, an outcome's `grant`. Flags stay booleans
  (`"goldenAge": true`).
- **⚖ An action's `grant` lands on the action's SUBJECT and is handed over ONCE** — gold into the treasury,
  espionage points with another player, a specialist, a promotion. Gold paid out (a negative amount) lands only
  from a treasury holding it, so a choice that costs more than the empire has is not offered.
- **⚖ AN ACTION MAY ADD A MODIFIER, AND THAT DOES NOT MAKE IT A GRANT.** A per-turn change an event leaves
  behind — a yield on a plot, on one building or on each building of a group, extra happiness or health in a city —
  is a regular modifier: a
  deposit in its family's §6 address, combined like any other ([cascade](../../cascade.md)). ⛔ The test is the
  grant/modifier line of [triggers.md](../triggers.md#the-classification-that-decides-ownership): what is handed
  over once is a grant; what changes a magnitude every turn is a modifier, whatever set it off. It is left in the
  persisted store of the object it lands on, which that object's read adds
  ([the persisted event/vote store](../../cascade/03-no-staleness-no-selfheal.md)).
- **Founder buildings are PLAIN `grants.buildings` on the settler** — the settler's considered action IS
  founding, so no bespoke section exists; an entry may carry `enabled` (`{ "building": BUILDING_X, "enabled"?:
  <condition> }`). **A settler granting buildings at settle time is a NEW mechanic coined for this rework
 — there is no legacy engine apply to port.** Do not go looking for one: the legacy `bNewCityFree` path
  (`CvPlayer::found`, gated on `isNewCityFree()`) is a DIFFERENT, now-dead mechanic that merely sits at the same
  call site. This lands with the grants machine's apply-loop
  ([grants-machine.md](../triggers.md) increment 5); the data is authored and
  waiting. The settler ALONE carries the founder buildings — no civilization authors a duplicate in its own
  `grants.buildings`.
  > **⛔ EVERY founder provision rides this shape — the NUMERIC PULSES too, not just buildings.** A
  > trait's start culture and its bonus starting population are **conditional grants that live on the FOUNDER**:
  > `grants.culture` / `grants.population` on the settler, with the trait as the entry's `enabled` condition.
  > Both channels are already §5 numeric-pulse vocabulary, so this needs no new key and no new machinery —
  > it is the founder shape above, applied to the payloads it was always meant to carry.
  > ⛔ **There is NO founding SECTION, and inventing one is the recurring rollerskate this callout exists to
  > stop.** A `cityFounding` block was minted by an agent, written into this spec's bespoke list, emitted by
  > the curator and read by `CvTraitInfo` — so every layer ratified it and the next reader found it sanctioned.
  > It is fantasy: the settler's considered action IS founding, which is exactly why the payload needs no home
  > of its own. ⚠ A standing per-city EFFECT is a modifier and belongs to its own family; a one-shot pulse
  > handed over AT founding is a grant. Neither is ever a bespoke section.
- **Recurring / chance-rolled / state-conditioned handouts are NOT grants — they are `triggers` entries**
  (trigger → chance → `action.grant`): the old `repeatable` wrapper and its `interval` field dissolve into the
  trigger; `freePromotions` is a `triggers` entry whose action promotes the units present.
  > **⚖ ITS HAPPENING IS `onUnitEnteredCity` — there is NO per-turn sweep on this plane.** The applier is
  > TARGETED PROPAGATION off the unit entering, with the source going ACTIVE completing the same relation for
  > units already present — the two-leg fold shape. The rescan that shape replaced measured 42,336 assign calls
  > in ONE turn, nearly all re-checking promotions the units already held, so an end-turn pass is not to be added.
  > ⚑ `action.promote.units: "present"` states the RELATION *(active source × unit present)*; the happening states
  > when it is re-checked. Both legs together are what keep it current — neither is a cadence.
  > ⛔ **The genuine per-turn trigger `onTurn` is a DIFFERENT thing and STAYS** — a recurring roll is a real
  > happening, and the property-scaled criminal spawn above is exactly it. Do not read this as trimming the turn
  > trigger; it retires ONE fossilised token, not the cadence vocabulary.
  > ⚑ **AND THE GATE IS PER PROMOTION, NOT PER ENTRY.** `action.promote.promotions` is a list of ordinary §3.9
  > entries — a bare `"PROMOTION_X"`, or `{"promotion": "PROMOTION_X", "enabled": <condition>}` — because ONE
  > source arms different unit classes differently from a SINGLE entry (a Riding School's `mounted` promotion
  > beside an unconditional one). The gate is the legacy `<FreePromotionCondition>`, mapped onto the `IS_<TAG>`
  > predicate (§3.5), and it reads the UNIT being promoted.
  > ⚖ **WHETHER THE UNIT CAN TAKE IT IS THE PROMOTION SYSTEM'S, ON EVERY PLANE.** One applier, `CvVerbs::promote`,
  > skips a promotion the unit already holds and asks `canAcquirePromotion(Promote | ForFree)`, whether the
  > promotion comes from this relation, an outcome or an event.
  > ⛔ **A reader that takes only the bare string does not degrade to "ungated" — it drops the conditioned entry
  > WHOLE, so the promotion reaches NOBODY.** That is the silent shape to watch for on every §3.9 list: the
  > unconditional authorings keep working, so the feature looks alive while every targeted one is missing.
- **Property pulses are `triggers` entries carrying spatial intent in the action** — a per-turn `PROPERTY_*`
  change an entity emits (the engine's `PropertyManipulator`):
  `{ "trigger": "onTurn", "action": { "PROPERTY_AIR_POLLUTION": -5, "on": "plot", "relation": "near",
  "distance": 1 } }`. **Properties are first-class** (early design decision) — a property source is **never a
  parked raw block**; the action carries the `on`/`relation`/`distance` so the (#429) spatial distribution reads
  its target from here. A scaling (non-`CONSTANT`) source carries a `per` count-scaler in its `chance`/value; a
  flat (`CONSTANT`) source is the bare amount.

---

