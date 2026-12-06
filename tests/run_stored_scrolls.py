#!/usr/bin/env python3
"""Exercise stored scroll recitation, including circle-zero spells."""
from pathlib import Path
import os
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / 'src/act.item.c').read_text()
start = source.index('void recite_scroll(')
recite = source[start:source.index('\n}', start) + 2]
harness = r'''
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#define MEDIUM_STRING 1024
#define NUM_CLASSES 2
#define MAX_SPELLS 10
#define ITEM_SCROLL 1
#define FEAT_IMPROVED_METAMAGIC_SCIENCE 1
#define ABILITY_USE_MAGIC_DEVICE 1
#define TAR_OBJ_INV 1
#define CAST_SCROLL 1
#define TRUE 1
#define TO_CHAR 1
#define TO_ROOM 2
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define HAS_FEAT(ch,f) ((ch)->meta_feat)
#define IS_SPELLCASTER_CLASS(i) 1
#define IS_SET(a,b) ((a)&(b))
#define STORED_SCROLLS(ch,s) ((ch)->scrolls[s])
#define USE_SWIFT_ACTION(ch) ((ch)->actions++)
struct obj_data { int unused; };
struct char_data { int meta_feat, scrolls[11], actions; struct obj_data *carrying; };
struct { int targets; const char *name; } spell_info[11];
static int circle, meta, check_result, checked_dc, cast_level, casts, saved;
static char output[2048];
static int parse_metamagic_for_consumables(struct char_data *ch,char **s,int x,int type) { return meta; }
static void half_chop(char *s,char *a,char *b) { char *p=strchr(s,' '); if (!p) { strcpy(a,s); *b=0; } else { memcpy(a,s,p-s); a[p-s]=0; strcpy(b,p+1); } }
static int find_skill_num(char *s) { return !strcmp(s,"continual light") ? 1 : !strcmp(s,"magic missile") ? 2 : 3; }
static struct char_data *get_char_room_vis(struct char_data *ch,char *s,void *p) { return ch; }
static struct obj_data *get_obj_in_list_vis(struct char_data *ch,char *s,void *p,struct obj_data *o) { return NULL; }
static void send_to_char(struct char_data *ch,const char *fmt,...) { va_list ap; va_start(ap,fmt); vsnprintf(output,sizeof(output),fmt,ap); va_end(ap); }
static int compute_spells_circle(struct char_data *ch,int i,int s,int m,int d) { return i ? 10 : circle; }
static void get_metamagic_description(int m,char *s,size_t n) { snprintf(s,n,"empowered"); }
static int calculate_metamagic_scroll_dc(int level,int m) { return 20+level; }
static int skill_check(struct char_data *ch,int s,int dc) { checked_dc=dc; return check_result; }
static int skill_roll(struct char_data *ch,int s) { return 0; }
static void act(const char *s,int x,struct char_data *ch,void *a,void *b,int c) {}
static void call_magic(struct char_data *ch,struct char_data *v,struct obj_data *o,int s,int m,int level,int type) { casts++; cast_level=level; }
static void save_char(struct char_data *ch,int x) { saved++; }
'''
main = r'''
int main(void) {
 struct char_data ch={0}; char a[]="me continual light", b[]="me magic missile", c[]="me unknown";
 spell_info[1].name="continual light"; spell_info[2].name="magic missile"; spell_info[3].name="unknown";
 ch.scrolls[1]=2; circle=0; recite_scroll(&ch,a);
 assert(casts==1 && cast_level==1 && ch.scrolls[1]==1 && ch.actions==1 && saved==1);
 ch.meta_feat=1; meta=1; recite_scroll(&ch,a);
 assert(casts==2 && checked_dc==20 && ch.scrolls[1]==0);
 ch.scrolls[2]=1; circle=2; check_result=-1; recite_scroll(&ch,b);
 assert(casts==2 && checked_dc==22 && ch.scrolls[2]==1);
 meta=0; ch.scrolls[3]=1; circle=10; recite_scroll(&ch,c);
 assert(casts==2 && ch.scrolls[3]==1 && strstr(output,"ERRRECITE1"));
 return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'test.c'
    path.write_text(harness + recite + main)
    exe = Path(tmp) / 'test'
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', str(path), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('PASS: stored scroll cantrips, metamagic DC, failed checks, and invalid circles')
