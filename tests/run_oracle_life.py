#!/usr/bin/env python3
"""Exercise Life commands with deterministic action, saving, and affect stubs."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/act.other.c').read_text()
command=s[s.index('ACMD(do_oraclelife)'):s.index('/* Durable and independent Bones pools')]
m=(root/'src/magic.c').read_text()
link_tick=m[m.index('void oracle_life_link_tick('):m.index('void affect_update(void)')]
prelude=r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include "oracle.h"
#define MAX_INPUT_LENGTH 256
#define CLASS_ORACLE 1
#define TRUE 1
#define FALSE 0
#define NOWHERE -1
#define AFF_POISON 1
#define AFF_DISEASE 2
#define SECS_PER_MUD_DAY 1800
#define atSTANDARD 1
#define atSWIFT 2
#define ABILITY_CHANNEL_POSITIVE_ENERGY 1
#define CAST_INNATE 1
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
struct player_special_data_saved {int oracle_mystery,oracle_revelations[6];time_t oracle_life_day;int oracle_life_uses[5];};
struct special {struct player_special_data_saved saved;};
struct affected_type {int bitvector,spell;struct affected_type *next;};
struct runtime {int oracle_life_channel;long oracle_life_link_target;int oracle_life_link_rounds;};
struct char_data {struct special *player_specials;struct char_data *next_in_room;struct affected_type *affected;struct runtime char_specials;int level,npc,group,hit,living,awake,maxhit,flags;long id;};
struct room {struct char_data *people;} world[1];
#define ACMD(name) void name(struct char_data *ch,const char *argument)
#define IS_NPC(ch) ((ch)->npc)
#define CLASS_LEVEL(ch,c) ((void)(c),(ch)->level)
#define GROUP(ch) ((ch)->group)
#define IN_ROOM(ch) 0
#define GET_CHA_BONUS(ch) 1
#define IS_LIVING(ch) ((ch)->living)
#define GET_HIT(ch) ((ch)->hit)
#define GET_MAX_HIT(ch) ((ch)->maxhit)
#define AWAKE(ch) ((ch)->awake)
#define GET_ID(ch) ((ch)->id)
#define IS_SET_AR(bits,bit) ((bits)&(bit))
#define AFF_FLAGGED(ch,bit) ((ch)->flags & (bit))
#define AFF_FLAGS(ch) ((ch)->flags)
#define REMOVE_BIT_AR(flags,bit) ((flags) &= ~(bit))
#define ORACLE_HAS_LIFE_REVELATION(ch,id) oracle_has_life_revelation((ch)->player_specials->saved.oracle_mystery,(ch)->level,(ch)->player_specials->saved.oracle_revelations,6,(id))
static int saved,failed,standard,swift,channel,heals,removed,last_heal,allow=1;
static struct char_data *selected;
static const char *one_argument(const char *in,char *out,size_t size) {size_t i=0;while(isspace((unsigned char)*in))in++;while(*in&&!isspace((unsigned char)*in)){if(i+1<size)out[i++]=*in;in++;}out[i]=0;while(isspace((unsigned char)*in))in++;return in;}
static int is_abbrev(const char *a,const char *b){return *a&&!strncmp(a,b,strlen(a));}
static void send_to_char(struct char_data *ch,const char *fmt,...){(void)ch;(void)fmt;}
static struct char_data *get_char_room_vis(struct char_data *ch,const char *name,void *p){(void)ch;(void)name;(void)p;return selected;}
static int is_poison_spell(int s){return s==99;}
static int is_action_available(struct char_data *ch,int type,int msg){(void)ch;(void)type;(void)msg;return allow;}
static int save_char_checked(struct char_data *ch,int v){(void)ch;(void)v;saved++;return !failed;}
#define USE_STANDARD_ACTION(ch) ((void)(ch),standard++)
#define USE_SWIFT_ACTION(ch) ((void)(ch),swift++)
static int call_magic(struct char_data *ch,void *v,void *o,int spell,int meta,int level,int type){(void)v;(void)o;(void)spell;(void)meta;(void)type;assert(ch->char_specials.oracle_life_channel&&level==ch->level);channel++;return 1;}
static void affect_remove(struct char_data *ch,struct affected_type *af){struct affected_type **p=&ch->affected;while(*p&&*p!=af)p=&(*p)->next;if(*p)*p=af->next;removed++;}
static void update_pos(struct char_data *ch){(void)ch;}
static int dice(int n,int sides){(void)sides;return n;}
static int process_healing(struct char_data *ch,struct char_data *t,int spell,int amount,int mv,int psp){(void)ch;(void)t;(void)spell;(void)mv;(void)psp;heals++;last_heal=amount;return 1;}
'''
main=r'''
int main(void){
 struct special s={0};struct char_data ch={0},ally={0},outsider={0};
 struct affected_type poison={AFF_POISON,99,0},disease={AFF_DISEASE,10,0};
 ch.player_specials=&s;ch.level=20;ch.living=ch.awake=1;ch.hit=100;ch.group=1;ch.id=1;
 ally.living=ally.awake=1;ally.hit=50;ally.maxhit=100;ally.group=1;ally.id=2;
 outsider.living=outsider.awake=1;outsider.hit=20;outsider.group=2;
 ch.next_in_room=&ally;ally.next_in_room=&outsider;world[0].people=&ch;selected=&ally;
 s.saved.oracle_mystery=ORACLE_LIFE;s.saved.oracle_revelations[0]=1;s.saved.oracle_revelations[1]=3;s.saved.oracle_revelations[2]=6;s.saved.oracle_revelations[3]=7;
 do_oraclelife(&ch,"channel");assert(channel==1&&standard==1&&!ch.char_specials.oracle_life_channel&&s.saved.oracle_life_uses[0]==1);
 do_oraclelife(&ch,"link ally");assert(ch.char_specials.oracle_life_link_target==2&&ch.char_specials.oracle_life_link_rounds==3);
 oracle_life_link_tick(&ch);assert(ally.hit==55&&ch.hit==95&&ch.char_specials.oracle_life_link_rounds==2);
 ch.hit=3;oracle_life_link_tick(&ch);assert(ch.hit==1&&ally.hit==57);
 oracle_life_link_tick(&ch);assert(ch.char_specials.oracle_life_link_rounds==0&&ch.hit==1);
 ch.hit=100;do_oraclelife(&ch,"link ally");ally.group=2;oracle_life_link_tick(&ch);assert(ch.char_specials.oracle_life_link_rounds==0);ally.group=1;
 selected=&outsider;do_oraclelife(&ch,"link outsider");assert(s.saved.oracle_life_uses[1]==2);selected=&ally;
 do_oraclelife(&ch,"affliction poison");assert(!s.saved.oracle_life_uses[2]&&!swift);
 poison.next=&disease;ch.affected=&poison;ch.flags=AFF_POISON|AFF_DISEASE;do_oraclelife(&ch,"affliction poison");assert(removed==1&&ch.affected==&disease&&!(ch.flags&AFF_POISON)&&(ch.flags&AFF_DISEASE)&&swift==1&&s.saved.oracle_life_uses[2]==1);
 do_oraclelife(&ch,"hands ally");assert(heals==1&&last_heal==10&&s.saved.oracle_life_uses[3]==1);
 do_oraclelife(&ch,"final");assert(heals==3&&last_heal==25&&s.saved.oracle_life_uses[4]==1);
 do_oraclelife(&ch,"final");assert(heals==3);
 failed=1;do_oraclelife(&ch,"channel");assert(channel==1&&s.saved.oracle_life_uses[0]==1);failed=0;
 allow=0;do_oraclelife(&ch,"channel");assert(channel==1);allow=1;
 s.saved.oracle_life_day=time(NULL)-SECS_PER_MUD_DAY;do_oraclelife(&ch,"channel");assert(channel==2&&s.saved.oracle_life_uses[4]==0);
 return 0; }
'''
with tempfile.TemporaryDirectory(prefix='oracle-life-') as tmp:
 c=Path(tmp)/'test.c';exe=Path(tmp)/'test';c.write_text(prelude+command+link_tick+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-I',str(root/'src'),str(c),str(root/'src/oracle.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Life command: targeting, separate uses, affliction, actions and save failure passed.')
