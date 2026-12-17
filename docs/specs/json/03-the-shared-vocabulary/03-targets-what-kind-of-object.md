# 3.3 Targets — *what kind of object* receives a deposit (always PLURAL)

> Part of the **[03-the-shared-vocabulary](../03-the-shared-vocabulary.md)** spec.

The differentiator between scope and target is **grammatical number.** A scope is singular (`empire`, `city`,
`plot`). A **target** is plural — `plots` · `units` · `cities` · `areas` · `empires` — and means **all objects of
that kind in the scope**, filtered by an optional predicate. So `empire` (singular) is unmistakably the *reach*
and `plots`/`units` (plural) the *receivers*, even when a root is shared. A deposit with **no** plural target
lands on the scope object itself (the city — the common case). Full deposit syntax: §6.

> **Ranked subset — `orderedBy` / `orderedByDescending` + `max:`.** A plural target may be
> narrowed to the **top-N (or bottom-N) by a metric** via an ordering qualifier plus the existing `max:` count:
> `cities.{ max: 5, orderedByDescending: CITY_SIZE }` = the **5 largest cities** (by population). `orderedBy` =
> ascending, `orderedByDescending` = descending (the standardized LINQ-style spelling); `max: N` caps the selection
> to N after ordering. This is a pure **extension** of `max:` (which both `grants` and conditions already use) — a
> bare `max:` with no ordering stays a plain count threshold, so nothing existing changes. Usable in **grants,
> conditions, and modifier targets**. **Metrics** are an extensible registry: `CITY_SIZE` (population) and
> `DISTANCE` (plot distance from the scope object in context, so `cities.{ max: 4, orderedBy: DISTANCE }` is the 4
> cities nearest the event's city, the city standing on the origin never among them). `N` is a literal (`max: 5`) or a world **token** when it tracks an engine constant — the *largest-cities* case is
> `max: "TARGET_NUM_CITIES"` (the world-size target city count; engine `getLargestCityHappiness` =
> `findPopulationRank() ≤ TargetNumCities`, i.e. the empire's largest *cities*, plural — **not** the single largest).
>
> ⚖ **ONE ORDERING, USED EVERYWHERE — the FULL SET IN, the ordered and cut set OUT.** The step takes the whole
> candidate set — the objects the plural target reaches that its entry's `enabled` admits — and returns it ordered
> by the metric and cut to N. It walks no database and knows neither what produced the set nor who consumes it,
> so a ranked target and the build list's sort are ONE implementation. A metric scores an object: a property of
> one that exists (`CITY_SIZE`) or the valuation of a candidate (what a building would give), so the registry is
> keyed by metric. Equal scores keep the set's own order, with no draw.
> ⚖ **A METRIC THE ENGINE ALREADY RANKS BY IS READ FROM THAT RANKING, NEVER COMPARED AGAIN.** `CITY_SIZE` is the
> engine's population rank within the owner's cities (`CvCity::findPopulationRank`: the larger city first, the
> lower city id first between equals), the one the largest-cities rule has always used.
> On an ACTION, `min` and `max` beside an ordering are the reach's range ([§5](../05-grants-pure-payload-on-the-considered-action-t.md):
> how many an action reaches): the engine draws N within it and takes the first N.
> ⛔ **A rank is never a predicate** — "is among the largest" is a selection, not a state
> ([superseded-ideas](../../../architecture/superseded-ideas.md) #47).
> Implementation TODO: [plans/ranked-target-selection.md](../../../plans/ranked-target-selection.md).

