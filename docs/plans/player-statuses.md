# Player statuses — what is left

The design is [state.md](../specs/state.md): the PLAYER scope carries statuses with the same store, accessor and
per-turn tick as the unit and city scopes, and this list is only what is not built.

- Each city takes golden age and anarchy as a city status off `SEVT_EMPIRE_STATUS_ADDED / _REMOVED` carrying
  `PLAYERSTATUS_GOLDEN_AGE` / `PLAYERSTATUS_ANARCHY`, and its consumers (`CvCity::isDisorder`, the golden-age plot
  and city reads) ask the city's own status.
