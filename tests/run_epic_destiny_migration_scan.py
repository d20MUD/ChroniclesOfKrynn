#!/usr/bin/env python3
"""Exercise the read-only migration inventory against isolated player files."""
import json
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
scanner = root / 'tools/epic_destiny_migration_scan.py'
with tempfile.TemporaryDirectory() as directory:
    files = Path(directory)
    (files / 'A-E').mkdir()
    (files / 'F-J').mkdir()
    (files / 'index').write_text('1 albert 29 0 1 0\n2 gwen 30 0 1 0\n3 carl 30 0 1 0\n~\n')
    (files / 'A-E/albert.plr').write_text('Name: Albert\nRace: 45\nLevl: 29\nId  : 1\n')
    (files / 'F-J/gwen.plr').write_text('Dcor: 2 500 1 1 0 0\nDmig: 0 0 0 0 0\nName: Gwen\nRace: 46\nLevl: 30\nId  : 2\n')
    (files / 'A-E/carl.plr').write_text('Name: Carl\nId  : 3\n')
    before = {p: p.read_bytes() for p in files.rglob('*') if p.is_file()}
    run = subprocess.run(['python3', str(scanner), str(files), '--campaign', 'dragonlance'],
                         capture_output=True, text=True, check=True)
    report = json.loads(run.stdout)
    assert not report['errors'] and len(report['characters']) == 2
    lich, vampire = report['characters']
    assert lich['legacy_below_30'] and lich['proposed_destiny_xp'] == 42000
    assert lich['proposed_race'] == 'Dragonlance human' and lich['status'] == 'review_required'
    assert not vampire['legacy_below_30'] and any('conflicts' in w for w in vampire['warnings'])
    assert before == {p: p.read_bytes() for p in files.rglob('*') if p.is_file()}
    (files / 'index').write_text('1 albert 29 0 1 0\n1 gwen 30 0 1 0\n')
    run = subprocess.run(['python3', str(scanner), str(files), '--campaign', 'other'], capture_output=True, text=True)
    assert run.returncode == 1 and json.loads(run.stdout)['errors']
print('PASS: read-only legacy inventory, conflicts, identity errors and unchanged files')
