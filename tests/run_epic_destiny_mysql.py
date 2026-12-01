#!/usr/bin/env python3
"""Destiny persistence against a disposable, socket-only MariaDB instance."""
from clan_database import ROOT, database
import subprocess, shlex
with database(('20261127_epic_destiny_v001.sql','20261128_epic_destiny_v002_migration.sql','20261201_epic_destiny_archmage_slots.sql')) as (tmp,socket,sql,client):
    flags=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','mariadb','json-c'],text=True))
    binary=tmp/'destiny-mysql'
    sources=['tests/epic_destiny_mysql.c','src/epic_destiny.c','src/epic_destiny_persistence.c','src/epic_destiny_earnings.c','src/epic_destiny_mysql.c']
    subprocess.run(['cc','-std=gnu90','-Wall','-Wextra','-Werror','-g','-fsanitize=address,undefined','-fno-pie','-no-pie','-Isrc',*sources,*flags,'-o',str(binary)],cwd=ROOT,check=True)
    subprocess.run([str(binary),str(socket)],check=True)
