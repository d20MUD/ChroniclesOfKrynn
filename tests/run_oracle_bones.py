#!/usr/bin/env python3
"""Test the native Bones resource accounting and revelation scaling."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/act.other.c').read_text()
spend=s[s.index('bool oracle_bones_spend('):s.index('ACMD(do_oraclebones)')]
prelude=r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#include "oracle.h"
#define FALSE 0
#define TRUE 1
#define SECS_PER_MUD_DAY 1800
struct player_special_data_saved {time_t oracle_bones_day;int oracle_bones_uses[6];};
struct special {struct player_special_data_saved saved;};
struct char_data {struct special *player_specials;int npc;};
#define IS_NPC(ch) ((ch)->npc)
static int saved,fail;
static int save_char_checked(struct char_data *ch,int mode){(void)ch;(void)mode;saved++;return !fail;}
'''
main=r'''
int main(void){
 struct special s={0};struct char_data ch={&s,0};int near[]={ORACLE_BONES_NEAR_DEATH};
 assert(!oracle_bones_spend(&ch,-1,1));
 assert(oracle_bones_spend(&ch,0,2));assert(s.saved.oracle_bones_uses[0]==1&&saved==1);
 fail=1;assert(!oracle_bones_spend(&ch,1,2));assert(!s.saved.oracle_bones_uses[1]);fail=0;
 assert(oracle_bones_spend(&ch,0,2));assert(!oracle_bones_spend(&ch,0,2));
 assert(oracle_bones_spend(&ch,5,1));assert(!oracle_bones_spend(&ch,5,1));
 s.saved.oracle_bones_day=time(NULL)-SECS_PER_MUD_DAY;
 assert(oracle_bones_spend(&ch,5,1));assert(!s.saved.oracle_bones_uses[0]&&s.saved.oracle_bones_uses[5]==1);
 assert(!oracle_has_bones_revelation(ORACLE_BONES,6,near,1,ORACLE_BONES_NEAR_DEATH));
 assert(oracle_bones_negative_resistance(ORACLE_BONES,7,near,1)==5);
 assert(oracle_bones_negative_resistance(ORACLE_BONES,15,near,1)==10);
 assert(oracle_bones_negative_resistance(ORACLE_BONES,20,NULL,0)==10);
 assert(!oracle_bones_negative_resistance(ORACLE_LIFE,20,near,1));
 return 0;}
'''
with tempfile.TemporaryDirectory(prefix='oracle-bones-') as tmp:
 c=Path(tmp)/'test.c';exe=Path(tmp)/'test';c.write_text(prelude+spend+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-I',str(root/'src'),str(c),str(root/'src/oracle.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Bones pools: independent limits, save rollback, reset and resistance scaling passed.')
