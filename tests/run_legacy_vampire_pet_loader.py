#!/usr/bin/env python3
"""Exercise native pet loader across process restarts with private SQL."""
from pathlib import Path
import re,shlex,subprocess
from clan_database import ROOT,database
build=ROOT/'build-agent-check'
with database(()) as (tmp,socket,sql,client):
 cols='vnum level hp max_hp str con dex ac intel wis cha pet_data_id purge_mob_timer purchased_pet pet_experience pet_hitroll pet_damroll pet_damnodice pet_damsizedice pet_dead pet_kind pet_training_rank pet_training_exp pet_skill_health pet_skill_attack pet_skill_damage pet_skill_armor pet_skill_saves pet_save_fort pet_save_reflex pet_save_will pet_save_poison pet_save_death pet_gold epic_doctrine epic_expiry'.split()
 strings='owner_name pet_name pet_sdesc pet_ldesc pet_ddesc epic_identity'.split()
 sql('CREATE TABLE pet_data ('+','.join(name+(' BIGINT NOT NULL AUTO_INCREMENT' if name=='pet_data_id' else ' BIGINT NOT NULL DEFAULT 0') for name in cols)+','+','.join(name+" VARCHAR(255) NOT NULL DEFAULT ''" for name in strings)+',PRIMARY KEY(pet_data_id)) ENGINE=InnoDB')
 sql("CREATE TABLE pet_save_objs(id BIGINT PRIMARY KEY AUTO_INCREMENT,pet_idnum BIGINT NOT NULL,owner_name VARCHAR(255) NOT NULL,serialized_obj TEXT NOT NULL) ENGINE=InnoDB")
 sql("INSERT INTO pet_data (pet_data_id,owner_name,vnum,level,hp,max_hp,pet_name) VALUES (1,'Destinyactor',40119,10,100,100,'nightwolf')")
 flags=(build/'CMakeFiles/circle.dir/flags.make').read_text();defs=shlex.split(re.search(r'^C_DEFINES = (.*)',flags,re.M)[1]);includes=shlex.split(re.search(r'^C_INCLUDES = (.*)',flags,re.M)[1]);(tmp/'fixture-missing-config').write_text('')
 obj=tmp/'pet.o';binary=tmp/'pet';subprocess.run(['cc','-std=gnu99','-g',*defs,*includes,'-c',str(ROOT/'tests/legacy_summon_pet_loader.c'),'-o',str(obj)],check=True)
 cmd=shlex.split((build/'CMakeFiles/circle.dir/link.txt').read_text());cmd[cmd.index('-o')+1]=str(binary)
 cmd.extend([str(obj),*['-Wl,--wrap='+n for n in ('main','time','mysql_pool_acquire','mysql_pool_release','send_to_char','act','write_to_output','save_char_checked','socket','read_mobile','load_mtrigger')]])
 subprocess.run(cmd,cwd=build,check=True)
 for phase in (0,1,2,3,4):
  subprocess.run([str(binary),str(socket),str(phase)],cwd=tmp,check=True,timeout=60)
  assert sql("SELECT epic_expiry FROM pet_data WHERE owner_name='Destinyactor'")=='1800000180'
 sql("CREATE TRIGGER reject_expiry BEFORE UPDATE ON pet_data FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='fixture failure'")
 subprocess.run([str(binary),str(socket),'-1'],cwd=tmp,check=True,timeout=60)
 assert sql("SELECT epic_expiry FROM pet_data WHERE owner_name='Destinyactor'")=='1800000180'
