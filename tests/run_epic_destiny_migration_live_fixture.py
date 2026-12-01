#!/usr/bin/env python3
"""Run native conversion on isolated, anonymized copies of indexed pfiles."""
from pathlib import Path
import argparse,json,re,shlex,subprocess,sys
from clan_database import ROOT,database
p=argparse.ArgumentParser();p.add_argument('plrfiles',type=Path);p.add_argument('--build',type=Path,default=ROOT/'build-agent-check');args=p.parse_args()
scan=json.loads(subprocess.check_output([sys.executable,str(ROOT/'tools/epic_destiny_migration_scan.py'),str(args.plrfiles),'--campaign','dragonlance'],text=True))
selected=[]
for char in scan['characters']:
 if len(char['warnings'])==3: selected.append(char)
if {char['legacy_race'] for char in selected}!={'Lich','Vampire'}: raise SystemExit('Both legacy race fixtures are required')
build=args.build.resolve()
with database(('20261127_epic_destiny_v001.sql','20261128_epic_destiny_v002_migration.sql','20261201_epic_destiny_archmage_slots.sql')) as (tmp,socket,sql,client):
 flags=(build/'CMakeFiles/circle.dir/flags.make').read_text();defs=shlex.split(re.search(r'^C_DEFINES = (.*)',flags,re.M)[1]);includes=shlex.split(re.search(r'^C_INCLUDES = (.*)',flags,re.M)[1]);(tmp/'fixture-missing-config').write_text('')
 obj=tmp/'fixture.o';binary=tmp/'native';subprocess.run(['cc','-std=gnu99','-g',*defs,*includes,'-c',str(ROOT/'tests/epic_destiny_migration_live_fixture.c'),'-o',str(obj)],check=True)
 cmd=shlex.split((build/'CMakeFiles/circle.dir/link.txt').read_text());cmd[cmd.index('-o')+1]=str(binary)
 cmd.extend([str(obj),*['-Wl,--wrap='+name for name in ('main','time','mysql_pool_acquire','mysql_pool_release','send_to_char','act','write_to_output','save_char_checked','durable_file_replace','socket')]])
 subprocess.run(cmd,cwd=build,check=True)
 for index,record in enumerate(selected):
  race=record['legacy_race'];num=45 if race=='Lich' else 46;name='Legacy'+chr(ord('a')+index);new_id=910000+index
  original=record['name'];first=original[0].lower();directory='A-E' if first<='e' else 'F-J' if first<='j' else 'K-O' if first<='o' else 'P-T' if first<='t' else 'U-Z'
  data=(args.plrfiles/directory/(original.lower()+'.plr')).read_text();data=re.sub(r'^Name:.*$',f'Name: {name}',data,flags=re.M);data=re.sub(r'^Id  :.*$',f'Id  : {new_id}',data,flags=re.M)
  dest=tmp/'plrfiles/K-O';dest.mkdir(parents=True,exist_ok=True);(dest/(name.lower()+'.plr')).write_text(data)
  for phase in (0,1,2):
   subprocess.run([str(binary),str(socket),name,str(num),str(new_id),str(phase)],cwd=tmp,check=True,timeout=60)
