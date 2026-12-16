# Unit states — glossary

The catalogue of a unit's **transient states** — fired → counted down → over. This is the **glossary** (the
namings); the **system** is the [json spec](json.md) §8. Sibling of [skills.md](skills.md).

> **Greenfield — open by design.** `state` was **never a first-class concept**: it's been faked via
> **pseudo-promotions** and **Python event handlers**, and this glossary formalizes it. Like its sibling
> registries ([json.md §8](json.md)) the member set grows as states are identified from the data — an ongoing
> activity, not a gap to close.

> ⚖ **AN ACTION APPLIES A STATUS AS A GRANT.** `"grant": { "status": { "paralyze": 2 } }` adds two turns to
> that status on the action's subject (a unit target, a city), through the holder's own status store. The block
> name is §8's `status`, and its members are the states listed below. `{ "empire": { "cities": { <name>: N } } }`
> adds the turns in every city of the empire.
> ⚖ **THE PARSE KNOWS ONLY THAT IT IS A STATUS.** A grant carries the status's name and its turns, nothing more;
> seeing which status that is, which holder it belongs on and what it does is the engine's, when the grant
> applies. So the event parse never changes when a status is added or given a meaning. Each status's name sits
> beside its enum member (`Engine/CvStatus.h`), the one place a status is added; a name the engine does not hold
> is not applied, and is counted as such.

> **⚖ STATUS IS A SCOPE CONCEPT, NOT A UNIT ONE.** A unit is PARALYZED, a PLAYER is in a GOLDEN AGE, a
> CITY is CELEBRATING — all three are the same mechanic: applied, ticking down every turn, over at zero. So each
> scope that carries statuses gets its own enum and the identical store / accessor / tick shape on its owner
> (`Engine/CvStatus.h`), instead of every timer being a hand-named member with its own getter, setter,
> decrement and save field. ⚑ That is the whole value: the legacy engine wrote this mechanic out longhand once
> per timer.
> ⚠ **A status change is not always a bare decrement.** Where crossing zero has CONSEQUENCES — a golden age
> starting cancels anarchy, announces its fact and re-yields — the crossing keeps its side-effect surface; the
> store replaces the hand-named counter, never the crossing logic ([save.md §6](save.md): audit a changer's
> whole body before cutting it).

> ⚖ **A SHORT STATUS RE-APPLIED EVERY TURN IS THE NATURAL SHAPE FOR "WHILE X HOLDS".** We Love the King/Emperor
> Day is re-applied every turn by its condition while its conditions match — so it lapses by simply not being
> re-applied. The trigger owns the TEST; the counter owns the ENDING.
> ⛔ **Its legacy trigger wiring STAYS:** re-homing that per-turn condition test is funky, so the status
> owns the storage and the read while the existing code owns deciding whether the conditions match. That is a
> ruled carve-out, not a half-migration to finish opportunistically.

> ⚖ **EACH STATUS TICKS ON THE FACT FOR A STEP OF ITS PLAYER'S TURN** — one fact per scope layer, never one per
> object ([every important timing in a turn is a fact](../spine/03-the-domain-emit-surface-every-fact.md)) — and
> the step is named beside the status: a city's statuses on `SEVT_CITIES_TURN_STARTED`, before anything in the
> city's turn re-applies them, except its unrest, on `SEVT_CITIES_TURN_ENDED`, once the cities' deposits are done;
> the statuses a city mirrors from its owner never (the fan, below); a unit's on `SEVT_UNITS_TURN_STARTED`; the player's two cooldowns on
> `SEVT_CITIES_TURN_STARTED`, after its civic and religion choice; golden age and anarchy on
> `SEVT_CITIES_TURN_ENDED`, once the cities' deposits are done. The tick is the step's fact, never a call placed
> inside a turn's processing. A player's statuses reduce once a turn, on the city step of the player's own run
> (between its `SEVT_EMPIRE_TURN_STARTED` and `_ENDED`), never again on the other maps' passes.
> ⚖ **A held status is reduced at its tick, with one declared condition: a golden age reduces only if it was
> held when the player's own step began**, so a golden age begun during that step — by an event at the turn's
> start, by a building in the city pass — covers as many city passes as its length, exactly as it always has.
> ⚖ **A golden age and anarchy never coexist.** A golden age starting ends anarchy at once, and anarchy does
> not land on an empire in a golden age.
> ⚖ **A crossing is ANNOUNCED by its scope's own status fact** — `SEVT_UNIT_STATUS_ADDED / _REMOVED`,
> `SEVT_CITY_STATUS_ADDED / _REMOVED`, `SEVT_EMPIRE_STATUS_ADDED / _REMOVED` — carrying which status, from the
> store's one write path; no status announces through a fact of its own. Its line names the status by its authored
> name (`status=anarchy`), beside its size (`value=`) and turns (`timer=`).

