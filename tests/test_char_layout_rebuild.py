#!/usr/bin/env python3
"""The Makefile rebuilds character users even if a changed header looks old."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'Makefile.am').read_text()
start = source.index('.PHONY: check-char-layout')
end = source.index('# Ensure constants.c', start)
rule = source[start:end]

with tempfile.TemporaryDirectory(prefix='char-layout-') as directory:
    work = Path(directory)
    (work / 'src').mkdir()
    header = work / 'src' / 'structs.h'
    header.write_text('old character layout\n')
    os.utime(header, (1, 1))
    (work / 'Makefile').write_text(
        'srcdir = .\ncircle_OBJECTS = unit.o\n' + rule +
        '\nunit.o: src/structs.h\n\tcp src/structs.h unit.o\n'
    )
    def build():
        subprocess.run(['make', '-s', 'unit.o'], cwd=work, check=True)
    build()
    assert (work / 'unit.o').read_text() == 'old character layout\n'
    first_mtime = (work / 'unit.o').stat().st_mtime_ns
    build()
    assert (work / 'unit.o').stat().st_mtime_ns == first_mtime
    header.write_text('new character layout\n')
    os.utime(header, (1, 1))
    build()
    assert (work / 'unit.o').read_text() == 'new character layout\n'
print('PASS: character layout changes rebuild objects with stale header timestamps')
