#!/usr/bin/env python3
"""Exercise production study boost assignment, undo and final application."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
source = (root / 'src/study.c').read_text()
start = source.index('void use_boost_point(')
assignment = source[start:source.index('\n}',start)+2]
start = source.index('  // assign boost choice\n')
end = source.index('\n  for (i = 0; i < NUM_CLASSES;', start)
finalize = source[start:end]
code = r'''
#include <assert.h>
#include <stddef.h>
struct descriptor_data;
struct char_data {struct descriptor_data *desc; int remaining,chosen[6],stat[6],trains;};
struct descriptor_data {struct char_data *character;};
struct level_data {int boosts[6];};
static const char *ability_score_names[]={"str","dex","con","int","wis","cha"};
#define GET_LEVELUP_BOOST_STATS(c,i) ((c)->chosen[i])
#define GET_LEVELUP_BOOSTS(c) ((c)->remaining)
#define GET_LEVELUP_SKILL_POINTS(c) ((c)->trains)
#define LEVELUP(c) ((struct level_data *)(void *)(c)->chosen)
#define GET_REAL_STR(c) ((c)->stat[0])
#define GET_REAL_DEX(c) ((c)->stat[1])
#define GET_REAL_CON(c) ((c)->stat[2])
#define GET_REAL_INT(c) ((c)->stat[3])
#define GET_REAL_WIS(c) ((c)->stat[4])
#define GET_REAL_CHA(c) ((c)->stat[5])
#define TRUE 1
#define NRM 0
static void send_to_char(struct char_data *c,const char *s,...) {(void)c;(void)s;}
static void mudlog(int a,int b,int c,const char *s,...) {(void)a;(void)b;(void)c;(void)s;}
static void main_boosts_disp_menu(struct descriptor_data *d) {(void)d;}
''' + assignment + r'''
static void finalize(struct char_data *ch) {
''' + finalize + r'''
}
int main(void) {
 struct char_data ch={0};struct descriptor_data d={&ch};ch.desc=&d;ch.remaining=2;
 use_boost_point(&ch,0);assert(ch.remaining==1 && ch.chosen[0]==1);
 use_boost_point(&ch,1);assert(!ch.remaining && ch.chosen[1]==1);
 use_boost_point(&ch,0);assert(ch.remaining==1 && !ch.chosen[0]);
 use_boost_point(&ch,2);assert(!ch.remaining && ch.chosen[1] && ch.chosen[2]);
 use_boost_point(&ch,3);assert(!ch.remaining && !ch.chosen[3]);
 use_boost_point(&ch,6);assert(!ch.remaining);
 finalize(&ch);assert(ch.stat[0]==0 && ch.stat[1]==1 && ch.stat[2]==1);
 { struct char_data mage={0};struct descriptor_data md={&mage};mage.desc=&md;mage.remaining=2;mage.stat[3]=15;
   use_boost_point(&mage,3);assert(mage.trains==1 && mage.remaining==1);
   use_boost_point(&mage,3);assert(mage.trains==0 && mage.remaining==2);
   use_boost_point(&mage,3);mage.trains=0;use_boost_point(&mage,3);
   assert(mage.chosen[3]==1 && mage.remaining==1);
 }
 return 0;
}
'''
with tempfile.TemporaryDirectory() as directory:
    source_file=Path(directory)/'study.c'; binary=Path(directory)/'study'
    source_file.write_text(code)
    subprocess.run(['cc','-std=gnu99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-pie','-no-pie',str(source_file),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print('PASS: multiple study boosts, undo, validation and applying both choices')