## What a state is (recap)
- **A BUFF OR A DEBUFF, AND A COUNTER DECREMENTED EVERY TURN** — applied to its object, ticking down, over at zero.
  Unlike a *mutable* skill (persists until changed) or an *immutable* tag (set at creation).
- ⚖ **A STATUS CARRIES ITS OWN SIZE — one system for every buff and debuff, never a second one beside it.** A held
  status is an INSTANCE: which status, its size, and the turns it has left. A status with a size (+1 happiness for
  10 turns) is a DEPOSIT like any other: its size folds into the object's package in its family — applied on the
  status fact that starts it, withdrawn on the one that ends it, through the modifier's ordinary fold — so every
  read, tooltip and valuation sees it as the yield it is, and nothing reads it beside the package; a status
  with none is size 0 and acts through what it gates — most statuses are this kind, straight up removing a
  side of the object's state while they hold (We Love the King Day its maintenance, others its unhappiness, a
  blackout its power, a paralysis its movement). Two instances on one
  object stay two — each keeps its own size and turns, they add up while both run, and each ends on its own
  ([json.md §8](json/09-classification-unit-skillstagsstate-building-a.md)).
- ⚑ **The block's name is `status`** ([json.md §8](json.md)); this file is its glossary.
- ⛔ **A status is NOT a skill**, and mis-filing one as a skill is a recurring error the owner has rejected more
  than once: a skill is an ability the unit HAS, a status is a condition something PUT ON it for N turns. The
  curator therefore maps no status tag into `skills` — an unmapped tag reports loudly instead.
- **The read is "held"** — a status HOLDS while one of its instances has turns left, and its turns are its
  longest instance's. Expiry IS the turns reaching 0; there is no separate present/absent plane beside it. A status
  with no size keeps ONE instance, whose turns are set and changed; a sized one gains an instance per application.
- ⚠ **A status's turns are not an amenity's count** — an amenity's count is a refcount of live grantors (moved
  when events add or repeal one), a status's turns move on their own. Different models; do not merge the
  mechanisms.
- ⚑ **ONE store holds every scope's statuses** (`CvStatusStore`, `Engine/CvStatus.h`): the unit, the city and the
  player keep the same instances and announce the same crossings, each in its own scope's fact.
- Applied by an action's `grant` (above); a pseudo-promotion or a Python handler standing in for one is legacy to
  re-home.

> **⚖ OPEN BY DESIGN — when we find more, we add more.** The `UnitStatus` enum is a HAND-MAINTAINED
> list and identifying new statuses is an ongoing activity for the life of the mod, exactly as it is for
> [tags](tags.md): a new member is a one-line addition, and **more arriving is the normal state, never a gap to
> close**. ⛔ So this glossary is never "incomplete" against a finish line, and the short list is not a backlog.

## States

**UNIT** (`UnitStatus`)

| state | meaning | legacy mechanism |
|---|---|---|
| `paralyze` | immobilises the unit for the turn (`setImmobileTimer(1)`) | a promotion granted by an event |
| … | *(to identify)* | pseudo-promotions / Python event handlers |

**CITY** (`CityStatus`)

