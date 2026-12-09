#!/usr/bin/env python3
"""Check every mystery bonus spell belongs to its cleric spell circle."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
classes = (root / 'src/class.c').read_text()
spells = (root / 'src/spell_prep.c').read_text()
table = spells.split('static const int oracle_mystery_spells', 1)[1].split('int oracle_mystery_bonus_spell', 1)[0]
rows = re.findall(r'\{0, ([^}]+)\}', table)
assert len(rows) == 8, f'Expected eight mysteries, found {len(rows)}'
cleric = {}
for name, level in re.findall(r'spell_assignment\(CLASS_CLERIC,\s*(SPELL_\w+),\s*(\d+)\)', classes):
    cleric.setdefault(name, set()).add(int(level))
for mystery, row in enumerate(rows, 1):
    names = row.split(', ')
    assert len(names) == 9, f'Mystery {mystery} has {len(names)} spells'
    for circle, name in enumerate(names, 1):
        expected_level = 2 * circle - 1
        assert expected_level in cleric.get(name, ()), (mystery, circle, name, cleric.get(name))
print('All 72 Oracle mystery spells are on the cleric list at their stated circle.')
