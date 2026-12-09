#!/usr/bin/env python3
"""Run the production Oracle premade choices through every normal level."""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
premade = (root / 'src/premadebuilds.c').read_text()
start = premade.index('static const int oracle_premade_spells')
end = premade.index('void levelup_oracle(', start)
production = premade[start:end]
assert 'case CLASS_ORACLE:\n    levelup_oracle(ch, level, TRUE);' in premade
classes = (root / 'src/class.c').read_text()
spells = sorted(set(re.findall(r'\bSPELL_[A-Z0-9_]+\b', production)))
assignments = {}
for spell, level in re.findall(r'spell_assignment\(CLASS_CLERIC,\s*(SPELL_\w+),\s*(\d+)\)', classes):
    assignments.setdefault(spell, set()).add(int(level))
rows = re.findall(r'\{(SPELL_[^}]+)\}', production.split('static void', 1)[0])
assert len(rows) == 9
for circle, row in enumerate(rows, 1):
    for spell in re.findall(r'SPELL_\w+', row):
        assert 2 * circle - 1 in assignments.get(spell, ()), (circle, spell, assignments.get(spell))
constants = (root / 'src/constants.c').read_text()
known = constants[constants.index('const int sorcerer_known['):]
known = known[:known.index('\n};') + 3]
spell_enum = 'enum { SPELL_SENTINEL = 0, ' + ', '.join(spells) + ', SPELL_COUNT };\n'
preamble = r'''
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <assert.h>
#include "oracle.h"
#define TOP_CIRCLE 9
#define NUM_CIRCLES 10
#define CLASS_ORACLE 1
#define MIN(a,b) ((a)<(b)?(a):(b))
#define FALSE 0
struct saved { int oracle_revelations[6], oracle_mystery, oracle_curse, oracle_weapon_family; };
struct player_special { struct saved saved; };
struct char_data { struct player_special *player_specials; int level; int known[SPELL_COUNT]; };
struct spell_info_type { const char *name; } spell_info[SPELL_COUNT];
static int circles[SPELL_COUNT];
static int life_bonus[SPELL_COUNT];
static int send_to_char(struct char_data *ch,const char *fmt,...) { (void)ch; (void)fmt; return 0; }
static bool is_a_known_spell(struct char_data *ch,int cl,int spell) {
  (void)cl; return ch->known[spell] || (life_bonus[spell] && ch->level >= 2*life_bonus[spell]+1);
}
static int count_known_spells_by_circle(struct char_data *ch,int cl,int circle) {
  int i,n=0;(void)cl;for(i=0;i<SPELL_COUNT;i++) if(ch->known[i] && circles[i]==circle && !(life_bonus[i] && ch->level >= 2*life_bonus[i]+1)) n++;return n;
}
static bool known_spells_add(struct char_data *ch,int cl,int spell,bool loading) {
  (void)cl;(void)loading;
  if (!circles[spell] || circles[spell] > (ch->level < 2 ? 1 : ch->level/2) || is_a_known_spell(ch,cl,spell)) return false;
  ch->known[spell]=1; return true;
}
'''
setup = '\n'.join(f'circles[{s}]={circle};' for circle,row in enumerate(rows,1) for s in re.findall(r'SPELL_\w+',row))
main = r'''
int main(void) {
  struct player_special ps = {0}; struct char_data ch = {0};
  int level,circle; ch.player_specials=&ps;
  SETUP
  life_bonus[SPELL_CURE_LIGHT]=1;
  ps.saved.oracle_mystery=ORACLE_BATTLE; ps.saved.oracle_curse=ORACLE_LAME;
  ps.saved.oracle_revelations[0]=ORACLE_BATTLE_IRON_SKIN;
  for (level=1;level<=20;level++) {
    ch.level=level; advance_premade_oracle_choices(&ch,level,false);
    assert(ps.saved.oracle_mystery==ORACLE_LIFE && ps.saved.oracle_curse==ORACLE_HAUNTED);
    assert(oracle_choices_valid(ORACLE_LIFE, ORACLE_HAUNTED, level, ps.saved.oracle_revelations,
                                oracle_revelation_allowance(level), true));
    for(circle=1;circle<=9;circle++)
      if (count_known_spells_by_circle(&ch,CLASS_ORACLE,circle)!=sorcerer_known[level][circle]) {
        fprintf(stderr, "level %d circle %d: %d != %d\n",level,circle,count_known_spells_by_circle(&ch,CLASS_ORACLE,circle),sorcerer_known[level][circle]); return 1;
      }
  }
  assert(ps.saved.oracle_revelations[0]==ORACLE_LIFE_CHANNEL);
  assert(ps.saved.oracle_revelations[5]==ORACLE_LIFE_HEALING_HANDS);
  return 0;
}
'''.replace('SETUP', setup)
with tempfile.TemporaryDirectory(prefix='oracle-premade-') as td:
    source=Path(td)/'test.c';exe=Path(td)/'test'
    source.write_text(spell_enum+preamble+known+'\n'+production+main)
    subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-I',str(root/'src'),str(source),str(root/'src/oracle.c'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
print('Oracle premade: levels 1–20 have valid Life revelations and all available known-spell selections.')
