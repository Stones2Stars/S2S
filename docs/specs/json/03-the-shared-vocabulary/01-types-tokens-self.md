# 3.1 Types, tokens, `SELF`

> Part of the **[03-the-shared-vocabulary](../03-the-shared-vocabulary.md)** spec.

- **Data Types** — `INFOTYPE_NAME` ids (`BONUS_COAL`, `UNIT_AXEMAN`, `BUILDING_FORGE`). The leading **infotype**
  prefix identifies the kind and routes the reference; the full prefix glossary (`UNIT_` = unit, `TRAIT_` =
  simple trait, `TRAIT_COMPLEX_` = complex, …) is the **[naming spec](../../naming.md)**.
- **Catch-all tokens** — engine concepts that aren't data Types: `TURN`, `POPULATION`, `MILITARY`, `CITY`,
  `TEAM`, `UNIT_LEVEL`, **`EXPERIENCE`** (the unit's experience points, `{ "type": "EXPERIENCE", "scope": "unit",
  "min": 7 }`), **`RELIGION`** (the number of religions present in the city, the count the §3.7 `religion:`
  qualifier reads; "at least 3 religions" is `{ "type": "RELIGION", "scope": "city", "min": 3 }`), `AREA_SIZE`, **`ERA`** (the player's current era as a plain **counter 1…X** — the era
  sequence; eras are ordered data defined in `Assets/Data/eras/`), **the commerce slider rates** `GOLD_RATE` /
  `RESEARCH_RATE` / `CULTURE_RATE` / `ESPIONAGE_RATE` (the player's current slider percents as plain counters —
  a wellbeing deposit per-scaled on one is "happiness per 10% culture rate" / "anger per gold rate"),
  **`TREASURY`** (the gold the player has accumulated — gold itself is a yield; "at least 100 gold in the treasury"
  is `{ "type": "TREASURY", "scope": "empire", "min": 100 }`),
  **`CULTURE_PERCENTAGE`** (the city's OWN-culture percent of its plot — the city-scope culture-share driver;
  foreign share authors as the `100 −` telescoping pair, never an inverse unit),
  **`CITY_LIMIT`** (SOURCE-resolved: the depositing civic's own city limit — its base-limit config × the
  world-size scale percent; the `per.above` threshold for the over-limit unhappiness class),
  **`DISTANCE_TO_GOVERNMENT_CENTER`** (plot distance from the city to its owner's NEAREST government centre,
  0 in one — the driver of distance maintenance; served from a maintained `CityContext` store, never a
  per-read walk),
  **`TARGET_NUM_CITIES`** (the world-size's
  expected city count — `CvWorldInfo.getTargetNumCities`, e.g. 2/3/4/6/8/11/14/18 per world size; a runtime-resolved
  world constant, used as a `max:` in ranked selection §3.3), **`DEFAULT_PLAYER_COUNT`** (the world size's default
  player count — its own `defaultPlayerCount`, `CvWorldInfo.getDefaultPlayers`, 2/4/6/8/10/12/14/16; the
  world-size yardstick a goal scales with, e.g. a quest's "as many libraries as there are players on this map size"
  is `{ "type": "BUILDING_LIBRARY", "scope": "empire", "min": "DEFAULT_PLAYER_COUNT" }`), **`WORLD_SIZE_MULTIPLIER`**
  (the world size's own `worldSizeMultiplier`, 1 on Standard, 0.25 … 2 from Duel to Gigantic; the scaler for an
  amount that grows with the map — a value authors its Standard-map amount once,
  `{ "value": 3, "per": "WORLD_SIZE_MULTIPLIER" }`, and never a per-size table; an amount that runs too large on a
  big map is tuned in the world sizes' multipliers, never per event), **`WORLD_WONDER`** / **`NATIONAL_WONDER`** /
  **`TEAM_WONDER`** (the count of wonders of that category in the scope — `city` = `CvCity::getNum{World,National,Team}Wonders`;
  the existing engine terms, pedia display names TBD; used as a `per` count-scaler, e.g. a trait's free-specialist-per-
  wonder), **`NET_HAPPINESS`** / **`NET_HEALTH`** (the city's signed net level, happiness less anger and health
  less unhealth — `InfoValuation::netHappiness` / `netHealth`, [wellbeing](../../../cascade/09-wellbeing-channels.md);
  "at least 3 unhappy" is `{ "type": "NET_HAPPINESS", "scope": "city", "max": -3 }`, "content" is `min: 1`),
  **`APPLICATIONS`** (how many times the [quest](../../triggers.md#choices-fires-and-quests) carrying
  it has applied — a value that grows each time is `{ "value": -1, "per": "APPLICATIONS" }`), … (an engine-resolved,
  extensible registry).
- **`SELF`** — "this entity's own type," resolved per-entity. Used only in a `per` count-scaler ("per how many of
  me exist"). It is **not** used in `requires` — a "one of me" cap is [`allowed`](../04-availability.md#44-allowed--caps), not a
  condition.

