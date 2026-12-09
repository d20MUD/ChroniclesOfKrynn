#!/usr/bin/env python3
"""Exercise Stone Iron Skin in the native damage reduction selector."""
from pathlib import Path
import subprocess, tempfile
root = Path(__file__).resolve().parents[1]
s = (root / 'src/fight.c').read_text()
start = s.index('static int apply_damage_reduction_epic(', s.index('bool weapon_bypasses_dr('))
code = s[start:s.index('#define MAX_PSN_LVL', start)]
prelude = r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#define TRUE 1
#define FALSE 0
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
#define DAM_BLUDGEON 11
#define DAM_PUNCTURE 10
#define DAM_SLICE 9
#define DAM_FIRE 3
#define CHURCH_DR 1
#define ED_DR 1
#define DR_BYPASS_CAT_UNUSED 0
#define DR_BYPASS_CAT_MATERIAL 1
#define MATERIAL_ADAMANTINE 1
#define SPELL_DEFENDING_BONE 21
#define AFFECT_EPIC_RUIN 22
#define SKILL_CRUSHING_BLOW 23
#define SKILL_SHATTERING_STRIKE 24
#define TOP_SPELL_DEFINE 2300
struct obj_data {int material;};
struct damage_reduction_type {int amount,max_damage,spell,bypass_cat[3],bypass_val[3];struct damage_reduction_type *next;};
struct runtime {time_t oracle_stone_iron_until;int oracle_stone_iron_remaining;};
struct char_data {struct runtime char_specials;struct damage_reduction_type *dr;int critical,sneak;};
#define GET_DR(ch) ((ch)->dr)
#define HIT_BY_CRITICAL(ch) ((ch)->critical)
#define HIT_BY_SNEAK_ATTACK(ch) ((ch)->sneak)
#define MONK_TYPE(ch) 0
static int religion_blessing_value(struct char_data *c,int x){(void)c;(void)x;return 0;}
static int compute_damage_reduction(struct char_data *c,int x){(void)c;(void)x;return 0;}
static int epic_destiny_bonus(struct char_data *c,int a,int b){(void)c;(void)a;(void)b;return 0;}
static int epic_destiny_undead_dr(struct char_data *v,struct char_data *c,struct obj_data *w,int a){(void)v;(void)c;(void)w;(void)a;return 0;}
static int weapon_bypasses_dr(struct obj_data *w,struct damage_reduction_type *d,struct char_data *c,int a){(void)c;(void)a;return w&&d->bypass_cat[0]==DR_BYPASS_CAT_MATERIAL&&w->material==d->bypass_val[0];}
static int final_batch_other_dr(struct char_data *c){(void)c;return 0;}
static int affected_by_spell(struct char_data *c,int x){(void)c;(void)x;return 0;}
static int is_bare_handed(struct char_data *c){(void)c;return 1;}
static int is_monk_weapon(struct obj_data *w){(void)w;return 0;}
static int get_monk_dr_bypass(struct char_data *c){(void)c;return 0;}
static int epic_rage_penetration(struct char_data *c,int x){(void)c;(void)x;return 0;}
static const char *get_wearoff(int x){(void)x;return 0;}
static void affect_from_char(struct char_data *c,int x){(void)c;(void)x;}
static void send_to_char(struct char_data *c,const char *s,...){(void)c;(void)s;}
static void send_combat_roll_info(struct char_data *c,const char *s,...){(void)c;(void)s;}
'''
main = r'''
int main(void){struct char_data a={0},v={0};struct obj_data adamantine={MATERIAL_ADAMANTINE};struct damage_reduction_type other={0};
 v.char_specials.oracle_stone_iron_until=time(NULL)+60;v.char_specials.oracle_stone_iron_remaining=12;
 assert(apply_damage_reduction(&a,&v,NULL,30,0,0)==20&&v.char_specials.oracle_stone_iron_remaining==2);
 other.amount=5;other.max_damage=-1;v.dr=&other;
 assert(apply_damage_reduction(&a,&v,NULL,30,0,0)==25&&v.char_specials.oracle_stone_iron_remaining==2);
 v.dr=NULL;assert(apply_damage_reduction(&a,&v,&adamantine,30,0,0)==30&&v.char_specials.oracle_stone_iron_remaining==2);
 assert(apply_damage_reduction_typed(&a,&v,30,0,DAM_FIRE)==30&&v.char_specials.oracle_stone_iron_remaining==2);
 assert(apply_damage_reduction_typed(&a,&v,30,0,DAM_BLUDGEON)==28&&!v.char_specials.oracle_stone_iron_remaining&&!v.char_specials.oracle_stone_iron_until);
 v.char_specials.oracle_stone_iron_until=time(NULL)-1;v.char_specials.oracle_stone_iron_remaining=10;
 assert(apply_damage_reduction(&a,&v,NULL,30,0,0)==30);return 0;}
'''
with tempfile.TemporaryDirectory(prefix='stone-dr-') as tmp:
 c=Path(tmp)/'test.c';exe=Path(tmp)/'test';c.write_text(prelude+code+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',str(c),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Stone Iron Skin: caps, competition, adamantine, damage types and expiry passed.')
