#!/usr/bin/env python3
"""Native race/creation/QEDIT guards plus idempotent help installation in MySQL."""
from clan_database import ROOT, database
import subprocess

def function(path, signature):
    text=(ROOT/path).read_text();start=text.index(signature)
    return text[start:text.index('\n}',start)+2]
qedit=(ROOT/'src/qedit.c').read_text();start=qedit.index('  case QEDIT_RACE:')
branch=qedit[start:qedit.index('  case QEDIT_FOLLOWER:',start)]
code=r'''
#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "oasis.h"
#include "quest.h"
#include "act.h"
#include <assert.h>
#include <errno.h>
struct race_data race_list[NUM_EXTENDED_RACES];
int has_unlocked_race(struct char_data *ch,int race) { (void)ch;(void)race;return TRUE; }
size_t write_to_output(struct descriptor_data *d,const char *fmt,...) { (void)d;(void)fmt;return 0; }
'''+function('src/race.c','bool race_is_available(')+r'''
static void parse_reward(struct descriptor_data *d,const char *arg)
{ int number=0;switch(QEDIT_RACE) {
'''+branch+r'''
} }
int main(void)
{
  struct descriptor_data d={0};struct oasis_olc_data olc={0};struct aq_data quest={0};struct char_data player={0};
  d.olc=&olc;olc.quest=&quest;
  race_list[RACE_HUMAN].is_pc=race_list[RACE_LICH].is_pc=race_list[RACE_VAMPIRE].is_pc=TRUE;
  assert(race_is_available(&player,RACE_HUMAN));
  assert(!race_is_available(&player,RACE_LICH) && !race_is_available(&player,RACE_VAMPIRE));
  assert(!race_is_available(&player,-1) && !race_is_available(&player,NUM_EXTENDED_RACES));
  parse_reward(&d,"45");assert(quest.race_reward==RACE_LICH);
  parse_reward(&d,"46");assert(quest.race_reward==RACE_VAMPIRE);
  parse_reward(&d,"-1");assert(quest.race_reward==-1);
  parse_reward(&d,"46junk");assert(quest.race_reward==-1);
  parse_reward(&d,"99999999999999999999999999999999");assert(quest.race_reward==-1);
  parse_reward(&d,"");assert(quest.race_reward==-1);
  puts("PASS: native race availability preserves human and blocks new undead races; QEDIT rejects malformed legacy destiny offer IDs");return 0;
}
'''
with database(()) as (tmp,socket,sql,client):
    source=tmp/'acquisition.c';source.write_text(code);binary=tmp/'acquisition'
    subprocess.run(['cc','-std=gnu90','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-pie','-no-pie','-Isrc',str(source),'-o',str(binary)],cwd=ROOT,check=True)
    subprocess.run([str(binary)],check=True)
    sql('CREATE TABLE help_entries(tag VARCHAR(80) PRIMARY KEY,category VARCHAR(40),entry LONGTEXT,min_level INT,max_level INT,auto_generated BOOL);CREATE TABLE help_keywords(help_tag VARCHAR(80),keyword VARCHAR(80),PRIMARY KEY(help_tag,keyword))')
    sql("INSERT INTO help_entries VALUES ('LICH','race','old racial reset',0,1000,TRUE),('RACE-LICH','race','old lich race',0,1000,TRUE)")
    migration=(ROOT/'sql/20261127_epic_destiny_help.sql').read_text();sql(migration)
    first=sql('SELECT * FROM help_entries ORDER BY tag;SELECT * FROM help_keywords ORDER BY help_tag,keyword')
    sql(migration);assert sql('SELECT * FROM help_entries ORDER BY tag;SELECT * FROM help_keywords ORDER BY help_tag,keyword')==first
    refresh=(ROOT/'sql/20261128_epic_destiny_phase7a_help.sql').read_text()
    sql(refresh);sql(refresh)
    assert sql('SELECT * FROM help_entries ORDER BY tag;SELECT * FROM help_keywords ORDER BY help_tag,keyword')==first
    actual=bytes.fromhex(sql("SELECT HEX(entry) FROM help_entries WHERE tag='DESTINY'")).decode()
    expected=(ROOT/'lib/text/help/epic_destiny.hlp').read_text().split('\n',2)[2].replace('\n','\r\n')
    assert actual==expected
    assert 'old racial reset' not in first and 'old lich race' not in first
    print('PASS: destiny help SQL is idempotent, matches the manual, and replaces legacy race guidance')
    paths=(ROOT/'sql/20261130_epic_destiny_paths_help.sql').read_text()
    death=(ROOT/'sql/20261130_epic_destiny_death_knight_help.sql').read_text()
    archmage=(ROOT/'sql/20261130_epic_destiny_archmage_help.sql').read_text()
    sql("SET SESSION sql_mode='NO_BACKSLASH_ESCAPES';"+paths+death+archmage)
    path_first=sql('SELECT tag,entry FROM help_entries ORDER BY tag;SELECT help_tag,keyword FROM help_keywords ORDER BY help_tag,keyword')
    sql("SET SESSION sql_mode='NO_BACKSLASH_ESCAPES';"+paths+death+archmage)
    assert sql('SELECT tag,entry FROM help_entries ORDER BY tag;SELECT help_tag,keyword FROM help_keywords ORDER BY help_tag,keyword')==path_first
    assert bytes.fromhex(sql("SELECT HEX(entry) FROM help_entries WHERE tag='DESTINY'")).decode()==expected
    for path in ('MIND','PRIMAL','TRICKSTER','CREATION','SEEKER','DEATH_KNIGHT','ARCHMAGE'):
        assert sql("SELECT COUNT(*) FROM help_entries WHERE tag='DESTINY_"+path+"'")=='1'
    print('PASS: seven path help entries install idempotently without changing general help, including no-backslash SQL mode')
    release=(ROOT/'sql/20261201_epic_destiny_archmage_release_help.sql').read_text()
    sql("SET SESSION sql_mode='NO_BACKSLASH_ESCAPES';"+release)
    released=sql('SELECT * FROM help_entries ORDER BY tag;SELECT * FROM help_keywords ORDER BY help_tag,keyword')
    sql("SET SESSION sql_mode='NO_BACKSLASH_ESCAPES';"+release)
    assert sql('SELECT * FROM help_entries ORDER BY tag;SELECT * FROM help_keywords ORDER BY help_tag,keyword')==released
    archmage_help=bytes.fromhex(sql("SELECT HEX(entry) FROM help_entries WHERE tag='DESTINY_ARCHMAGE'")).decode()
    assert 'New slots start spent' in archmage_help and 'currently staged' not in archmage_help
    print('PASS: Archmage release help refresh is idempotent and describes spent slots')
    death_release=(ROOT/'sql/20261201_epic_destiny_death_knight_release_help.sql').read_text()
    sql("SET SESSION sql_mode='NO_BACKSLASH_ESCAPES';"+death_release)
    released=sql('SELECT * FROM help_entries ORDER BY tag;SELECT * FROM help_keywords ORDER BY help_tag,keyword')
    sql("SET SESSION sql_mode='NO_BACKSLASH_ESCAPES';"+death_release)
    assert sql('SELECT * FROM help_entries ORDER BY tag;SELECT * FROM help_keywords ORDER BY help_tag,keyword')==released
    death_help=bytes.fromhex(sql("SELECT HEX(entry) FROM help_entries WHERE tag='DESTINY_DEATH_KNIGHT'")).decode()
    assert 'While staged' not in death_help and 'Deathless Champion' in death_help
    print('PASS: Death Knight release help refresh is idempotent')
    respec=(ROOT/'sql/20261201_epic_destiny_respec_help.sql').read_text()
    sql("SET SESSION sql_mode='NO_BACKSLASH_ESCAPES';"+respec)
    updated=sql('SELECT * FROM help_entries ORDER BY tag;SELECT * FROM help_keywords ORDER BY help_tag,keyword')
    sql("SET SESSION sql_mode='NO_BACKSLASH_ESCAPES';"+respec)
    assert sql('SELECT * FROM help_entries ORDER BY tag;SELECT * FROM help_keywords ORDER BY help_tag,keyword')==updated
    assert 'removes half your destiny XP' in bytes.fromhex(sql("SELECT HEX(entry) FROM help_entries WHERE tag='DESTINY'")).decode()
    print('PASS: respec help refresh is idempotent and describes the XP loss')
# These acquisition routes must never call the removed destructive transformation.
for name in ('src/quest.c','src/hlquest.c'):
    text=(ROOT/name).read_text()
    assert 'epic_destiny_quest_offer(ch,' in text
    assert 'GET_REAL_RACE(ch) = RACE_LICH' not in text and 'GET_REAL_RACE(ch) = RACE_VAMPIRE' not in text
    assert 'respec_engine(' not in text and 'GET_EXP(ch) = 0' not in text
print('PASS: both legacy transformation quest routes preserve race, classes, XP and alignment')
