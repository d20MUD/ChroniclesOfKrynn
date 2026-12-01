#!/usr/bin/env python3
"""Shared destiny production modules, sanitizers and isolated real MariaDB."""
from clan_database import ROOT, database
import subprocess, shlex
with database(('20261127_epic_destiny_v001.sql',)) as (tmp,socket,sql,client):
    text=(ROOT/'src/epic_feats.c').read_text()
    start=text.index('int epic_typed_increment(')
    end=text.index('\nint epic_artisan_roll',start)
    target=(ROOT/'src/legendary_effects.c').read_text()
    ta=target.index('bool legendary_target_legal(');tb=target.index('\n}',ta)+2
    native=(ROOT/'src/utils.c').read_text()
    pa=native.index('bool pvp_ok(');pb=native.index('\nbool pvp_ok_single(',pa)
    typed=tmp/'typed.inc';typed.write_text(text[start:end]+'\n'+target[ta:tb]+'\n'+native[pa:pb])
    player=(ROOT/'src/players.c').read_text()
    block=player[player.index('  /* Save affects */'):player.index('  /* Save Damage Reduction */')]
    with typed.open('a') as stream:
        stream.write('\n#define BUFFER_WRITE(...) do { if(fprintf(fl,__VA_ARGS__)<0) goto restore_character; } while(0)\n')
        stream.write('static bool test_save_affects(FILE *fl,struct char_data *ch) {\nstruct affected_type tmp_aff[MAX_AFFECT]={{0}},*aff,*p=ch->affected;int i;\nfor(i=0;p&&i<MAX_AFFECT;i++,p=p->next)tmp_aff[i]=*p;\n'+block+'\nreturn true;restore_character:return false;\n}\n#undef BUFFER_WRITE\n')
    flags=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','mariadb','json-c'],text=True))
    sources=['tests/epic_destiny_effects.c']+[f'src/epic_destiny{suffix}.c' for suffix in ('','_persistence','_earnings','_mysql','_player','_feats','_runtime','_effects','_commands','_undead','_catalog','_ui')]
    binary=tmp/'destiny-effects'
    subprocess.run(['cc','-std=gnu90','-Wall','-Wextra','-Werror','-g','-DEPIC_DESTINY_EARNINGS_TEST',f'-DDESTINY_TYPED_INCLUDE="{typed}"','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-fsanitize=address,undefined','-fno-pie','-no-pie','-Isrc',*sources,*flags,'-o',str(binary)],cwd=ROOT,check=True)
    subprocess.run([str(binary),str(socket)],check=True)
