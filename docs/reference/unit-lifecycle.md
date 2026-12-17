# Unit lifecycle — birth, the death sequence, and why deletion is delayed

> How a `CvUnit` comes into existence, how it stops existing, and the constraints the death path is built
> around. Engine behaviour as it is today. The death fact's place on the spine is
> [spine.md](../spine.md); this page is the mechanism the fact comes from.

## The object

A unit is an entry in its owner's `FFreeListTrashArray` (`CvPlayer::m_units`), reached by id
(`CvPlayer::getUnit`) and iterated by `CvPlayer::units()`. Its map position is **not a pointer** — it is the
`m_iX` / `m_iY` pair, and `CvUnit::plot()` resolves them through `CvMap::plotSorenINLINE` on every call.

⛔ **`plot()` reports NULL for exactly one coordinate pair: `INVALID_PLOT_COORD`.** Any other out-of-range
coordinate (a stored `-1`) resolves to a WRONG plot rather than to NULL. A check for "is this unit on the map"
must therefore test the coordinate range too, never `plot() != NULL` alone.

Two independent lists hold a unit besides the owner's array — the **plot's** unit list and the **selection
group's** unit list. Leaving the map (`setXY`) removes it from the first; leaving the group (`joinGroup(NULL)`)
removes it from the second. Neither removes it from the owner's array; only `CvPlayer::deleteUnit` does, and
that is what frees the object.

## Birth

`CvPlayer::initUnit` → `CvUnit::init`, which emits `SEVT_UNIT_CREATED`. A LOADED unit never runs `init`, so
`CvUnit::read` emits the same fact from inside the save read (the reseed, [the load reseed](../spine/05-the-load-reseed.md#5-the-load-reseed)).

The unit's worth toward its owner's power and assets starts counting at the end of `init`, and for a loaded unit
at the end of `CvUnitAI::read`; it stops on the first line of `die`, beside the death fact
(`CvUnit::setWorthValues`, [the named fact families](../spine/03-the-domain-emit-surface-every-fact/02-the-named-fact-families.md)).
The scratch unit never counts.

### The unique name — drawn once, and the unit keeps the KEY

A unit whose info authors `identity.uniqueNames` (the great-person types) draws one entry at birth, while
fewer units of that type have been created than there are names. `init` takes one synchronized draw for an
offset, walks the list from there, and takes the first name no great person in this game already carries.

The unit stores **both halves**: the resolved text in `m_szName`, which is what it is called, and the TXT key
it came from in `m_szUniqueNameKey`, which is who it is. Both are serialized, because the pick is a draw and
cannot be re-derived.

- **The key is identity, not the display name.** A rename (`setName`) leaves it alone.
- **It rides with the name through every transformation.** Where a successor takes a predecessor's name
  (`convert` for upgrade, gift, trade and assimilation; merge and split and their `CvMessageData` net
  twins — the transformation set of [triggers.md](../specs/triggers.md)), it takes the key in the same call,
  `CvUnit::copyNameFrom`. ⛔ A site that copies a name unit-to-unit with a bare `setName` drops the key.
- **Python reads the key off the unit**: `CyUnit.getUniqueNameKey()`, empty when the unit was given none.
  Portrait art and pedia text are keyed off it (`ART_DEF_<suffix>`, `TXT_KEY_<suffix>_PEDIA`).
  ⛔ Never recover it by matching the unit's name text against the info's list: that breaks on a rename and
  on a save loaded in another language.
- ⚠ `CvUnit::getNameKey` is NOT this read. It returns the current name TEXT once one is set, and the info's
  text key otherwise; it exists to be passed as a `getText` argument.
- A unit born before the key was stored answers empty.

## The death sequence — one job per operation

Five operations in `CvUnit`, each with exactly one job. **The names are load-bearing: only `die()` kills.**

| operation | its ONE job |
|---|---|
| **`kill(bDelay, ePlayer, bMessaged)`** | the dispatcher every caller uses; owns the recursion brake and nothing else |
| **`killUnconditional(...)`** | the same, minus the brake — what the delayed-death pass calls to reap an already-scheduled death |
| **`scheduleDeath(...)`** | every effect of the KILLING BLOW, before the outcome is known. Never kills |
| **`resolveScheduledDeath()`** | the reaper: asks the survival question once, dispatches to exactly one outcome |
| **`evacuateToCapital(city)`** / **`surviveLastStand()`** | the two NON-death outcomes — a relocate + damage set, and a damage set |
| **`die()`** | the ONE terminal: announce, detach, decrement, delete |

`die()` carries **no early return and no conditional deletion**. `emitUnitKilled` is its first line and
`CvPlayer::deleteUnit` its last, so `SEVT_UNIT_KILLED` is true **by construction** rather than by being placed
past a run of survival branches. The `if (plot != NULL)` guards inside it govern what the unit is DETACHED
FROM, never whether it dies.

⛔ **A new outcome that leaves a unit alive is a branch in `resolveScheduledDeath`, never an early return in
`die()`.** That is the whole point of the split: a function named for killing only ever kills.

### `canDefend` — the predicate that decides whether a plot is HELD at all

A unit defends a plot when it has combat strength of its own and is not riding in a transport
(`CvUnit::canDefend` — `canFight()` is `m_iBaseCombat100 > 0`). ⛔ **It is not a combat-strength lookup with a
convenient name: it is the question "is anything here holding this plot", and two mechanics resolve entirely
through it.**

- **Capture instead of combat.** `CvUnit::setXY` walks the plot it is entering and, for each enemy unit that
  cannot defend, takes it (`setCapturingPlayer` → `kill`) rather than fighting it. That is the whole of how a
  worker or a settler changes hands.
  ⚖ **A unit that CAN defend is captured by a KILL OUTCOME — the same mechanism that subdues an animal.**
  The captive is authored on the loser's species class (`UNITCOMBAT_SPECIES_HUMAN` →
  `OUTCOME_CAPTURE_MILITARY`, `UNITCOMBAT_SPECIES_NEANDERTHAL` → `OUTCOME_CAPTURE_NEANDERTHAL`), and its
  chance is the `captureContest` contest ([mission-outcome-system.md](mission-outcome-system.md)). ⛔ There is
  no captive rule in Python and none hand-written in the DLL: a new kind of captive is a new authored outcome.
- **Walking into an undefended city.** `CvCity::isDirectAttackable` lets a city be entered past its minimum
  defense floor exactly when `getNumDefenders(getOwner())` is zero, so an empty city is taken whatever its
  defenses have recovered to. That count is `PUF_canDefend`.

⚠ **So a permissive answer here does not merely mis-rank something — it switches both mechanics off**: every
non-combat unit becomes a garrison, defenceless units stop being capturable, and a city holding one worker
cannot be entered or attacked until its defenses are bombarded to nothing. The AI reads it the same way
(`!getGroup()->canDefend()` is how an unescorted worker decides to retreat), so a unit that wrongly "defends"
also stops asking for an escort.

### What `scheduleDeath` runs — and for units that survive

`scheduleDeath` runs before the outcome is decided, so its effects land on units that go on to live:
deselection, the worker plot-claim release, the cargo's fate (each cargo unit rolls to escape to an adjacent
plot or drowns — a recursive kill), `CvEventReporter::unitKilled` to Python, the global "a leader was killed"
broadcast, and clearing the worker's city assignment. **This is deliberate: they are consequences of the
killing BLOW, not of the death.**

