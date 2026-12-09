#!/usr/bin/env python3
"""Check Oracle recovery command routing and player-facing documentation."""
from pathlib import Path
import re
root = Path(__file__).resolve().parents[1]
source = (root/'src/interpreter.c').read_text()
entries = re.findall(r'\{"([^"]+)",\s*"[^"]+",\s*POS_\w+,\s*(\w+),\s*[^,]+,\s*(\w+)', source)
for command in ('contemplate', 'oraclerecover'):
    matching = [item for item in entries if item[0].startswith(command)]
    assert matching and matching[0] == (command, 'do_gen_preparation', 'SCMD_ORACLE_RECOVER'), (command, matching[:1])
assert next(item for item in entries if item[0].startswith('con'))[0] == 'consider'
assert '{"contemplate", "contemplating", "contemplated", "contemplations"}' in (root/'src/constants.c').read_text()
helptext = (root/'lib/text/help/oracle.hlp').read_text()
assert 'Use CONTEMPLATE to recover spent spell slots.' in helptext
assert 'CONTEMPLATE ORACLERECOVER ORACLE-CONTEMPLATION' in helptext
assert 'ORACLERECOVER also works.' in helptext
print('Oracle recovery: contemplate and legacy alias route to the same recovery command; help and display match.')
