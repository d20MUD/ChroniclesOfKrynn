#!/usr/bin/env python3
"""Production earning/player adapters with real isolated MySQL and native actors."""
from clan_database import ROOT, database
import subprocess, shlex
with database(('20261127_epic_destiny_v001.sql',)) as (tmp,socket,sql,client):
    flags=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','mariadb','json-c'],text=True))
    binary=tmp/'destiny-runtime'
    sources=['tests/epic_destiny_player.c','src/epic_destiny.c','src/epic_destiny_catalog.c','src/epic_destiny_persistence.c','src/epic_destiny_earnings.c','src/epic_destiny_mysql.c','src/epic_destiny_player.c','src/epic_destiny_feats.c','src/epic_destiny_runtime.c']
    subprocess.run(['cc','-std=gnu90','-Wall','-Wextra','-Werror','-g','-DEPIC_DESTINY_EARNINGS_TEST','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-fsanitize=address,undefined','-fno-pie','-no-pie','-Isrc',*sources,*flags,'-o',str(binary)],cwd=ROOT,check=True)
    subprocess.run([str(binary),str(socket)],check=True)
