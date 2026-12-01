#!/usr/bin/env python3
"""Exercise the real vnumreview formatter and zone authorization in isolation."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
wizard = (root / 'src/act.wizard.c').read_text()
block = wizard[wizard.index('enum vnumreview_type'):wizard.index('#define ZOCMD zone_table')]
oasis = (root / 'src/oasis.c').read_text()
access = oasis[oasis.index('int can_edit_zone('):oasis.index('\nvoid send_cannot_edit(', oasis.index('int can_edit_zone('))]
source = r'''
#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "comm.h"
#include "act.h"
#include "oasis.h"
#include "shop.h"
#include "quest.h"
#include "dg_scripts.h"
#include "genolc.h"
#include <assert.h>
#include <stdarg.h>
#undef ACMD
#define ACMD(name) void name(struct char_data *ch,const char *argument,int cmd,int subcmd)
struct player_special_data dummy_mob;
void basic_mud_log(const char *fmt,...) { (void)fmt; }
static struct room_data rooms[3]; struct room_data *world=rooms; room_rnum top_of_world=1;
static struct zone_data zones[1]; struct zone_data *zone_table=zones; zone_rnum top_of_zone_table=0;
static struct index_data mobs[2],objects[1],triggers[2];
struct index_data *mob_index=mobs,*obj_index=objects,**trig_index;
mob_rnum top_of_mobt=1;obj_rnum top_of_objt=-1;int top_of_trigt=1;
static struct shop_data shops[11];struct shop_data *shop_index=shops;int top_shop=10;
static struct aq_data quests[3];struct aq_data *aquest_table=quests;qst_rnum total_quests=3;
static char output[8192];
size_t send_to_char(struct char_data *ch,const char *fmt,...)
{ va_list ap;int n;size_t len=strlen(output);(void)ch;va_start(ap,fmt);n=vsnprintf(output+len,sizeof(output)-len,fmt,ap);va_end(ap);return n>0?(size_t)n:0; }
int is_name(const char *name,const char *namelist) { return name && namelist && !strcmp(name,namelist); }
zone_rnum real_zone(zone_vnum zone) { return zone==12?0:NOWHERE; }
room_vnum genolc_zone_bottom(zone_rnum zone) { return zone_table[zone].bot; }
void send_cannot_edit(struct char_data *ch,zone_vnum zone) { (void)zone;send_to_char(ch,"denied\r\n"); }
'''
source += '\n' + access + '\n' + block + r'''
int main(void)
{
  struct char_data ch={0};struct player_special_data ps={0};struct descriptor_data desc={0};int i;
  ch.player_specials=&ps;ch.desc=&desc;ch.player.name="builder";GET_LEVEL((&ch))=LVL_BUILDER;GET_OLC_ZONE((&ch))=NOWHERE;
  IN_ROOM((&ch))=0;zones[0].number=12;zones[0].bot=1200;zones[0].top=1210;zones[0].builders="builder";
  rooms[0].number=1200;rooms[1].number=1205;rooms[0].zone=0;
  mobs[0].vnum=1210;mobs[1].vnum=1202;
  for(i=0;i<11;i++) shops[i].vnum=1200+i;
  trig_index=malloc(sizeof(*trig_index));assert(trig_index);
  triggers[0].vnum=1200;trig_index[0]=&triggers[0];
  quests[0].vnum=1206;quests[1].vnum=1203;quests[2].vnum=1203;
  do_vnumreview(&ch,"",0,0);
  assert(!strcmp(output,"Available vnums in zone 12 (1200-1210):\r\n"
    "Rooms: 1201-1204, 1206-1210\r\nMobs: 1200-1201, 1203-1209\r\n"
    "Objs: 1200-1210\r\nShops: none\r\nTriggers: 1201-1210\r\n"
    "Quests: 1200-1202, 1204-1205, 1207-1210\r\n"));
  output[0]=0;top_of_trigt=0;do_vnumreview(&ch,"",0,0);assert(strstr(output,"Triggers: 1200-1210\r\n"));
  top_of_trigt=1;
  output[0]=0;zones[0].builders="other";do_vnumreview(&ch,"",0,0);assert(!strcmp(output,"denied\r\n"));
  output[0]=0;GET_OLC_ZONE((&ch))=12;do_vnumreview(&ch,"",0,0);assert(strstr(output,"Rooms: 1201-1204"));
  output[0]=0;SET_BIT_AR(zones[0].zone_flags,ZONE_NOBUILD);do_vnumreview(&ch,"",0,0);assert(!strcmp(output,"denied\r\n"));
  REMOVE_BIT_AR(zones[0].zone_flags,ZONE_NOBUILD);output[0]=0;GET_LEVEL((&ch))=LVL_IMMORT-1;do_vnumreview(&ch,"",0,0);assert(!*output);
  GET_LEVEL((&ch))=LVL_BUILDER;IN_ROOM((&ch))=NOWHERE;do_vnumreview(&ch,"",0,0);assert(strstr(output,"no valid zone"));
  output[0]=0;IN_ROOM((&ch))=0;zones[0].bot=2147483646;zones[0].top=2147483647;
  mobs[0].vnum=2147483646;mobs[1].vnum=2147483647;
  do_vnumreview(&ch,"",0,0);assert(strstr(output,"Rooms: 2147483646-2147483647\r\n") && strstr(output,"Mobs: none\r\n"));
  output[0]=0;zones[0].bot=1202;zones[0].top=1203;mobs[0].vnum=1210;mobs[1].vnum=1202;do_vnumreview(&ch,"",0,0);
  assert(strstr(output,"Mobs: 1203\r\n") && strstr(output,"Quests: 1202\r\n"));
  free(trig_index);puts("PASS: vnumreview zone access, bounds, all indexes, gaps and full ranges");return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='vnumreview-') as tmp:
    src=Path(tmp)/'test.c'; binary=Path(tmp)/'test';src.write_text(source)
    subprocess.run(['cc','-std=gnu99','-Wall','-Wextra','-Werror','-Wno-unused-parameter','-Wno-sign-compare','-fsanitize=address,undefined','-fno-pie','-no-pie','-Isrc',str(src),'-o',str(binary)],cwd=root,check=True)
    subprocess.run([str(binary)],cwd=root,check=True)
