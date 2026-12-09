#!/usr/bin/env python3
"""Exercise the native Waves command, effects, targeting and durable pools."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/act.other.c').read_text()
code=s[s.index('bool oracle_waves_spend('):s.index('void perform_call(')]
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
#define atSTANDARD 2
#define atSWIFT 3
#define CAST_INNATE 1
#define EVOCATION 1
#define SAVING_REFL 1
#define SAVING_FORT 2
#define ROOM_PEACEFUL 1
#define MOB_NOKILL 1
#define SPELL_FIREBALL 1
#define SPELL_CONE_OF_COLD 2
#define SPELL_WATER_BREATHE 3
#define SPELL_WATERWALK 4
#define AFF_SCUBA 1
#define AFF_WATERWALK 2
#define ATTACK_TYPE_UNARMED 1
#define TYPE_UNDEFINED 0
#define DAM_BLUDGEON 1
#define DAM_COLD 2
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
struct player_special_data_saved {int oracle_mystery,oracle_revelations[6];time_t oracle_waves_day;int oracle_waves_uses[4];};
struct special {struct player_special_data_saved saved;};
struct runtime {time_t oracle_waves_surge_until;};
struct char_data {struct special *player_specials;struct runtime char_specials;int npc,level,group,hit,flags,aff;struct char_data *fighting;};
struct affected_type {int spell,duration,bitvector;time_t legendary_expiry;};
#define ACMD(name) void name(struct char_data *ch,const char *argument)
#define IS_NPC(ch) ((ch)->npc)
#define CLASS_LEVEL(ch,id) ((void)(id),(ch)->level)
#define GET_CHA_BONUS(ch) 1
#define GET_HIT(ch) ((ch)->hit)
#define GROUP(ch) ((ch)->group)
#define FIGHTING(ch) ((ch)->fighting)
#define IN_ROOM(ch) 0
#define ROOM_FLAGGED(room,flag) ((void)(room),(roomflags&(flag)))
#define MOB_FLAGGED(ch,flag) ((ch)->flags&(flag))
#define AFF_FLAGGED(ch,flag) ((ch)->aff&(flag))
#define SET_BIT_AR(bits,bit) ((bits)|=(bit))
#define ORACLE_HAS_WAVES_REVELATION(ch,id) oracle_has_waves_revelation((ch)->player_specials->saved.oracle_mystery,(ch)->level,(ch)->player_specials->saved.oracle_revelations,6,(id))
#define ORACLE_WAVES_FINAL(ch) ((ch)->player_specials && (ch)->player_specials->saved.oracle_mystery==ORACLE_WAVES && (ch)->level>=20)
static int fail,standard,swift,attacks,damage_total,save_result,roomflags,allowed=1,last_type,hit_roll=1,distance=1;
static struct char_data *selected;
static const char *one_argument(const char *in,char *out,size_t n){size_t i=0;while(isspace((unsigned char)*in))in++;while(*in&&!isspace((unsigned char)*in)){if(i+1<n)out[i++]=*in;in++;}out[i]=0;return in;}
static int is_abbrev(const char *a,const char *b){return *a&&!strncmp(a,b,strlen(a));}
static void send_to_char(struct char_data *ch,const char *fmt,...){(void)ch;(void)fmt;}
static int save_char_checked(struct char_data *ch,int x){(void)ch;(void)x;return !fail;}
static int is_action_available(struct char_data *ch,int x,int y){(void)ch;(void)x;(void)y;return allowed;}
#define USE_STANDARD_ACTION(ch) ((void)(ch),standard++)
#define USE_SWIFT_ACTION(ch) ((void)(ch),swift++)
static struct char_data *get_char_room_vis(struct char_data *ch,const char *name,void *p){(void)ch;(void)name;(void)p;return selected;}
static int aoeOK(struct char_data *ch,struct char_data *v,int spell){(void)spell;return v!=ch&&v->group!=ch->group;}
static int is_mission_mob(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 1;}
static int ok_damage_shopkeeper(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return 1;}
static int combat_distance(struct char_data *ch,struct char_data *v){(void)ch;(void)v;return distance;}
static int attack_roll(struct char_data *ch,struct char_data *v,int a,int b,int c){(void)ch;(void)v;(void)a;(void)b;(void)c;return hit_roll;}
static void new_affect(struct affected_type *af){memset(af,0,sizeof(*af));}
static void affect_to_char(struct char_data *ch,struct affected_type *af){assert(af->duration==5&&af->legendary_expiry>time(NULL));ch->aff|=af->bitvector;}
static int dice(int n,int sides){return n*sides;}
static int savingthrow_flatdc(struct char_data *ch,struct char_data *v,int a,int b,int c,int d,int e,int f){(void)ch;(void)v;(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return save_result;}
static int damage(struct char_data *ch,struct char_data *v,int n,int a,int b,int c){(void)ch;(void)v;(void)a;(void)c;attacks++;damage_total+=n;last_type=b;return 0;}
'''
main=r'''
int main(void){struct special s={0};struct char_data ch={0},enemy={0},ally={0},outsider={0};
 ch.player_specials=&s;ch.level=15;ch.hit=100;ch.group=1;enemy.npc=1;enemy.hit=50;enemy.group=2;ally.hit=10;ally.group=1;outsider.hit=10;outsider.group=2;
 s.saved.oracle_mystery=ORACLE_WAVES;s.saved.oracle_revelations[0]=ORACLE_WAVES_SURGE;s.saved.oracle_revelations[1]=ORACLE_WAVES_TOUCH;s.saved.oracle_revelations[2]=ORACLE_WAVES_BREATH;s.saved.oracle_revelations[3]=ORACLE_WAVES_WAVEBORNE;
 selected=&ally;do_oraclewaves(&ch,"surge ally");assert(!attacks&&!s.saved.oracle_waves_uses[0]);
 selected=&enemy;do_oraclewaves(&ch,"surge enemy");assert(attacks==1&&damage_total==42&&last_type==DAM_BLUDGEON&&enemy.char_specials.oracle_waves_surge_until>time(NULL));
 save_result=1;enemy.char_specials.oracle_waves_surge_until=0;do_oraclewaves(&ch,"surge enemy");assert(attacks==2&&damage_total==63&&!enemy.char_specials.oracle_waves_surge_until);
 ch.fighting=&enemy;distance=10;do_oraclewaves(&ch,"touch enemy");assert(!s.saved.oracle_waves_uses[1]);distance=1;hit_roll=0;do_oraclewaves(&ch,"touch enemy");assert(s.saved.oracle_waves_uses[1]==1&&attacks==2);hit_roll=1;do_oraclewaves(&ch,"touch enemy");assert(attacks==3&&last_type==DAM_COLD&&damage_total==69);
 selected=&outsider;do_oraclewaves(&ch,"breath outsider");assert(!outsider.aff&&!s.saved.oracle_waves_uses[2]);
 selected=&ally;do_oraclewaves(&ch,"breath ally");assert((ally.aff&AFF_SCUBA)&&s.saved.oracle_waves_uses[2]==1);
 do_oraclewaves(&ch,"waveborne");assert((ch.aff&AFF_WATERWALK)&&swift==1&&s.saved.oracle_waves_uses[3]==1);
 fail=1;do_oraclewaves(&ch,"surge enemy");assert(s.saved.oracle_waves_uses[0]==2);fail=0;
 s.saved.oracle_waves_day=time(NULL)-SECS_PER_MUD_DAY;selected=&enemy;roomflags=ROOM_PEACEFUL;do_oraclewaves(&ch,"surge enemy");assert(s.saved.oracle_waves_uses[0]==2);
 roomflags=0;do_oraclewaves(&ch,"surge enemy");assert(s.saved.oracle_waves_uses[0]==1&&!s.saved.oracle_waves_uses[3]);
 return 0;}
'''
with tempfile.TemporaryDirectory(prefix='oracle-waves-') as tmp:
 c=Path(tmp)/'test.c';exe=Path(tmp)/'test';c.write_text(prelude+code+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-I',str(root/'src'),str(c),str(root/'src/oracle.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Waves command: targets, saves, surge, movement effects and durable uses passed.')
