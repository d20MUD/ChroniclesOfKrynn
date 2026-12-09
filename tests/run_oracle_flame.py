#!/usr/bin/env python3
"""Exercise the native Flame command, targeting and durable pools."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/act.other.c').read_text()
code=s[s.index('bool oracle_flame_fire_spell('):s.index('bool oracle_heavens_spend(')]
prelude=r'''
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
#define NUM_SPELLS 565
#define SECS_PER_MUD_DAY 1800
#define PULSE_VIOLENCE 60
#define PASSES_PER_SEC 10
#define atSWIFT 1
#define atSTANDARD 2
#define CAST_INNATE 1
#define EVOCATION 1
#define SAVING_REFL 1
#define TYPE_UNDEFINED 0
#define DAM_FIRE 1
#define ATTACK_TYPE_UNARMED 1
#define ROOM_PEACEFUL 1
#define ROOM_NOFLY 2
#define MOB_NOKILL 1
#define PLR_NOTDEADYET 1
#define AFF_FLYING 1
#define SKILL_RUSH_OF_GALE_SPIRITS 1
#define AFFECT_ORACLE_FLAME_WINGS 1350
#define SPELL_FIRE_BOLT 1
#define SPELL_BURNING_HANDS 2
#define SPELL_FIREBALL 3
#define SPELL_FIREBRAND 4
#define SPELL_PRODUCE_FLAME 5
#define SPELL_SCORCHING_RAY 6
#define SPELL_FLAME_ARROW 7
#define SPELL_FIRE_SEEDS 8
#define SPELL_FIRE_STORM 9
#define SPELL_METEOR_SWARM 10
#define SPELL_BURNING_DISARM 11
#define SPELL_FLAME_STRIKE 12
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
struct player_special_data_saved {int oracle_mystery,oracle_revelations[6];time_t oracle_flame_day;int oracle_flame_uses[5];};
struct special {struct player_special_data_saved saved;};
struct runtime {bool oracle_flame_burning_disabled,oracle_flame_empower_armed;};
struct char_data {struct special *player_specials;struct runtime char_specials;struct char_data *next_in_room;int npc,level,group,hit,flags;long id;};
struct affected_type {int spell,duration,bitvector;time_t legendary_expiry;};
struct room {struct char_data *people;} world[1];
#define ACMD(name) void name(struct char_data *ch,const char *argument)
#define IS_NPC(ch) ((ch)->npc)
#define CLASS_LEVEL(ch,id) ((void)(id),(ch)->level)
#define GET_CHA_BONUS(ch) 1
#define IN_ROOM(ch) 0
#define ROOM_FLAGGED(room,flag) ((void)(room), (roomflags & (flag)))
#define MOB_FLAGGED(ch,flag) ((ch)->flags & (flag))
#define PLR_FLAGGED(ch,flag) ((ch)->flags & (flag))
#define FIGHTING(ch) 0
#define GET_ID(ch) ((ch)->id)
#define DEAD(ch) ((ch)->hit<=0)
#define SET_BIT_AR(bits,bit) ((bits)|=(bit))
#define ORACLE_HAS_FLAME_REVELATION(ch,id) oracle_has_flame_revelation((ch)->player_specials->saved.oracle_mystery,(ch)->level,(ch)->player_specials->saved.oracle_revelations,6,(id))
static int saved,fail,standard,swift,attacks,damage_total,save_reflex,roll=1,flight,roomflags,allowed=1;
static struct char_data *selected,*source;
static const char *one_argument(const char *in,char *out,size_t n){size_t i=0;while(isspace((unsigned char)*in))in++;while(*in&&!isspace((unsigned char)*in)){if(i+1<n)out[i++]=*in;in++;}out[i]=0;return in;}
static int is_abbrev(const char *a,const char *b){return *a&&!strncmp(a,b,strlen(a));}
static void send_to_char(struct char_data *ch,const char *fmt,...){(void)ch;(void)fmt;}
static int save_char_checked(struct char_data *ch,int x){(void)ch;(void)x;saved++;return !fail;}
static int is_action_available(struct char_data *ch,int x,int y){(void)ch;(void)x;(void)y;return allowed;}
#define USE_STANDARD_ACTION(ch) ((void)(ch),standard++)
#define USE_SWIFT_ACTION(ch) ((void)(ch),swift++)
static struct char_data *get_char_room_vis(struct char_data *ch,const char *name,void *p){(void)ch;(void)name;(void)p;return selected;}
static int aoeOK(struct char_data *ch,struct char_data *v,int spell){(void)spell;return v!=ch&&v->group!=ch->group;}
static int is_mission_mob(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 1;}
static int ok_damage_shopkeeper(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 1;}
static int combat_distance(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 0;}
static int affected_by_spell(struct char_data *ch,int s){(void)ch;(void)s;return 0;}
static void affect_from_char(struct char_data *ch,int s){(void)ch;(void)s;}
static void new_affect(struct affected_type *a){memset(a,0,sizeof(*a));}
static void affect_to_char(struct char_data *ch,struct affected_type *a){(void)ch;assert(a->duration==5&&(a->bitvector&AFF_FLYING));flight++;}
static int attack_roll(struct char_data *ch,struct char_data *v,int a,int b,int c){(void)ch;(void)v;(void)a;(void)b;(void)c;return roll;}
static int dice(int n,int sides){(void)sides;return n*6;}
static int savingthrow_flatdc(struct char_data *ch,struct char_data *v,int a,int b,int c,int d,int e,int f){(void)ch;(void)v;(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return save_reflex;}
static int damage(struct char_data *ch,struct char_data *v,int n,int a,int b,int c){(void)ch;(void)v;(void)a;(void)b;(void)c;attacks++;damage_total+=n;return 0;}
static struct char_data *find_char(long id){return source&&source->id==id?source:0;}
'''
main=r'''
int main(void){struct special s={0};struct char_data ch={0},ally={0},enemy={0};
 ch.player_specials=&s;ch.level=20;ch.hit=100;ch.group=1;ch.id=5;source=&ch;
 ally.group=1;ally.hit=10;enemy.group=2;enemy.hit=50;enemy.npc=1;
 ch.next_in_room=&ally;ally.next_in_room=&enemy;world[0].people=&ch;selected=&enemy;
 s.saved.oracle_mystery=ORACLE_FLAME;s.saved.oracle_revelations[0]=1;s.saved.oracle_revelations[1]=3;s.saved.oracle_revelations[2]=5;s.saved.oracle_revelations[3]=6;s.saved.oracle_revelations[4]=7;
 assert(oracle_flame_fire_spell(SPELL_FIREBALL)&&oracle_flame_fire_spell(SPELL_FLAME_STRIKE)&&!oracle_flame_fire_spell(500));
 do_oracleflame(&ch,"breath");assert(attacks==1&&damage_total==60&&standard==1&&s.saved.oracle_flame_uses[0]==1);
 save_reflex=1;do_oracleflame(&ch,"firestorm");assert(attacks==2&&damage_total==105&&s.saved.oracle_flame_uses[2]==1);
 do_oracleflame(&ch,"firestorm");assert(attacks==2);
 roll=0;do_oracleflame(&ch,"touch enemy");assert(attacks==2&&s.saved.oracle_flame_uses[1]==1);
 roll=1;save_reflex=0;do_oracleflame(&ch,"touch enemy");assert(attacks==3&&damage_total==121);
 roomflags=ROOM_NOFLY;do_oracleflame(&ch,"wings");assert(!flight&&!s.saved.oracle_flame_uses[3]);roomflags=0;
 do_oracleflame(&ch,"wings");assert(flight==1&&swift==1&&s.saved.oracle_flame_uses[3]==1);
 fail=1;do_oracleflame(&ch,"breath");assert(s.saved.oracle_flame_uses[0]==1);fail=0;
 do_oracleflame(&ch,"burning");assert(ch.char_specials.oracle_flame_burning_disabled);
 do_oracleflame(&ch,"empower");assert(ch.char_specials.oracle_flame_empower_armed);
 assert(oracle_flame_spend(&ch,4,1));assert(!oracle_flame_spend(&ch,4,1));
 s.saved.oracle_flame_day=time(NULL)-SECS_PER_MUD_DAY;do_oracleflame(&ch,"breath");assert(s.saved.oracle_flame_uses[0]==1&&!s.saved.oracle_flame_uses[2]);
 return 0;}
'''
with tempfile.TemporaryDirectory(prefix='oracle-flame-') as tmp:
 c=Path(tmp)/'test.c';exe=Path(tmp)/'test';c.write_text(prelude+code+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-I',str(root/'src'),str(c),str(root/'src/oracle.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Flame command: target filtering, actions, damage, limits and save rollback passed.')
