#!/usr/bin/env python3
"""Exercise the production room capture and housing logic with live C structs."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]


def extract(path, signature):
    source = (root / path).read_text()
    start = source.index(signature)
    brace = source.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        if source[end] == '{':
            depth += 1
        elif source[end] == '}':
            depth -= 1
        end += 1
    return source[start:end]


source = r'''
#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "comm.h"
#include "handler.h"
#include <assert.h>
void basic_mud_log(const char *fmt, ...) { (void)fmt; }
struct player_special_data dummy_mob;
static struct room_data rooms[4];
struct room_data *world=rooms;
room_rnum top_of_world=3;
struct home_room { long house, id; };
static struct home_room home={42,99};
static struct home_room *room_record(room_vnum v) { return v==303 ? &home : NULL; }
static room_vnum exterior(long house) { assert(house==42);return 999; }
'''
source += extract('src/players.c', 'static void capture_login_room(')
source += '\n' + extract('src/housing.c', 'void housing_capture_location(')
source += r'''
static int saved_room,extracted;
bool return_all_eidolon_gear(struct char_data *ch) { (void)ch;return true; }
void mudlog(int type,int level,int file,const char *fmt,...) { (void)type;(void)level;(void)file;(void)fmt; }
void stop_fighting(struct char_data *ch) { FIGHTING(ch)=NULL; }
const char *act(const char *s,int hide,struct char_data *ch,struct obj_data *obj,void *vict,int type)
{ (void)hide;(void)ch;(void)obj;(void)vict;(void)type;return s; }
void char_to_room(struct char_data *ch,room_rnum room) { IN_ROOM(ch)=room; }
void char_from_room(struct char_data *ch) { IN_ROOM(ch)=NOWHERE; }
void cleanup_supply_slots(struct char_data *ch) { (void)ch; }
void save_char_pets(struct char_data *ch) { (void)ch; }
void dismiss_all_followers(struct char_data *ch) { (void)ch; }
void save_char(struct char_data *ch,int mode)
{ (void)mode;capture_login_room(ch);housing_capture_location(ch);saved_room=GET_LOADROOM(ch); }
bool Crash_rentsave(struct char_data *ch,int cost) { (void)ch;(void)cost;return true; }
void Crash_crashsave(struct char_data *ch) { (void)ch; }
void Crash_idlesave(struct char_data *ch) { (void)ch; }
size_t send_to_char(struct char_data *ch,const char *s,...) { (void)ch;(void)s;return 0; }
struct config_data config_info;
void add_llog_entry(struct char_data *ch,int type) { (void)ch;(void)type; }
void extract_char(struct char_data *ch) { (void)ch;++extracted; }
'''
source += '\n' + extract('src/comm.c', 'static void extract_linkdead_player(struct char_data *ch)\n{')
source += '\n' + extract('src/limits.c', 'void check_idling(struct char_data *ch)\n{')
source += r'''
int main(void) {
  struct char_data ch={0};struct player_special_data ps={0};struct descriptor_data desc={0};
  ch.player_specials=&ps;rooms[0].number=101;rooms[1].number=102;
  rooms[2].number=303;rooms[3].number=404;
  GET_WAS_IN((&ch))=NOWHERE;IN_ROOM((&ch))=3;
  capture_login_room(&ch);housing_capture_location(&ch);
  assert(GET_LOADROOM((&ch))==404 && !ps.housing_house_id);
  IN_ROOM((&ch))=1;GET_WAS_IN((&ch))=3;
  capture_login_room(&ch);assert(GET_LOADROOM((&ch))==404);
  GET_WAS_IN((&ch))=2;capture_login_room(&ch);housing_capture_location(&ch);
  assert(GET_LOADROOM((&ch))==999 && ps.housing_house_id==42 && ps.housing_room_id==99);
  SET_BIT_AR(PLR_FLAGS((&ch)),PLR_LOADROOM);GET_LOADROOM((&ch))=777;
  IN_ROOM((&ch))=3;capture_login_room(&ch);assert(GET_LOADROOM((&ch))==777);
  REMOVE_BIT_AR(PLR_FLAGS((&ch)),PLR_LOADROOM);IN_ROOM((&ch))=NOWHERE;
  capture_login_room(&ch);housing_capture_location(&ch);assert(GET_LOADROOM((&ch))==777);
  IN_ROOM((&ch))=3;GET_WAS_IN((&ch))=NOWHERE;ch.player.name="Tester";
  extract_linkdead_player(&ch);
  assert(extracted==1 && IN_ROOM((&ch))==3 && saved_room==404);
  IN_ROOM((&ch))=1;GET_WAS_IN((&ch))=2;extract_linkdead_player(&ch);
  assert(extracted==2 && saved_room==999 && ps.housing_house_id==42);
  IN_ROOM((&ch))=1;GET_WAS_IN((&ch))=3;ch.desc=&desc;desc.character=&ch;
  CONFIG_IDLE_VOID=1;CONFIG_IDLE_RENT_TIME=2;CONFIG_FREE_RENT=1;ch.char_specials.timer=3;
  check_idling(&ch);assert(extracted==3 && IN_ROOM((&ch))==3 && GET_WAS_IN((&ch))==NOWHERE);
  save_char(&ch,0);assert(saved_room==404);
  puts("PASS: normal room, idle void, housing, explicit load room and NOWHERE capture");
  return 0;
}
'''

with tempfile.TemporaryDirectory(prefix='login-room-') as tmp:
    path = Path(tmp) / 'test.c'
    binary = Path(tmp) / 'test'
    path.write_text(source)
    subprocess.run(['cc', '-std=gnu99', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-pie', '-no-pie',
                    '-I', str(root / 'src'), str(path), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