### The two survival outcomes

Both are asked only of a unit still on the map, and both are nested under the owner's **capital city** — the
evacuation needs it as a destination, and the survivor roll shares that nesting, so a player without a capital
has neither available.

- **`evacuateToCapital`** — `isCanRespawn()` and the unit is not already at the capital: teleport there, set
  damage to 90%, spend an `oneUpCount`.
- **`surviveLastStand`** — `isSurvivor()`: leave the unit one hit from death and clear the survivor flag (it
  applies to THIS combat only; the unit can be attacked again the same turn).

Neither emits a death fact — nothing died. Both clear the death schedule.

## Delayed death — the schedule, and why DELETION is the point

`m_bDeathDelay` is a **serialized** boolean meaning *"this unit's death is decided but not yet performed."*
`isDelayedDeath()` returns it, and `isDead()` is `isDelayedDeath() || getDamage() >= getMaxHP()` — so a
scheduled unit reads as dead everywhere while still being a live object.

⛔ **`isDead()` is `DllExport`: the closed Firaxis `.exe` calls it.** Its semantics, and the member's name and
type, are fixed.

**Delayed DELETION is the real constraint.** Combat resolution holds raw `CvUnit*` pointers across the whole
exchange (attacker, defender, the animation/entity layer), so a unit that dies mid-combat must not be freed
until the exchange is over. `kill(true, …)` therefore performs the pre-death bookkeeping, sets the schedule,
and returns with the object intact. The reaper runs later:

- `CvSelectionGroup::doDelayedDeath` walks its units and calls `CvUnit::doDelayedDeath` on each whose death is
  scheduled; that calls `killUnconditional(false, …)` **only when `!isInBattle()`**. A unit still in battle is
  simply skipped and reaped on a later pass.
- The group-level pass runs from `CvPlayer::doTurn` and from the group's own mission/activity choke points.

**Consequence for callers:** ~8 call sites dereference a unit after `kill` returns, and are correct only
because they pass `bDelay = true`. Two shapes: an explicit follow-up read
(`CvPlayer.cpp` golden-age `pBestUnit->plot()` / `->getGroup()` after the kill; `CvMap::moveUnitToMap`'s
`TravelingUnit` record), and **iterator validity** — `CvPlot.cpp`'s nuke and terrain-change loops call
`kill(true)` from inside `foreach_(… units())`, and the unit staying in the plot's list is what keeps the
iterator valid.