| state | meaning | legacy mechanism |
|---|---|---|
| `weLoveTheKingDay` | the celebration; a DURATION-1 status re-applied every turn while its conditions hold | its own bool + timer |
| `powerDisabled` | a blackout — the city's power is out for N turns and comes back on its own | `m_iDisabledPowerTimer`, longhand |
| `happiness` | a happiness buff or debuff of its own size for N turns — the `happiness` family's timed effect, a deposit in the city's package | `m_iHappinessTimer`, which gave the fixed `TEMP_HAPPY` |
| `unrest` | the city's unrest from any source but its owner's anarchy — a conquest's occupation, a culture revolt, an espionage revolt, an event's `occupationTime`; a city in unrest is in disorder | `m_iOccupationTimer`, longhand |
| `goldenAge` | the owner's golden age, mirrored on the city (the fan, below) | read off the owner |
| `anarchy` | the owner's anarchy, mirrored on the city (the fan, below); a city in anarchy is in disorder | read off the owner |

**PLAYER** (`PlayerStatus`)

| state | meaning | legacy mechanism |
|---|---|---|
| `goldenAge` | the empire-wide boost period. Starting one **instantly ENDS anarchy** — not merely mutually exclusive with it ([golden-age.md](../reference/golden-age.md)) | `m_iGoldenAgeTurns`, longhand |
| `anarchy` | the empire is in anarchy — **city disorder, empire-wide** (the callout below) | `m_iAnarchyTurns`, longhand |
| `revolutionCooldown` | how long until CIVICS may be changed again | `m_iRevolutionTimer`, longhand |
| `conversionCooldown` | how long until the STATE RELIGION may be changed again | `m_iConversionTimer`, longhand |

> **⚖ ANARCHY IS CITY DISORDER, EMPIRE-WIDE — AND IT IS AN EMPIRE-SIDE STATUS IN ITS OWN RIGHT.** The
> city half is already the model working: `CvCity::isDisorder()` is the city's `unrest` or its mirrored `anarchy`, so
> an anarchic empire's cities are in disorder and the [economy.md](../reference/economy.md) participation gate
> already declines their packages at the Σ. ⛔ That does NOT make anarchy a purely city-landed effect: it
> ALSO acts at the empire — the research line is replaced by an anarchy COUNTDOWN — so the player genuinely
> HOLDS a status rather than merely sourcing one the cities hold.
> ⚑ **Which is why the PLAYER scope carries statuses at all, and why the list above is not just the two.**
> The anarchy COOLDOWNS are the same shape and the same scope: each bars its action until its counter reaches
> zero, gated `> 0` and ticked once per turn, with the UI reading *"while in anarchy"* and then *"wait N more
> turns"* off them. ⛔ So they are not timers to leave longhand on the grounds that anarchy is the interesting
> one — they are members of this enum.
> ⚖ **AND THE COOLDOWN IS PER-ACTION: TWO members, never one.** A civic change and a religion change
> bar only THEMSELVES, from counters set at different moments, so folding them into a single empire cooldown
> would make converting your religion bar a civic swap. ⛔ That is a BEHAVIOUR change wearing a consolidation,
> which is exactly what the one-member reading looks like from the outside — the two counters are the mechanic,
> not duplication to tidy.
> ⚠ **The city fan is therefore anarchy's CITY HALF, never its whole expression** — reading the
> land-on-each-city design below as the complete model is what leaves the empire-side effects homeless.

> **⚖ GOLDEN AGE AND ANARCHY REACH EVERY CITY BY LANDING A STATUS ON EACH CITY.** The player holds the status;
> its CITY-reaching half is driven by the empire-scope happening — `SEVT_EMPIRE_STATUS_ADDED` / `_REMOVED`
> carrying `PLAYERSTATUS_GOLDEN_AGE` or `PLAYERSTATUS_ANARCHY` — and each city holds the per-city EFFECT as an
> ordinary city status.
> ⚖ **A MIRRORED STATUS IS THE OWNER'S, LANDED — so the city never ticks it, never saves it, and it is never
> granted to the city directly.** It holds exactly while the owner holds the player status it mirrors
> (`CITY_STATUS_MIRRORS`, `Engine/CvStatus.h`), so it ends when the owner's does, at the end of the city pass. It
> lands on every city of the owner, on every map, at the owner's crossing, and on a single city at
> `SEVT_CITY_OWNER_ADDED`, which covers a city founded, acquired or loaded — the load needs nothing of its own.
> ⚠ A PLOT is not a city, so a plot's golden-age leg reads its owner's status, not a city's.
> ⚑ **So the object-local rule is not broken by them — it is RESTORED by the fan.** Once the per-city effect is
> city-held, `hasStatus()` at the point of use is the whole wiring again, exactly as everywhere else.
> ⚠ **But the fan is not the whole model** (the callout above): an empire-side effect — the anarchy countdown
> displacing the research line, the two post-anarchy countdowns barring their own action — is held and read at
> the PLAYER, and has no city to land on.

