#!/usr/bin/env python3
"""Exercise the real legacy summon expiry claim against a private MariaDB."""
from pathlib import Path
import subprocess
from clan_database import ROOT, database
source=(ROOT/'src/players.c').read_text()
def function(signature):
    start=source.index(signature)
    return source[start:source.index('\n}',start)+2]
code=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <mysql.h>
#define EPIC_DESTINY_MAX_TIME INT64_C(253402300799)
#define MOB_CHILDREN_OF_THE_NIGHT_WOLVES 40119
#define MOB_CHILDREN_OF_THE_NIGHT_RATS 40120
#define MOB_CHILDREN_OF_THE_NIGHT_BATS 40121
#define MOB_CREATE_VAMPIRE_SPAWN 40122
#define PASSES_PER_SEC 10
'''
for name in ('static int legacy_vampire_summon_limit(', 'static long legacy_vampire_summon_pulses(', 'static bool legacy_vampire_summon_expiry('):
    code+='\n'+function(name)+'\n'
code+=r'''
int main(int argc,char **argv) {
 MYSQL *db; int64_t expiry=0; (void)argc;
 db=mysql_init(NULL);assert(db && mysql_real_connect(db,NULL,"root",NULL,"clan_test",0,argv[1],0));
 assert(legacy_vampire_summon_expiry(db,1,40119,0,1000,&expiry) && expiry==1180);
 /* Simulate a crash before any pet save and a restart 20 seconds later. */
 mysql_close(db);db=mysql_init(NULL);assert(db && mysql_real_connect(db,NULL,"root",NULL,"clan_test",0,argv[1],0));
 assert(legacy_vampire_summon_expiry(db,1,40119,0,1020,&expiry) && expiry==1180);
 assert(legacy_vampire_summon_expiry(db,1,40119,100,1030,&expiry) && expiry==1040);
 assert(legacy_vampire_summon_expiry(db,1,40119,0,1100,&expiry) && expiry==1040);
 assert(legacy_vampire_summon_expiry(db,2,40122,300,1000,&expiry) && expiry==1030);
 assert(!legacy_vampire_summon_expiry(db,3,40122,0,1000,&expiry));
 assert(!legacy_vampire_summon_expiry(db,4,40122,0,1000,&expiry));
 assert(!legacy_vampire_summon_expiry(db,99,40122,0,1000,&expiry));
 assert(!legacy_vampire_summon_expiry(db,2,40122,-1,1000,&expiry));
 assert(mysql_query(db,"DROP TABLE pet_data")==0);
 assert(!legacy_vampire_summon_expiry(db,1,40119,0,1000,&expiry));
 mysql_close(db);return 0;
}
'''
with database(()) as (tmp,socket,sql,client):
    sql('CREATE TABLE pet_data(pet_data_id BIGINT PRIMARY KEY, vnum INT NOT NULL, purchased_pet INT NOT NULL DEFAULT 0, pet_dead INT NOT NULL DEFAULT 0, epic_expiry BIGINT NOT NULL DEFAULT 0) ENGINE=InnoDB; INSERT INTO pet_data VALUES (1,40119,0,0,0),(2,40122,0,0,0),(3,40122,1,0,0),(4,40122,0,1,0);')
    c=tmp/'expiry.c'; binary=tmp/'expiry';c.write_text(code)
    flags=subprocess.check_output(['mariadb_config','--cflags','--libs'],text=True).split()
    subprocess.run(['cc','-std=gnu99','-Wall','-Wextra','-Werror',str(c),*flags,'-o',str(binary)],check=True)
    subprocess.run([str(binary),str(socket)],check=True)
print('PASS: durable summon expiry, interrupted save, restart, shorter timer, ownership and SQL failure')
