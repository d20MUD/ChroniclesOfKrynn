#!/usr/bin/env python3
"""Verify that the Oracle help catalog ships complete, navigable topics."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
helpdir = root / 'lib/text/help'
files = ['oracle.hlp', 'oracle_mysteries.hlp', 'oracle_curses.hlp']
files += [f'oracle_{name}.hlp' for name in ('battle','life','bones','flame','heavens','nature','stone','waves')]
files += [f'oracle_curse_{name}.hlp' for name in ('haunted','lame','wasting','restless','marked','prophecy')]
db = (root/'src/db.c').read_text()
extra = db.split('static int oracle_extra_help(',1)[1].split('\nvoid index_boot(',1)[0]
entries = {}
for name in files:
    assert f'"{name}"' in extra, f'{name}: not loaded on installations without a local index entry'
    text = (helpdir/name).read_text()
    assert text.endswith('$\n'), f'{name}: missing file terminator'
    chunks = text[:-2].strip().split('\n#0\n')
    for chunk in chunks:
        chunk = chunk.removesuffix('\n#0')
        lines = chunk.strip().splitlines()
        assert len(lines) >= 3 and lines[0] and lines[1] == '', f'{name}: malformed help entry'
        for alias in lines[0].split():
            assert alias not in entries, f'duplicate alias {alias}'
            entries[alias] = name

expected = ['CLASS-ORACLE','ORACLEMYSTERIES','ORACLECURSES','ORACLESPELLS']
expected += ['ORACLE'+name.upper() for name in ('battle','life','bones','flame','heavens','nature','stone','waves')]
expected += ['ORACLE'+name.upper() for name in ('haunted','lame','wasting','restless','marked','prophecy')]
for alias in expected:
    assert alias in entries, f'missing help topic: {alias}'
for name in ('battle','life','bones','flame','heavens','nature','stone','waves'):
    text = (helpdir/f'oracle_{name}.hlp').read_text()
    assert 'Minimum oracle levels for revelations:' in text
    assert 'Mystery bonus spells by circle' in text
    assert 'ORACLEMYSTERIES' in text
for name in ('haunted','lame','wasting','restless','marked','prophecy'):
    text = (helpdir/f'oracle_curse_{name}.hlp').read_text()
    assert 'Drawback:' in text and 'ORACLECURSES' in text
print(f'Oracle help: {len(files)} files, {len(entries)} unique aliases, all mystery and curse topics available.')
