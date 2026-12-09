#!/usr/bin/env python3
"""Test class-bound Oracle slot extraction using the native implementation."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/spell_prep.c').read_text()
source=s[s.index('int spell_prep_gen_extract_by_class('):s.index('/**\n * spell_prep_gen_extract -')]
prelude=r'''
#include <assert.h>
#include <stdbool.h>
#define CLASS_ORACLE 1
#define CLASS_SUMMONER 2
#define CLASS_CLERIC 3
#define CLASS_INQUISITOR 4
#define CLASS_UNDEFINED -1
#define NUM_CLASSES 8
#define TOP_CIRCLE 9
#define INVALID_PREP_TIME -1
#define DOMAIN_UNDEFINED 0
#define METAMAGIC_NONE 0
#define FEAT_AUTOMATIC_SILENT_SPELL 1
#define FEAT_AUTOMATIC_STILL_SPELL 2
#define METAMAGIC_SILENT 1
#define METAMAGIC_STILL 2
#define FALSE 0
struct char_data { int level,epic_shared_spell; };
static int known=1,slots=1,used,added;
#define CLASS_LEVEL(ch,cl) ((void)(cl),(ch)->level)
#define GET_1ST_DOMAIN(ch) ((void)(ch),0)
#define HAS_FEAT(ch,f) ((void)(ch),(void)(f),0)
#define REMOVE_BIT(var,bit) ((var)&=~(bit))
static int compute_spells_circle(struct char_data *ch,int c,int s,int m,int d) {(void)ch;(void)c;(void)s;(void)m;(void)d;return 2;}
static int is_a_known_spell(struct char_data *ch,int c,int s) {(void)ch;(void)c;(void)s;return known;}
static int compute_slots_by_circle(struct char_data *ch,int c,int n) {(void)ch;(void)c;(void)n;return slots;}
static int count_total_slots(struct char_data *ch,int c,int n) {(void)ch;(void)c;(void)n;return used;}
static int compute_spells_prep_time(struct char_data *ch,int c,int n,int d) {(void)ch;(void)c;(void)n;(void)d;return 4;}
static void innate_magic_add(struct char_data *ch,int c,int n,int m,int p,int d) {(void)ch;(void)c;(void)n;(void)m;(void)p;(void)d;added++;}
static int is_spell_in_collection(struct char_data *ch,int c,int s,int m) {(void)ch;(void)c;(void)s;(void)m;return 0;}
static int collection_remove_by_class(struct char_data *ch,int c,int s,int m) {(void)ch;(void)c;(void)s;(void)m;return 0;}
static int is_domain_spell_of_ch(struct char_data *ch,int s) {(void)ch;(void)s;return 0;}
static void prep_queue_add(struct char_data *ch,int c,int s,int m,int p,int d) {(void)ch;(void)c;(void)s;(void)m;(void)p;(void)d;}
'''
main=r'''
int main(void) { struct char_data ch={7,0};
 assert(spell_prep_gen_extract_by_class(&ch,CLASS_ORACLE,12,0)==CLASS_ORACLE&&added==1);
 used=1;assert(spell_prep_gen_extract_by_class(&ch,CLASS_ORACLE,12,0)==CLASS_UNDEFINED&&added==1);
 used=0;known=0;assert(spell_prep_gen_extract_by_class(&ch,CLASS_ORACLE,12,0)==CLASS_UNDEFINED&&added==1);
 known=1;ch.level=0;assert(spell_prep_gen_extract_by_class(&ch,CLASS_ORACLE,12,0)==CLASS_UNDEFINED&&added==1);
 return 0; }
'''
with tempfile.TemporaryDirectory(prefix='oracle-slot-') as tmp:
 c=Path(tmp)/'test.c'; exe=Path(tmp)/'test';c.write_text(prelude+source+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',str(c),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Oracle class-bound slot extraction: known spells, availability and class levels passed.')
