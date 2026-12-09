#!/usr/bin/env python3
"""Test Freezing Spells eligibility and post-mitigation damage handling."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
f=(root/'src/fight.c').read_text(); m=(root/'src/magic.c').read_text()
code=f[f.index('int oracle_waves_freeze_damage('):f.index('int oracle_nature_deal_damage(')]
expr=m[m.index('    bool waves_packet ='):m.index('    long waves_caster_id',m.index('    bool waves_packet ='))]
prelude=r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#include "oracle.h"
#define FALSE 0
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CLASS_ORACLE 1
#define CAST_SPELL 1
#define DAM_COLD 2
#define DAM_FIRE 3
#define PULSE_VIOLENCE 60
#define PASSES_PER_SEC 10
#define MAG_DAMAGE 1
#define MAG_AREAS 2
#define MAG_MASSES 4
#define MAG_GROUPS 8
#define MAG_LOOPS 16
#define IS_SET(v,mask) ((v)&(mask))
struct runtime {time_t oracle_waves_freezing_ready;bool oracle_waves_freezing_pending;long oracle_waves_freezing_target;};
struct char_data {struct runtime char_specials;long id;int level,npc,casting_class,epic_spell_depth,epic_cast_context,epic_spell_context,has_revelation;};
struct spell {int routines;} spell_info[2];
#define GET_ID(ch) ((ch)->id)
#define CLASS_LEVEL(ch,id) ((void)(id),(ch)->level)
#define IS_NPC(ch) ((ch)->npc)
#define GET_CASTING_CLASS(ch) ((ch)->casting_class)
#define ORACLE_HAS_WAVES_REVELATION(ch,id) ((void)(id),(ch)->has_revelation)
static int resist_percent;
static int compute_damtype_reduction(struct char_data *v,int e,struct char_data *c,int s){(void)v;(void)e;(void)c;(void)s;return resist_percent;}
'''
wrap='static bool eligible(struct char_data *ch, int dam, int element, int casttype, int spellnum) {\n'+expr+'return waves_packet;\n}\n'
main=r'''
int main(void){struct char_data c={0},v={0},other={0};
 c.level=12;c.has_revelation=1;c.casting_class=CLASS_ORACLE;c.epic_spell_depth=1;c.epic_cast_context=CAST_SPELL;c.epic_spell_context=1;v.id=4;other.id=5;spell_info[1].routines=MAG_DAMAGE;
 assert(eligible(&c,20,DAM_COLD,CAST_SPELL,1));
 assert(!eligible(&c,0,DAM_COLD,CAST_SPELL,1));assert(!eligible(&c,20,DAM_FIRE,CAST_SPELL,1));
 spell_info[1].routines=MAG_DAMAGE|MAG_AREAS;assert(!eligible(&c,20,DAM_COLD,CAST_SPELL,1));
 spell_info[1].routines=MAG_DAMAGE|MAG_LOOPS;assert(!eligible(&c,20,DAM_COLD,CAST_SPELL,1));
 spell_info[1].routines=MAG_DAMAGE;c.epic_spell_depth=2;assert(!eligible(&c,20,DAM_COLD,CAST_SPELL,1));c.epic_spell_depth=1;
 c.char_specials.oracle_waves_freezing_pending=1;c.char_specials.oracle_waves_freezing_target=v.id;
 assert(oracle_waves_freeze_damage(&c,&v,0,1,DAM_COLD,0)==0&&!c.char_specials.oracle_waves_freezing_ready);
 assert(oracle_waves_freeze_damage(&c,&other,20,1,DAM_COLD,0)==20);
 assert(oracle_waves_freeze_damage(&c,&v,20,1,DAM_COLD,1)==20);
 assert(oracle_waves_freeze_damage(&c,&v,20,1,DAM_COLD,0)==23&&c.char_specials.oracle_waves_freezing_ready>time(NULL));
 c.char_specials.oracle_waves_freezing_pending=1;assert(oracle_waves_freeze_damage(&c,&v,20,1,DAM_COLD,0)==20);
 c.char_specials.oracle_waves_freezing_ready=time(NULL)-1;resist_percent=50;assert(oracle_waves_freeze_damage(&c,&v,20,1,DAM_COLD,0)==22);
 c.char_specials.oracle_waves_freezing_pending=1;c.char_specials.oracle_waves_freezing_ready=time(NULL)-1;c.level=3;assert(oracle_waves_freeze_damage(&c,&v,20,1,DAM_COLD,0)==20);return 0;}
'''
with tempfile.TemporaryDirectory(prefix='waves-freezing-') as tmp:
 c=Path(tmp)/'test.c';exe=Path(tmp)/'test';c.write_text(prelude+code+wrap+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-I',str(root/'src'),str(c),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Freezing Spells: direct cold spells, mitigation, target and per-round limits passed.')
