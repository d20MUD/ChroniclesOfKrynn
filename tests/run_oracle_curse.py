#!/usr/bin/env python3
"""Exercise the native oraclecurse command with deterministic engine stubs."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/act.other.c').read_text()
command = source[source.index('ACMD(do_oraclecurse)'):source.index('ACMD(do_sorcerer_arcane_apotheosis)')]
prelude = r'''
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#include "oracle.h"
#define CLASS_ORACLE 38
#define SPELL_LEVITATE 309
#define SPELL_DETECT_INVIS 19
#define SPELL_SENSE_LIFE 44
#define SPELL_SHIELD_OF_FAITH 323
#define CAST_INNATE 1
#define atSTANDARD 1
#define TRUE 1
struct saved_data { int oracle_curse; time_t oracle_curse_ready; };
struct special { struct saved_data saved; };
struct char_data { struct special *player_specials; int level; int npc; };
#define ACMD(name) void name(struct char_data *ch)
#define IS_NPC(ch) ((ch)->npc)
#define CLASS_LEVEL(ch, id) ((void)(id), (ch)->level)
#define ORACLE_HAS_CURSE(ch, id) ((ch)->player_specials->saved.oracle_curse == (id) && (ch)->level > 0)
static int saved, fail_save, actions, casts, spells[4], allowed=1;
void send_to_char(struct char_data *ch, const char *fmt, ...) { (void)ch; (void)fmt; }
int is_action_available(struct char_data *ch, int type, int msg) { (void)ch;(void)type;(void)msg;return allowed; }
int save_char_checked(struct char_data *ch, int mode) { (void)ch;(void)mode;saved++;return !fail_save; }
#define USE_STANDARD_ACTION(ch) ((void)(ch), actions++)
int call_magic(struct char_data *ch, struct char_data *vict, void *obj, int spell, int meta, int level, int type) {
 (void)ch;(void)vict;(void)obj;(void)meta;(void)level;(void)type;spells[casts++]=spell;return 1;
}
'''
main = r'''
int main(void) {
 struct special s = {0}; struct char_data ch = {&s, 5, 0};
 s.saved.oracle_curse=ORACLE_HAUNTED;
 do_oraclecurse(&ch); assert(saved==1 && actions==1 && casts==1 && spells[0]==SPELL_LEVITATE);
 assert(s.saved.oracle_curse_ready > time(NULL));
 do_oraclecurse(&ch); assert(saved==1 && actions==1 && casts==1);
 s.saved.oracle_curse_ready=0; fail_save=1; do_oraclecurse(&ch);
 assert(saved==2 && actions==1 && casts==1 && s.saved.oracle_curse_ready==0);
 fail_save=0; s.saved.oracle_curse=ORACLE_MARKED; ch.level=10;
 do_oraclecurse(&ch); assert(actions==2 && casts==3 && spells[1]==SPELL_DETECT_INVIS && spells[2]==SPELL_SENSE_LIFE);
 s.saved.oracle_curse_ready=0; s.saved.oracle_curse=ORACLE_POWERLESS_PROPHECY; ch.level=11;
 do_oraclecurse(&ch); assert(actions==3 && casts==4 && spells[3]==SPELL_SHIELD_OF_FAITH);
 s.saved.oracle_curse_ready=0; allowed=0; do_oraclecurse(&ch); assert(actions==3 && casts==4);
 return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='oracle-curse-test-') as tmp:
    c = Path(tmp) / 'test.c'
    exe = Path(tmp) / 'test'
    c.write_text(prelude + command + main)
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-I', str(root / 'src'), str(c), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('Oracle curse command: powers, cooldown, failed save and action checks passed.')
