# Event port (#425) — what is left

The design is [triggers.md](../specs/triggers.md#choices-fires-and-quests); this list is only what is not done.
The legacy events XML is not a source ([triggers.md](../specs/triggers.md)), so every item below is authored
afresh. ⛔ An item that seems to need a mechanism of its own is a reading failure until proven otherwise
([if you think something is missing, you are most probably wrong](../../AGENTS.md#conduct)): find the existing
shape first.

## Authoring
The legacy trigger list is the inventory, the loaded modules' triggers included (the Cultures module's
`TOXCATL`), sorted by [what an event is](../specs/triggers.md#-the-scope-rule--what-the-machine-is-for). Author
every legacy trigger as an `EVENT_` entry except the ones below. An event keeps the gameplay it has unless there
is a reason to change it; a change with a reason is made in the port, now, while nothing about the mod's gameplay
is final, never left for later. Where the legacy engine does something other than what its event data states, the
data is what is ported:
- a random gold range pays the stated range — legacy ignores it when the base is 0, and widens a negative base
  downward instead of across;
- a bonus or plot requirement holds whether or not the trigger asks for a plot — legacy tests it only then;
- a `NONE` in a plot list means "no improvement / bonus / route / feature here" (`"!HAS_IMPROVEMENT"` …) — legacy
  drops it at load;
- a building or unit count is the stated count — legacy tests it as at least one;
- a number the event Python picks by world size is its Standard-map amount scaled by the world size,
  `{ "value": N, "per": "WORLD_SIZE_MULTIPLIER" }`
  ([json §3.1](../specs/json/03-the-shared-vocabulary/01-types-tokens-self.md));
- a set of unit types the event Python names by hand is the combination of tags that describes it
  ([tags.md](../specs/tags.md)), and a sum over them is a `TAG_` count
  (`{ "type": "TAG_NAVAL", "scope": "empire", "max": … }`, [json §3.4](../specs/json/03-the-shared-vocabulary/04-conditions-all-any-noneof.md)).
- a switch the event Python makes to the first of several civics the player can adopt is one choice per civic,
  each a `grant.civics` of that one civic, offered only where it can land
  ([what a choice offers](../specs/triggers.md#choices-fires-and-quests)); the player picks, never the engine.
- **Conditional triggers on their carrier**, outside the one-random-event pick. A legacy weight is a share of that
  pick, not odds, so each one's `chance` is authored afresh.
  - A property's consequences are not events: they are `triggers` on the property's own entity, firing in a city
    by its value there. On `property_flammability.json`: `CITY_FIRE_LOWEST`, `_LOW`, `_MEDIUM`, `_HIGH`,
    `_HIGHEST`, `CIGARETTE_SMOKER`, `INDUSTRIAL_FIRE`.
  - On the effect building the legacy trigger requires
    ([triggers.md](../specs/triggers.md#-the-scope-rule--what-the-machine-is-for)): `BLACK_DEATH` on
    `BUILDING_DISEASE_BUBONIC_PLAGUE`, `SMALLPOX` on `BUILDING_DISEASE_SMALLPOX`, `INFLUENZA`, `INFLUENZA1` and
    `INFLUENZA2` on `BUILDING_DISEASE_COMMON_COLD`, `GLOBALWARMING` on `BUILDING_POLLUTION_MAJOR_GLOBAL_WARMING`.
- **An event that only carries an outcome's effect moves onto the outcome**
  ([triggers.md](../specs/triggers.md#-the-scope-rule--what-the-machine-is-for)); no `EVENT_` is authored for it:
  - `LAWYER_LITIGATION`: the lawyer's outcome (`unit_lawyer.json`, `MISSION_LAWYER_REMOVE_CORPORATIONS`) purges the
    city's corporations itself, `"purge": "corporation"`.
  - The eight `<NAME>_ACHIEVEMENT` triggers: the achievement building is `notConstructible`, placed only by a great
    person's construct, so `EVENT_ACHIEVEMENT`'s reward (10 happy turns in every city of the empire) rides that
    construct. It goes only to the first player in the world to place each achievement, as it does today.
  These are the only two: no other outcome, Python path or engine call sets off an event (the event-trigger screen
  and WorldBuilder are developer tools).
- **An event whose legacy effect is a Python callback is recreated as proper triggers** from what the callback
  does. One the plane cannot express is dropped, and listed here with the reason. An event that needs a construct
  of its own, which nothing else would use, is dropped too: the language does not grow for one event, and whoever
  wants such an event authors it afresh.
- **Quest closes** are the opening event's `quest`: each `<NAME>_DONE` closes `EVENT_<NAME>_1`, and
  `MODERNOLYMPICS` closes `EVENT_ANCIENTOLYMPICS_2`.
- **Comebacks fold into their parent**, which reads its own occurrence count
  ([an event that comes back](../specs/triggers.md#an-event--event_namejson)): `FARM_BANDITS_AGAIN` into
  `FARM_BANDITS`, `DUSTBOWL_CONT` into `DUSTBOWL`, `MORE_FIAT_MONEY` (its two choices gated on the count) into
  `FIAT_MONEY`, and `SLAVE_REVOLT_AGAIN` into `SLAVE_REVOLT`.
- Events that need an unhappy or unhealthy city are ordinary events whose condition reads the city's
  `NET_HAPPINESS` / `NET_HEALTH` ([json §3.1](../specs/json/03-the-shared-vocabulary/01-types-tokens-self.md)):
  `INDUSTRIAL_ACTION`, `NATIONAL_ANTHEM`, `SHERIFF`, `SLAVE_REVOLT`, `LOOTERS` and `SNAKEOIL`, and the happy-city
  ones (`HAPPY_HUNTING`, `FISH_FOUND`, `WHALE_FOUND`, `ELECTRIC_COMPANY`).
  Legacy armed each only after one particular choice (`FARM_BANDITS_3`, `DUSTBOWL_2`, `FIAT_MONEY_1`,
  `SLAVE_REVOLT_3`); the count is of the event, so each comes back after any of its parent's choices.
- Six legacy triggers are off in every game today, because the per-game switch draws against a missing or zero
  percentage: `NATUROPATHY_FOUNDED`, `ARCHERY_FOUNDED`, `SAILING_FOUNDED`, `TRADE_FOUNDED`, `GLOBALWARMING` and
  `CIVIL_WAR`. Each is authored, and one kept off carries `"disabled": true`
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
- Delete the legacy event XML (`Assets/XML/Events/CIV4EventInfos.xml`, `CIV4EventTriggerInfos.xml` and the
  `Assets/Modules/zWIP/ExtraDiplomacy/` event files) once the carrier triggers are authored from it. Nothing loads
  it; until it goes, `verify-python-callbacks.py` reports its callbacks, which name the deleted event Python.
- Cut every variable and function that reads the XML event fields. A fired event's record (`EventTriggeredData`,
  in `CvPlayer::m_eventsTriggered`) holds the context it fired in — turn, player, city, plot, unit, counterpart and
  its city, religion, corporation, building — and is the saved store for a choice awaiting its pick and for a
  quest's context, keyed by its `EVENT_` id.

## Firing an event by hand
- A debug page in the BUG options menu lists every `EVENT_` and fires the chosen one for the active player. It lives
  in the BUG menu because that is where it is easy to reach, and shows only when a BUG option turns it on or the game
  is in debug mode. It sets the event off as a `fires` does, through a
  network message the engine applies; Python only lists the events and sends the pick
  ([data fetching and choice, never gameplay](../architecture/patterns/06-the-python-read-boundary-one.md#the-four-words)).
- WorldBuilder keeps an event screen: `WBEventScreen.py` lists the `EVENT_` entities and fires through the same
  network message.
- `EventTriggerScreen.py` and its debug hotkey (`CvEventManager.py`, `KB_E`) are deleted with the XML event
  infos they list.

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
- Timed effects, `<family>: { "duration": N }` on `happiness`, `hurryAnger`, `occupationTime` and `anarchy`
  ([json §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md)); immobile turns are
  `grant.status.paralyze`. Legacy hurry anger N is `"hurryAnger": { "duration": 10×N }` (`HURRY_ANGER_DIVISOR`).
- `research` lands on the research in progress; `{ "percent": N }` is N percent of its cost.
- `gift` (resources to the counterpart, as a deal through the existing deal code) and `spread` (the religion or
  corporation in context into a city, through the missionary's spread) ([json.md §5](../specs/json/05-grants-pure-payload-on-the-considered-action-t.md)).
- `purge` through `CvUnit::performInquisition`'s removal, generalized to take a religion or a corporation, so the
  inquisitor and the lawyer's outcome share it; `doEventLawyer` is deleted with the event Python.
- The outcome plane reads the effect verbs it carries (`purge` on the lawyer's outcome), and the great person's
  construct carries the achievement reward; the outcome's `triggers` key then has no user left and goes.
- The quest ([triggers.md](../specs/triggers.md#choices-fires-and-quests)): one saved object, placed by `quest`
  on the empire, a city, a unit or a plot, holding its `triggers`, its optional `success` / `fail`, its
  `APPLICATIONS` count and the context it was placed in (the counterpart, religion or corporation), all saved. It
  is re-asked on the spine facts that bear on its conditions, matched as every entry on the plane is. The player free-promotion registry `applyEvent` writes goes: an event's free promotion for
  a unit class is a quest on the empire carrying the trait's `onUnitEnteredCity` entry.
- `self` in an event is the object it happens on ([triggers.md](../specs/triggers.md#choices-fires-and-quests)),
  so `destroy: self` on an event that pops on a unit disbands it.
- The evaluator resolves the `NET_HAPPINESS` / `NET_HEALTH` tokens from the city's realized wellbeing.
- The condition parser registers the bare `HAS_IMPROVEMENT`, `HAS_BONUS` and `HAS_ROUTE` beside `HAS_FEATURE`
  (`CvJsonConditionParse.cpp`).
- The engine picks a religion or a corporation for an event that is about one, into the eval context's source
  slots, and the counterpart for which a `counterpart` node holds
  ([json §3.4](../specs/json/03-the-shared-vocabulary/04-conditions-all-any-noneof.md)).
- `war`: the carrier declares war on its counterpart ([json.md §5](../specs/json/05-grants-pure-payload-on-the-considered-action-t.md)).
- `forcePeace`: the carrier makes peace with its counterpart ([json.md §5](../specs/json/05-grants-pure-payload-on-the-considered-action-t.md)).
- An event a choice `fires` for the counterpart runs in the same context with the roles swapped; an event with no
  `weight` is never a random candidate ([triggers.md](../specs/triggers.md#choices-fires-and-quests)).
- Attitude changed by an action: `"attitude": { "value": -2, "duration": 50, "reason": <text key> }` changes the
  attitude between the carrier and its counterpart, both ways unless `"mutual": false` limits it to the
  counterpart's attitude toward the carrier. Each change is state its holder keeps
  as its own record — the amount, the turns left and the reason — never folded into the AI memory counts. The
  diplomacy list shows the reason beside the amount, and the record ends when its turns run out.
- Ending another event or quest.
- Replace the outcome's `promotes` key (14 data uses, read by `CvOutcome.cpp`) with `promote: { "promotions":
  [ … ] }`.
- `fires` (set off another trigger): the trigger engine applies it.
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
  The saved record of the events that have occurred (`m_mapEventsOccured`) is that count's store, so an old save's
  history loads into it; an old `EVENT_` id with no JSON event drops as any removed type does.
- The cut keeps every old save loading ([save.md §3](../specs/save.md)): the countdowns, the fired-trigger list and
  the free-promotion registry are drained, never read into anything, and a fired-event record whose id names no
  `EVENT_` drops at load as an orphan does today. An event that was in flight when the save was made is lost, and
  one may fire again once after the load.
- The condition parser takes a literal `true` / `false`, so `"disabled": true` parses.
- The condition parser accepts `CIVILIZATION_` as a type reference (`cp_isTypeRef`), answering whether the empire
  is that civilization, and `TAG_` as a count atom read through the per-tag tally (`countUnitsWithTag`).
- `spawns` reads `count`, `unitAI` and `promotions`, and a list of entries
  ([json §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md)); today `CvOutcome::mapFrom` reads
  one object. It takes the plural empire address `{ "world": { "empires": { …, "enabled": … } } }` as `attitude`
  does.
- A `grants.units` or `grants.buildings` entry that names a tag combination: the engine grants the best unit the
  empire can train, or the building whose requirements hold where it lands, carrying those tags
  ([json §5](../specs/json/05-grants-pure-payload-on-the-considered-action-t.md); Crusade).
- An action's plot address (`"on": "plot", "relation": "near", "distance": N`) applies to every verb in it, not
  only to property pulses, and its `count` (exactly), `min` (at least) and `max` (up to) let the engine choose how
  many of the plots ([json §5](../specs/json/05-grants-pure-payload-on-the-considered-action-t.md)); `collateral` applies as a
  one-shot, and `destroy`, `places` and `terraform` take entry lists with `enabled`
  ([json §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md); the volcanoes).
- The grant channel `noNukes` (`"grant": { "noNukes": true }`, the UN vote's effect name), applied as a permanent
  ban on the world's no-nukes count, as the legacy event's `changeNoNukesCount(1)` did (Overwhelm).
- The fold-target reader takes `features` beside `terrains` (`FOLDTARGET_IS_IMPASSABLE` names `FEATURE_ICE`), and
  the condition parser resolves a fold target's predicate (`IS_IMPASSABLE`) before its `IS_<TAG>` fall-through.
- Conditions use the existing vocabulary ([json.md §3.5](../specs/json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)):
  latitude, corporation headquarters (`IS_HEADQUARTERS`), plot owner (`IS_OWNED`) and another player or team
  (`IS_FOREIGN`, `{ "IS_FOREIGN": "team" }`) are registry entries already, a lake is the `TERRAIN_LAKE` atom, and impassable is a generalized plot type, so it is a
  `foldTargets` set like `IS_WATER`. The registry gains only what has no entry: `IS_HUMAN`, and the relations to another
  player — `{ "IS_AT_WAR": "self" }`, `{ "HAS_MET": "self" }`, `{ "SHARES_BORDER": "self" }`, asked between the
  counterpart and `self` (a shared state religion is composed from `IS_STATE_RELIGION`, never a predicate), the empire's
  `{ "CAN_TRAIN": "UNIT_X" }`, and the plot's `{ "BORDERS": "self" }` ([json §3.5](../specs/json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)). Bare, `IS_AT_WAR` is at war with anyone, as bare `IS_HOLY_CITY` is any religion's holy city. The gold accumulated is the `TREASURY` token
  ([json.md §3.1](../specs/json/03-the-shared-vocabulary/01-types-tokens-self.md)), and the default player count the
  `DEFAULT_PLAYER_COUNT` world token beside `TARGET_NUM_CITIES`, read from the world size's own
  `defaultPlayerCount`, and the world size's scale the `WORLD_SIZE_MULTIPLIER` token, read from its
  `worldSizeMultiplier` (`CvWorldInfo::mapFrom` reads the key); the
  engine resolves all three, and a count's `min` takes a token as `max` already does (`CvModifiers.cpp`).
- The evaluator resolves the `EXPERIENCE` token (a unit's experience points; Experienced Captain) and the
  `RELIGION` token (the religions present in a city; Freedom Concert).
- Ranked target selection, `orderedBy` / `orderedByDescending` + `max`, with the `CITY_SIZE` and `DISTANCE` metrics
  ([json §3.3](../specs/json/03-the-shared-vocabulary/03-targets-what-kind-of-object.md); the parked
  [ranked-target-selection.md](parked/ranked-target-selection.md)); Super Virus reaches the cities nearest its city.
- The condition parser registers `IS_HUMAN`, the relations, `{ "IS_OWNED": "self" }` and
  `{ "HAS_RELIGION": "religion" }`
  ([json §3.5](../specs/json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)).
- The other player an event involves fills the counterpart slot ([json.md §3.5](../specs/json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)),
  so `IS_FOREIGN` answers for `PREDICATE_MET_AT_PEACE` unchanged, and `HAS_MET`,
  `IS_AT_WAR` and `SHARES_BORDER` read the same slot.

## Event dispositions
- Not ported, each needing a construct of its own; whoever wants one authors it afresh: Silver Rain, Pirates of
  the Neutral Zones (a navy's summed sea strength against a difficulty-scaled threshold), Blessed Sea (it
  counts the map's landmasses and the player's), Greed (a time limit, a war-capability test and a unit picked by
  the resource it uses) and Corporate Expansion (a count relative to the quest's start).
- Hostile Takeover and Great Depression are not ported: the corporation events wait on the corporation rework.
- Interstate is not ported: its effect, a team-wide cut to one route's movement cost, is a construct nothing else
  uses.
- Unlimited Power is not ported: it hands a city power with no power source, going around the power mechanic,
  and a flat "powered" with no amount has nothing to become once power is a capacity a city draws against
  ([json §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md)); its second choice promises power to every city on the continent, delivers none in legacy, and prices it per
  city without saying whether once or per turn.
- `NATIVEGOOD_1` … `NATIVEGOOD_4` are not ported: every one's check returns false before reading anything, so they
  have never fired.
- Not ported, each asking what nothing measures: Marathon (a war begun this turn, with the enemy's units on your
  land), Whale of a Thing (the share of your cities that are coastal) and Immigrants (a city's culture per turn).
- Blarney Visit is a trigger on `BUILDING_BLARNEY_CASTLE`, not an event: a 2% per-turn chance replaces legacy's
  "weight 100 on every 50th turn".
- Holy Mountain is not ported until the language can show the player the revealed plot after the event fires:
  legacy only pans the camera to an unexplored plot, so the player never learns which plot the holy mountain is.
- A legacy "the map is at least X% water" gate is not ported: a quest whose goal needs ships cannot be met without
  coast (Harbormaster, Overwhelm, Warships).
- A random tech handed out is the great person's discovery, `"discover": { "base": …, "multiplier": … }` as a great
  person authors it: research into a tech the engine picks as `getDiscoveryTech` does, and the data names none
  (Classic Literature, with the great scientist's numbers).
- "This player can train `UNIT_X`" is `{ "CAN_TRAIN": "UNIT_X" }`
  ([json §3.5](../specs/json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md)), so the mercenary
  events fire while the player can train their counter unit.
- Civil War (`applyCivilWar`) belongs to the revolutions work, not this port
  ([revolutions-port.md](revolutions-port.md)).
- New World Cities (`triggerNewWorldCities`) is not ported.
- Baby Boom fires at peace with everyone (`"!IS_AT_WAR"`). Legacy also required a war to have ended the turn
  before; nothing measures how long ago a war ended, so that part is not ported.
- Nothing measures how long a war has lasted, how it is going for each side, or how many landmasses the map has,
  so those parts of a legacy check are not ported: Great Mediator, Carnation Revolution, the Generals' Putsch and
  War Taxes fire while at war with the counterpart, Heroic Gesture likewise, and Solo Flight on Flight alone. A
  legacy "not in network multiplayer" check is not ported: the counterpart's answer is a fired event the engine
  applies, so it does not desync.
- A legacy trigger that checks the player can adopt the civic a choice switches to is that choice's own
  landability (Carnation Revolution, the Generals' Putsch, Less Dictator, Compulsory Democracy); the revolution
  cooldown it also checks is `revolutionCooldown` ([state.md](../specs/state.md)), which is not wired, so it is
  not ported.
- Hurricane and Monsoon offer both their choices, as Cyclone does: legacy offered the population loss only when
  no building could be destroyed.
- Carnation Revolution's switch to Republic and Planned, and its two turns of anarchy, apply whether the
  counterpart is human or AI; legacy applied them only against an AI.
- Farm Bandits pops on a plot with a farm and a road in a city's vicinity: its food loss is that city's, and its paralysis lands
  on a unit in that city.
- Wedding Feud's other-player side is three fired events, run with the roles swapped: each pays the counterpart
  its gold, two are messages, and the third offers the choice to declare war, which the AI values like any choice.
- The seven triggers that carry no event (`FOREST_NEW_2`, `MOTHER_LODE`, `WASHED_OUT`, `SANDSTORM`, `BLIZZARD`,
  `BONUS_TAX`, `TORNADO`) are not ported: they can never fire and do nothing.
- The per-game switch (`iPercentGamesActive`, `CvGame::isEventActive`: an event active in only X% of games) is not
  ported; every event is in the game unless it is authored `disabled`.
- The mercenary and pirate spawns are `spawns` addressed to the barbarian empire, the plural empire target
  filtered to `CIVILIZATION_NPC_BARBARIAN` ([json §3.4](../specs/json/03-the-shared-vocabulary/04-conditions-all-any-noneof.md));
  the unit is the `UNIT_` type the legacy Python names, fixed per event (the trigger's prerequisites keep it to its
  era); how many is the spawn's `count` and the unit AI its optional `unitAI`
  ([json §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md)), both as the legacy Python sets
  them; the custom name it gave the unit is not ported. They land on the plot
  in context: the engine picks it, the event's condition
  only describes it, and the spawn searches for no plot of its own
  ([the data never targets](../specs/triggers.md#choices-fires-and-quests)). A land spawn's plot is described by
  `{ "BORDERS": "self" }` alone; the legacy test that its landmass holds one of the player's cities is not ported.
  The legacy test that a sea spawn's plot holds no units is the engine's placement
  ([json §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md)), never a condition.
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
- Two trigger `canDo` predicates change game state: `canTriggerDustbowlCont`, `canTriggerHolyMountainRevealed`.
- A human's pick travels as a global `EventTypes` that `applyEvent` never checks against the trigger's options.
- `EVENTTRIGGER_EXPERIENCED_CAPTAIN`, `EVENTTRIGGER_PAPYRUS` and `EVENTTRIGGER_TEA` are each defined twice; the
  loader merges the second into the first, so each runs as one trigger mixing two (`TEA` recurs at weight 1 yet
  keeps the first entry's Commercial Port requirement and `canTriggerTea`). Authored afresh, each is two events.