> **⚖ THE STORE IS SERIALIZED; WHAT IS NOT CARRIED IS THE CONVERSION.** Turns-remaining is genuine
> NON-DERIVABLE state — nothing reconstructs *"three turns of blackout left"* from anything else — so it is
> exactly the class [save.md §5](save.md) keeps a serialized store for, and
> [derived data is never trusted from a save](save.md#5-derived-data-serializes-nothing-) does not reach it: that
> rule bans serializing DERIVED data.
> ⛔ **What is deliberately dropped is the MIGRATION of a legacy timer into the store.** Re-homing one deletes
> its old save field, so an existing save's in-flight value is lost. The old statuses are NOT converted to the
> new object, for virtually no real gain. **The blackout is the worked case:** a save taken mid-blackout
> loads with the power already back on. The old tag is named in `Assets/savemigration.txt` and drains
> ([save.md §3](save.md)).
> ⚑ **The recipe generalizes to every status that follows:** re-home onto the store, name the old tag, take the
> one-time loss. There is no per-status migration to design, and none is worth designing.
> ⚠ Its PLAYER-ALERT ("power restored") died with the per-turn maintainer, as those alerts do, and comes back
> as a CONSUMER of the fact ([spine.md](../spine.md)).

> **⚖ A STATUS ACTS ON ITS OWN OBJECT — ITS CONSUMERS ARE NOTIFICATIONS AND LOGGING.** *"Not a lot of
> things outside of notifications and logging actually care about statuses; they mostly have an effect on the
> actual ongoings on its own object."* A paralyzed unit cannot move, a blackout city is not powered, a
> celebrating city pays no maintenance — the effect lands **where the status is held**, so almost nothing
> downstream needs to hear about it at all.
> ⛔ **So a status gets NO context store, NO dictionary and NO mirror anywhere.** It is object-owned and O(1), so
> it is FORWARDED under the STORES-vs-FORWARDS split ([contexts.md](../cascade.md)) — storing it a
> second time would be the duplication that rule exists to prevent. ⚠ This is the sentence to re-read before
> "wiring statuses into" anything: the wiring is a `hasStatus` call at the point of use.
> ⚑ **That is also why the generic fact is enough.** It carries which status and its size, which is all the one
> machine that folds a status (the modifier, for a sized one) needs; per-status facts would buy a routing
> precision nobody consumes — while costing an engine change per authored status.
> ⚠ **Three things qualify this, and they are DIFFERENT KINDS of exception — do not collapse them.**
> - **A SIZED status is a deposit**, so the modifier consumes its fact like any source's: the size applies to
>   the holder's package on the status starting and withdraws on its ending (§ a status carries its own size).
> - **A cross-machine READER, effect still object-local.** `CITYSTATUS_POWER_DISABLED` gates
>   `CvCity::isPowered()`, which `HAS_POWER` reads. The rule survives intact: the consumer reads the verdict off
>   the CITY and the fact only tells it to re-gate — the fact carries the trigger, never the value. Something
>   outside listens; the effect still lands where the status is held.
> - **An EFFECT that lands on ANOTHER scope's objects** — golden age and anarchy, held by the player and acting
>   on every city (the callout above). These resolve by FANNING the empire happening into a per-city status,
>   after which they are ordinary again.
> ⇒ **The test for any new status: where does its EFFECT land?** On its holder ⇒ ordinary, wire it. On a
> different scope's objects ⇒ it is the golden-age class: the holder announces, and a consumer lands a status on
> each object the effect reaches. ⛔ The storage never moves up to the announcing scope.

> **⛔ A SIZELESS STATUS IS MIDDLEWARE BETWEEN A SOURCE AND ITS TARGETS — IT GATES WHAT IS DELIVERED, NEVER WHAT IS
> STORED.** (A sized status delivers its own size, above; what it never does is gate or change another source's
> store.) A status lives as middleware — inputs and outputs — so if blackout, even
> though power amenity is operational, it doesn't get to the targets."* The source keeps its own truth and the
> status decides whether that truth reaches anyone.
> ⚑ **The worked case is POWER, and the two planes stay entirely separate** (§ a status's turns are not an amenity's count, above): the
> `AMENITY_PROVIDES_POWER` refcount is untouched by a blackout — two power plants are two live grantors
> throughout an outage — while the city delivers nothing. ⛔ So a status is NEVER folded into the store it
> gates and never given a grantor's `±1`; what reaches the cascade from a status is its own size, as a deposit
> in its family, and a sizeless status reaches it only through what it gates.
> ⚑ **This GENERALIZES an instance the specs already carried:** a city under WLTKD or disorder emits **0 instead
> of its maintenance package** ([economy.md](../reference/economy.md) — *"the package is sent out to the rest of
> the cascade only if no status negates it"*, suppressing the CONSUMPTION of the value and never its contents).
> That was written as a maintenance quirk; it is this rule, and the rule is what binds.
> ⚖ **AND THE GATED VALUE THEREFORE EARNS AN EXPLICIT GETTER** — *"power having an explicit getter that
> blackout as a status can tap into makes sense here"* — the one qualification to
> [patterns.md](../architecture/patterns.md)'s one-getter-per-group grammar: **a gate needs a named point to tap
> into**, which a channel-indexed group read does not offer. ⛔ That is not licence to grow the per-channel
> getter surface back (what I don't want is to have the getter spaghetti we used to have) — the test
> is whether a getter carries a CONCEPT something else attaches to, not whether a caller wants one value.
> ⚑ The shape it takes: an **UNGATED** read (the source's own answer, `CvCity::hasPowerSource`) and the **GATED**
> read every consumer uses (`CvCity::isPowered`), the second composing the first with the status.
> ⛔ **The gated read is then the ONE definition, and the CROSSING that is announced is ITS crossing, never the
> store's.** The two genuinely differ — a grantor arriving mid-blackout moves the store and delivers nothing; the
> blackout lifting delivers power while the store stands still — so announcing the store would put the fact and
> every consumer's read on two different values, leaving [the maintained sum](../cascade/05-three-planes.md#-the-maintained-sum--three-planes-one-slot-and-nothing-is-ever-recomputed)'s
> plane C holding deposits nothing withdraws. The fold owns that announcement
> ([contexts.md](../cascade.md)), and the status crossing reaches the fold for that reason alone.

> **⚖ THE CROSSING IS ANNOUNCED, AND THE FACT IS GENERIC OVER THE STATUS.** Every write to a city's store — set,
> add, the per-turn tick and the LOAD — reports its crossings to the ONE place that announces them, which emits
> `SEVT_CITY_STATUS_ADDED` / `_REMOVED` at the 0-crossing only, carrying WHICH status in `iType` and its size.
> ⚠ **The load therefore LANDS through those writes, never straight into the store.** The store deserializes
> wholesale, so a status left in it as read announces nothing and every consumer gating on it reads a holder that
> is not held — the same hole the plot substrate had. ⛔ That id is not the discriminator
> [a fact names the happening](../spine/03-the-domain-emit-surface-every-fact/01-a-fact-names-the-happening.md#-a-fact-names-the-happening--something-changed-is-not-a-fact) bans: it names which
> member of an OPEN registry moved, exactly as a religion or property id does, and the direction is in the event
> name. A fact per status would mean an engine change per authored status — the very thing the open registry and
> the no-named-accessor rule exist to avoid.

## Open
- **Identify the faked states** — catalogue everything currently implemented as a pseudo-promotion or a Python
  event handler that is really a transient state, and list each here.

## See also
- [json.md](json.md) §8 — the system. · [skills.md](skills.md) · [tags.md](tags.md) · [capabilities.md](capabilities.md).
