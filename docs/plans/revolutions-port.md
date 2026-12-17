# Revolutions port — what is left on the trigger plane

Revolutions follow the event port ([event-port.md](event-port.md)) and land on the same plane
([triggers.md](../specs/triggers.md#choices-fires-and-quests)). This list holds only the trigger-related items
found so far; the revolution Python itself is uncensused
([python-read-map.md §3.1](../reference/python-read-map.md#31-revolution)).

- `newCivilization` ([triggers.md](../specs/triggers.md#a-new-civilization--newcivilization)): generalize
  `CvPlayer::splitEmpire` to take cities instead of an area, with the `civilization` kind and the `stance`; the
  colony split becomes a caller of it. The engine's `setParent` / `getParent` are renamed to the data's word
  (`setStance(target)` / `getStance(target)`) in the same change.
- Author Civil War (`applyCivilWar` in `CvRandomEventInterface.py`) and barbarians becoming a civilization
  (`Revolution/Gameready/BarbarianCiv.py`, `GAMEOPTION_BARBARIAN_CIV`) as triggers on `newCivilization`, and delete
  both Python paths.
- Civil War has never created a civilization: its free-slot loop returns at the first living slot, and its
  `GAME.addPlayer` call passes three arguments to a four-argument binding. Porting it switches on a mechanic that
  has never run.
- Author a revolution's demands as `choices` on its triggers; a revolution is not an event, so it stands outside
  the one-random-event pick, and a demand on another player is a trigger that player's target carries
  ([triggers.md](../specs/triggers.md#choices-fires-and-quests)).
- A standing revolutionary goal that resolves later is a `quest` (`success` / `fail`).
- The duration-bound effects built for events (revolt turns, anarchy, hurry anger) are the same vocabulary here.
- `grants.revolution` is an existing pulse channel; check it covers what the revolution Python changes directly.
- Census the revolution Python the same way as the events: hooks by kind, state writes, `isHuman()` branches,
  anything that runs on one machine only.
