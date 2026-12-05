# Event port (#425) — what is left

The design is [triggers.md](../specs/triggers.md#choices-fires-and-quests); this list is only what is not done.
The legacy events XML is not a source ([triggers.md](../specs/triggers.md)), so every item below is authored
afresh. ⛔ An item that seems to need a mechanism of its own is a reading failure until proven otherwise
([if you think something is missing, you are most probably wrong](../../AGENTS.md#conduct)): find the existing
shape first.

## Census
- Sort every legacy trigger by [what an event is](../specs/triggers.md#-the-scope-rule--what-the-machine-is-for):
  a random moment the player cannot plan for is an `EVENT_`; one that follows from an entity's ordinary state is a
  conditional trigger authored on that entity.
- Quests with a stage between opening and closing (Holy Mountain's reveal): count them, then decide the shape.
- Every `isHuman()` branch in the event Python: a gameplay difference between AI and human, listed for the owner.

## The event entity
- Stand up the `EVENT_` entity type ([triggers.md](../specs/triggers.md#an-event--event_namejson)): the
  `Assets/Data/events/` folder, its row in the per-type repo dispatch, an `_order.json`, and the
  [naming.md](../specs/naming.md) row moved off "XML only".

## What the trigger engine must apply
An event's values are the existing channels and families, and its verbs are the one verb vocabulary shared with
the outcome plane ([json.md §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md)): nothing
here is new vocabulary. What is missing is the trigger engine APPLYING them, which today covers `grant`
(buildings, civics, culture, techs, units, golden age, population, promotions, revolution, specialists, starting
gold), `destroy`, `promote`, `heal` and property deltas.
- Giving something is a `grant`, on the carrier or on a target. Channels the engine does not apply yet: gold
  (including a random range), food, experience, tech progress, a bonus.
- The outcome verbs on a plot: `places`, `terraform`, and removing a bonus, feature, improvement or route.
- Values with a `duration` (hurry anger, happy turns, revolt turns, immobile turns, anarchy).
- `diplomacy` deposits on a target (attitude, memory, espionage), war and peace.
- Ending another event or quest, religion and corporation spread.
- Replace the outcome's `promotes` key (14 data uses, read by `CvOutcome.cpp`) with `promote: { "promotions":
  [ … ] }`.
- `fires` (set off another trigger): the trigger engine applies it, and the outcome's `triggers` key (read by
  `CvOutcome.cpp`) is replaced by it.
- Predicate registry entries the conditions read and the registry lacks: impassable, lake, latitude, shares a
  border, at war, has met, corporation headquarters, plot owner, is human, treasury. Engine-resolved token for the
  world's default player count.

## Event dispositions
- Civil War (`applyCivilWar`) belongs to the revolutions work, not this port
  ([revolutions-port.md](revolutions-port.md)).
- New World Cities (`triggerNewWorldCities`) is not ported.
- The per-game switch (`iPercentGamesActive`, `CvGame::isEventActive`: an event active in only X% of games) is not
  ported; every event is always in the game.
- The mercenary and pirate spawns are unit grants to the barbarian player; the unit's name is part of the grant.

## Defects found on the way
- Carnation Revolution's second-party popup applies its effects only on the clicking machine
  (`CvDLLButtonPopup` calls the Python click handler with no network message): an OOS in network multiplayer when
  the other player is human. Wedding Feud, Heroic Gesture and Great Mediator avoid it only by switching off in
  network multiplayer.
- `CvOutcome::AI_getValueInPlot` dereferences `initTriggeredData`'s result without a NULL check, and builds a
  real triggered record (synchronized draws, a free-list id) inside a valuation.
- Two trigger `canDo` predicates change game state: `canTriggerDustbowlCont`, `canTriggerHolyMountainRevealed`.
- A human's pick travels as a global `EventTypes` that `applyEvent` never checks against the trigger's options.
