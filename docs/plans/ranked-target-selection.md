# Ranked target selection — what is left

The design is [json §3.3](../specs/json/03-the-shared-vocabulary/03-targets-what-kind-of-object.md) (ranked
subset, one ordering used everywhere); this list is only what is not done. The one ordering step is
`CvRankedSelection`, and an action's plural `cities` and its `spread` reach through it.

- A ranked deposit on a civic or a trait applies to every city today (13 civics, 86 traits, most of them
  "+N happiness in the `TARGET_NUM_CITIES` largest cities"): the cascade keeps the top N current as the metric
  moves.
- `TARGET_NUM_CITIES` resolves nowhere as a token (`CvWorldInfo::getTargetNumCities` holds the number).
- The build list's sort goes through the same step.
- Whether a deposit's `min` selects the bottom N, and how ties compare with the engine's `findPopulationRank` for
  the largest-cities happiness.
