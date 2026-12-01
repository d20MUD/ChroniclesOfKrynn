#!/usr/bin/env python3
"""Link the real server's combat objects with a synthetic, private-SQL fixture."""
from clan_database import ROOT, database
from pathlib import Path
import argparse,re,shlex,subprocess
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--build',type=Path,default=ROOT/'build-agent-check')
p.add_argument("--debug",action="store_true")
args=p.parse_args();build=args.build.resolve()
with database(('20261127_epic_destiny_v001.sql','20261201_epic_destiny_archmage_slots.sql')) as (tmp,socket,sql,client):
    flags=(build/'CMakeFiles/circle.dir/flags.make').read_text()
    definitions=shlex.split(re.search(r'^C_DEFINES = (.*)',flags,re.M)[1])
    includes=shlex.split(re.search(r'^C_INCLUDES = (.*)',flags,re.M)[1])
    (tmp/'fixture-missing-config').write_text('')
    obj=tmp/'fixture.o';binary=tmp/'native'
    subprocess.run(['cc','-std=gnu99','-g',*definitions,*includes,'-c',str(ROOT/'tests/epic_destiny_phase7a_native.c'),'-o',str(obj)],check=True)
    cmd=shlex.split((build/'CMakeFiles/circle.dir/link.txt').read_text());cmd[cmd.index('-o')+1]=str(binary)
    cmd.extend([str(obj),*['-Wl,--wrap='+name for name in ('main','time','mysql_pool_acquire','mysql_pool_release','send_to_char','act','write_to_output','save_char_checked','socket')]])
    subprocess.run(cmd,cwd=build,check=True)
    debug=tmp/'trace.gdb'
    debug.write_text('set debuginfod enabled off\nrun\nbt\n')
    subprocess.run((["gdb","--batch","-x",str(debug),"--args"] if args.debug else [])+[str(binary),str(socket)],cwd=tmp,check=True,timeout=60)
