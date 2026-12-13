"""verify-verbs -- every action verb the data authors has ONE parse and ONE applier.

docs/specs/json/01-the-big-picture.md: a condition, a deposit and an action verb each mean the same thing wherever
they are written, so each has ONE applier and every plane calls it. docs/specs/triggers.md: one verb parse
(triggersParseActionKey, Sources/Infos/CvTriggers.cpp) and one dispatch (CvVerbs::apply, Sources/Engine/CvVerbs.cpp);
a family is a VALUE, never a verb.

Every key authored inside an action -- a trigger entry's `action`, each of its `choices`, a quest's entries, an
outcome entry -- is classified:
  verb        the one parse accepts it (`szKey == "<key>"` in triggersParseActionKey)
  family      a modifier family (the engine's INFO_FAMILY_KEYS) or a PROPERTY_ key: a value, never a verb
  structural  part of the entry shape (text, enabled, choices, the plot address, count/min/max, ...)
  UNPARSED    none of these: authored data no parse reads                                          -> FAIL

and, for the verbs:
  NOT APPLIED  the parse fills CvTriggerAction members that CvVerbs.cpp never reads (`fires` and `consumes` are
               the caller's: the trigger engine sets a fire off, the outcome spends its unit)          -> FAIL
  SECOND PARSE a verb key compared as a string in a Sources/ file outside CvTriggers.cpp that builds a
               CvTriggerAction (another file comparing the word means a section of its own)          -> FAIL

A verb key that is also a family name (`collateral`, `happiness`) is a verb: the action word wins, because the parse
reads it. Family values are reported by mechanism -- a `duration` leaf runs a timer, anything else is a deposit --
for the value mechanisms that land them.

Run from the repo root:  python Tools/verify-verbs.py [--list]
"""
import glob
import json
import os
import re
import sys
from collections import Counter, defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TRIGGERS_CPP = os.path.join(ROOT, "Sources", "Infos", "CvTriggers.cpp")
VERBS_CPP = os.path.join(ROOT, "Sources", "Engine", "CvVerbs.cpp")
KINDS_CPP = os.path.join(ROOT, "Sources", "Infos", "CvInfoKinds.cpp")

# The entry shape around the verbs (json §3.9, §5, triggers.md), never a verb itself.
STRUCTURAL = {
    "text", "announcement", "enabled", "disabled", "choices", "chance", "weight", "trigger", "action",
    "count", "min", "max", "on", "relation", "distance", "unitCombat",
    "requires", "odds", "mission", "outcomes", "python",
}
# Verbs whose applier is the caller, not CvVerbs: the trigger engine sets a fire off, an outcome spends its unit.
CALLER_APPLIED = {"fires", "consumes"}


def read(path):
    with open(path, encoding="utf-8", errors="replace") as handle:
        return handle.read().replace("\r\n", "\n")


def family_keys():
    text = read(KINDS_CPP)
    start = text.index("INFO_FAMILY_KEYS[")
    block = text[start:text.index("};", start)]
    return set(re.findall(r'^\s*"([A-Za-z]+)",', block, re.M))


def parse_branches():
    """The keys triggersParseActionKey accepts (its branches live in triggersParseVerb), each with the
    CvTriggerAction members its branch fills."""
    text = read(TRIGGERS_CPP)
    start = re.search(r"static bool triggersParseVerb\([^;{]*\)\s*\{", text).start()   # the definition, not a declaration
    body = text[start:text.index("\n}\n", start)]
    branches = {}
    matches = list(re.finditer(r'szKey == "([A-Za-z_]+)"', body))
    for index, match in enumerate(matches):
        end = matches[index + 1].start() if index + 1 < len(matches) else len(body)
        branch = body[match.end():end]
        members = set(re.findall(r"pAction->(\w+)", branch))
        # a helper the branch hands pAction to fills members too (triggersParsePromotion)
        for helper in set(re.findall(r"(\w+)\(pAction\b", branch)):
            definition = re.search(r"\b%s\([^;{]*\)\s*\{" % re.escape(helper), text)
            if definition:
                helper_body = text[definition.start():text.index("\n}\n", definition.start())]
                members.update(re.findall(r"pAction->(\w+)", helper_body))
        branches.setdefault(match.group(1), set()).update(members)
    return branches


PARSED_VERBS = set()   # filled in main(): a key the one parse reads is a verb, so it is not counted as a value


