#!/usr/bin/env python3
"""Exercise native Heavens commands, targeting, saving throws and cooldowns."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/act.other.c').read_text()
code=s[s.index('bool oracle_heavens_spend('):s.index('bool oracle_nature_spend(')]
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
#define SECS_PER_MUD_DAY 1800
#define PULSE_VIOLENCE 60
#define PASSES_PER_SEC 10
#define atSWIFT 1
#define atSTANDARD 2
#define CAST_INNATE 1
#define EVOCATION 1
#define SAVING_REFL 1
#define SAVING_FORT 2
#define TYPE_UNDEFINED 0
#define DAM_FIRE 1
#define DAM_COLD 2
#define ROOM_PEACEFUL 1
#define ROOM_NOFLY 2
#define MOB_NOKILL 1
#define PLR_NOTDEADYET 1
#define AFF_FLYING 1
#define AFF_FATIGUED 2
#define SKILL_RUSH_OF_GALE_SPIRITS 1
#define AFFECT_ORACLE_HEAVENS_FLIGHT 1351
#define AFFECT_ORACLE_HEAVENS_FATIGUE 1352
#define SPELL_CONE_OF_COLD 1
#define SPELL_FIREBALL 2
#define TO_ROOM 1
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
struct player_special_data_saved {int oracle_mystery,oracle_curse,oracle_revelations[6];time_t oracle_heavens_day;int oracle_heavens_uses[6];};
struct special {struct player_special_data_saved saved;};
struct runtime {time_t oracle_heavens_coat_until,oracle_heavens_insight_until,oracle_heavens_ward_until;};
struct char_data {struct special *player_specials;struct runtime char_specials;struct char_data *next_in_room;int npc,level,group,hit,flags,aff,living;long id;};
struct affected_type {int spell,duration,bitvector;time_t legendary_expiry;};
struct room {struct char_data *people;} world[1];
#define ACMD(name) void name(struct char_data *ch,const char *argument)
#define IS_NPC(ch) ((ch)->npc)
#define CLASS_LEVEL(ch,id) ((void)(id),(ch)->level)
#define GET_CHA_BONUS(ch) 1
#define IN_ROOM(ch) 0
#define ROOM_FLAGGED(room,flag) ((void)(room),(roomflags&(flag)))
#define MOB_FLAGGED(ch,flag) ((ch)->flags&(flag))
#define PLR_FLAGGED(ch,flag) ((ch)->flags&(flag))
#define AFF_FLAGGED(ch,flag) ((ch)->aff&(flag))
#define GET_ID(ch) ((ch)->id)
#define GET_HIT(ch) ((ch)->hit)
#define GROUP(ch) ((ch)->group)
#define IS_LIVING(ch) ((ch)->living)
#define DEAD(ch) ((ch)->hit<=0)
#define SET_BIT_AR(bits,bit) ((bits)|=(bit))
#define ORACLE_HAS_CURSE(ch,id) ((ch)->player_specials&&(ch)->player_specials->saved.oracle_curse==(id))
#define ORACLE_HAS_HEAVENS_REVELATION(ch,id) oracle_has_heavens_revelation((ch)->player_specials->saved.oracle_mystery,(ch)->level,(ch)->player_specials->saved.oracle_revelations,6,(id))
static int saved,fail,standard,swift,attacks,damage_total,save_result,flight,fatigues,roomflags,allowed=1;
static struct char_data *selected,*source;
static const char *one_argument(const char *in,char *out,size_t n){size_t i=0;while(isspace((unsigned char)*in))in++;while(*in&&!isspace((unsigned char)*in)){if(i+1<n)out[i++]=*in;in++;}out[i]=0;return in;}
static int is_abbrev(const char *a,const char *b){return *a&&!strncmp(a,b,strlen(a));}
static void send_to_char(struct char_data *ch,const char *fmt,...){(void)ch;(void)fmt;}
static void act(const char *s,int a,struct char_data *ch,void *b,void *c,int d){(void)s;(void)a;(void)ch;(void)b;(void)c;(void)d;}
static int save_char_checked(struct char_data *ch,int x){(void)ch;(void)x;saved++;return !fail;}
static int is_action_available(struct char_data *ch,int x,int y){(void)ch;(void)x;(void)y;return allowed;}
#define USE_STANDARD_ACTION(ch) ((void)(ch),standard++)
#define USE_SWIFT_ACTION(ch) ((void)(ch),swift++)
static struct char_data *get_char_room_vis(struct char_data *ch,const char *name,void *p){(void)ch;(void)name;(void)p;return selected;}
static int aoeOK(struct char_data *ch,struct char_data *v,int spell){(void)spell;return v!=ch&&v->group!=ch->group;}
static int is_mission_mob(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 1;}
static int ok_damage_shopkeeper(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 1;}
static int affected_by_spell(struct char_data *ch,int s){(void)ch;(void)s;return 0;}
static void affect_from_char(struct char_data *ch,int s){(void)ch;(void)s;}
static void new_affect(struct affected_type *a){memset(a,0,sizeof(*a));}
static void affect_to_char(struct char_data *ch,struct affected_type *a){ch->aff|=a->bitvector;if(a->spell==AFFECT_ORACLE_HEAVENS_FLIGHT)flight++;else if(a->spell==AFFECT_ORACLE_HEAVENS_FATIGUE)fatigues++;}
static int dice(int n,int sides){return n*sides;}
static int savingthrow_flatdc(struct char_data *ch,struct char_data *v,int a,int b,int c,int d,int e,int f){(void)ch;(void)v;(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return save_result;}
static int damage(struct char_data *ch,struct char_data *v,int n,int a,int b,int c){(void)ch;(void)v;(void)a;(void)b;(void)c;attacks++;damage_total+=n;return 0;}
static struct char_data *find_char(long id){return source&&source->id==id?source:0;}
'''
main=r'''
int main(void){struct special s={0};struct char_data ch={0},ally={0},enemy={0};
 ch.player_specials=&s;ch.level=20;ch.hit=100;ch.living=1;ch.group=1;ch.id=5;source=&ch;
 ally.group=1;ally.hit=10;ally.living=1;enemy.group=2;enemy.hit=50;enemy.npc=1;enemy.living=1;
 ch.next_in_room=&ally;ally.next_in_room=&enemy;world[0].people=&ch;selected=&enemy;
 s.saved.oracle_mystery=ORACLE_HEAVENS;s.saved.oracle_revelations[0]=1;s.saved.oracle_revelations[1]=3;s.saved.oracle_revelations[2]=4;s.saved.oracle_revelations[3]=5;s.saved.oracle_revelations[4]=6;s.saved.oracle_revelations[5]=7;
 do_oracleheavens(&ch,"coat");assert(ch.char_specials.oracle_heavens_coat_until>time(NULL)&&standard==1);
 do_oracleheavens(&ch,"void enemy");assert(attacks==1&&damage_total==60&&fatigues==1&&(enemy.aff&AFF_FATIGUED));
 do_oracleheavens(&ch,"void enemy");assert(fatigues==1);
 save_result=1;do_oracleheavens(&ch,"spray");assert(attacks==3&&damage_total==140);
 do_oracleheavens(&ch,"insight");assert(ch.char_specials.oracle_heavens_insight_until>time(NULL)&&swift==1);
 do_oracleheavens(&ch,"ward enemy");assert(!enemy.char_specials.oracle_heavens_ward_until&&!s.saved.oracle_heavens_uses[5]);
 selected=&ally;do_oracleheavens(&ch,"ward ally");assert(ally.char_specials.oracle_heavens_ward_until>time(NULL)&&s.saved.oracle_heavens_uses[5]==1);
 do_oracleheavens(&ch,"ward ally");assert(s.saved.oracle_heavens_uses[5]==1);
 roomflags=ROOM_NOFLY;do_oracleheavens(&ch,"lure");assert(!flight&&!s.saved.oracle_heavens_uses[2]);roomflags=0;
 do_oracleheavens(&ch,"lure");assert(flight==1&&swift==2);
 fail=1;do_oracleheavens(&ch,"coat");assert(s.saved.oracle_heavens_uses[0]==1);fail=0;
 s.saved.oracle_heavens_day=time(NULL)-SECS_PER_MUD_DAY;do_oracleheavens(&ch,"coat");assert(s.saved.oracle_heavens_uses[0]==1&&!s.saved.oracle_heavens_uses[5]);
 return 0;}
'''
with tempfile.TemporaryDirectory(prefix='oracle-heavens-') as tmp:
 c=Path(tmp)/'test.c';exe=Path(tmp)/'test';c.write_text(prelude+code+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-I',str(root/'src'),str(c),str(root/'src/oracle.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Heavens command: actions, fatigue, saves, group targeting and saved limits passed.')
