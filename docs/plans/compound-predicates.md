# Compound predicates — what is left

A predicate that says two things is composed from predicates that each say one
([json §3.5](../specs/json/03-the-shared-vocabulary/05-predicates-a-systems-runtime-state.md): a relation that is two
facts is composed, never one predicate). This list is the compound predicates still in the engine and the data.

- **`IS_STATE_RELIGION_HOLY_CITY`** goes. Its 10 uses are the complex traits' "holy city of a non-state religion"
  deposits (`trait_complex_aloof*`, `_anti_clerical*`, `_fanatical*`, `_pious2`), which become
  `all: [{ "IS_HOLY_CITY": "religion" }, "!IS_STATE_RELIGION"]`. In order, because the traits are live:
  1. The modifier plane binds the religion slot for each of a city's holy religions when a deposit's condition asks
     a source-slot religion predicate, as the counted-religion walk binds it; without that, the composed form never
     applies on a deposit.
  2. The condition parser and evaluator take `{ "IS_HOLY_CITY": "religion" }`.
  3. The 10 trait deposits are rewritten to the composed form.
  4. The predicate is deleted: parser, evaluator, enabler (`CvEnablerKernel`), the gated-deposit index
     (`CvModifierConsumer`), the holy-city flip on the spine, and its help text (`CvEntryText`).
- **`STATE_RELIGION_IN_CITY`** ("the state religion is present here") is the next: the religion is present
  (`HAS_RELIGION` on the religion in context) and it is the state religion (`IS_STATE_RELIGION`). Audit its uses the
  same way before changing it.
