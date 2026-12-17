# Group consolidation

Building groups and unitcombats are the two group kinds ([json §4.4](../../specs/json/04-availability.md#44-allowed--caps),
[tags.md](../../specs/tags.md)). The set grew piecemeal, and is consolidated as one pass.

- Fold overlapping groups into one where the member sets mean the same thing: the 10 unitcombats and 2 building
  groups authored for the random events (`UNITCOMBAT_AXEMEN`, `_BASIC_HUNTERS`, `_CROSSBOWMEN`, `_EARLY_WARSHIPS`,
  `_FIELD_CANNONS`, `_GUNPOWDER_ARTILLERY`, `_HEAVY_MELEE_INFANTRY`, `_MODERN_WARSHIPS`, `_MUSKETEERS`, `_PIKEMEN`,
  `BUILDINGGROUP_HOUSES_OF_WORSHIP`, `_MILLS`) against the existing weapon/type unitcombats and the
  `CATHEDRAL`/`PANTHEON` building groups.
  The nearest usable existing group for each, all broader than the event's set: `HUNTER`; `WOODEN_SHIPS` (no
  Ironclad) / `NAVAL_COMBATANT`; `SIEGE_GUNPOWDER` (also bombards, mortars, machine guns) for both cannon groups;
  `ARMOR_HEAVY` (excludes the medium-armour heavy swordsman); `NAVAL_COMBATANT`; `GUN`; `CATHEDRAL` ∪ `PANTHEON`
  (one count cannot span two groups); none for the axemen, crossbowmen, pikemen and mills. Folding one in widens
  who triggers its event.
- The pass covers every unitcombat, not only these: the set is large and grew without a plan. The
  `UNITCOMBAT_WEAPON_*` classes are equipment-mod relics that are never used
  ([engine.md](../../reference/engine.md)) and leave in this pass; the 4 new groups that borrow a `WEAPON_*` text
  key for their label (axemen, crossbowmen, pikemen, field cannons) get their own.
- Give every group that keeps its place a name of its own: those 12, and `BUILDINGGROUP_ALTERNATIVE_POWER` and
  `BUILDINGGROUP_SHRINE`, borrow an existing text key, so the pedia shows duplicate or wrong labels on their members.
- Fold the other groupings the data still spells separately — `pediaCategory`, `specialBuildingType`-era kinds, the
  role and domain tags authored twice — into groups where they are a set of types.
