#!/usr/bin/env python
"""Verify the building-group data under Assets/Data.

Invariants:

  A. REGISTRY: Assets/Data/buildinggroups/ exists and every entity's "type" starts BUILDINGGROUP_.
  B. NO LEFTOVERS: no data file contains SPECIALBUILDING_, specialBuildingType or specialBuildings, and
     Assets/Data/specialbuildings/ does not exist. Text keys (TXT_KEY_SPECIALBUILDING_*) are exempt.
  C. BUILDING MEMBERSHIP: every entry of a building's "groups" is a string naming an existing BUILDINGGROUP_ id
     (a UNITCOMBAT_ or unknown id is a violation), with no duplicates. A building without "groups" is fine.
  D. REFERENCES: every key or entry under buildingGroups / buildingGroupsWaived (enables, civics,
     buildRate.empire.buildingGroups) names an existing group.
  E. FLAGS: the five group_* entities carry allowed.empire == 1 and the five valid:false entities carry
     identity.valid == false.
  F. UNIT CLASSES: a unit's combatClass / combatClasses entries are UNITCOMBAT_ ids.

Exit 1 on any violation, one line each.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, 'Assets', 'Data')
GROUPS_DIR = os.path.join(DATA, 'buildinggroups')

ALLOWED_EMPIRE_ONE = [
    'BUILDINGGROUP_GROUP_DELUXE_WINERIES',
    'BUILDINGGROUP_GROUP_ELITE_MILITARY_ACADEMIES',
    'BUILDINGGROUP_GROUP_ELITE_UNIVERSITIES',
    'BUILDINGGROUP_GROUP_LEGENDARY_LANDSCAPES',
    'BUILDINGGROUP_GROUP_PREHISTORIC_CAVES',
]
VALID_FALSE = [
    'BUILDINGGROUP_CLONING_LABORATORY',
    'BUILDINGGROUP_DEEP_SPACE_RESEARCH_INSTITUTE',
    'BUILDINGGROUP_D_T_FUSION_POWER_PLANT',
    'BUILDINGGROUP_SPACE_LABORATORY',
    'BUILDINGGROUP_WORLD_BANK',
]

LEFTOVER = re.compile(r'(?<!TXT_KEY_)SPECIALBUILDING_|specialBuildingType|specialBuildings')

violations = []


def rel(path):
    return os.path.relpath(path, ROOT).replace(os.sep, '/')


def fail(path, message):
    violations.append('%s: %s' % (rel(path), message))


def load(path):
    try:
        with open(path, encoding='utf-8') as handle:
            return json.load(handle)
    except (ValueError, OSError) as error:
        fail(path, 'unreadable JSON (%s)' % error)
        return None


def json_files(top):
    for folder, _dirs, names in os.walk(top):
        for name in sorted(names):
            if name.endswith('.json'):
                yield os.path.join(folder, name)


def group_references(node, path):
    """Yield every group id named under a buildingGroups / buildingGroupsWaived key, at any depth."""
    if isinstance(node, dict):
        for key, value in node.items():
            if key in ('buildingGroups', 'buildingGroupsWaived'):
                if isinstance(value, dict):
                    for name in value:
                        yield key, name
                elif isinstance(value, list):
                    for name in value:
                        yield key, name
            else:
                for found in group_references(value, path):
                    yield found
    elif isinstance(node, list):
        for item in node:
            for found in group_references(item, path):
                yield found


def main():
    known = {}
    if not os.path.isdir(GROUPS_DIR):
        fail(GROUPS_DIR, 'buildinggroups/ does not exist')
    else:
        for path in json_files(GROUPS_DIR):
            if os.path.basename(path) == '_order.json':
                continue
            entity = load(path)
            if not isinstance(entity, dict):
                continue
            entity_type = entity.get('type', '')
            if not str(entity_type).startswith('BUILDINGGROUP_'):
                fail(path, 'type %r does not start BUILDINGGROUP_' % entity_type)
            known[entity_type] = entity
    if os.path.isdir(os.path.join(DATA, 'specialbuildings')):
        fail(os.path.join(DATA, 'specialbuildings'), 'specialbuildings/ still exists')

    for path in json_files(DATA):
        with open(path, encoding='utf-8', errors='replace') as handle:
            text = handle.read()
        for lineno, line in enumerate(text.splitlines(), 1):
            match = LEFTOVER.search(line)
            if match:
                fail(path, 'line %d still contains %s' % (lineno, match.group(0)))
                break

    buildings_dir = os.path.join(DATA, 'buildings')
    units_dir = os.path.join(DATA, 'units')
    for path in json_files(DATA):
        in_buildings = path.startswith(buildings_dir + os.sep)
        in_units = path.startswith(units_dir + os.sep)
        data = load(path)
        if data is None:
            continue
        if in_buildings and isinstance(data, dict) and 'groups' in data:
            groups = data['groups']
            if not isinstance(groups, list):
                fail(path, 'groups is not a list')
            else:
                seen = set()
                for name in groups:
                    if not isinstance(name, str):
                        fail(path, 'groups entry %r is not a string' % (name,))
                        continue
                    if name in seen:
                        fail(path, 'duplicate group %s' % name)
                    seen.add(name)
                    if not str(name).startswith('BUILDINGGROUP_'):
                        fail(path, 'groups entry %s is not a BUILDINGGROUP_ id' % name)
                    elif name not in known:
                        fail(path, 'groups entry %s names no existing group' % name)
        if in_units and isinstance(data, dict):
            unit_classes = list(data.get('combatClasses', [])) if isinstance(data.get('combatClasses'), list) else []
            if 'combatClass' in data:
                unit_classes.append(data['combatClass'])
            for name in unit_classes:
                if not isinstance(name, str) or not name.startswith('UNITCOMBAT_'):
                    fail(path, 'combat class %r is not a UNITCOMBAT_ id' % (name,))
        if path.startswith(GROUPS_DIR + os.sep):
            continue
        for key, name in group_references(data, path):
            if name not in known:
                fail(path, '%s names unknown group %s' % (key, name))

    for name in ALLOWED_EMPIRE_ONE:
        entity = known.get(name)
        if entity is None:
            fail(GROUPS_DIR, 'missing %s (must keep allowed.empire: 1)' % name)
        elif entity.get('allowed', {}).get('empire') != 1:
            fail(GROUPS_DIR, '%s lost allowed.empire: 1' % name)
    for name in VALID_FALSE:
        entity = known.get(name)
        if entity is None:
            fail(GROUPS_DIR, 'missing %s (must keep identity.valid: false)' % name)
        elif entity.get('identity', {}).get('valid') is not False:
            fail(GROUPS_DIR, '%s lost identity.valid: false' % name)

    for line in violations:
        print(line)
    print('verify-building-groups: %d violation(s), %d group(s) found' % (len(violations), len(known)))
    return 1 if violations else 0


if __name__ == '__main__':
    sys.exit(main())