def walk_action(action, source, keys, family_values, families):
    if not isinstance(action, dict):
        return
    for key, value in action.items():
        if key == "choices" and isinstance(value, list):
            for choice in value:
                walk_action(choice, source, keys, family_values, families)
        if key == "quest" and isinstance(value, dict):
            for part in ("triggers",):
                for entry in value.get(part, []) or []:
                    if isinstance(entry, dict):
                        walk_action(entry.get("action"), source, keys, family_values, families)
            for part in ("success", "fail"):
                if isinstance(value.get(part), dict):
                    walk_action(value[part].get("action"), source, keys, family_values, families)
        keys[key] += 1
        keys_sources[key].add(source)
        if (key in families or key.startswith("PROPERTY_")) and key not in PARSED_VERBS:
            family_values["duration" if '"duration"' in json.dumps(value) else "deposit"][key] += 1


def walk_outcomes(node, source, keys, family_values, families):
    if isinstance(node, list):
        for item in node:
            walk_outcomes(item, source, keys, family_values, families)
    elif isinstance(node, dict):
        walk_action(node, source, keys, family_values, families)
        if "outcomes" in node:
            walk_outcomes(node["outcomes"], source, keys, family_values, families)


keys_sources = defaultdict(set)


def main():
    list_all = "--list" in sys.argv
    families = family_keys()
    branches = parse_branches()
    PARSED_VERBS.update(set(branches) - STRUCTURAL)
    keys = Counter()
    family_values = defaultdict(Counter)
    for path in glob.glob(os.path.join(ROOT, "Assets", "Data", "**", "*.json"), recursive=True):
        try:
            data = json.loads(read(path))
        except ValueError:
            continue
        source = os.path.relpath(path, ROOT).replace("\\", "/")
        for entity in (data if isinstance(data, list) else [data]):
            if not isinstance(entity, dict):
                continue
            for entry in entity.get("triggers", []) or []:
                if isinstance(entry, dict):
                    walk_action(entry.get("action"), source, keys, family_values, families)
            outcomes = entity.get("outcomes")
            if isinstance(outcomes, dict):
                for entries in outcomes.values():
                    walk_outcomes(entries, source, keys, family_values, families)

    verbs_cpp = read(VERBS_CPP)
    failures = 0
    print("verify-verbs: %d authored action keys, %d parsed verbs" % (len(keys), len(branches)))

    unparsed = [k for k in keys if k not in branches and k not in families and not k.startswith("PROPERTY_")
                and k not in STRUCTURAL]
    for key in sorted(unparsed, key=lambda k: -keys[k]):
        failures += 1
        print("  UNPARSED     %-18s x%-4d e.g. %s" % (key, keys[key], sorted(keys_sources[key])[0]))

    for key, members in sorted(branches.items()):
        if key in STRUCTURAL or key in CALLER_APPLIED:
            continue
        unread = sorted(m for m in members if not re.search(r"action\.%s\b" % m, verbs_cpp))
        if members and len(unread) == len(members):
            failures += 1
            print("  NOT APPLIED  %-18s x%-4d its members (%s) are never read by CvVerbs.cpp"
                  % (key, keys.get(key, 0), ", ".join(unread)))

    verb_keys = set(branches) - STRUCTURAL
    for path in glob.glob(os.path.join(ROOT, "Sources", "**", "*.cpp"), recursive=True):
        if os.path.samefile(path, TRIGGERS_CPP):
            continue
        text = read(path)
        # a second parse of a verb builds a CvTriggerAction; a file that never names one compares the same word for a
        # section of its own (`requires.spread`), never the verb
        if "CvTriggerAction" not in text:
            continue
        for key in verb_keys:
            if re.search(r'==\s*"%s"' % re.escape(key), text):
                failures += 1
                print("  SECOND PARSE %-18s compared in %s" % (key, os.path.relpath(path, ROOT)))

    for mechanism in ("deposit", "duration"):
        counted = family_values[mechanism]
        if counted:
            print("  family values, %-8s: %d (%s)" % (mechanism, sum(counted.values()),
                  ", ".join("%s=%d" % kv for kv in counted.most_common())))
    if list_all:
        for key, count in keys.most_common():
            kind = ("verb" if key in branches and key not in STRUCTURAL else
                    "family" if key in families or key.startswith("PROPERTY_") else
                    "structural" if key in STRUCTURAL else "UNPARSED")
            print("    %-24s %-10s x%d" % (key, kind, count))

    if failures:
        print("verify-verbs: %d failure(s)" % failures)
        return 1
    print("verify-verbs: clean -- every authored verb has its one parse and its applier.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
