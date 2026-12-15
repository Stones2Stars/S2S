# Player statuses — what is left

The design is [state.md](../specs/state.md): the PLAYER scope carries statuses with the same store, accessor and
per-turn tick as the unit and city scopes, and this list is only what is not built.

- A status store on `CvPlayer` in the city's shape (`getStatus` / `hasStatus` / `setStatus` / `changeStatus` /
  `doStatusTurn`): serialized, its 0-crossing announced as a player status fact, a loaded status landing through
  `setStatus`.
- `PlayerStatus` names the four members state.md lists — `goldenAge`, `anarchy`, `revolutionCooldown`,
  `conversionCooldown` — each with its authored name beside it, as `CityStatus` does.
- Re-home `m_iGoldenAgeTurns`, `m_iAnarchyTurns`, `m_iRevolutionTimer` and `m_iConversionTimer` onto the store and
  name each old tag in `Assets/savemigration.txt` ([save.md §3](../specs/save.md)); an existing save's in-flight
  golden age, anarchy and cooldowns are lost at load ([state.md](../specs/state.md), the store is serialized).
  Audit each changer's whole body first ([save.md §6](../specs/save.md)): a golden age starting ends anarchy, and
  both announce `SEVT_EMPIRE_GOLDEN_AGE_*` / `SEVT_EMPIRE_ANARCHY_*`.
- Each city takes golden age and anarchy as a city status off those empire facts.
- The empire-side effects read the player status: the anarchy countdown in place of the research line, and each
  cooldown barring its own action.
