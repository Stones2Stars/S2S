# Event port (#425) — what is left

The design is [triggers.md](../specs/triggers.md#choices-fires-and-quests); this list is only what is not done.
The legacy events XML is not a source ([triggers.md](../specs/triggers.md)), so every item below is authored
afresh. ⛔ An item that seems to need a mechanism of its own is a reading failure until proven otherwise
([if you think something is missing, you are most probably wrong](../../AGENTS.md#conduct)): find the existing
shape first.

## Authoring
The legacy trigger list is the inventory, the loaded modules' triggers included (the Cultures module's
`TOXCATL`), sorted by [what an event is](../specs/triggers.md#-the-scope-rule--what-the-machine-is-for). Author
every legacy trigger as an `EVENT_` entry except the ones below.
- **Conditional triggers on their carrier**, outside the one-random-event pick. A legacy weight is a share of that
  pick, not odds, so each one's `chance` is authored afresh.
  - On the city, by `PROPERTY_FLAMMABILITY`: `CITY_FIRE_LOWEST`, `_LOW`, `_MEDIUM`, `_HIGH`, `_HIGHEST`,
    `CIGARETTE_SMOKER`, `INDUSTRIAL_FIRE`.
  - On the effect building the legacy trigger requires
    ([triggers.md](../specs/triggers.md#-the-scope-rule--what-the-machine-is-for)): `BLACK_DEATH` on
    `BUILDING_DISEASE_BUBONIC_PLAGUE`, `SMALLPOX` on `BUILDING_DISEASE_SMALLPOX`, `INFLUENZA`, `INFLUENZA1` and
    `INFLUENZA2` on `BUILDING_DISEASE_COMMON_COLD`, `GLOBALWARMING` on `BUILDING_POLLUTION_MAJOR_GLOBAL_WARMING`.
  - On the city, by its unhappiness: `INDUSTRIAL_ACTION`, `NATIONAL_ANTHEM`, `SHERIFF`, `SLAVE_REVOLT`. `LOOTERS`
    is carried by a neighbour's unhappy city, and the player next door is its counterpart.
  - On the city, by its unhealthiness: `SNAKEOIL`.
  - On the achievement building a great person places (`BUILDING_ACHIEVEMENT_<NAME>`, in the construct repertoire
    of the great-person units): the eight `<NAME>_ACHIEVEMENT` triggers, a reward the player plans for.
- **Quest closes** are the opening event's `quest`: each `<NAME>_DONE` closes `EVENT_<NAME>_1`, and
  `MODERNOLYMPICS` closes `EVENT_ANCIENTOLYMPICS_2`. Holy Mountain's reveal (`HOLY_MOUNTAIN_REVEALED`) is an entry
  in that quest's own `triggers` ([a quest has no stages](../specs/triggers.md#choices-fires-and-quests)); legacy
  gives it to human players only.
- **Comebacks fold into their parent**, which reads its own occurrence count
  ([an event that comes back](../specs/triggers.md#an-event--event_namejson)): `FARM_BANDITS_AGAIN` into
  `FARM_BANDITS`, `DUSTBOWL_CONT` into `DUSTBOWL`, `MORE_FIAT_MONEY` (its two choices gated on the count) into
  `FIAT_MONEY`. `SLAVE_REVOLT_AGAIN` folds into the city's slave-revolt trigger, which recurs on its own condition.
  Legacy armed each only after one particular choice (`FARM_BANDITS_3`, `DUSTBOWL_2`, `FIAT_MONEY_1`,
  `SLAVE_REVOLT_3`); the count is of the event, so each comes back after any of its parent's choices.
- `LAWYER_LITIGATION` is not a random event: it is off in every game, and only the lawyer's outcome sets it off
  (`unit_lawyer.json`), which `fires` it.
- Seven legacy triggers are off in every game today, because the per-game switch draws against a missing or zero
  percentage: `NATUROPATHY_FOUNDED`, `ARCHERY_FOUNDED`, `SAILING_FOUNDED`, `TRADE_FOUNDED`, `GLOBALWARMING`,
  `CIVIL_WAR` and `LAWYER_LITIGATION`. Each is authored, and one kept off carries `"disabled": true`
  ([the entity gate](../specs/json/02-anatomy-of-an-entity.md)); the four `_FOUNDED` stay off.
- Forest fire is two mechanisms on the same thing: the `FOREST_FIRE` and `MASSIVE_FOREST_WILDFIRE` events, which
  take the one random-event slot, and the Woodland Cycle's per-turn burn (`Contrib/WoodlandCycle.py`), which turns
  a forest into `FEATURE_FOREST_BURNT` and damages the units on it outside the pick. Port the two events as
  events, then settle forest fire as one mechanic, with the Woodland Cycle moved off Python onto the trigger plane
  ([purely-Python effects are triggers](../specs/triggers.md#-purely-python-never-xml-effects-are-out-of-scope-for-this-data-model--but-out-of-scope-is-not-their-destination)).
- `GLOBALWARMING` is wanted and stays `disabled` until its spec covers what its terrain changes do when they
  rewrite the map's areas ([its parked plan](parked/global-warming-mod.md)).
- Every `isHuman()` branch in the event Python is authored as it stands, with `IS_HUMAN`
  ([a predicate, never a field](../specs/triggers.md#an-event--event_namejson)); whether a branch keeps its
  human/AI difference is a data decision made afterwards.

## The event entity
In this order:
1. Author the event JSONs into `Assets/Data/events/`, with an `_order.json`. Until step 4 nothing maps them.
2. Cut the XML event load (`CIV4EventInfos`, `CIV4EventTriggerInfos`) and the event Python.
3. Cut every variable and function that reads the XML event fields.
4. Wire the JSON into `CvEventInfo`, which the JSON entity takes over: its row in the per-type repo dispatch
   ([triggers.md](../specs/triggers.md#an-event--event_namejson)), and the [naming.md](../specs/naming.md) row
   moved off "XML only".

## What the trigger engine must apply
An event's values are the existing channels and families, and its verbs are the one verb vocabulary shared with
the outcome plane ([json.md §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md)): nothing
here is new vocabulary. What is missing is the trigger engine APPLYING them, which today covers `grant`
(buildings, civics, culture, techs, units, golden age, population, promotions, revolution, specialists, starting
gold), `destroy`, `promote`, `heal` and property deltas.
- Giving something is a `grant`, landing on the object of its own scope in the context, and what an event leaves
  behind is one too
  ([json §5](../specs/json/05-grants-pure-payload-on-the-considered-action-t.md)). Channels the engine does not
  apply yet: gold (including a random range), food, experience, tech progress, a bonus, happiness and health in a
  city, a yield on a plot or on one building, espionage points with another player, inflation, unit support.
  Attitude is not a grant: it is the `attitude` action below.
- The outcome verbs on a plot: `places`, `terraform`, and `destroy` on a bonus, feature, improvement or route.
- Values with a `duration` (hurry anger, revolt turns, immobile turns, anarchy). Happy turns are the outcome
  verb `happiness: { "duration": N }` ([json §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md)),
  which the trigger engine applies as the outcome does.
- `war`: the carrier declares war on its counterpart ([json.md §5](../specs/json/05-grants-pure-payload-on-the-considered-action-t.md)).
- Peace with the counterpart.
- An event a choice `fires` for the counterpart runs in the same context with the roles swapped; an event with no
  `weight` is never a random candidate ([triggers.md](../specs/triggers.md#choices-fires-and-quests)).
- Attitude changed by an action: `"attitude": { "value": -2, "duration": 50, "reason": <text key> }` changes the
  attitude between the carrier and its counterpart, both ways unless `"mutual": false` limits it to the
  counterpart's attitude toward the carrier. Each change is state its holder keeps
  as its own record — the amount, the turns left and the reason — never folded into the AI memory counts. The
  diplomacy list shows the reason beside the amount, and the record ends when its turns run out.
- Ending another event or quest, religion and corporation spread.
- Replace the outcome's `promotes` key (14 data uses, read by `CvOutcome.cpp`) with `promote: { "promotions":
  [ … ] }`.
- `fires` (set off another trigger): the trigger engine applies it, and the outcome's `triggers` key (read by
  `CvOutcome.cpp`) is replaced by it.
- An event's trigger reads `weight` (its share of the pick), never `chance`.
- The trigger parser (`CvTriggers.cpp`) reads `choices`, `text` and `announcement`
  ([triggers.md](../specs/triggers.md#choices-fires-and-quests)).
- The event engine picks the context an event pops in — the plot, its city, a unit there, the counterpart — and
  each effect lands on the object of its own scope in it ([triggers.md](../specs/triggers.md#choices-fires-and-quests)).
- The plot context of a city's vicinity walk binds each plot, and the plot atoms answer about it ([json.md §3.5](../specs/json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md):
  target-relative). Today `HAS_TERRAIN`, `HAS_FEATURE` and `HAS_IMPROVEMENT` read a bound plot only when a unit is
  bound, and the `TERRAIN_` / `FEATURE_` / `IMPROVEMENT_` / `ROUTE_` atoms always scan the city's radius.
- The player's count of each event's occurrences, saved on the player, and the tally's `EVENT_` domain that
  reads it ([tally.md §5](../specs/tally.md#5-domain-coverage)); `m_triggersFired` is its `min: 1` case and goes.
- The condition parser takes a literal `true` / `false`, so `"disabled": true` parses.
- Revealing a plot to a player (Holy Mountain): find its shape in [vision.md](../specs/vision.md) before naming a
  verb.
- Conditions use the existing vocabulary ([json.md §3.5](../specs/json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)):
  latitude, corporation headquarters (`IS_HEADQUARTERS`), plot owner (`IS_OWNED`) and another player or team
  (`IS_FOREIGN`, `{ "IS_FOREIGN": "team" }`) are registry entries already, a lake is the `TERRAIN_LAKE` atom, and impassable is a generalized plot type, so it is a
  `foldTargets` set like `IS_WATER`. The registry gains only what has no entry: `IS_HUMAN`, and the relations to another
  player — `{ "IS_AT_WAR": "self" }`, `{ "HAS_MET": "self" }`, `{ "SHARES_BORDER": "self" }`,
  `{ "SHARES_STATE_RELIGION": "self" }`, asked between the counterpart and `self`. Bare, `IS_AT_WAR` is at war with anyone, as bare `IS_HOLY_CITY` is any religion's holy city. The gold accumulated is the `TREASURY` token
  ([json.md §3.1](../specs/json/03-the-shared-vocabulary/01-types-tokens-self.md)), and the default player count a
  world token beside `TARGET_NUM_CITIES`; the engine resolves both.
- The relations go into [json.md §3.5](../specs/json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)
  and the condition parser.
- The other player an event involves fills the counterpart slot ([json.md §3.5](../specs/json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)),
  so `IS_FOREIGN` answers for `PREDICATE_MET_AT_PEACE` unchanged, and `HAS_MET`,
  `IS_AT_WAR`, `SHARES_BORDER` and `SHARES_STATE_RELIGION` read the same slot.

## Event dispositions
- Civil War (`applyCivilWar`) belongs to the revolutions work, not this port
  ([revolutions-port.md](revolutions-port.md)).
- New World Cities (`triggerNewWorldCities`) is not ported.
- Baby Boom fires at peace with everyone (`"!IS_AT_WAR"`). Legacy also required a war to have ended the turn
  before; nothing measures how long ago a war ended, so that part is not ported.
- Farm Bandits pops on a plot with a farm and a road in a city's vicinity: its food loss is that city's, and its paralysis lands
  on a unit in that city.
- Wedding Feud's other-player side is three fired events, run with the roles swapped: each pays the counterpart
  its gold, two are messages, and the third offers the choice to declare war, which the AI values like any choice.
- The seven triggers that carry no event (`FOREST_NEW_2`, `MOTHER_LODE`, `WASHED_OUT`, `SANDSTORM`, `BLIZZARD`,
  `BONUS_TAX`, `TORNADO`) are not ported: they can never fire and do nothing.
- The per-game switch (`iPercentGamesActive`, `CvGame::isEventActive`: an event active in only X% of games) is not
  ported; every event is in the game unless it is authored `disabled`.
- The mercenary and pirate spawns are unit grants to the barbarian player; the unit's name is part of the grant.
- Legacy `ClearEvents` is not authored. Of its 51 uses, 45 close a quest, which its `success` trigger already does,
  and 6 disarm a comeback, which the occurrence count replaces.
- An event's amounts scale with game speed in the engine at grant time, as an outcome's do
  ([json §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md)); no event authors it. Legacy scaled
  only the choices flagged `bGameSpeedScale` (305 of 879), so the rest now scale too.

## Defects found on the way
- Carnation Revolution's second-party popup applies its effects only on the clicking machine
  (`CvDLLButtonPopup` calls the Python click handler with no network message): an OOS in network multiplayer when
  the other player is human. Wedding Feud, Heroic Gesture and Great Mediator avoid it only by switching off in
  network multiplayer.
- `CvOutcome::AI_getValueInPlot` dereferences `initTriggeredData`'s result without a NULL check, and builds a
  real triggered record (synchronized draws, a free-list id) inside a valuation.
- Two trigger `canDo` predicates change game state: `canTriggerDustbowlCont`, `canTriggerHolyMountainRevealed`.
- A human's pick travels as a global `EventTypes` that `applyEvent` never checks against the trigger's options.
- `EVENTTRIGGER_EXPERIENCED_CAPTAIN`, `EVENTTRIGGER_PAPYRUS` and `EVENTTRIGGER_TEA` are each defined twice; the
  loader merges the second into the first, so each runs as one trigger mixing two (`TEA` recurs at weight 1 yet
  keeps the first entry's Commercial Port requirement and `canTriggerTea`). Authored afresh, each is two events.
