#!/usr/bin/env python3
"""Exercise the actual Stone command, targeting, actions and durable pools."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
s = (root / 'src/act.other.c').read_text()
code = s[s.index('bool oracle_stone_spend('):s.index('bool oracle_waves_spend(')]
prelude = r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include "oracle.h"
#define TRUE 1
#define FALSE 0
#define MAX_INPUT_LENGTH 256
#define CLASS_ORACLE 1
#define NOWHERE -1
#define SECS_PER_MUD_DAY 1800
#define PULSE_VIOLENCE 60
#define PASSES_PER_SEC 10
#define atSTANDARD 2
#define CAST_INNATE 1
#define EVOCATION 1
#define SAVING_REFL 2
#define ROOM_PEACEFUL 1
#define MOB_NOKILL 1
#define PLR_NOTDEADYET 1
#define SPELL_FIREBALL 1
#define TYPE_UNDEFINED 0
#define DAM_BLUDGEON 1
#define DAM_PUNCTURE 2
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
struct player_special_data_saved {int oracle_mystery,oracle_revelations[6];time_t oracle_stone_day;int oracle_stone_uses[5];};
struct special {struct player_special_data_saved saved;};
struct runtime {time_t oracle_stone_armor_until,oracle_stone_iron_until;int oracle_stone_iron_remaining;};
struct char_data {struct special *player_specials;struct runtime char_specials;struct char_data *next_in_room;int npc,level,group,hit,flags;long id;};
struct room {struct char_data *people;} world[1];
#define ACMD(name) void name(struct char_data *ch,const char *argument)
#define IS_NPC(ch) ((ch)->npc)
#define CLASS_LEVEL(ch,id) ((void)(id),(ch)->level)
#define GET_CHA_BONUS(ch) 1
#define IN_ROOM(ch) 0
#define ROOM_FLAGGED(room,flag) ((void)(room),(roomflags&(flag)))
#define MOB_FLAGGED(ch,flag) ((ch)->flags&(flag))
#define PLR_FLAGGED(ch,flag) ((ch)->flags&(flag))
#define GET_ID(ch) ((ch)->id)
#define DEAD(ch) ((ch)->hit<=0)
#define ORACLE_HAS_STONE_REVELATION(ch,id) oracle_has_stone_revelation((ch)->player_specials->saved.oracle_mystery,(ch)->level,(ch)->player_specials->saved.oracle_revelations,6,(id))
#define ORACLE_STONE_FINAL(ch) ((ch)->level>=20)
static int fail,standard,attacks,damage_total,save_result,roomflags,allowed=1,last_type;
static struct char_data *selected,*source;
static const char *one_argument(const char *in,char *out,size_t n){size_t i=0;while(isspace((unsigned char)*in))in++;while(*in&&!isspace((unsigned char)*in)){if(i+1<n)out[i++]=*in;in++;}out[i]=0;return in;}
static int is_abbrev(const char *a,const char *b){return *a&&!strncmp(a,b,strlen(a));}
static void send_to_char(struct char_data *ch,const char *fmt,...){(void)ch;(void)fmt;}
static int save_char_checked(struct char_data *ch,int x){(void)ch;(void)x;return !fail;}
static int is_action_available(struct char_data *ch,int x,int y){(void)ch;(void)x;(void)y;return allowed;}
#define USE_STANDARD_ACTION(ch) ((void)(ch),standard++)
static struct char_data *get_char_room_vis(struct char_data *ch,const char *name,void *p){(void)ch;(void)name;(void)p;return selected;}
static int aoeOK(struct char_data *ch,struct char_data *v,int spell){(void)spell;return v!=ch&&v->group!=ch->group;}
static int is_mission_mob(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 1;}
static int ok_damage_shopkeeper(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 1;}
static int dice(int n,int sides){return n*sides;}
static int savingthrow_flatdc(struct char_data *ch,struct char_data *v,int a,int b,int c,int d,int e,int f){(void)ch;(void)v;(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return save_result;}
static int damage(struct char_data *ch,struct char_data *v,int n,int a,int b,int c){(void)ch;(void)v;(void)a;(void)c;attacks++;damage_total+=n;last_type=b;return 0;}
static struct char_data *find_char(long id){return source&&source->id==id?source:0;}
'''
main = r'''
int main(void){struct special s={0};struct char_data ch={0},enemy={0},ally={0},other={0};
 ch.player_specials=&s;ch.level=20;ch.hit=100;ch.group=1;ch.id=5;source=&ch;
 enemy.npc=1;enemy.hit=50;enemy.group=2;ally.hit=10;ally.group=1;other.npc=1;other.hit=10;other.group=2;
 ch.next_in_room=&ally;ally.next_in_room=&enemy;enemy.next_in_room=&other;world[0].people=&ch;
 s.saved.oracle_mystery=ORACLE_STONE;s.saved.oracle_revelations[0]=ORACLE_STONE_ARMOR;s.saved.oracle_revelations[1]=ORACLE_STONE_ROCK;s.saved.oracle_revelations[2]=ORACLE_STONE_IRON;s.saved.oracle_revelations[3]=ORACLE_STONE_SHARDS;
 do_oraclestone(&ch,"armor");assert(ch.char_specials.oracle_stone_armor_until>time(NULL)&&standard==1);
 selected=&ally;do_oraclestone(&ch,"rock ally");assert(!attacks&&!s.saved.oracle_stone_uses[1]);
 selected=&enemy;do_oraclestone(&ch,"rock enemy");assert(attacks==1&&damage_total==60&&last_type==DAM_BLUDGEON);
 save_result=1;do_oraclestone(&ch,"shards");assert(attacks==3&&damage_total==150&&last_type==DAM_PUNCTURE);
 do_oraclestone(&ch,"iron");assert(ch.char_specials.oracle_stone_iron_until>time(NULL)&&ch.char_specials.oracle_stone_iron_remaining==150&&s.saved.oracle_stone_uses[2]==1);
 do_oraclestone(&ch,"iron");assert(s.saved.oracle_stone_uses[2]==1);
 do_oraclestone(&ch,"final");assert(s.saved.oracle_stone_uses[4]==1&&s.saved.oracle_stone_uses[2]==1);
 fail=1;do_oraclestone(&ch,"armor");assert(s.saved.oracle_stone_uses[0]==1);fail=0;
 s.saved.oracle_stone_day=time(NULL)-SECS_PER_MUD_DAY;do_oraclestone(&ch,"iron");assert(s.saved.oracle_stone_uses[2]==1&&!s.saved.oracle_stone_uses[4]);
 roomflags=ROOM_PEACEFUL;do_oraclestone(&ch,"shards");assert(attacks==3&&!s.saved.oracle_stone_uses[3]);
 ch.level=19;do_oraclestone(&ch,"final");assert(!s.saved.oracle_stone_uses[4]);
 return 0;}
'''
with tempfile.TemporaryDirectory(prefix='oracle-stone-') as tmp:
    c = Path(tmp) / 'test.c'; exe = Path(tmp) / 'test'; c.write_text(prelude + code + main)
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-I', str(root / 'src'), str(c), str(root / 'src/oracle.c'), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('Stone command: targeting, saves, independent uses and save rollback passed.')
