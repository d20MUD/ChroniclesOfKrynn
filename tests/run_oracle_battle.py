#!/usr/bin/env python3
"""Exercise the actual Battle command with deterministic action and save stubs."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
s = (root / 'src/act.other.c').read_text()
command = s[s.index('ACMD(do_oraclebattle)'):s.index('/* Life uses are separate')]
prelude = r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
#include <stdarg.h>
#include <ctype.h>
#include "oracle.h"
#define MAX_INPUT_LENGTH 256
#define CLASS_ORACLE 1
#define TRUE 1
#define FALSE 0
#define SECS_PER_MUD_DAY 1800
#define PULSE_VIOLENCE 60
#define PASSES_PER_SEC 10
#define TOP_CIRCLE 9
#define DOMAIN_UNDEFINED 0
#define SPELL_CURE_LIGHT 1
#define SPELL_CURE_MODERATE 2
#define SPELL_CURE_SERIOUS 3
#define SPELL_CURE_CRITIC 4
#define atSTANDARD 1
#define atSWIFT 2
#define MAX(a,b) ((a)>(b)?(a):(b))
struct player_special_data_saved {int oracle_mystery; int oracle_revelations[6]; time_t oracle_battle_day; int oracle_battle_uses[4];};
struct special {struct player_special_data_saved saved;};
struct runtime {int oracle_battlecry_bonus,oracle_resiliency_hp; time_t oracle_battlecry_until,oracle_resiliency_until;};
struct char_data {struct special *player_specials; struct runtime char_specials; struct char_data *next_in_room; int level,npc,group;};
struct room {struct char_data *people;} world[1];
#define ACMD(name) void name(struct char_data *ch, const char *argument)
#define IS_NPC(ch) ((ch)->npc)
#define CLASS_LEVEL(ch,c) ((void)(c),(ch)->level)
#define GROUP(ch) ((ch)->group)
#define IN_ROOM(ch) 0
#define GET_CHA_BONUS(ch) 1
#define ORACLE_HAS_BATTLE_REVELATION(ch,id) oracle_has_battle_revelation((ch)->player_specials->saved.oracle_mystery,(ch)->level,(ch)->player_specials->saved.oracle_revelations,6,(id))
static int saved, failed, standard, swift, casting, known=1, slots=1, cast_ok=1;
static struct char_data *target;
static const char *one_argument(const char *in,char *out,size_t size) {size_t i=0;while(isspace((unsigned char)*in))in++;while(*in&&!isspace((unsigned char)*in)) {if(i+1<size)out[i++]=*in;in++;}out[i]=0;while(isspace((unsigned char)*in))in++;return in;}
static int is_abbrev(const char *a,const char *b) {return *a && !strncmp(a,b,strlen(a));}
static void send_to_char(struct char_data *ch,const char *fmt,...) {(void)ch;(void)fmt;}
static int is_action_available(struct char_data *ch,int t,int v) {(void)ch;(void)t;(void)v;return 1;}
static int save_char_checked(struct char_data *ch,int v) {(void)ch;(void)v;saved++;return !failed;}
static void save_char(struct char_data *ch,int v) {(void)ch;(void)v;}
#define USE_STANDARD_ACTION(ch) ((void)(ch),standard++)
#define USE_SWIFT_ACTION(ch) ((void)(ch),swift++)
static struct char_data *get_char_room_vis(struct char_data *ch,const char *arg,void *p) {(void)ch;(void)arg;(void)p;return target;}
static int compute_spells_circle(struct char_data *ch,int a,int b,int c,int d) {(void)ch;(void)a;(void)b;(void)c;(void)d;return 1;}
static int is_a_known_spell(struct char_data *ch,int a,int b) {(void)ch;(void)a;(void)b;return known;}
static int compute_slots_by_circle(struct char_data *ch,int a,int b) {(void)ch;(void)a;(void)b;return slots;}
static int count_total_slots(struct char_data *ch,int a,int b) {(void)ch;(void)a;(void)b;return 0;}
static int oracle_combat_heal_cast_stub(struct char_data *ch,struct char_data *t,int spell) {(void)ch;(void)t;(void)spell;casting++;return cast_ok;}
#define oracle_combat_heal_cast oracle_combat_heal_cast_stub
'''
main = r'''
int main(void) {
 struct special s={0}; struct char_data ally={0},ch={0};
 ch.player_specials=&s;ch.level=20;ch.group=1;ch.next_in_room=&ally;ally.group=1;world[0].people=&ch;target=&ally;
 s.saved.oracle_mystery=ORACLE_BATTLE;s.saved.oracle_revelations[0]=1;s.saved.oracle_revelations[1]=3;s.saved.oracle_revelations[2]=7;
 do_oraclebattle(&ch,"battlecry");assert(standard==1&&saved==1&&s.saved.oracle_battle_uses[0]==1);
 assert(ch.char_specials.oracle_battlecry_bonus==2&&ally.char_specials.oracle_battlecry_bonus==2);
 do_oraclebattle(&ch,"resiliency");assert(swift==1&&ch.char_specials.oracle_resiliency_hp==40&&s.saved.oracle_battle_uses[1]==1);
 ch.char_specials.oracle_resiliency_hp=2;do_oraclebattle(&ch,"resiliency");assert(ch.char_specials.oracle_resiliency_hp==40);
 do_oraclebattle(&ch,"final");do_oraclebattle(&ch,"final");assert(swift==3&&s.saved.oracle_battle_uses[3]==1);
 failed=1;do_oraclebattle(&ch,"battlecry");assert(s.saved.oracle_battle_uses[0]==1&&standard==1);failed=0;
 known=0;do_oraclebattle(&ch,"heal light ally");assert(!casting&&!s.saved.oracle_battle_uses[2]);known=1;
 slots=0;do_oraclebattle(&ch,"heal light ally");assert(!casting);slots=1;
 cast_ok=0;do_oraclebattle(&ch,"heal light ally");assert(casting==1&&!s.saved.oracle_battle_uses[2]);cast_ok=1;
 do_oraclebattle(&ch,"heal light ally");do_oraclebattle(&ch,"heal light ally");do_oraclebattle(&ch,"heal light ally");assert(casting==3&&s.saved.oracle_battle_uses[2]==2);
 s.saved.oracle_battle_day=time(NULL)-SECS_PER_MUD_DAY;do_oraclebattle(&ch,"battlecry");assert(s.saved.oracle_battle_uses[0]==1&&s.saved.oracle_battle_uses[2]==0);
 return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='oracle-battle-') as tmp:
    c = Path(tmp)/'test.c'; exe = Path(tmp)/'test'
    c.write_text(prelude+command+main)
    subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-I',str(root/'src'),str(c),str(root/'src/oracle.c'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
print('Battle command: group bonus, refresh, separate pools, save failure and healer checks passed.')
