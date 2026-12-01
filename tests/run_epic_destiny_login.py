#!/usr/bin/env python3
"""Exercise the production login conversion and retry using isolated fixtures."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'src/players.c').read_text()
def function(signature):
    start = source.index(signature)
    return source[start:source.index('\n}', start) + 2]
code = r'''
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <openssl/evp.h>
#include "epic_destiny_earnings.h"
#define NUM_FEATS 16
#define RACE_LICH 45
#define RACE_VAMPIRE 46
#define DL_RACE_HUMAN 29
#define RACE_HUMAN 0
#define RACE_WOLF 117
#define RACE_BAT 130
#define CAMPAIGN_DL
#define PLR_FILE 1
#define PASSES_PER_SEC 10
#define SECS_PER_MUD_DAY 1800
#define eLICH_TOUCH 1
#define eLICH_FEAR 2
#define eLICH_REJUV 3
#define eVAMPIREBLOODDRAIN 4
#define eCHILDRENOFTHENIGHT 5
#define eVAMPIREENERGYDRAIN 6
struct event {long ticks;};
struct mud_event_data {struct event *pEvent;};
static struct event timer={1234}; static struct mud_event_data legacy_event={&timer};
static int active_event=0;
static struct mud_event_data *char_has_mud_event(void *ch,int id) {(void)ch;return id==active_event ? &legacy_event : NULL;}
static long event_time(struct event *event) {return event->ticks;}
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
struct race_feat_assign {int feat_num,level_received; bool stacks; struct race_feat_assign *next;};
struct race_data {struct race_feat_assign *featassign_list;} race_list[47];
struct specials {struct {struct epic_destiny_state epic_destiny; struct epic_destiny_earnings destiny_earnings; unsigned char legacy_undead_boost_version;} saved; uint64_t destiny_revision; unsigned char boosts; bool legacy_pfile_digest_valid; unsigned char legacy_pfile_digest[32];};
struct char_data {struct specials *player_specials; struct {struct {int feats[NUM_FEATS];} saved;} char_specials; int race,level,hp,move,psp,maxhp,maxmove,maxpsp,shaped,disguise,destiny_form,morphed;};
#define IS_NPC(c) 0
#define GET_REAL_RACE(c) ((c)->race)
#define IS_WILDSHAPED(c) ((c)->shaped)
#define IS_MORPHED(c) ((c)->morphed)
#define GET_DISGUISE_RACE(c) ((c)->disguise)
#define GET_LEVEL(c) ((c)->level)
#define HAS_REAL_FEAT(c,i) ((c)->char_specials.saved.feats[i])
#define SET_FEAT(c,i,v) (HAS_REAL_FEAT(c,i)=(v))
#define EPIC_DESTINY(c) ((c)->player_specials->saved.epic_destiny)
#define GET_NAME(c) "fixture"
#define GET_IDNUM(c) 123
#define GET_BOOSTS(c) ((c)->player_specials->boosts)
#define GET_HIT(c) ((c)->hp)
#define GET_MOVE(c) ((c)->move)
#define GET_PSP(c) ((c)->psp)
#define GET_MAX_HIT(c) ((c)->maxhp)
#define GET_MAX_MOVE(c) ((c)->maxmove)
#define GET_MAX_PSP(c) ((c)->maxpsp)
typedef struct {void *conn;} MYSQL_POOL_CONN;
static MYSQL_POOL_CONN pool;
static int mysql_available=1,save_ok=1,has_journal=0,save_calls=0;
static struct epic_destiny_state stored;
static unsigned char original[128]; static size_t original_len;
static MYSQL_POOL_CONN *mysql_pool_acquire(void) {return &pool;}
static void mysql_pool_release(MYSQL_POOL_CONN *c) {(void)c;}
static int get_filename(char *out,size_t n,int type,const char *name) {(void)type;(void)name;snprintf(out,n,"player.plr");return 1;}
static void affect_total(struct char_data *c) {(void)c;}
static void wildshape_return(struct char_data *c) {assert(c->destiny_form);c->shaped=0;c->morphed=0;c->disguise=0;c->destiny_form=0;}
static bool epic_destiny_mysql_migration_complete(void *db,long id,int src,int dst,uint64_t rev) {(void)db;(void)id;(void)src;(void)dst;(void)rev;return true;}
static void test_log(const char *fmt,...) {(void)fmt;}
#define log test_log
static bool save_char_checked(struct char_data *c,int mode) {(void)c;(void)mode;++save_calls;return save_ok;}
static bool epic_destiny_mysql_migration_read(void *db,long id,bool *found,int *src,int *dst,bool *complete,void **buf,size_t *size) {
 (void)db;(void)id;*found=has_journal;*complete=false;if(has_journal){*src=45;*dst=29;*size=original_len;*buf=malloc(*size);memcpy(*buf,original,*size);}return true;
}
static enum epic_destiny_store_result epic_destiny_mysql_migration_begin(void *db,long id,struct epic_destiny_state *cur,const struct epic_destiny_state *next,struct epic_destiny_earnings *e,uint64_t *rev,int target,const void *data,size_t n) {
 (void)db;(void)id;(void)e;assert(target==29 && n<sizeof(original));memcpy(original,data,n);original_len=n;has_journal=1;stored=*next;*cur=*next;*rev=1;return DESTINY_STORE_COMMITTED;
}
'''
code += '\n' + function('static bool epic_destiny_digest_loaded_file(')
code += '\n' + function('bool epic_destiny_remove_legacy_feats(')
code += '\n' + function('static bool epic_destiny_map_legacy_events(')
code += '\n' + function('int epic_destiny_migrate_login(')
code += r'''
int main(void) {
 struct specials ps={0}; struct char_data ch={0}; FILE *f;
 struct race_feat_assign c={2,1,false,NULL}, e={1,1,true,&c}, d2={1,1,true,&e}, c2={1,1,true,&d2}, b={1,1,true,&c2}, a={1,1,true,&b};
 race_list[45].featassign_list=&a;ch.player_specials=&ps;ch.race=45;ch.level=30;
 ch.hp=90;ch.move=50;ch.psp=40;ch.maxhp=80;ch.maxmove=60;ch.maxpsp=60;
 HAS_REAL_FEAT(&ch,1)=7;HAS_REAL_FEAT(&ch,2)=1;HAS_REAL_FEAT(&ch,3)=2;GET_BOOSTS(&ch)=1;
 epic_destiny_init(&EPIC_DESTINY(&ch));f=fopen("player.plr","wb");assert(f);fputs("original player file",f);fclose(f);
 { f=fopen("player.plr","rb");assert(f && epic_destiny_digest_loaded_file(f,ps.legacy_pfile_digest));fclose(f);ps.legacy_pfile_digest_valid=true; }
 f=fopen("player.plr","wb");assert(f);fputs("modified since load",f);fclose(f);
 assert(epic_destiny_migrate_login(&ch)==-1 && !has_journal && save_calls==0);
 f=fopen("player.plr","wb");assert(f);fputs("original player file",f);fclose(f);
 active_event=eLICH_FEAR;timer.ticks=-1;
 assert(epic_destiny_migrate_login(&ch)==-1 && !has_journal && save_calls==0);
 timer.ticks=1234;save_ok=0;assert(epic_destiny_migrate_login(&ch)==-1);assert(ch.race==45 && HAS_REAL_FEAT(&ch,1)==7 && HAS_REAL_FEAT(&ch,2)==1 && GET_BOOSTS(&ch)==1);
 assert(has_journal && stored.xp==42000 && stored.ready[4]==stored.enrolled_at+124 && save_calls==1);
 assert(stored.ready[2]==stored.enrolled_at+1800 && stored.ready[6]==stored.enrolled_at+1800);
 EPIC_DESTINY(&ch)=stored;ps.destiny_revision=1;save_ok=1;
 f=fopen("player.plr","wb");assert(f);fputs("changed player file",f);fclose(f);
 assert(epic_destiny_migrate_login(&ch)==-1 && ch.race==45 && HAS_REAL_FEAT(&ch,1)==7);
 f=fopen("player.plr","wb");assert(f);fwrite(original,1,original_len,f);fclose(f);
 assert(epic_destiny_migrate_login(&ch)==1);assert(ch.race==29 && HAS_REAL_FEAT(&ch,1)==2 && !HAS_REAL_FEAT(&ch,2) && HAS_REAL_FEAT(&ch,3)==2);
 assert(ch.hp==80 && GET_BOOSTS(&ch)==3 && EPIC_DESTINY(&ch).xp==42000 && epic_destiny_level(EPIC_DESTINY(&ch).xp)==3);
 assert(epic_destiny_migrate_login(&ch)==0 && HAS_REAL_FEAT(&ch,1)==2 && GET_BOOSTS(&ch)==3 && save_calls==2);
 { struct specials prior={0};struct char_data human={0};human.player_specials=&prior;human.race=29;human.level=30;
   EPIC_DESTINY(&human)=stored;prior.destiny_revision=1;memcpy(prior.legacy_pfile_digest,ps.legacy_pfile_digest,32);prior.legacy_pfile_digest_valid=true;
   GET_BOOSTS(&human)=4;save_ok=0;assert(epic_destiny_migrate_login(&human)==-1 && GET_BOOSTS(&human)==4 && !prior.saved.legacy_undead_boost_version);
   save_ok=1;assert(epic_destiny_migrate_login(&human)==2 && GET_BOOSTS(&human)==6 && prior.saved.legacy_undead_boost_version==1);
   assert(epic_destiny_migrate_login(&human)==0 && GET_BOOSTS(&human)==6);
 }
 {
   struct specials vampire_ps={0}; struct char_data vampire={0};
   struct race_feat_assign v={4,1,false,NULL}; race_list[46].featassign_list=&v;
   active_event=eVAMPIREBLOODDRAIN;vampire.player_specials=&vampire_ps;vampire.race=46;vampire.level=18;vampire.shaped=1;vampire.disguise=RACE_BAT;
   vampire.hp=vampire.maxhp=100;vampire.move=vampire.maxmove=30;vampire.psp=vampire.maxpsp=20;
   HAS_REAL_FEAT(&vampire,4)=2;epic_destiny_init(&EPIC_DESTINY(&vampire));has_journal=0;
   memcpy(vampire_ps.legacy_pfile_digest,ps.legacy_pfile_digest,32);vampire_ps.legacy_pfile_digest_valid=true;
   assert(epic_destiny_migrate_login(&vampire)==1);
   assert(vampire.race==29 && !vampire.shaped && !vampire.disguise && HAS_REAL_FEAT(&vampire,4)==1 && EPIC_DESTINY(&vampire).destiny==DESTINY_VAMPIRE && GET_BOOSTS(&vampire)==2 && EPIC_DESTINY(&vampire).legacy_below_30 && EPIC_DESTINY(&vampire).ready[2]==EPIC_DESTINY(&vampire).enrolled_at+124);
   assert(EPIC_DESTINY(&vampire).ready[5]==EPIC_DESTINY(&vampire).enrolled_at+1800 && EPIC_DESTINY(&vampire).ready[7]==EPIC_DESTINY(&vampire).enrolled_at+1800);
 }
 { struct specials other_ps={0}; struct char_data other={0};struct race_feat_assign other_grant={4,1,false,NULL};
   race_list[46].featassign_list=&other_grant;other.player_specials=&other_ps;other.race=46;other.level=18;other.shaped=1;other.disguise=42;
   other.hp=other.maxhp=100;other.move=other.maxmove=30;other.psp=other.maxpsp=20;
   epic_destiny_init(&EPIC_DESTINY(&other));memcpy(other_ps.legacy_pfile_digest,ps.legacy_pfile_digest,32);other_ps.legacy_pfile_digest_valid=true;
   has_journal=0;active_event=0;assert(epic_destiny_migrate_login(&other)==1 && other.shaped && other.disguise==42);
 }
 remove("player.plr");return 0;
}
'''
with tempfile.TemporaryDirectory() as directory:
    directory = Path(directory)
    (directory / 'test.c').write_text(code)
    subprocess.run(['cc','-std=gnu99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-pie','-no-pie','-I',str(root / 'src'),str(directory / 'test.c'),str(root / 'src/epic_destiny.c'),'-lcrypto','-o',str(directory / 'test')],check=True)
    subprocess.run([str(directory / 'test')],cwd=directory,check=True)
print('PASS: login conversion, feat ranks, save failure, retry and no repeated conversion')
