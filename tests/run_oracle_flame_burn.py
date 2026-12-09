#!/usr/bin/env python3
"""Test native Burning Magic queue, turn resolution and safety filters."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/fight.c').read_text()
code=s[s.index('struct oracle_flame_burn {'):s.index('int legendary_combat_packet(')]
prelude=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <time.h>
#include "oracle.h"
#define TRUE 1
#define FALSE 0
#define CLASS_ORACLE 1
#define CAST_SPELL 1
#define CAST_INNATE 2
#define NOWHERE -1
#define ROOM_PEACEFUL 1
#define PULSE_VIOLENCE 60
#define PASSES_PER_SEC 10
#define SAVING_REFL 1
#define EVOCATION 1
#define SPELL_FIRE_BOLT 1
#define TYPE_UNDEFINED 0
#define DAM_FIRE 1
#define MOB_NOTDEADYET 1
#define PLR_NOTDEADYET 1
struct runtime {int oracle_flame_burning_disabled;time_t oracle_flame_burning_ready;};
struct char_data {struct runtime char_specials;int npc,level,hit,room,flags,epic_spell_depth,epic_cast_context,epic_spell_context,casting_class,revelation;long id;};
#define CREATE(v,t,n) ((v)=calloc((n),sizeof(t)))
#define IS_NPC(ch) ((ch)->npc)
#define GET_ID(ch) ((ch)->id)
#define GET_HIT(ch) ((ch)->hit)
#define GET_CHA_BONUS(ch) 2
#define CLASS_LEVEL(ch,id) ((void)(id),(ch)->level)
#define GET_CASTING_CLASS(ch) ((ch)->casting_class)
#define ORACLE_HAS_FLAME_REVELATION(ch,id) ((void)(id),(ch)->revelation)
#define IN_ROOM(ch) ((ch)->room)
#define ROOM_FLAGGED(room,flag) ((void)(room),(void)(flag),0)
#define DEAD(ch) ((ch)->hit<=0)
#define MOB_FLAGGED(ch,flag) ((ch)->flags&(flag))
#define PLR_FLAGGED(ch,flag) ((ch)->flags&(flag))
static struct char_data *chars[8];
static int saves,applications;
static struct char_data *find_char(long id){int i;for(i=0;i<8;i++)if(chars[i]&&chars[i]->id==id)return chars[i];return 0;}
bool oracle_flame_fire_spell(int spell){return spell==1;}
static int aoeOK(struct char_data *a,struct char_data *b,int s){(void)a;(void)b;(void)s;return 1;}
static int savingthrow_flatdc(struct char_data *a,struct char_data *b,int c,int d,int e,int f,int g,int h){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;return saves;}
static int dice(int n,int sides){(void)sides;return n*6;}
static int damage(struct char_data *a,struct char_data *b,int n,int c,int d,int e){(void)a;(void)c;(void)d;(void)e;b->hit-=n;applications++;return 0;}
'''
main=r'''
int main(void){struct char_data src={0},v={0},other={0};
 src.id=1;src.level=11;src.hit=100;src.room=1;src.epic_spell_depth=1;src.epic_cast_context=CAST_SPELL;src.epic_spell_context=1;src.casting_class=CLASS_ORACLE;src.revelation=1;
 v.id=2;v.npc=1;v.hit=50;v.room=1;other.id=3;other.npc=1;other.hit=50;other.room=1;chars[0]=&src;chars[1]=&v;chars[2]=&other;
 oracle_flame_burning_hit(&src,&v,0);assert(!oracle_flame_burns);
 oracle_flame_burning_hit(&src,&v,5);assert(oracle_flame_burns&&oracle_flame_burns->dice_count==2);
 oracle_flame_burning_hit(&src,&other,5);assert(oracle_flame_burns&&!oracle_flame_burns->next);
 oracle_flame_burning_turn(&other);assert(!applications);
 oracle_flame_burning_turn(&v);assert(applications==1&&v.hit==38&&!oracle_flame_burns);
 src.char_specials.oracle_flame_burning_ready=0;saves=1;oracle_flame_burning_hit(&src,&v,1);oracle_flame_burning_turn(&v);assert(applications==1&&!oracle_flame_burns);
 saves=0;src.char_specials.oracle_flame_burning_ready=0;oracle_flame_burning_hit(&src,&v,1);v.room=2;oracle_flame_burning_turn(&v);assert(applications==1&&!oracle_flame_burns);
 src.epic_cast_context=CAST_INNATE;src.char_specials.oracle_flame_burning_ready=0;oracle_flame_burning_hit(&src,&v,1);assert(!oracle_flame_burns);
 return 0;}
'''
with tempfile.TemporaryDirectory(prefix='flame-burn-') as tmp:
 c=Path(tmp)/'test.c';exe=Path(tmp)/'test';c.write_text(prelude+code+main)
 subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-I',str(root/'src'),str(c),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('Burning Magic: eligible hits, first target, delayed resolution and saves passed.')
