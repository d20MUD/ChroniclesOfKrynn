#!/usr/bin/env python3
"""Test native Heavens charge consumption and typed ward increments."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/magic.c').read_text()
code=s[s.index('static int oracle_heavens_save_location('):s.index('static int savingthrow_resolve(')]
prelude=r'''
#include <assert.h>
#include <time.h>
#define SAVING_FORT 1
#define SAVING_REFL 2
#define SAVING_WILL 3
#define SAVING_POISON 4
#define APPLY_SAVING_FORT 1
#define APPLY_SAVING_REFL 2
#define APPLY_SAVING_WILL 3
#define APPLY_SAVING_POISON 4
#define APPLY_SAVING_DEATH 5
#define BONUS_TYPE_INSIGHT 1
#define BONUS_TYPE_RESISTANCE 2
#define ENCHANTMENT 3
struct runtime {time_t oracle_heavens_insight_until,oracle_heavens_ward_until;};
struct char_data {struct runtime char_specials;int is_final,insight,resistance;};
#define ORACLE_HEAVENS_FINAL(ch) ((ch)->is_final)
static void send_to_char(struct char_data *v,const char *s,...){(void)v;(void)s;}
static int epic_typed_increment(struct char_data *v,int loc,int specific,int kind,int amount){int old=kind==BONUS_TYPE_INSIGHT?v->insight:v->resistance;(void)loc;(void)specific;return amount>old?amount-old:0;}
static int is_spell_mind_affecting(int effect){return effect==10;}
static int is_fear_spell(int effect){return effect==11;}
'''
main=r'''
int main(void){struct char_data ch={0};
 ch.char_specials.oracle_heavens_insight_until=time(NULL)+10;
 assert(oracle_heavens_insight_consume(&ch,SAVING_FORT)==2&&!ch.char_specials.oracle_heavens_insight_until);
 assert(!oracle_heavens_insight_consume(&ch,SAVING_FORT));
 ch.insight=3;ch.char_specials.oracle_heavens_insight_until=time(NULL)+10;
 assert(!oracle_heavens_insight_consume(&ch,SAVING_REFL)&&!ch.char_specials.oracle_heavens_insight_until);
 ch.char_specials.oracle_heavens_ward_until=time(NULL)+10;
 assert(!oracle_heavens_ward_increment(&ch,SAVING_WILL,12,0));
 assert(oracle_heavens_ward_increment(&ch,SAVING_WILL,10,0)==2);
 assert(oracle_heavens_ward_increment(&ch,SAVING_WILL,11,0)==2);
 assert(oracle_heavens_ward_increment(&ch,SAVING_WILL,12,ENCHANTMENT)==2);
 ch.resistance=3;assert(!oracle_heavens_ward_increment(&ch,SAVING_WILL,10,0));
 ch.resistance=0;ch.is_final=1;assert(!oracle_heavens_ward_increment(&ch,SAVING_WILL,10,0));
 ch.is_final=0;ch.char_specials.oracle_heavens_ward_until=time(NULL)-1;
 assert(!oracle_heavens_ward_increment(&ch,SAVING_WILL,10,0));return 0;}
'''
with tempfile.TemporaryDirectory(prefix='heavens-saves-') as tmp:
 c=Path(tmp)/'test.c';exe=Path(tmp)/'test';c.write_text(prelude+code+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',str(c),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Heavens saves: charge consumption, eligible effects and nonstacking passed.')
