# Triggers & grants — the provisions machine

> The cascade's **provisions** consumer: an `IEventConsumer` on the [event spine](../spine.md) that, on a
> `DOMAIN` state change, resolves the source entity's payload off its info and APPLIES it. The AUTHORING shapes are
> [json.md §5](json.md); this doc is the **machine** that consumes them.
>
> **⚖ TRIGGER IS THE TOP-LEVEL CONCEPT — A GRANT IS A TRIGGER WITH A NULL CONDITION.** One plane, one
> engine, one spine domain. `grants` stays a first-class AUTHORING shape (the overwhelmingly common "acquiring me
> gives this"), but nothing about it needs its own machinery.

## ONE compiled plane — how `grants` and `triggers` meet

Both authoring shapes compile into the **same entry list** (`CvTriggers` on the info); there is no separate grants
section and no `m_grants` member anywhere. A `grants` block becomes ONE entry with `consideredAction = true`, no
condition and no roll — the degenerate trigger — and its payload lives in that entry exactly as an explicit
`action.grant` payload does. The considered-action entry is an O(1) read (its index captured at parse, never
searched for).

⚑ The implicit happening is a compiled FLAG, not an `on*` token: it is never authored, so there is no token to
collide with, and the dispatching event already names which considered action it is — a building's construction, a
tech's research, a civic's adoption.

⛔ **The ODDS are data; the ROLL is not.** A trigger authors a `chance` — a plain number — and the engine compares
its own draw against it. That draw comes off the SYNCHRONIZED stream, which is shared save state, so no JSON
authors a seed, a stream or a draw and neither the cascade nor the curator models one
([the synchronized RNG is shared state](../reference/engine.md#-the-synchronized-rng-is-shared-save-state--do-not-touch-the-draws)).

## ⚖ THE SCOPE RULE — what the machine is for

**The machine's job is to UNIFY ALL THE RANDOM PLACES THAT ADD RANDOM THINGS TO THE MAP, OUTSIDE "NORMAL
CREATION"** — construct / research / train / adopt / purchase.

That is the membership test, and it is deliberately broad: the qualifier is *how the thing arrived*, not which
info class declared it. If something appears in the world and the player did not build, research, train, adopt or
buy it, the machine owns it.

- **IN** — vote awards (including a whole city), NPC/barbarian spawners, combat loot / pillage / capture units,
  plot bonus discovery, leader-level-up traits, the trait city-founding provisions (`cityStartCulture`,
  `bonusPopulationinNewCities`), `barbarianInitialDefenders`, the start-era `freePopulation` / `FreeStartEra`
  buildings. **Being authored outside a `grants` block is not an exemption** — the scope test is how the thing
  arrived, not which block holds it; a provision homed elsewhere is a HOMING question, not a scope one.
- **OUT — normal creation.** A built building, a trained unit, a researched tech, an adopted civic, an
  advanced-start *purchase*. (The advanced-start *budget* is granted; what it buys is normal creation.)
- **OUT — not an arrival.** A transfer or transformation of something already owned: `CvUnit::convert`
  (upgrade/merge promotion carry-over), unit merge/split, scrap refunds, production→gold overflow, negotiated
  deal/gift transfers, improvement upgrades.
- **OUT — modifiers.** Anything alive only while its source is never "arrived" independently; it is the source's
  ongoing effect, and it belongs to [the cascade](../cascade.md).

⚖ **RANDOM EVENTS ARE IN THE MACHINE — the event port (#425) authors every event on this plane.** The trigger
plane as specced is the home for every event case, and an event's help text is generated in C++ from its authored
data; no Python decides, applies or describes an event.
⛔ **The legacy events XML is NOT a source.** Its shape is not compatible with triggers, so it is never converted
shape-for-shape and nothing relies on it: each event is authored afresh in the trigger vocabulary.
⛔ **An event the plane cannot express is REPORTED for a keep-or-drop decision** — never accommodated with a
bespoke section or an event-only verb ([no special-case exceptions](../../AGENTS.md#design)).
⚖ **AN EVENT IS A PURELY RANDOM "SOMETHING HAPPENS" MOMENT, GOOD OR BAD.** It may have prerequisites, but a
player can never plan to get one. That is the test for what an event is.
⚖ **NOT EVERY LEGACY EVENT IS AN EVENT.** One that a property or state threshold fires on an entity — a
building catching fire from flammability, a city losing population to disease — is a trigger authored ON that
entity (the `PROPERTY_FLAMMABILITY` shape in [json.md §5](json.md)), never an `EVENT_` entry: it follows from
the entity's ordinary state, so it can be planned for. A property's triggers are asked each turn in every city,
against that city's value. A trigger on an entity that reads more of its context than the city — the counterpart, a
religion, a unit — is asked in the contexts the city's own plot gives it, as an event's are
([how an event is chosen](#an-event--event_namejson), step 3), and fires in one picked off the synchronized stream.
Something that happens because of a corporation, its founding included, is a trigger on that corporation, never an
event that has to find a corporation for its context ([#626](https://github.com/Stones2Stars/S2S/issues/626)).
A trigger meant for one playable civilization is authored on that civilization, in its own `triggers`, never as
an event that names it: an event may name only an NPC civilization, which is in every game
([json §3.4](json/03-the-shared-vocabulary/04-conditions-all-any-noneof.md)).
A trigger that follows from a property's band — a disease, a
pollution stage — sits on that band's effect building (the building the band places, `BUILDING_DISEASE_<NAME>`,
`BUILDING_POLLUTION_<NAME>`), so the city holds it exactly while the band holds. Choices, `fires` and quests:
[the section below](#choices-fires-and-quests).
⚖ **AN EVENT THAT ONLY CARRIES AN OUTCOME'S EFFECT IS THE OUTCOME'S.** Where a unit's mission sets off an event
whose sole job is to apply what the mission does — or places a building whose only reward arrives as an event —
the effect is authored on the outcome itself, in the [§8 verbs](json/09-classification-unit-skillstagsstate-building-a.md),
and there is no event: the lawyer's litigation is `"purge": "corporation"` on its outcome.
⚖ **A REWARD FOR AN ENTITY'S OWN ARRIVAL IS A TRIGGER ON THAT ENTITY, NEVER AN EVENT.** An achievement's reward is
the achievement building's own `onConstructed` trigger
([json §5](json/05-grants-pure-payload-on-the-considered-action-t.md)), gated by the building's world count so only
the first empire in the world to place it is rewarded.

⛔ **OUT OF SCOPE — the remaining Python-driven subsystems.** Goody huts and espionage are Python-based and stay
OUT of the machine. Their C++ apply helpers (`receiveGoody`, `doEspionageMission`) are the hand-over mechanism for
a Python-driven system — do NOT read those as gaps to close; re-flagging them as "unmigrated grants" is a
rediscovery loop. They move only if the Python boundary moves.

⛔ **THE OUTCOME SYSTEM KEEPS ITS OWN ROLL.** The `outcomes.kill[]`/`actions[]` rolls are their OWN system: the
`CvOutcome`/`CvOutcomeMission`/`CvOutcomeList` classes pick an outcome, fed from JSON via `mapFrom`
([mission-outcome-system.md](../reference/mission-outcome-system.md)) — do not fold that pick into this machine.
⚖ What the picked outcome DOES is an action, the same object every plane holds (`CvTriggerAction`): its verbs are
read by the one verb parser (`triggersParseActionKey`) and applied by the one dispatch (`CvVerbs::apply`)
([json.md §1](json/01-the-big-picture.md)). The roll is the outcome system's; the action, its parse and its
dispatch are the language's. A verb an action carries that cannot land where it is applied, or that the parse could
not read, is counted unapplied, so no plane's report claims more than happened.
⛔ **A FAMILY IS A VALUE, NEVER A VERB — no family gets an applier of its own.** A modifier family in an action
(`culture`, `health`, `inflation`, any of them) is a deposit in its §6 address, compiled by the one §6 walk
([json.md §1](json/01-the-big-picture.md): a non-reserved object-valued key is a family), and the values an action
carries take three mechanisms, each over every family alike: a grant's amount is handed over once; a deposit an
action leaves behind lands in the persisted event store the cascade reads
([cascade §03](../cascade/03-no-staleness-no-selfheal.md)); a `duration` runs that family's timer for N turns
([json.md §8](json/09-classification-unit-skillstagsstate-building-a.md)). The verbs are the action words
(`destroy`, `places`, `spawns`, `fires`, `attitude`, …), and each has one applier in `CvVerbs`.

⛔ **THE MACHINE REPLACES LEGACY — IT NEVER WIDENS IT.** The goal is a FULL replacement and a **vast reduction of
endpoints**: many scattered apply sites collapse into one. So a change that *widens a legacy apply path to
accommodate the machine* is backwards by construction — it grows the endpoint count in service of a machine whose
whole purpose is to shrink it. Widening a condemned legacy member is the transitional shim
[build the proper structure once](../../AGENTS.md#design) bans.

## Choices, `fires` and quests

The three shapes the event port adds to the plane. Each is ordinary plane vocabulary that ANY trigger may use, on
any entity — none of them is event-only.

⚖ **A CHOICE STAYS A CHOICE, AND IT IS A LIST OF ORDINARY ACTIONS — `choices: [action, action, …]`.** Each element
is an `action` from the one verb registry; the player picks one and the engine applies it. A threshold deciding
WHEN something fires never removes the decision it offers: the fire that lets a city pay to contain it keeps that
response.
- **The pick travels as the choice's INDEX**, never as an identity of its own, and every machine checks it against
  the list before applying it. A choice is not a registry entity. The record waiting on it names the entry by its
  carrier's type and its place in that carrier's plane, so an event's, a building's and a quest's choices travel the
  same way; only an event's pick counts as an occurrence of it. That record (`EventTriggeredData`, in
  `CvPlayer::m_eventsTriggered`) holds the context the event fired in — turn, player, city, plot, unit, counterpart
  and its city, religion, corporation, building — and is the saved store for a choice awaiting its pick and for a
  quest's context.
- **What a choice offers is read off its action** — whether it can land — plus an optional condition for a true
  precondition, the [entry](json/03-the-shared-vocabulary/09-the-one-entry-shape.md)'s own `enabled` / `disabled`
  pair beside its verbs. A choice whose action `fires` an event by name, with no delay, is offered only where that
  event can happen in the context the `fires` carries forward, so a choice is never offered for a follow-up that could
  not happen; what an event's own action fires does not decide where the event itself can happen. Its help text is
  generated from the action, and the AI values it by what the action does; no authored AI weight.
- **The AI answers on the turn the event fires**: it values each offered choice in gold (`CvEventChoiceAI`) and
  applies the best, the first of equals, with no draw. Gold is the one scale because the choices of one event mix
  gold with buildings, units and values left on cities, and a gold amount is what most of them hand out: a building
  or a unit is worth twice its production cost, a value left on a city counts each turn over a 20-turn horizon, and a
  `fires` counts its event by its odds. A verb with no worth in gold adds nothing and is counted on the pick's line
  (`[TRIGGERS/eventAIPick] … unvalued=`). It compares one event's choices with each other and with nothing else, so
  it stands apart from the production valuations.
- **A trigger entry and a choice each carry an optional `text`**: the flavour the player reads, as a text key. On
  the entry it is what the moment says (the popup's body); on a choice it is that option's own line, beside its verbs —
  `{ "text": "TXT_KEY_…", "grant": { … } }`. The generated help text describes what the action does and stands
  next to it, never in its place. An entry that offers no choice shows its text as a message.
- **A trigger entry and a choice each carry an optional `announcement`**: the text key the OTHER players read when
  it happens ("the Romans have struck gold"). `text` is for the player it happens to; `announcement` is for
  everyone else -- every player who has met the empire, pointed at the plot where they have seen it.
- **A text key reads the event's context in a fixed argument order.** `text`: the other player's adjective, the
  city, the unit, the religion's adjective, the building, the other player's city, then the plot's terrain,
  improvement, bonus and route, then the corporation. `announcement`: the empire's adjective, the city, the
  religion's adjective, the other player's adjective, the other player's city, the corporation. Every argument is
  passed, empty where the context holds none, because the text formatter is varargs.
- **Either takes one text key, or a list of [entries](json/03-the-shared-vocabulary/09-the-one-entry-shape.md)**
  (`{ "value": <text key>, "enabled"?: <condition>, "disabled"?: <condition> }`), and one of the entries whose
  condition holds is shown,
  drawn at random. That covers both variants and text that changes with the era. The draw decides only what is
  shown, so it never comes off the synchronized stream.

⚖ **AT MOST ONE RANDOMLY OCCURRING EVENT PER PLAYER PER TURN.** The random event is the loop of the `randomEvent`
category: every event carrying it is a candidate, and the engine picks ONE by its weight, off the synchronized
stream, and the others do not fire ([how an event is chosen](#an-event--event_namejson)). An event set off by something — a `fires`, a happening — is not random and is not a
candidate.
- **Fire, disease, revolution and their kin are not random events at all**: they are conditional triggers on the
  entity's ordinary state ([not every legacy event is an event](#-the-scope-rule--what-the-machine-is-for)), and
  they fire when their condition holds, whether or not they offer a choice.
- **A follow-up an event sets off for another player belongs to that event**, never to the other player's pick:
  the trigger it `fires` for that player is asked whatever else that player has this turn.

⚖ **A CHOICE IS ANSWERED ON THE TURN IT FIRES.** The popup offers no way to close it while an option is
available, so nothing waits on the player; an unanswered choice expires after two turns as a safety net for a pick
that never arrives.

⚖ **`fires` SETS OFF ANOTHER TRIGGER — now, or after a delay, optionally with a chance — and carries the current
subject forward.** It is the one way an action leads to another trigger: an event's follow-up, an escalation (a
minor fire that may become a major one), and an outcome that sets off an event all author it. Anything that happens
by chance, or because something else happened, is a trigger, so there is one way to set one off.
`"fires": "EVENT_X"` sets it off now; the [entry](json/03-the-shared-vocabulary/09-the-one-entry-shape.md) form
`{ "value": "EVENT_X", "delay": 5, "chance": 50 }` sets it off after `delay` turns, with `chance` percent odds; a
list fires several.
⚖ **A `fires` MAY NAME A KIND OF EVENT INSTEAD OF ONE EVENT** — `{ "category": "CATEGORY_FLAMMABILITY" }`, or a combination,
`{ "category": { "all": ["CATEGORY_FLAMMABILITY", "CATEGORY_DISASTER"] } }` — over the events' `categories`
([json.md §8](json/09-classification-unit-skillstagsstate-building-a.md)). The data describes the event and the
engine picks it, as a grant's tag-combination unit is picked ([json.md §5](json/05-grants-pure-payload-on-the-considered-action-t.md)):
of the events carrying it whose condition holds and whose action can land in the firing context, ONE, off the
synchronized stream, each by its `weight`. None that can land means nothing happens, and the line says so.
⚖ **EACH CATEGORY IS ITS OWN LOOP, AND EVERY LOOP IS A CATEGORY.** An event is a candidate of the loops of the
categories it carries, the random event's included (`randomEvent`), and its `weight` is its share of each loop's
pick, one when it authors none. It may carry several categories, and is then a candidate of each, by the same weight;
a combination picks among the events it matches. A
flammability trigger decides THAT a city burns; the category picks WHICH fire plays out. Which party a fired trigger happens to is the engine's, as every context is
([the data never targets](#choices-fires-and-quests)): the conditions say what the parties have to be, and a `fires`
never names one.
⚖ **SETTING AN EVENT OFF BY HAND IS A `fires` FROM OUTSIDE THE DATA.** The Events page of the BUG options (shown
when `Core__EventDebugPage` is on or the game is in debug mode) and WorldBuilder's event screen list the `EVENT_`
entities and send the pick as a network message; it announces the same spine fact a `fires` does
(`SEVT_EVENT_SET_OFF`, the event and the player), and the trigger engine finds the context and applies the event
exactly as it would one set off by data. Neither screen picks a context: an event whose conditions hold nowhere
for that player does not happen, and its `[TRIGGERS/event]` line says so (`contexts=0`).

⛔ **THE DATA NEVER TARGETS. THE ENGINE DECIDES WHAT EVENT POPS, AND WHERE.** A trigger's condition is evaluated
in contexts like every other condition ([the eval contexts](../cascade/12-eval-ctx-and-counts.md)), and the engine
picks one context it holds in: the plot, its city, a unit there, the counterpart when the condition asks a
relation or names it in a `counterpart` node
([json.md §3.4](json/03-the-shared-vocabulary/04-conditions-all-any-noneof.md)), and a religion or a corporation when
the event is about one (the eval context's source slots, [the eval contexts](../cascade/12-eval-ctx-and-counts.md)).
⚖ **A context holds only what the event involves — every part of it.** City, plot, unit, counterpart and religion
are each in context only when the entry's conditions or verbs involve one: an event about the empire alone has
none of them and happens to the player, one on a plot outside every city's vicinity has no city, one that never
mentions a unit has no unit. A missing part is the context, never a gap to fill with a nearby one. A fact about a
part not in hand answers as it does with nothing in hand, and a verb that lands on it cannot land there.
Every effect
lands on the object of its own scope in that context, as a deposit with no plural target does
([json.md §3.3](json/03-the-shared-vocabulary/03-targets-what-kind-of-object.md)): food on the city, a status on
the unit, a bonus on the plot. An effect on every object of a kind takes its plural target, the ordinary §6 address
([json.md §6.1](json/07-effects-modifier-families.md#61-two-ways-a-deposit-picks-what-it-lands-on)):
`"food": { "empire": { "cities": { "flat": 150 } } }` feeds every city of the empire. A relation verb (`attitude`,
`war`, `forcePeace`) acts between the empire in context and the counterpart, and a verb about a religion or a corporation
(`spread`) acts on the one in context unless it names one.
- **What an effect itself requires is the engine's to check, never the data's.** A placed bonus needs a plot that
  can hold it; the engine finds one where it can land, and the data names only the bonus
  (`"places": "BONUS_COPPER_ORE"`). ⛔ Data is data and the engine handles it: whatever rules the engine keeps about
  where something can land are never restated as a condition in the data, so they can change without touching it.
- **`self` is the object the event happens on** — the unit, the city, the plot, or the player when it happens to
  the empire as a whole. An event that pops on a unit and disbands it authors `"destroy": "self"`. It is the most
  particular object in context: the unit when the event involves one, else its city; `destroy: self` disbands that
  unit, or the city once the event has said and done everything else, and cannot land where the context holds
  neither. It adds nothing to what the event involves: an event whose conditions name no unit has no unit for it.
- **A second party is the counterpart.** When it answers, the choice is an event the first party's option `fires`:
  it runs in the same context with the two roles swapped, so the counterpart is its empire in context and the
  first party its counterpart, and it offers its own `choices` like any other — so the second answer travels and applies
  exactly as the first one did. A message the second party only reads is the same: a fired event with a `text`
  and no `choices`. ⚖ **The fired event says it is the second party's in its own condition**, with the predicate
  `IS_SET_OFF_BY_COUNTERPART` (the counterpart in context is the player whose `fires` set the event off), never in
  the `fires` that sets it off. The engine asks such an entry with the roles as they are and swapped, and only such
  an entry: a follow-up that does not ask stays with the first party. Swapped, the event happens in the
  counterpart's city in context, or its capital when none was picked, on that city's own plot.

⚖ **A QUEST IS THE ONE OBJECT THAT HOLDS TRIGGERS OPEN ACROSS TURNS — `quest: { triggers, success?, fail? }`.**
An action places it on an object of its context — the empire in most cases, or a city, a unit or a plot — and that
object keeps it in its saved state. Which object is the engine's: it decides the event fires, finds where it
applies, and the quest lands on that object, the event's `self`; the data never names or searches for one.
**A quest keeps the context it was placed in** — the empire, and the counterpart, religion or corporation the
engine picked — saved with it, and its `triggers`, `success` and `fail` are asked against that same context until
it closes: a crusade's quest goes on asking about the religion and the counterpart it started with. A quest an
event places is held by the empire, with the city and plot the event happened in, and its counterpart and religion,
as its context: its `triggers`
reach a unit entering any of the empire's cities, as a trait's do, and its `success` and `fail` are asked in that
city and plot. ⛔ **A stored quest is an ordinary consumer of the spine**: it is re-asked when a spine fact that
bears on its conditions arrives, matched as every other entry on this plane is
([the spine is the machine's only way in](#-the-machine-replaces-the-per-turn-work--and-the-spine-is-its-only-way-in)),
never by a sweep over every open quest each turn. Its `success` and `fail` conditions compile to the kinds of fact
they read — a building count, a unit count, a tech — and a condition no count fact answers is re-asked on every
fact a quest listens to. A quest is also asked when it is placed, since a goal already met has no fact still to
come. `success` is asked first; a quest whose city is no longer the empire's, or whose counterpart is no longer in the
game, has no context to be asked in and closes unapplied.
⚖ **AN EVENT'S TARGET MAY BE ANOTHER PLAYER'S CITY, AND A QUEST ON IT FOLLOWS THE TARGET.** When an entry involves
a counterpart and a city, the counterpart's cities are targets the event can happen at, as the player's own are
(step 3 below): Crusade's target is the other player's holy city. A quest placed there is held on its target and
asked again when a fact about the target arrives — its plot's owner, the city on it, that city's owner — and it
succeeds when the target's state becomes what its `success` asks: Crusade's when the holy city's plot is the
empire's. A target that changes hands is the quest's business, never a context lost. Each step is a `[TRIGGERS/quest]` line in `Cascade.log`: placed (with the units its promotions
reached), `succeeded`, `failed` or `lost`. It is the one thing on this plane that waits across turns, and every standing
trigger an action leaves behind is a quest: a goal to reach, a repeatable handout, a trigger that gets worse each
time it applies. The name is what sets it apart from an ordinary `triggers` entry, which fires and is done.
⛔ **The quest is the ONLY new structure the event port brings, and it is a convenience of naming**: its entries
are ordinary trigger entries, applied by the handlers the plane already has. It has no handler of its own; every
other event need is the existing vocabulary and machinery, with a verb added only for a genuinely new effect
(`forcePeace`).
- **`triggers`** — ordinary trigger entries (`trigger` → `action`). While it stands open the quest is a carrier
  like any entity, so each entry applies whenever its trigger holds, and it stays open.
- **`success`** and **`fail`** — optional, each an ordinary trigger entry. The first of them to fire applies its
  action and closes the quest. A quest with neither stays open for the rest of the game: the classic repeatable
  grant, such as a free promotion for every unit of a class
  ([free promotions](#free-promotions--two-sources-one-relation): the same `onUnitEnteredCity` entry a trait
  authors).
- **It counts its own applications.** Each time one of its entries applies, its count rises, and a value or a
  condition inside it reads that count as the `APPLICATIONS` token
  ([json.md §3.1](json/03-the-shared-vocabulary/01-types-tokens-self.md)): `{ "value": -1, "per": "APPLICATIONS" }`
  is a loss that grows by one each time.

⚖ **A QUEST HAS NO STAGES.** Something that happens partway through one — the holy mountain revealed once the
player's faith is strong enough — is one more `triggers` entry.
```jsonc
"quest": {
  "triggers": [ { "trigger": <faith condition>, "action": <reveal the plot to the player> } ],
  "success":  { "trigger": <own the plot>,     "action": { "choices": [ <reward>, <reward> ] } },
  "fail":     { "trigger": <another owns the plot>, "action": { <message> } }
}
```

Its subject is the object it was placed on, and its conditions name that subject as `self`
([json.md §3.2](json/03-the-shared-vocabulary/02-scopes-the-containment-spine.md)) — a quest placed on a
religion's holy city says "own the holy city of `self`" as a plain condition, with no reference mechanism of its own.

## An event — `event_<name>.json`

⚖ **AN EVENT IS AN ORDINARY ENTITY WHOSE PAYLOAD IS A TRIGGER.** One object per file,
`Assets/Data/events/event_<name>.json`, type prefix `EVENT_`, carrying a `triggers` entry in the same shape as any
other entity's ([json.md §5](json/05-grants-pure-payload-on-the-considered-action-t.md)) and pretty much nothing
else — no event-only section, no event-only key.
```jsonc
{
  "type": "EVENT_<NAME>",
  "triggers": [ { "trigger": <prerequisites>, "weight": <share>, "text": <text key>,
                  "action": { "choices": [ { "text": <text key>, <verbs> }, { "text": <text key>, <verbs> } ] } } ]
}
```
Its one presentation field is the picture its popup shows above the text, `ui.art.image`
([json.md §7](json/08-intrinsic.md)). The popup draws, from the context and with nothing authored, the choices as a
bullet list (a choice not offered greyed), a button that opens the event's city, and a circle on its plot. A
building whose trigger offers choices shows its own `ui.art.image` the same way: the picture is the carrier's art.

⚖ **AN EVENT AUTHORS `weight`, NEVER `chance`.** `chance` is odds, a percentage rolled on its own; an event's
number is its SHARE of its loops' picks, relative to the other candidates, so it carries the word for that.
`weight` takes the same `per` scaler ([json.md §3.7](json/03-the-shared-vocabulary.md)). An event that carries no
category is never picked by a loop: it happens only when a `fires` sets it off.

⚖ **AN EVENT THAT COMES BACK IS ONE EVENT, READING HOW OFTEN IT HAS HAPPENED.** The player keeps a count of each
event's occurrences, and the [tally](tally.md) reads it like any other count, so an event's `weight`, its
prerequisites or one of its `choices` names `{ "type": "EVENT_<NAME>", "scope": "empire", "min": 1 }` to act
differently once it has happened before. A second entry for "the same thing, again" is never authored.
An occurrence counts once the event is over — its action applied, or its choice picked or expired — so while it
plays out, its own text and choices still read the count from before it.

⚖ **WHAT AN EVENT DID STAYS IN THE GAME STATE, NEVER TIED BACK TO THE EVENT.** Its results land on the objects
they changed and are saved there; nothing reads them through the event. Removing an event therefore stops it
happening again, and everything it already did stays.

⚖ **WHAT AN EVENT TELLS APART IS A PREDICATE IN A CONDITION, NEVER A FIELD OF ITS OWN.** A human-only event, choice
or quest entry names `IS_HUMAN` ([json.md §3.5](json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md))
in its condition, and an AI-only one names it under `noneOf`; there is no `humanOnly` key. The same holds for every
other distinction an event draws: the existing predicates, extended where one is missing.
It is a new entity type, so it takes everything that requires
([what a new entity type requires](#game-start-provisions--start-packages)).

⚖ **HOW AN EVENT IS CHOSEN — once per player, on that player's turn, by this machine.** It arrives as the
player-scoped turn event like the rest of the per-turn work
([the spine is its only way in](#-the-machine-replaces-the-per-turn-work--and-the-spine-is-its-only-way-in)):
1. **Does a random event happen to this player this turn?** One draw off the synchronized stream against the
   era's `eventChance`, never on the game's first turn, for every player but the NPCs, unless the game is set to
   no events. If it misses, no event is chosen.
2. **Which event?** ONE, picked by its `weight` off the synchronized stream among the events carrying the
   `randomEvent` category ([at most one per player per turn](#choices-fires-and-quests)); the `per` scaler on it
   ([json.md §5](json/05-grants-pure-payload-on-the-considered-action-t.md)) is what makes an event likelier the
   more of something the player has.
3. **Where?** The engine searches that event's contexts — the ones its condition needs: the player, its cities
   and units, the plots it owns or borders, and, when the condition names a counterpart, that counterpart and its
   cities. What an entry needs is read off its conditions and verbs: a relation predicate, a `counterpart` node or a
   relation verb needs a counterpart, and a city fact under a `counterpart` node its city; a religion-in-context
   predicate or a `spread` naming no religion needs a religion; a unit predicate or a `promote` with no target needs
   a unit on the plot; a city fact or a verb landing on a city needs a city, a plot fact or a verb landing on a plot
   a plot. An entry needing both is searched in each city with each plot of its vicinity, one needing a city alone in
   each city, one needing a plot alone on each plot the player owns or borders, and one needing neither happens to
   the player. A condition or verb whose place the engine cannot tell needs both. A plot another empire owns is that empire's, so it is searched only with that empire as the
   counterpart. It picks one its `trigger` holds in and its action can land in: each verb with a rule about where it
   lands (a placed bonus, feature or improvement; a granted building in the city) is asked that rule there, through
   the same query its applier obeys, and an event offering `choices` needs at least one choice offered there. A
   choice is asked again when it is picked, and a pick that can no longer land is not applied. The condition describes a usable plot (`{ "BORDERS": "self" }`
   and `"!IS_OWNED"` for one just outside the borders,
   [json §3.5](json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)). **If it holds nowhere,
   nothing happens this turn**: no other event is drawn in its place, and `eventChance` is what tunes how often
   events land.
4. **It fires** in the context the engine picks, and its action applies there — through the player's pick when it
   offers `choices`.

⚖ **ONE WAY DECIDES EVERY EVENT AND WHERE IT HAPPENS: the event first, then where.** An event set off by hand or by
a `fires` takes steps 3 and 4 exactly as the random pick does; a `fires` searches only the one context it carries
forward, so it happens there or not at all. Only the drawn event's contexts are searched, never
every event's, and the search tests a whole context — a plot with its city when it lies in one's vicinity, and with
the other parts the event reads — rather than
fixing one part before testing the rest. The legacy event engine's order (every trigger's context first, then the
pick) is not a reference.

## A new civilization — `newCivilization`

⚖ **CREATING A CIVILIZATION FROM CITIES IS ONE ENGINE STEP, AND EVERY ROUTE ENDS THERE** — as
[creating a unit is one step](#-a-granted-entity-is-an-ordinary-entity). The step is `CvPlayer::splitEmpire`
taking a set of cities instead of an area; the colony split, a civil war and barbarians becoming a civilization
are three callers of it, never three ways of doing it.
```jsonc
"action": { "newCivilization": { "cities": "self", "civilization": "either", "stance": "war" } }
```
- **`cities`** — `self`, or a §3.3 city target. They change owner through `CvPlayer::acquireCity`, which seats the
  capital of an empire that has none ([the palace](#-the-palace-three-triggers-not-one)); their units change owner
  through `modifyUnit`.
- **`civilization`** — which KIND of civilization the new player is: `revive` (a dead one comes back), `new` (one
  not yet in the game) or `either`. The engine picks the actual civilization and leader within that kind; the data
  never names them.
- **`stance`** — the new civilization's stance toward the player who owned the cities just before: `vassal`, `war`
  or `none`. A barbarian origin is `none`.
- **No free player slot, or no civilization of the asked kind, means the trigger does not fire.**
- The new player joins through the ordinary player creation (`CvGame::addPlayer` → `SEVT_PLAYER_INIT`), so it
  starts with what any new player starts with, and the spine announces it like any other.

## The classification that decides ownership

Three distinctions, each of which has been got wrong at least once:

- **GRANT** — handed over once, then persists with no living source. The machine's business.
- **MODIFIER** — alive only while its source is; refcounted or toggled with the source's presence. NOT the
  machine's business ([the cascade](../cascade.md) — the `freeSpecialists` precedent).
- **READ** — a consumer of the same info data for pedia/AI/UI. Not an apply, but **must keep working when an apply
  moves**.

And, orthogonally:

- **LEGACY-THAT-STOPPED** — a legacy behaviour whose apply is dead today (usually a stubbed poco getter). Needs a
  ruling: was the drop intended?
- **NEW-DESIGN-NOT-YET-BUILT** — authored data for a mechanic that never had an apply. Not a regression.
  A founder's `grants.buildings` (settlers seeding buildings at settle time) is this: a **new mechanic coined for this
  rework**, not a port of the legacy `bNewCityFree`.

**MODIFIER, not grant** — building `getFreeTraitTypes` ("conferred while active"); vote
`tradeRoutes`/`isFreeTrade`/`forceCivic` (reversed on repeal); vote-source religion yields;
building/civic/trait `freeSpecialists`. **Nor is a policy a grant**: a resolution or an action that enacts one
sets it on every empire ([json.md §9](json/10-auxiliary-bespoke-sections.md)) — the no-nukes ban is the
`noNukes` policy.

⚖ **THE FREE BUILDING IS A GRANT — in all scenarios these behave like grants.** A building naming another (or
itself) hands that building over, and the receiving city genuinely HAS it: the authored data gates on holding
these targets in over a thousand `requires` atoms, so a shape that delivered only the EFFECTS would silently break
every one of them. It authors `grants.buildings` on the SOURCE, landing in every city of the empire.
⚠ **This is a behaviour change from legacy, stated rather than hidden** ([validation.md](validation.md)): the
legacy pair was refcounted ±1 with the source's presence and REMOVED the copies when the source went. A grant
persists — losing the wonder keeps the granted buildings.
⚖ **The population SPLITS on empire-uniformity, and only the varying half stays a grant.** A building granting
ITSELF into every city, and a `notConstructible` marker whose only arrival is an empire-wide grant, are
`identity.empireLevel` buildings the PLAYER holds once ([enabler.md §2](enabler.md)) — no fan, no fold, nothing to
transfer on capture. What remains is the wonder granting an ordinary constructible building to every city (a
Granary, Irrigation Canals): real per-city copies whose presence genuinely varies.
⛔ **For that surviving population THE APPLY HAS TWO LEGS, and the second is the one a fan-at-construction
misses: "AFTERWARDS".** A city FOUNDED or ACQUIRED later must receive the copies for every source its owner
already holds, so the grantor fact fanning over the cities that already stand is only half of it — the other half
fires when a CITY STARTS EXISTING and folds what the owner holds. ⚠ A one-shot fan passes every test on the
cities standing at the time and silently misses every future one.

## ⛔ The traps, and the cases that only LOOK like defects

- ⚠ **The full heal is a verb, not a city counter.** The herbalist shape, "set N units to 100% HP", is authored as
  a `triggers` entry ([json.md §5](json.md): a recurring handout is a trigger, never a grant), its payload on the
  compiled entry (`heal: "full"`, `count`), applied by `CvVerbs::healFull` through the one dispatch: each entry
  heals with its own shuffle on the synchronized stream. A consumer that SCORES or DISPLAYS it reads
  `CvInfo::hasTriggerFullHeal()`.
  ⚑ **It touches no cache and no cascade** — setting units to full HP moves no deposit and no derived value, so the
  applier needs no mark and the read needs no eval context. ⛔ Do not wire an invalidation for it.
- ⚠ **`m_aPropertySpawns`'s serialization survives as an inert stream drain**, and it cannot simply be dropped.
  Its shape is a count tag named `iNumElts` — **shared by 23 variable-length blocks in `CvCity::read`** — followed
  by N raw untagged records, so naming it in `savemigration.txt` would drain the WRONG block, and dropping the
  write would orphan a tag old saves carry (leaving `iNumElts` holding the previous block's value and reading
  garbage). It retires when those blocks get per-block tags ([save.md](save.md)).
- ⚖ **The religion founder grant — two things that LOOK like defects and are BY DESIGN.** Under
  `GAMEOPTION_RELIGION_DIVINE_PROPHETS`, `foundReligion` early-returns because **founding a religion is an
  OUTCOME** under that option — the outcome system's job, which is a separate system. Nothing is missing. And the
  `eSlotReligion` / `eReligion` split is deliberate: the **SLOT** is what is being claimed (it drives
  `isReligionSlotTaken` / `getTechPrereq`) and therefore sets the free-unit **COUNT**; the **CHOSEN** religion sets
  the free-unit **TYPE**. Slot = reward size, chosen religion = its flavour.
  ⚑ To MOVE this grant the emit must carry what the apply needs: the chosen religion, the slot religion, the award
  flag and the target city — a religion-founded fact carrying only player + religion is not enough.
- ⚠ **A separate ARRIVAL mechanism feeds the same targets and is NOT this machine:** the buildings and heritages
  handed over by animals or entertainers come from the unit's CONSTRUCT MISSION — its own repertoire, not a grant.
- ⚑ **`bFirst` is deliberately NOT a second event.** It does not say how the building arrived, so it names no
  happening; folding it in would mint a fact for a flag.

⚠ **THE THREE LEGACY PER-TURN LEDGERS ARE NOT ONE CLASS — the replacement OWNER differs**, which is the
classification above applied to the very sites that look most alike. All three are Σ over the city's buildings of
a static info field (the stored-accumulator drift class, cut via the `savemigration.txt` soft-remove), but they do
not all land in the same machine:

| ledger | mechanic | replaced by |
|---|---|---|
| `m_aPropertySpawns` | per-turn unit spawn — an arrival outside normal creation | **this machine** |
| `m_iNumUnitFullHeal` | discrete per-turn action (fully heals up to N damaged units) — [json.md §5](json.md) names a heal as a `repeatable` payload | **this machine** |
| `m_paiHealUnitCombatTypeVolume` | **continuous heal-RATE contribution**, not a discrete event | **the MODIFIER heal channel** — alive-with-source ⇒ modifier, the `freeSpecialists` precedent |

## ⚖ THE PALACE: three triggers, not one

The capital building is placed by **three different events**, and covering fewer leaves an empire with no capital:

| event | who places it |
|---|---|
| a city is FOUNDED and the empire has no palace | the settler's `grants.buildings`, gated `{BUILDING_PALACE, empire, max:0}` |
| a capital is CAPTURED and the capital relocates | **OWNER CHANGE must handle it** — not the founding gate |
| a city is ACQUIRED by an empire that has no capital | the acquiring side of the same owner change: `CvPlayer::acquireCity` seats it through `findNewCapital` |

⚠ **The third is the empire that never founded anything** — a civ that emerges from a barbarian city, or one
handed its first city by trade or a flip. No settler ran and no capital was lost, so neither of the other two
fires. An NPC owner is excluded: the Barbarians hold cities with no capital by design.

**The gate is "the empire has NO PALACE", never a city count.** A `{CITY, empire, max:0}` proxy is wrong twice: it
can never hold at founding (the grant applies after `initCity` has registered the new city, so the count is
already 1 — verified live: the Palace was silently never seeded and games started with no capital), and it refuses
the case that matters — losing your capital while other cities stand should re-seed one. The building gating on
its OWN absence is correct at both triggers and needs no off-by-one reasoning.

⛔ **The civ-grant palace was NOT redundant.** `BUILDING_PALACE` sat in ~48 civilizations' `grants.buildings` and
was dropped as a duplicate of the settler's founder list. It was not: the founder list covers FOUNDING, while
`CvPlayer::findNewCapital` / `setCapitalCity` place the **civilization building list** into the newly-chosen
capital — that list was the only thing that moved a palace on RELOCATION. Dropping it removed the mechanism.

## ⛔ A GRANTED ENTITY IS AN ORDINARY ENTITY

The ONLY difference between a building granted and one constructed is that a grant spent no production.
So the machine gets **no** parallel apply path, no "granted" flag, no distinct lifecycle, no ledger of
its own: it places the entity through the **SAME creation mechanism** as normal creation, and the ONLY divergence
is that the production/cost step is skipped. Settled by this, not open:

- **A grant fires the ordinary DOMAIN events** — *"like anything else"* — so the enabler, the modifier packages and
  the tally see a granted building exactly as they see a constructed one. The machine FEEDS the spine; it never
  bypasses it ([spine.md](../spine.md): the spine is the SINGLE place a state change is announced).
- **A granted building runs its own first-build block**, because a construct would. The resulting grant→event→grant
  chain is intended behaviour, not re-entrancy to guard against.
- **Nothing downstream may branch on "was this granted?"** — there is no such state to read.

> **⛔ AND IT BINDS UNITS EXACTLY AS IT BINDS BUILDINGS — GRANT AND TRAIN ARE ONE PATH: *"creating a unit
> is creating a unit; how we got to the creation step does not matter."*** The route by which a unit was decided
> upon — a production order, a trigger payload, a first-discoverer award, a founder package — ends at the SAME
> creation step, and everything that step owes a new unit is owed identically. ⛔ So a payload applier does NOT
> hand-assemble its own creation sequence beside the trained one; the divergence is the production debit and
> nothing else.
> ⚑ **The tell that the rule is being broken is a DIVERGENT SIDE-EFFECT SET, not a divergent call**: the same
> `initUnit` reached from several places, each remembering a different subset of what creation owes — free XP
> here, free promotions there, the AI type somewhere else. That is the parallel apply path this section bans,
> merely spelled as duplication rather than as a flag.
> ⚑ **THE ONE STEP IS `CvPlayer::createUnit(eUnit, iX, iY, eUnitAI, bConscript)`** — it brings the unit into
> existence and settles what creation owes it; a CITY standing at that location settles its own share (the free
> experience it gives units born in it), and a unit born in the field has nobody to owe it. Every route ends
> there: the production order, the conscription, each trigger payload, the outcome spawn, the event handout, the
> founding and culture-flip defenders, and the great-person birth, whose CEREMONY sits on top of it.
> ⛔ A payload applier calls it and adds only what is genuinely its own — the excile's jump, a spent movement
> allowance — never a second creation sequence.
> ⚖ **A SPAWNED OR GRANTED UNIT JUST SPAWNS: nothing about the unit is checked where it appears.** Whether it
> appears is the trigger's question — its condition, its odds, an outcome's own gates — so the requirements of an
> event's spawned unit live on the event, never on the spawn. A unit's own `requires` describe where it can be
> TRAINED and are never asked of a spawn. Its AI is the spawn's `unitAI` when the data names one
> (`"spawns": { "unit": "UNIT_THIEF", "unitAI": "UNITAI_BARB_CRIMINAL" }`), its own default otherwise; WHO receives
> it is the action's context, so a hostile property's spawn is the barbarian player's.
> ⚖ **IT IS THE PLAYER'S, NOT THE CITY'S, AND THE TELL IS WORTH KEEPING.** The player OWNS units, and
> not every creation has a city — so a city-side step forces every caller holding only COORDINATES to resolve a
> city first, and the moment two of them did, a second entry point was about to be minted beside it. **Two entry
> points for one concept is the signal that the step is on the wrong object.** On the player it is one total
> signature, and the hostile property spawn needs no owner argument at all: the receiver IS the owner, and the
> city it surfaces in still settles its share.
> ⚠ **MOVEMENT is deliberately NOT settled there**, and that is a distinction to keep: the engine has two
> standing answers (a trained unit is spent, a conscript is ready to act), so the caller states which it means
> rather than inheriting one by accident.
> ⚑ **WHICH UNITS ARE OWED THE CITY'S EXPERIENCE IS DATA, NOT A CARVE-OUT HERE.** `addProductionExperience`
> gates on `canAcquirePromotionAny()`, and a unit the data declares `unpromotable` ([tags.md](tags.md)) answers
> false — so a great person born in a city takes none, without the step carrying an exception for it. ⛔ Do not
> re-add one: if some unit is taking experience it should not, the defect is its TAG, not this step.
> ⚠ **Measured, and the reason the step exists:** three creation shapes had disagreed — the property spawn called
> `addProductionExperience`, the religion founder's free units did not, and the first-discoverer leg went through
> `createGreatPeople`. A unit's starting experience therefore depended on which payload created it, which is
> exactly the "downstream can tell it was granted" state the ruling says must not exist.
> ⛔ **A SCHEDULED REWORK IS NOT A REASON TO STAY OFF THE STEP.** The outcome system's ground-up rework bounds
> what may be REDESIGNED and what may be folded into this machine — it does not license a system keeping its own
> creation shape meanwhile. Re-pointing a creation call is not a redesign.
> **⛔ A SECOND WAY TO CREATE A UNIT IS A ROLLERSKATING SURFACE — AND THE MODDER-FACING ONE MOST OF ALL
>.** The more unified `createUnit` is, the better: a single place that can create a unit by some other route
> is a rollerskating surface, and a modder-facing one most of all. ⇒ **The EDITOR goes through it
> too** — `CyPlayer::createUnit` creates through the step, which is why it carries a FACING DIRECTION parameter;
> WorldBuilder is exactly where an alternate path would teach the wrong lesson, and WorldBuilder is already
> required to travel the engine's own paths — every WB mutation emits like any other ([spine.md](../spine.md)).
> ⚑ **"Unified" means STANDARDIZED PATHS, not merely few of them** — the point is that a reader looking
> for how a unit comes into being finds ONE answer and cannot invent a second.
> ⛔ So a scope boundary is never a reason to keep a creation call off the step: an ARRIVAL created anywhere —
> a combat CAPTURE, an espionage BRIBE, an advanced-start placement, a field spawn — goes through it.
>
> ⚖ **AND THE TRANSFORMATIONS GET THEIR OWN TWIN — `modifyUnit`, in the same vein.** A unit that
> ALREADY EXISTS changing type, owner or count is not a creation: upgrade · gift · trade · merge / split (and
> their `CvMessageData` net twins) · `assimilatePlayer` · the map transfer. Each stands a successor up in place
> of a predecessor, carries its state across (`CvUnit::convert`) and retires the source.
> ⛔ **They must NOT ride `createUnit`, and the reason is concrete rather than taxonomic:** the step settles what
> a city owes a unit BORN there, so routing an upgrade through it would hand out the city's free experience on
> every upgrade, merge and gift — a barracks city turning transformation into an XP faucet.
> ⚑ Until `modifyUnit` lands, those sites are the ONLY legitimate direct callers of `initUnit`, which is what
> keeps the rule checkable: **`initUnit` should be reachable from the step and from a transformation, nothing
> else.** ⚠ Two live non-creations sit outside both by construction and are not gaps — `CvPlayer::getTempUnit`
> (`m_pTempUnit`, the off-map pathing anchor, excluded from `units()` iteration and from every death sweep) and
> a `(UnitTypes)0` probe at the origin in `CvGame`'s slot-takeover path, which passes birthmark `0` and so
> consumes no draw; converting that one would ADD a draw to the synchronized stream
> ([the synchronized RNG is shared state](../reference/engine.md#-the-synchronized-rng-is-shared-save-state--do-not-touch-the-draws)).

## ⛔ THE MACHINE REPLACES THE PER-TURN WORK — and the spine is its ONLY way in

It is not a resolver running beside legacy: the per-turn work MOVES onto the machine, and the legacy call sites are
DELETED, not re-pointed. Their ledgers become derived and are cut by
[the uniform legacy-accumulator cut](../cascade/03-no-staleness-no-selfheal.md#-the-legacy-accumulator-cut--every-accumulator-one-uniform-mechanism) via the `savemigration.txt`
soft-remove ([save.md §3](save.md)) — never a `@SAVEBREAK`.

⛔ **The per-turn apply arrives as a spine EVENT, never a direct call from `doTurn`.** The machine is an
`IEventConsumer` and that is its only front door; a machine taking events through `onEvent` *and* per-turn work
through a bespoke entry point has two front doors, which is the scattered-endpoint disease it exists to cure. The
player-scoped turn event is the natural grain — legacy ran the per-turn work inside the city loop within the
player's turn, so consuming the player boundary and walking that player's cities preserves the ordering.
⚖ **THE MAP'S OWN TRIGGERS RUN ON THE GLOBAL TURN.** A terrain's and a feature's `onTurn` entries are asked once per
game turn, on the game-scoped turn fact, for every plot: every player has exactly one turn in a game turn, so the
map changes once per game turn whatever the order of play. The plot's owner is the subject, or the barbarian player
where no one owns it, so the wilderness changes too, and a plot in the vicinity of its owner's city is asked with that
city. A property pulse on a terrain or a feature is the property system's, never applied here.
⚖ **THE WOODLAND CYCLE IS A CATEGORY LOOP, AND FOREST FIRE IS ITS ALONE.** Each woodland state on a plot — bare land
that can grow woods, bamboo, young, grown, ancient and burnt forest — carries an `onTurn` trigger firing
`CATEGORY_WOODLAND_CYCLE`, its odds an `ERA` band per era. The loop's events are the cycle's changes: growing, ageing,
clearing and burning, the plain woodland fire, `FOREST_FIRE` and `MASSIVE_FOREST_WILDFIRE` among them. A forest fire is
never a random event and never part of the city fire loop (`CATEGORY_FLAMMABILITY`).

**Perf constraint:** it must NOT re-create a per-city list of pending provisions (that list is the ledger being
deleted). It gates on the enabler's already-maintained **operating-building set**
([enabler.md §3.2](enabler.md)) — required for correctness anyway, since a dormant building must grant nothing.

⛔ **It never reads the legacy collapse members**, which LOSE `interval`/`enabled`/`chance` at map time. It reads
the composed entries, which carry the full structure. Never widen a legacy member to carry the missing fields.

## Registration order — the machine registers LAST

After the contexts, the enabler and the modifier: it READS the contexts (every entry condition evaluates through
the fill seams) and the enabler's operating set (a dormant building grants nothing), and unlike those machines it
**APPLIES** — so a stale read hands out a wrong GRANT, not merely a wrong number.

⚠ Every eval context it builds must be filled through the ONE seam AND wired with the enabler's operating set. The
enabler's precomputed sets are the THIRD LEG of the eval state, fed in rather than re-derived; without them the
operating-set legs sit EMPTY and any condition asking an active-building or vicinity-provides question evaluates
against nothing and quietly answers false.

> **⚖ A THRESHOLD ON A HAPPENING IS A TRIGGER, NOT A MAGNITUDE — the `techShare` worked case.** Tech
> sharing reads as a diplomacy number and is not one: *"if 2 civs have the tech, then whoever has the wonder also
> gets the tech."* The `2` is not an amount anything accumulates — it is the **fire condition of an
> `onTechResearched` trigger** whose action grants the tech. So it authors on this plane
> (`trigger` → `chance` → `action`), never as a `diplomacy.<scope>.techShare` deposit, and it carries **no kind**
> — the same standing as the rest of the trigger-plane set (`survivor`, `cityCapture`, `combat.subdueAnimal`,
> `combat.nukeInterception`), which `CvInfoKinds.h` keeps deliberately unkinded pending this re-home.
> ⚑ **The TELL that generalizes** — and it is worth applying to every remaining family member: a number whose
> value is a **COUNT OF OTHER PARTIES / a threshold that decides WHETHER something happens** is a trigger
> condition; a number that is **added, scaled or stacked** is a modifier. `techShare: 2` never combines with
> another `techShare`, which is the giveaway that no channel was ever involved.
> **The condition form, settled:** `{type: TECH_X, scope: world, min: N}` — the world tech count
> ([tally.md](tally.md)), evaluated on the tech-acquired happening, with the action granting that tech.
> ⚖ **The legacy `isHasMet` filter is DROPPED:** `CvTeam::updateTechShare` counted only teams you had
> MET, and the world count does not — tech-sharing happens late enough that all players have normally been met
> by then. An intentional divergence, stated rather than reproduced
> ([validation.md](validation.md): the spec leads).
> ⚑ **And it is RE-ADDABLE, not lost** — the met filter goes back in after the fact if it is wanted. It
> comes back as an ordinary CONDITION on the entry — a met predicate — which *extends* the vocabulary rather than
> reshaping anything ([conditions are predicates, never bespoke members](json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md#35-predicates--a-systems-runtime-state-query):
> the predicate registry is extensible by design). ⛔ So do NOT preserve the legacy filter now "to keep the option
> open" — the option is open by construction, and keeping it is the half-migration.
> ⚠ Two residues of that swap, both harmless but worth knowing rather than rediscovering: the world count is over
> **EVER-alive** teams, so a dead civ's tech still counts toward the threshold; and it does not exclude the asking
> team, which is inert here because the trigger only fires for a tech you do NOT hold.
>
> ⛔ Its consumer stays DANGLING until the re-home lands — do not restore it by minting or keeping a kind.

## ⛔ Purely-Python, never-XML effects are out of scope for this data model — but out of scope is not their destination

⚖ **They move to C++ after the rework, and most of them are triggers: *"all these scripts is something we
will port to C++ after rework is done; having scripts like this in Python is root of all evil"* — *"most of it
can even be expressed as triggers."*** The gameplay scripts in `CvEventManager` and the contrib mods (the
per-wonder combat and turn effects, the combat-promotion mod, the respawn and revive handouts) are
**trigger-SHAPED by construction**: a happening, a chance, an action (this doc) — which is the same plane
`CvEventReporter`'s successor already lands on ([patterns.md](../architecture/patterns.md): events move INTO
C++, but that is a separate, later effort).

A KEEP-WORKING repair on one of these — re-pointing a handler onto the id surface — holds a mechanic alive until
its trigger exists; it is never an investment in the Python expression of it. Do the minimum that makes it work,
and do not improve, restructure or extend the script while in there.

⚠ **Do not start the port opportunistically.** Authoring one of these as a trigger needs its happening and its
verb to exist, and minting either speculatively for one mechanic is banned outright (§ What the plane must NOT
do, below). This data model migrates the **XML-dealt-with surface** (XML data + the engine machinery that reads
it). Gameplay living ONLY in Python that reads NO XML field is a separate surface this model never touches — the
hardcoded per-turn wonder spawns/grants in `CvEventManager`, and effects that are structurally INEXPRESSIBLE in
the model (a culture burst when a unit dies has no home in the `grants`/modifier/enabler vocabulary, which
declares provisions on standard triggers, not arbitrary event reactions). ⚑ Their absence from any migration
inventory is the scope boundary working, not a gap — and there is **no exposure by construction**: the grants
machine applies only what is in the XML-derived JSON, so an effect that was never in XML never enters the JSON
and can never double-up or be lost.

## What the plane must NOT do

- ⛔ **The per-turn applier must NOT apply property pulses.** Their carriers bridge theirs at load; applying them
  again would double the value AND land it outside the solver's ordered pass, where spread resolves against
  PRE-source values ([engine.md](../reference/engine.md)) — and that engine's math is owner-LOCKED.
- ⛔ **Do not build machinery for a hypothetical verb.** A verb with zero authorings is an EXAMPLE in the spec, not
  live data; it lands if and when its authoring direction is taken.
  ⚑ **The worked case — building counter-damage: IF WE WANT IT, IT IS A TRIGGER; UNTIL THEN IT IS
  NOTHING.** A trap building damaging a unit that attacks its city is a trigger by shape — a happening, a roll,
  an effect on the attacker. Modelling it needs an **`onAttacked`** happening and a **`damage`** verb, neither of
  which exists. The ruling takes neither of the two tempting shortcuts: the verbs are NOT minted speculatively for
  one mechanic, and the legacy member is NOT kept alive in the meantime — **the data goes out and the mechanic is
  authored fresh when the rework is taken.** ⚠ So being trigger-SHAPED is not on its own a reason to re-home
  something, and it is equally not a reason to preserve the old shape while waiting: a member parked on the
  `defense` family is a half-migration that reads as done. *(The UNIT-side trap subsystem is separately dead —
  [skills.md](skills.md).)*
- ⚠ **A promotion that stops being valid is dropped by the PROMOTION SYSTEM itself**. So a granted
  promotion needs no take-away verb, and "the payload plane cannot revoke" is NOT an argument for re-homing the
  free-promotion shapes.

## ⛔ A DROPPED TRIGGER ANNOUNCES — every skip goes through the ONE census

**If a trigger fails to parse or to land, say so**. The plane is fail-closed in several places — the bridge
refuses a source it cannot faithfully translate rather than applying it under a wrong condition, and the parser
refuses malformed input — and being fail-closed is right. Being fail-closed *and silent* is not: authored data that
loads, never applies, and reports nothing is invisible on both axes at once.

Every drop routes through the ONE load-time census
([the DRY single-implementation law](../architecture/patterns/03-dry-one-implementation-per.md#dry--one-implementation-per-calculation--evaluation-the-single-source-law)) — the same mechanism the
parser already uses for unknown verbs and keys, surfacing on readJson's coverage counts. ⛔ Do NOT add a second
reporting path or a bespoke spine domain for this.

⚑ The case that was genuinely invisible: a conditioned pulse whose condition falls outside the bridge's known
predicate set, dropped with nothing said. What the census reports is a real question to ASK of a loaded game.

---

## Game-start provisions — START PACKAGES

The game-start sequence (what a player begins the game holding) is a set of JSON-authored **start packages** the
machine applies, replacing the hardcoded engine selection. Owner intent: *"this gives modders a chance to set up
how they want."*

**The problem it solves.** Today the start is split between data and hardcoded engine logic, and the engine half is
the problem: the COUNTS are curated, but the **unit identity is not authored anywhere** — it is picked at runtime by
scanning the whole unit database, filtering on trainability and scoring with an AI valuation — and the **settler is
not in data at all**. A modder therefore cannot say what a start looks like; they can only nudge counts and hope the
scorer picks the unit they meant.

A start package is an ordinary entity — one JSON object per file — essentially a named `grants` block plus the
condition that decides when it applies:

```jsonc
{
  "type": "STARTPACKAGE_ANCIENT_DEFAULT",
  "enabled": { "type": "ERA", "max": 1 },          // the ordinary entity-level gate
  "grants": {
    "units": [ { "unit": "UNIT_SETTLER", "count": 1 },
               { "unit": "UNIT_BRUTE",   "count": 2 } ],
    "startingGold": 40
  }
}
```

- **Reuses `grants` wholesale** — no parallel vocabulary ([json.md §5](json.md)).
- **The settler stops being hardcoded** — it is just a `units` entry.
- The per-role starting counts are superseded by explicit unit entries.

> **⚖ THE POINT: author the shared start ONCE, not per civilization.** `grants` can already express a start,
> but putting it on the CIVILIZATION means repeating the same block with the same conditionals across ~50 civ files
> that all start identically — *"kinda dumb, when it's the same package for all of them."* A package inverts that:
> **the condition lives ON THE PACKAGE, evaluated once**, and every civ it applies to gets it without authoring
> anything. A civilization authors something only when it DEVIATES, and that deviation is its own package stacking
> on top of the shared default.

**Packages STACK.** Applicable packages sum, exactly like any other grants deposit — they are not mutually
exclusive alternatives. Stacking SUBSUMES single-selection, so the modder chooses the granularity: one coherent
package, or era + handicap + civilization composing. Single-selection could not express the second, and the engine
already adds era + handicap counts today, so stacking is the behaviour-preserving choice as well as the flexible one.

⛔ **"Conditionally loaded" means the ENTITY GATE, never a load-time prune.** The applicability condition is the
entity-level `enabled`/`disabled` pair evaluated LIVE ([the whole-entity applicability gate](json/02-anatomy-of-an-entity.md#2-anatomy-of-an-entity)).
Do NOT build a "load these files, skip those" prune — that is the killed `loadPrune`
([superseded-ideas](../architecture/superseded-ideas.md) #3). Every package loads; the gate decides which APPLY.

**What a new entity type requires** (skipping any of these is how an entity ends up half-wired): a folder under
`Assets/Data/`, one object per file · the `STARTPACKAGE_` infotype prefix registered in [naming.md](naming.md) · a
row in the ONE per-type repo dispatch (which earns it the full-registry re-map, the DepositIndex push, and an
info-repo home) · an `_order.json` manifest · and authoring through `_additions`, since entity curation is
complete and there is no legacy XML to convert — the unit identities never existed as data.

## Free promotions — TWO SOURCES, one relation

A city's OPERATING BUILDINGS and the unit owner's HELD TRAITS both arm units, and they author the identical
shape, so the plane carries no trait-specific payload — only a different owner and a different leg (2).

|  | the source is | leg (1) unit arrives | leg (2) source arrives |
|---|---|---|---|
| **building** | the CITY's, active per the operating set | walk the city's active buildings | `SEVT_CITY_BUILDING_ACTIVATED` — that city's units |
| **trait** | the UNIT OWNER's, held per the empire | walk the owner's held traits | `SEVT_EMPIRE_TRAIT_ADDED` — that empire's units, over all its cities |

⚠ **The owner axis differs and the difference is load-bearing:** a same-team ally's unit standing in your city
is armed by your BUILDING (the city arms whoever it shelters) and by its OWN empire's traits — never by yours.
So the building leg filters on TEAM and the trait leg on the unit's OWNER; using one filter for both silently
hands your traits to a teammate.

⛔ **Do NOT answer a dangling trait promotion by restoring a trait-side promotion × unitcombat map** — that is
the legacy mechanism whose data moved, and it swept the whole trait registry per promotion to do it. The trait
legs of `CvUnit::setFreePromotion` are gone deliberately.

⚖ **THE LEGACY FUNCTION SPLIT THREE WAYS, AND ONLY TWO LEGS ARE THIS MACHINE'S.** `CvUnit::setFreePromotion`
folded three sources with different LIFETIMES, so it must never be moved wholesale:

| leg | lifetime | owner |
|---|---|---|
| the unit info's own free promotions — fed from **`grants.promotions`** | set at creation, never removed | **GRANT — this machine** |
| the player free-promotion registry, keyed by unit type AND unitcombat | written **ONLY** by `CvPlayer::applyEvent` | **the event port** (genuine one-shot event-store state, re-homed with the event that writes it) |
| trait `isFreePromotionUnitCombats` | removed when the trait is lost | **TRIGGER/GRANT — this machine** |

Moving the whole function would fold an event's own store into the other two legs — the exact classification
mistake above. The unit-info and TRAIT legs migrate here; the event-registry leg goes with the event that writes it.

⚖ **FREE PROMOTIONS LIVE ON THIS PLANE — EVERY LEG, INCLUDING THE TRAIT'S.** The alive-with-source lifetime does
NOT re-home this one to the modifier plane: a free promotion is a PAYLOAD handed to units, not a magnitude
deposited into a channel, and there is no `freePromotions` modifier family for it to land in.
⛔ So the removing-the-source-removes-it test ([json.md §5](json.md)) does not decide the PLANE here; it decides
`grants`-vs-`freeSpecialists` for a SPECIALIST, and reading it as a general plane test is what put this row on the
modifier plane.

⚑ **A trait is EMPIRE-scoped while this happening is a CITY relation, and that is the authored model, not an
oversight:** a trait's promotions reach a unit that is in one of the empire's cities. In practice that is every
unit at birth (creation runs the same applier) and every unit that ever passes through one; a promotion once
handed over is permanent, so nothing has to hold the unit there. The re-fire is free — the applier skips a
promotion the unit already holds.

## See also
- [json.md §5](json.md) — the authoring shapes (`grants`, `triggers`).
- [spine.md](../spine.md) — the `IEventConsumer` front door and the DOMAIN facts this dispatches on.
- [enabler.md §3.2](enabler.md) — the operating-building set the per-turn apply gates on.
- [mission-outcome-system.md](../reference/mission-outcome-system.md) — the outcome system, which is NOT this
  machine and must not be folded into it.
