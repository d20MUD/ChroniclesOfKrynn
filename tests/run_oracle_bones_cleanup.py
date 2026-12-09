#!/usr/bin/env python3
"""Exercise native temporary-servant release without live character pointers."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/magic.c').read_text()
source=s[s.index('static void oracle_bones_release_servant('):s.index('/* Link IDs identify')]
prelude=r'''
#include <assert.h>
#include <stdbool.h>
#include <time.h>
#define FALSE 0
#define AFF_CHARM 1
#define MOB_NOTDEADYET 1
struct runtime { long oracle_bones_owner; time_t oracle_bones_servant_until; int oracle_bones_summoned; };
struct char_data {struct runtime char_specials;struct char_data *next,*master;int npc,flags,extracted;long id;};
struct char_data *character_list;
#define IS_NPC(ch) ((ch)->npc)
#define GET_ID(ch) ((ch)->id)
#define MOB_FLAGGED(ch,flag) ((ch)->extracted && (flag))
#define AFF_FLAGS(ch) ((ch)->flags)
#define REMOVE_BIT_AR(flags,bit) ((flags)&=~(bit))
static int stopped,extracted;
static void stop_follower(struct char_data *mob){mob->master=0;mob->flags&=~AFF_CHARM;stopped++;}
static void extract_char(struct char_data *mob){mob->extracted=1;extracted++;}
'''
main=r'''
int main(void){struct char_data owner={0},original={0},summon={0},other={0};
 owner.id=10;original.npc=1;original.master=&owner;original.flags=AFF_CHARM;original.char_specials.oracle_bones_owner=10;
 summon.npc=1;summon.master=&owner;summon.flags=AFF_CHARM;summon.char_specials.oracle_bones_owner=10;summon.char_specials.oracle_bones_summoned=1;
 other.npc=1;other.char_specials.oracle_bones_owner=11;
 character_list=&original;original.next=&summon;summon.next=&other;
 oracle_bones_release_owned(&owner);
 assert(stopped==2&&extracted==1&&!original.extracted&&summon.extracted);
 assert(!original.master&&!original.flags&&!original.char_specials.oracle_bones_owner);
 assert(!summon.char_specials.oracle_bones_owner&&other.char_specials.oracle_bones_owner==11);
 oracle_bones_release_owned(&owner);assert(stopped==2&&extracted==1);return 0;}
'''
with tempfile.TemporaryDirectory(prefix='bones-release-') as tmp:
 c=Path(tmp)/'test.c';exe=Path(tmp)/'test';c.write_text(prelude+source+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',str(c),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Bones servant cleanup: owner isolation, release, extraction and idempotence passed.')
