#define _GNU_SOURCE
#include "epic_destiny_mysql.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static const struct epic_destiny_actor actor={false,true,30};
static const int64_t now=1800000000;
static void query(MYSQL *db,const char *q) { if(mysql_query(db,q)) { fprintf(stderr,"%s\n",mysql_error(db)); abort(); } }
int main(int argc,char **argv)
{
  MYSQL *db; struct epic_destiny_state s,next,stale,reloaded;
  struct epic_destiny_earnings e={0},loaded; uint64_t rev=0,oldrev,r; bool found; int credited,i;
  FILE *f; char *encoded=NULL; size_t n=0; struct epic_destiny_earnings decoded;
  assert(argc==2); db=mysql_init(NULL); assert(db);
  assert(mysql_real_connect(db,NULL,"root","","clan_test",0,argv[1],0));
  {
    struct epic_destiny_state a,b,old;struct epic_destiny_earnings earned={0},retry;
    uint64_t revision=0,old_revision;MYSQL_RES *result;MYSQL_ROW row;int64_t intent;int slot_class;bool pending;
    assert(epic_destiny_mysql_load(db,909,&a,&earned,&revision));
    assert(epic_destiny_mysql_checkpoint(db,909,&a,&earned,&revision));
    assert(epic_destiny_prepare_selection(&a,&actor,DESTINY_ARCHMAGE,now,0,0,&b));
    assert(epic_destiny_mysql_commit(db,909,&a,&b,&earned,&revision,"archmage:select")==DESTINY_STORE_COMMITTED);
    a.xp=epic_destiny_threshold(4);assert(epic_destiny_mysql_checkpoint(db,909,&a,&earned,&revision));
    assert(epic_destiny_prepare_choice(&a,4,2,0,&b));old=a;retry=earned;old_revision=revision;
    query(db,"CREATE TRIGGER ed_slots_failure BEFORE INSERT ON epic_destiny_archmage_slots FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='slot journal failure'");
    assert(epic_destiny_mysql_commit(db,909,&a,&b,&earned,&revision,"archmage:slots")==DESTINY_STORE_ERROR);
    assert(!a.choices[4].branch && revision==old_revision);
    query(db,"DROP TRIGGER ed_slots_failure");
    assert(epic_destiny_mysql_commit(db,909,&a,&b,&earned,&revision,"archmage:slots")==DESTINY_STORE_COMMITTED);
    assert(epic_destiny_mysql_commit(db,909,&old,&b,&retry,&old_revision,"archmage:slots")==DESTINY_STORE_DUPLICATE);
    assert(epic_destiny_mysql_archmage_slot_pending(db,909,0,&pending,&intent,&slot_class) && pending && intent==a.award_sequence && slot_class==0);
    assert(epic_destiny_mysql_archmage_slot_pending(db,909,intent,&pending,&intent,&slot_class) && !pending);
    query(db,"SELECT casting_class,award_sequence FROM epic_destiny_archmage_slots WHERE player_id=909");
    result=mysql_store_result(db);assert(result && mysql_num_rows(result)==1);row=mysql_fetch_row(result);
    assert(row && !strcmp(row[0],"0") && atoll(row[1])==a.award_sequence);mysql_free_result(result);
  }
  assert(epic_destiny_mysql_load(db,101,&s,&e,&rev) && rev==0 && s.destiny==0);
  query(db,"SET SESSION sql_mode='STRICT_ALL_TABLES,NO_BACKSLASH_ESCAPES'");
  assert(epic_destiny_mysql_checkpoint(db,101,&s,&e,&rev) && rev==1);
  assert(epic_destiny_prepare_selection(&s,&actor,DESTINY_CHAMPION,now,0,0,&next));
  assert(epic_destiny_mysql_commit(db,101,&s,&next,&e,&rev,"enroll:101")==DESTINY_STORE_COMMITTED);
  e.count=1; strcpy(e.pending[0].receipt,"kill:101"); e.pending[0].category=DESTINY_COMBAT;
  e.pending[0].amount=10; e.pending[0].started=e.pending[0].occurred=now;
  assert(epic_destiny_mysql_checkpoint(db,101,&s,&e,&rev));
  assert(epic_destiny_prepare_xp(&s,&actor,1,10,now,now,&next,&credited) && credited==10);
  stale=s; oldrev=rev;
  /* Receipt insert failure must roll back the state and its counters too. */
  query(db,"CREATE TRIGGER ed_test_failure BEFORE INSERT ON epic_destiny_receipts FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='test rollback'");
  assert(epic_destiny_mysql_commit(db,101,&s,&next,&e,&rev,"kill:101")==DESTINY_STORE_ERROR);
  assert(s.xp==0 && rev==oldrev);
  assert(epic_destiny_mysql_load(db,101,&reloaded,&loaded,&r) && reloaded.xp==0 && loaded.count==1 && r==rev);
  query(db,"DROP TRIGGER ed_test_failure");
  assert(epic_destiny_mysql_commit(db,101,&s,&next,&e,&rev,"kill:101")==DESTINY_STORE_COMMITTED);
  assert(s.xp==10 && s.daily[1]==10);
  /* Lost acknowledgement: retry with the old process image returns the receipt. */
  assert(epic_destiny_mysql_commit(db,101,&stale,&next,&loaded,&oldrev,"kill:101")==DESTINY_STORE_DUPLICATE);
  assert(stale.xp==10 && oldrev==rev);
  assert(epic_destiny_mysql_seen(db,101,"kill:101",&found) && found);
  assert(epic_destiny_mysql_seen(db,102,"kill:101",&found) && !found);
  assert(!epic_destiny_mysql_seen(db,101,"bad' OR 1=1",&found));
  /* Stale snapshots cannot overwrite a newer writer. */
  oldrev=rev; r=rev; assert(epic_destiny_mysql_checkpoint(db,101,&s,&e,&rev));
  assert(!epic_destiny_mysql_checkpoint(db,101,&s,&e,&oldrev));
  assert(epic_destiny_prepare_xp(&s,&actor,1,10,now,now,&next,&credited));
  assert(epic_destiny_mysql_commit(db,101,&s,&next,&e,&r,"kill:stale")==DESTINY_STORE_ERROR);
  assert(epic_destiny_mysql_load(db,101,&s,&e,&rev));
  /* A higher-priority death is processed once at zero credit, with the
   * normalized base retained in the audit row. */
  strcpy(e.pending[0].receipt,"bounty:excluded"); e.pending[0].category=DESTINY_BOUNTIES; e.pending[0].amount=0;
  assert(epic_destiny_mysql_checkpoint(db,101,&s,&e,&rev));
  assert(epic_destiny_prepare_xp(&s,&actor,DESTINY_BOUNTIES,0,now,now,&next,&credited) && credited==0);
  assert(epic_destiny_mysql_commit(db,101,&s,&next,&e,&rev,"bounty:excluded")==DESTINY_STORE_COMMITTED);
  assert(s.xp==10 && s.daily[DESTINY_BOUNTIES]==0);
  {
    MYSQL_RES *result; MYSQL_ROW row;
    query(db,"SELECT requested,credited FROM epic_destiny_receipts WHERE player_id=101 AND receipt='bounty:excluded'");
    result=mysql_store_result(db); assert(result); row=mysql_fetch_row(result);
    assert(row && !strcmp(row[0],"100") && !strcmp(row[1],"0")); mysql_free_result(result);
  }
  /* Persist outstanding work, original completion time, quests and mission. */
  strcpy(e.work[0].uid,"0123456789abcdef0123456789abcdef"); e.work[0].category=DESTINY_CRAFTING;
  e.work[0].method=123; e.work[0].seconds=60; e.work[0].started=now; e.work[0].completed=now+60;
  e.quests[3]=now; e.mission=now;
  s.xp=7000; s.ready[1]=now+300;
  assert(epic_destiny_mysql_checkpoint(db,101,&s,&e,&rev));
  assert(epic_destiny_mysql_load(db,101,&reloaded,&loaded,&r));
  assert(loaded.work[0].completed==now+60 && loaded.quests[3]==now && loaded.mission==now);
  assert(reloaded.ready[1]==now+300 && reloaded.daily[1]==10);
  /* The pfile projection retains progress but never timers or daily usage. */
  f=open_memstream(&encoded,&n); assert(f && epic_destiny_write_progress(f,&s)); assert(!fclose(f));
  f=fmemopen(encoded+8,n-8,"r");
  assert(f && epic_destiny_read(f,"1",&reloaded,NULL,0)); fclose(f); free(encoded); encoded=NULL;
  assert(reloaded.xp==7000 && reloaded.ready[1]==0 && reloaded.daily_total==0 && reloaded.day==-1);
  f=open_memstream(&encoded,&n); assert(f && epic_destiny_earnings_write(f,&loaded)); assert(!fclose(f));
  f=fmemopen(encoded+8,n-8,"r"); assert(f && epic_destiny_earnings_read(f,"1",&decoded)); fclose(f);
  assert(decoded.work[0].completed==now+60); free(encoded);
  /* Stable registry and normalized baselines, including no batch/yield scaling. */
  for(i=1;i<=8;++i) assert(epic_destiny_categories[i].id==i && epic_destiny_categories[i].cap==250);
  assert(epic_destiny_activity_weight(DESTINY_CRAFTING,1,5)==0);
  assert(epic_destiny_activity_weight(DESTINY_CRAFTING,1,60)==10);
  assert(epic_destiny_activity_weight(DESTINY_CRAFTING,1,86400)==25);
  assert(epic_destiny_activity_weight(DESTINY_COMBAT,2,0)==25);
  assert(epic_destiny_activity_weight(DESTINY_QUESTS,3,0)==150);
  assert(!epic_destiny_activity_weight(DESTINY_EXPLORATION,1,0));
  {
    struct epic_destiny_state blank, prepared, replay, recovered;
    struct epic_destiny_earnings empty={0}, replay_earnings={0};
    uint64_t revision=0, replay_revision=0, check_revision;
    const char original[]={'p','f','i','l','e',0,'x'};
    void *backup=NULL; size_t backup_size=0; int source=0,target=0; bool complete=false,has_journal=false;
    epic_destiny_init(&blank); replay=blank;
    assert(epic_destiny_prepare_legacy(&blank,45,29,now,&prepared));
    prepared.ready[4]=now+90; assert(epic_destiny_valid(&prepared,NULL,0));
    /* A journal insertion failure rolls back the new authoritative row too. */
    query(db,"CREATE TRIGGER ed_migration_failure BEFORE INSERT ON epic_destiny_migrations FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='test rollback'");
    assert(epic_destiny_mysql_migration_begin(db,201,&blank,&prepared,&empty,&revision,29,original,sizeof(original))==DESTINY_STORE_ERROR);
    assert(epic_destiny_mysql_load(db,201,&recovered,&loaded,&check_revision) && !check_revision);
    query(db,"DROP TRIGGER ed_migration_failure");
    assert(epic_destiny_mysql_migration_begin(db,201,&blank,&prepared,&empty,&revision,29,original,sizeof(original))==DESTINY_STORE_COMMITTED);
    assert(blank.xp==42000 && revision==1);
    assert(epic_destiny_mysql_migration_read(db,201,&has_journal,&source,&target,&complete,&backup,&backup_size));
    assert(has_journal && source==45 && target==29 && !complete && backup_size==sizeof(original) && !memcmp(backup,original,backup_size));
    free(backup); backup=NULL;
    assert(epic_destiny_mysql_migration_read(db,999,&has_journal,&source,&target,&complete,&backup,&backup_size) && !has_journal && !backup);
    assert(epic_destiny_mysql_migration_begin(db,201,&replay,&prepared,&replay_earnings,&replay_revision,29,original,sizeof(original))==DESTINY_STORE_DUPLICATE);
    assert(replay.xp==42000 && replay.ready[4]==now+90 && replay_revision==1);
    assert(!epic_destiny_mysql_migration_complete(db,201,45,29,2));
    assert(!epic_destiny_mysql_migration_complete(db,201,46,29,1));
    assert(epic_destiny_mysql_migration_complete(db,201,45,29,1));
    assert(epic_destiny_mysql_migration_complete(db,201,45,29,1));
    assert(epic_destiny_mysql_migration_read(db,201,&has_journal,&source,&target,&complete,&backup,&backup_size));
    assert(has_journal && complete);free(backup);backup=NULL;
    epic_destiny_init(&replay); replay_revision=0;
    assert(epic_destiny_mysql_migration_begin(db,201,&replay,&prepared,&replay_earnings,&replay_revision,29,"different",9)==DESTINY_STORE_ERROR);
    assert(epic_destiny_mysql_migration_begin(db,201,&replay,&prepared,&replay_earnings,&replay_revision,0,original,sizeof(original))==DESTINY_STORE_ERROR);
    assert(epic_destiny_mysql_load(db,201,&recovered,&loaded,&check_revision) && recovered.xp==42000 && check_revision==1);
    epic_destiny_init(&blank); revision=0;
    assert(epic_destiny_mysql_checkpoint(db,202,&blank,&empty,&revision));
    { uint64_t stale_revision=0;
      assert(epic_destiny_mysql_migration_begin(db,202,&blank,&prepared,&empty,&stale_revision,29,original,sizeof(original))==DESTINY_STORE_ERROR);
    }
    assert(epic_destiny_mysql_migration_begin(db,202,&blank,&prepared,&empty,&revision,29,original,sizeof(original))==DESTINY_STORE_COMMITTED);
    assert(revision==2 && blank.xp==42000);
  }
  query(db,"UPDATE epic_destiny_players SET state='corrupt' WHERE player_id=101");
  assert(!epic_destiny_mysql_load(db,101,&s,&e,&rev));
  query(db,"DROP TABLE epic_destiny_receipts");
  assert(!epic_destiny_mysql_seen(db,101,"kill:101",&found));
  mysql_close(db);
  puts("PASS: MySQL atomic awards, rollback, replay, identities, stale writers, temporal persistence and schema failure");
  return 0;
}