### The recursion brake

Both survival outcomes call `setDamage` while the death is still scheduled. `setDamage` ends with
`if (isDead()) kill(true, …)`, and `isDelayedDeath()` alone makes `isDead()` true — so that is an immediate
re-entry. **`CvUnit::kill`'s `if (bDelay && m_bDeathDelay) return;` is what absorbs it.** It is load-bearing,
not defensive. `killUnconditional` deliberately skips it: reaping a death that is already on the books is
exactly what it is for.

## The OFF-MAP unit

A unit whose `plot()` is NULL is a real state, not only a save defect:

- **The death path's own window.** In `die()`, `setXY(INVALID_PLOT_COORD, …)` severs the plot link and
  `CvPlayer::deleteUnit` runs several statements later. In between, the unit is **live but off-map** — off the
  plot's unit list, `plot()` NULL, yet still yielded by `CvPlayer::units()`. The capture block inside that
  window calls Python (`unitCaptured`) and can run a nested kill, so re-entry is reachable, not theoretical.
- **Python.** Every Python kill passes `bDelay = False`, and several iterate `player.units()` rather than a
  plot's units (`CvEventManager.onBuildingBuilt`'s nanite defuser, `CvRandomEventInterface.doNuclearProtest1`,
  the WorldBuilder delete-by-id screens) — so they can reach an off-map unit directly.
- **`m_pTempUnit`**, the per-player pathing anchor, is permanently off-map. It is EXCLUDED from
  `CvPlayer::units()` iteration and from every death sweep; it is not a unit in the game.
- **Saves** occasionally contain units with no plot or with out-of-range coordinates.

**An off-map death is a real outcome, not a skipped one.** `scheduleDeath` never defers it — the delayed-death
pass reaps through the selection groups standing on the map, so a deferral it cannot see would strand the unit
alive forever — and `die()` deletes the unit whether or not it held a plot. **One mechanism removes a unit,
and it is `die()`.** `CvPlayer::read`'s save repair therefore forces the invalid coordinates (so the unit is
genuinely off-map rather than pointing at a wrong plot) and calls `kill`; it does not delete anything itself.

## ⚠ Re-entrancy — the single-threaded "race"

The death path re-enters itself by several routes, on ONE call stack, against a half-updated object. Known
routes, all live:

- `setDamage` → `kill(true)` (braked, see above).
- `scheduleDeath`'s cargo loop → `unitX->kill(bDelay, …)` — a nested full death sequence per cargo unit.
- `die()`'s capture block → `pkCapturedUnit->kill(false, …)` and the Python `unitCaptured` handler.

⛔ **The cargo loop walks a MANIFEST taken before it starts, never the live plot list — and the reason is that
resolving a cargo unit's fate mutates that list by TWO independent routes.** An **escaping** unit leaves the
plot through `setXY`, and a **drowning** one is deleted outright whenever `bDelay` is false (every Python kill,
`doDelayedDeath`'s reap, the flanking kill). ⚠ So the escape route mutates the container *whatever* `bDelay`
says: forcing the recursive kill to delay would not have made the live walk safe.

⚑ **The manifest holds IDENTITIES (`IDInfo`), not pointers, and that is the half a snapshot alone does not
buy.** `units_safe()` copies raw `CvUnit*` (`copy_iterator`), which survives container mutation but not
DELETION — and a nested cargo cascade (a transport carrying a transport) frees units that are themselves on
this plot, so a pointer snapshot can be left holding freed memory that the loop's own transport guard then
dereferences. Each entry is re-resolved through `getUnit(IDInfo)` instead, so a unit that died meanwhile
resolves to NULL and is skipped — which is correct, it is already dead.

⚖ The set walked is therefore the cargo manifest **at the moment of the killing blow**, which is the thing
being resolved; the draws are unchanged, in the same order, over the same units.

## Displacement — a unit pushed off a plot it can no longer hold

`CvUnit::jumpToNearestValidPlot` moves a unit to the nearest plot it may stand on, whenever its own plot stops
being one: the plot becomes impassable (a new volcano), or a created unit surfaces where it may not stay.
⚠ **The bump code carries many defects, and it is the most common way two warring stacks end up on one plot.**
Such a pair coexists until one moves off, which is accepted
([json §8](../specs/json/09-classification-unit-skillstagsstate-building-a.md), `spawns`); the misplacement
itself is the bump code's defect, not a rule.

## See also
- [spine.md](../spine.md) — `SEVT_UNIT_KILLED` / `SEVT_UNIT_DEATH_SCHEDULE_ADDED / _REMOVED` and the reseed.
- [engine.md](engine.md) — the save-load and pointer-lifetime constraints the toolchain imposes.
