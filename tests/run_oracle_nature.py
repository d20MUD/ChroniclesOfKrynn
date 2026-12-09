#!/usr/bin/env python3
"""Exercise Nature's actual command, targeting, damage healing and saved pools."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
s = (root / 'src/act.other.c').read_text()
code = s[s.index('bool oracle_nature_spend('):s.index('/* Curse-granted supernatural magic')]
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
#define NECROMANCY 1
#define SAVING_FORT 2
#define ROOM_PEACEFUL 1
#define MOB_NOKILL 1
#define PLR_NOTDEADYET 1
#define SPELL_HARM 1
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
struct player_special_data_saved {int oracle_mystery,oracle_revelations[6];time_t oracle_nature_day;int oracle_nature_uses[2];};
struct special {struct player_special_data_saved saved;};
struct runtime {time_t oracle_nature_ward_until;int oracle_nature_ward_bonus;};
struct char_data {struct special *player_specials;struct runtime char_specials;int npc,level,group,hit,flags;long id;};
#define ACMD(name) void name(struct char_data *ch,const char *argument)
#define IS_NPC(ch) ((ch)->npc)
#define CLASS_LEVEL(ch,id) ((void)(id),(ch)->level)
#define GET_CHA_BONUS(ch) 1
#define IN_ROOM(ch) 0
#define ROOM_FLAGGED(room,flag) ((void)(room),(roomflags&(flag)))
#define MOB_FLAGGED(ch,flag) ((ch)->flags&(flag))
#define PLR_FLAGGED(ch,flag) ((ch)->flags&(flag))
#define GET_ID(ch) ((ch)->id)
#define GET_HIT(ch) ((ch)->hit)
#define GET_NAME(ch) "companion"
#define DEAD(ch) ((ch)->hit<=0)
#define ORACLE_HAS_NATURE_REVELATION(ch,id) oracle_has_nature_revelation((ch)->player_specials->saved.oracle_mystery,(ch)->level,(ch)->player_specials->saved.oracle_revelations,6,(id))
static int fail,standard,attacks,damage_total,save_result,roomflags,allowed=1,healing,actual_damage=20;
static struct char_data *selected,*source,*companion;
static const char *one_argument(const char *in,char *out,size_t n){size_t i=0;while(isspace((unsigned char)*in))in++;while(*in&&!isspace((unsigned char)*in)){if(i+1<n)out[i++]=*in;in++;}out[i]=0;return in;}
static int is_abbrev(const char *a,const char *b){return *a&&!strncmp(a,b,strlen(a));}
static void send_to_char(struct char_data *ch,const char *fmt,...){(void)ch;(void)fmt;}
static int save_char_checked(struct char_data *ch,int x){(void)ch;(void)x;return !fail;}
static int is_action_available(struct char_data *ch,int x,int y){(void)ch;(void)x;(void)y;return allowed;}
#define USE_STANDARD_ACTION(ch) ((void)(ch),standard++)
static struct char_data *get_char_room_vis(struct char_data *ch,const char *name,void *p){(void)ch;(void)name;(void)p;return selected;}
static struct char_data *get_animal_companion_mob(struct char_data *ch){(void)ch;return companion;}
static int aoeOK(struct char_data *ch,struct char_data *v,int spell){(void)spell;return v!=ch&&v->group!=ch->group;}
static int is_mission_mob(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 1;}
static int ok_damage_shopkeeper(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 1;}
static int dice(int n,int sides){return n*sides;}
static int savingthrow_flatdc(struct char_data *ch,struct char_data *v,int a,int b,int c,int d,int e,int f){(void)ch;(void)v;(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return save_result;}
static int oracle_nature_deal_damage(struct char_data *ch,struct char_data *v,int n){(void)ch;(void)v;attacks++;damage_total+=n;return MIN(n,actual_damage);}
static void process_healing(struct char_data *ch,struct char_data *v,int spell,int n,int a,int b){(void)ch;(void)v;(void)spell;(void)a;(void)b;healing+=n;}
static struct char_data *find_char(long id){return source&&source->id==id?source:0;}
'''
main = r'''
int main(void){struct special s={0};struct char_data ch={0},pet={0},enemy={0},ally={0};
 ch.player_specials=&s;ch.level=20;ch.hit=100;ch.group=1;ch.id=5;source=&ch;
 pet.npc=1;pet.hit=10;pet.group=1;companion=&pet;enemy.npc=1;enemy.hit=50;enemy.group=2;ally.hit=10;ally.group=1;
 s.saved.oracle_mystery=ORACLE_NATURE;s.saved.oracle_revelations[0]=ORACLE_NATURE_LEACH;s.saved.oracle_revelations[1]=ORACLE_NATURE_WARD;
 selected=&enemy;do_oraclenature(&ch,"leach enemy");assert(attacks==1&&damage_total==60&&healing==5&&standard==1);
 save_result=1;actual_damage=100;do_oraclenature(&ch,"leach enemy");assert(damage_total==90&&healing==12);
 selected=&ally;do_oraclenature(&ch,"ward ally");assert(!ally.char_specials.oracle_nature_ward_until&&!s.saved.oracle_nature_uses[1]);
 selected=&pet;do_oraclenature(&ch,"ward pet");assert(pet.char_specials.oracle_nature_ward_until>time(NULL)&&pet.char_specials.oracle_nature_ward_bonus==4);
 fail=1;do_oraclenature(&ch,"ward");assert(!ch.char_specials.oracle_nature_ward_until&&s.saved.oracle_nature_uses[1]==1);fail=0;
 s.saved.oracle_nature_day=time(NULL)-SECS_PER_MUD_DAY;do_oraclenature(&ch,"ward");assert(ch.char_specials.oracle_nature_ward_until>time(NULL)&&s.saved.oracle_nature_uses[1]==1&&!s.saved.oracle_nature_uses[0]);
 roomflags=ROOM_PEACEFUL;selected=&enemy;do_oraclenature(&ch,"leach enemy");assert(attacks==2&&!s.saved.oracle_nature_uses[0]);
 return 0;}
'''
with tempfile.TemporaryDirectory(prefix='oracle-nature-') as tmp:
    c = Path(tmp) / 'test.c'
    exe = Path(tmp) / 'test'
    c.write_text(prelude + code + main)
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-I', str(root / 'src'), str(c), str(root / 'src/oracle.c'), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('Nature command: targeting, saves, actual damage healing and saved limits passed.')
