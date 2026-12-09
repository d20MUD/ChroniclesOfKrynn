#include "conf.h"
#include "epic_destiny_effects.h"
#include "sysdep.h"
#include "structs.h"
#include "handler.h"
#include "utils.h"
#include "db.h"
#include "deities.h"
#include "domains_schools.h"
#include "epic_destiny_player.h"
#include <inttypes.h>
#include "mysql.h"
#include "epic_destiny_mysql.h"
#include "epic_destiny_ui.h"
#include "spell_prep.h"

/* Saved parameter IDs are native registry IDs, not display-name offsets. */
typedef char destiny_native_patron_ids[(NUM_DEITIES <= EPIC_DESTINY_PATRON_COUNT) ? 1 : -1];
/* Archmage detail IDs 0-37 are fixed; appended classes do not renumber them. */
typedef char destiny_native_class_ids[(NUM_CLASSES >= 38 && CLASS_LOREMASTER == 37) ? 1 : -1];
typedef char destiny_native_school_ids[(NUM_SCHOOLS == 9) ? 1 : -1];
typedef char destiny_native_race_ids[(RACE_LICH == 45 && RACE_VAMPIRE == 46) ? 1 : -1];

bool epic_destiny_archmage_slots_recover(struct char_data *ch)
{
  MYSQL_POOL_CONN *connection;bool found;int64_t sequence;int casting_class,mask=0,circle;
  if(!ch || IS_NPC(ch) || !ch->player_specials) return false;
  ch->player_specials->destiny_archmage_slot_ready=false;
  if(EPIC_DESTINY(ch).destiny!=DESTINY_ARCHMAGE || EPIC_DESTINY(ch).choices[4].branch!=2) {
    if(ch->player_specials->saved.destiny_archmage_slot_class) {
      casting_class=ch->player_specials->saved.destiny_archmage_slot_class-1;
      mask=ch->player_specials->saved.destiny_archmage_slot_mask;
      if(!spell_prep_archmage_revoke_slots(ch,casting_class,mask)) return false;
      ch->player_specials->saved.destiny_archmage_slot_class=0;
      ch->player_specials->saved.destiny_archmage_slot_mask=0;
      ch->player_specials->destiny_archmage_slot_pending=true;
    }
    if(ch->player_specials->destiny_archmage_slot_pending) {
      if(!save_char_checked(ch,1)) return false;
      ch->player_specials->destiny_archmage_slot_pending=false;
    }
    return true;
  }
  if(!mysql_available || !(connection=mysql_pool_acquire())) return false;
  if(!epic_destiny_mysql_archmage_slot_pending(connection->conn,GET_IDNUM(ch),
       ch->player_specials->saved.destiny_archmage_slot_ack,&found,&sequence,&casting_class)) {
    mysql_pool_release(connection);return false;
  }
  if(found) {
    if(sequence>EPIC_DESTINY(ch).award_sequence || casting_class!=EPIC_DESTINY(ch).choices[4].detail ||
       ch->player_specials->saved.destiny_archmage_slot_class) { mysql_pool_release(connection);return false; }
    for(circle=1;circle<=3;++circle)
      if(epic_destiny_archmage_slot_eligible(ch,casting_class,circle)) mask|=1<<(circle-1);
    if(!mask || !spell_prep_archmage_spent_slots(ch,casting_class,mask)) { mysql_pool_release(connection);return false; }
    ch->player_specials->saved.destiny_archmage_slot_ack=sequence;
    ch->player_specials->saved.destiny_archmage_slot_class=casting_class+1;
    ch->player_specials->saved.destiny_archmage_slot_mask=mask;
    ch->player_specials->destiny_archmage_slot_pending=true;
  } else {
    int64_t saved_ack=ch->player_specials->saved.destiny_archmage_slot_ack;
    if(!saved_ack || ch->player_specials->saved.destiny_archmage_slot_class!=EPIC_DESTINY(ch).choices[4].detail+1 ||
       !epic_destiny_mysql_archmage_slot_pending(connection->conn,GET_IDNUM(ch),saved_ack-1,&found,&sequence,&casting_class) ||
       !found || sequence!=saved_ack || casting_class!=EPIC_DESTINY(ch).choices[4].detail) {
      mysql_pool_release(connection);return false;
    }
  }
  mysql_pool_release(connection);
  /* New native circles can become available after the original choice. The
   * mask and queues share one pfile checkpoint, so a crash replays both. */
  casting_class=ch->player_specials->saved.destiny_archmage_slot_class-1;
  mask=0;
  for(circle=1;circle<=3;++circle)
    if(!(ch->player_specials->saved.destiny_archmage_slot_mask & (1<<(circle-1))) &&
       epic_destiny_archmage_slot_eligible(ch,casting_class,circle)) mask|=1<<(circle-1);
  if(mask) {
    if(!spell_prep_archmage_spent_slots(ch,casting_class,mask)) return false;
    ch->player_specials->saved.destiny_archmage_slot_mask|=mask;
    ch->player_specials->destiny_archmage_slot_pending=true;
  }
  if(ch->player_specials->destiny_archmage_slot_pending) {
    if(!save_char_checked(ch,1)) return false;
    ch->player_specials->destiny_archmage_slot_pending=false;
  }
  ch->player_specials->destiny_archmage_slot_ready=true;
  return true;
}

bool epic_destiny_player_valid(struct char_data *ch, char *error, size_t size)
{
  const struct epic_destiny_state *s;
  if (!ch || IS_NPC(ch) || !ch->player_specials || ch->player_specials->destiny_load_failed)
    return false;
  s = &EPIC_DESTINY(ch);
  if (!epic_destiny_valid(s,error,size) ||
      !epic_destiny_earnings_valid(&ch->player_specials->saved.destiny_earnings)) return false;
  if (ch->player_specials->saved.destiny_feats_spent<0 ||
      ch->player_specials->saved.destiny_feats_spent>
        (s->destiny ? epic_destiny_feat_entitlement(s->xp) : 0)) return false;
  if (!epic_destiny_feat_picks_valid(ch->player_specials->saved.destiny_feat_picks,
      ch->player_specials->saved.destiny_feats_spent) || ch->player_specials->saved.destiny_respec_ack<0 ||
      ch->player_specials->saved.destiny_respec_ack>s->award_sequence ||
      ch->player_specials->saved.destiny_archmage_slot_ack<0 ||
      ch->player_specials->saved.destiny_archmage_slot_ack>s->award_sequence ||
      ch->player_specials->saved.destiny_archmage_slot_class<0 ||
      ch->player_specials->saved.destiny_archmage_slot_class>NUM_CLASSES ||
      ch->player_specials->saved.destiny_archmage_slot_mask<0 ||
      ch->player_specials->saved.destiny_archmage_slot_mask>7 ||
      (!!ch->player_specials->saved.destiny_archmage_slot_class != !!ch->player_specials->saved.destiny_archmage_slot_mask)) return false;
  if (s->deity >= NUM_DEITIES) {
    if (error && size) snprintf(error,size,"deity ID is not valid in this campaign");
    return false;
  }
  return true;
}
/* Pfiles contain progress. SQL retains timers, activity tracking and the latest
 * committed award snapshot, so a lost pfile acknowledgement cannot lose XP. */
bool epic_destiny_player_restore(struct char_data *ch, const char *pfile)
{
  MYSQL_POOL_CONN *connection;
  bool ok;
  struct epic_destiny_state progress;
  (void)pfile;
  if (!ch || IS_NPC(ch) || !ch->player_specials || !mysql_available ||
      !(connection = mysql_pool_acquire())) return false;
  ch->player_specials->destiny_load_failed = false;
  progress = EPIC_DESTINY(ch);
  ok = epic_destiny_mysql_load(connection->conn,GET_IDNUM(ch),&EPIC_DESTINY(ch),
      &ch->player_specials->saved.destiny_earnings,&ch->player_specials->destiny_revision);
  /* Missing SQL history must never turn an existing player's cleared pfile
   * timer placeholders into a fresh daily allowance. */
  if (ok && (progress.destiny || progress.xp || progress.award_sequence) &&
      !ch->player_specials->destiny_revision) ok=false;
  else if (ok && progress.award_sequence > EPIC_DESTINY(ch).award_sequence) ok=false;
  mysql_pool_release(connection);
  /* A committed respec can lower feat entitlement before its native feat
   * removals have been replayed from the durable intent journal. */
  if (ok && !epic_destiny_respec_recover(ch)) ok=false;
  if (ok && !epic_destiny_archmage_slots_recover(ch)) ok=false;
  if (ok) ok = epic_destiny_player_valid(ch,NULL,0);
  if (!ok) {
    ch->player_specials->destiny_load_failed=true;
    log("SYSERR: MySQL destiny recovery failed for %s; original pfile retained",GET_NAME(ch));
  }
  if (ok) {
    /* Eligibility checks consult this flag while rebuilding derived stats. */
    ch->player_specials->destiny_sql_uncertain=false;
    if (ch->desc && STATE(ch->desc)==CON_PLAYING) {
      int hp=GET_HIT(ch),psp=GET_PSP(ch),move=GET_MOVE(ch);
      struct follow_type *f;
      affect_total(ch);
      GET_HIT(ch)=MIN(hp,GET_MAX_HIT(ch));
      GET_PSP(ch)=MIN(psp,GET_MAX_PSP(ch));
      GET_MOVE(ch)=MIN(move,GET_MAX_MOVE(ch));
      for(f=ch->followers;f;f=f->next) epic_destiny_companion_refresh(f->follower);
    }
  }
  return ok;
}
bool epic_destiny_player_checkpoint(struct char_data *ch)
{
  MYSQL_POOL_CONN *connection;
  bool ok;
  if (!epic_destiny_player_valid(ch,NULL,0)) return false;
  /* Keep activity checkpoints durable even before a path has been selected. */
  if (!EPIC_DESTINY(ch).destiny && !ch->player_specials->destiny_revision) {
    const struct epic_destiny_earnings *e=&ch->player_specials->saved.destiny_earnings;
    unsigned int i;
    bool pending=e->count || e->mission;
    for (i=0;i<DESTINY_QUEST_SLOTS;++i) if (e->quests[i]) pending=true;
    for (i=0;i<DESTINY_WORK_SLOTS;++i) if (*e->work[i].uid) pending=true;
    if (!pending) return true;
  }
  if (!mysql_available || !(connection = mysql_pool_acquire())) return false;
  ok = epic_destiny_mysql_checkpoint(connection->conn,GET_IDNUM(ch),&EPIC_DESTINY(ch),
      &ch->player_specials->saved.destiny_earnings,&ch->player_specials->destiny_revision);
  if (!ok) ch->player_specials->destiny_sql_uncertain=true;
  mysql_pool_release(connection); return ok;
}
bool epic_destiny_player_seen(struct char_data *ch,const char *receipt,bool *found)
{
  MYSQL_POOL_CONN *connection; bool ok;
  if (!ch || !mysql_available || !(connection=mysql_pool_acquire())) return false;
  ok=epic_destiny_mysql_seen(connection->conn,GET_IDNUM(ch),receipt,found);
  mysql_pool_release(connection); return ok;
}
enum epic_destiny_store_result epic_destiny_player_commit(struct char_data *ch,
    const struct epic_destiny_state *prepared, const char *receipt)
{
  MYSQL_POOL_CONN *connection;
  enum epic_destiny_store_result result;
  if (!epic_destiny_player_valid(ch,NULL,0) || !prepared ||
      !epic_destiny_valid(prepared,NULL,0) || prepared->deity >= NUM_DEITIES ||
      !mysql_available || !(connection=mysql_pool_acquire())) return DESTINY_STORE_ERROR;
  if (!ch->player_specials->destiny_revision &&
      !epic_destiny_mysql_checkpoint(connection->conn,GET_IDNUM(ch),&EPIC_DESTINY(ch),
        &ch->player_specials->saved.destiny_earnings,&ch->player_specials->destiny_revision)) {
    mysql_pool_release(connection); return DESTINY_STORE_ERROR;
  }
  result=epic_destiny_mysql_commit(connection->conn,GET_IDNUM(ch),&EPIC_DESTINY(ch),prepared,
      &ch->player_specials->saved.destiny_earnings,&ch->player_specials->destiny_revision,receipt);
  if (result==DESTINY_STORE_PENDING) ch->player_specials->destiny_sql_uncertain=true;
  mysql_pool_release(connection); return result;
}

int epic_destiny_player_feat_points(struct char_data *ch)
{
  int earned;
  if (!epic_destiny_player_valid(ch,NULL,0)) return 0;
  if (!EPIC_DESTINY(ch).destiny) return 0;
  earned=epic_destiny_feat_entitlement(EPIC_DESTINY(ch).xp);
  return ch->player_specials->saved.destiny_feats_spent>=0 &&
      ch->player_specials->saved.destiny_feats_spent<=earned ?
      earned-ch->player_specials->saved.destiny_feats_spent : 0;
}
bool epic_destiny_player_finish_study(struct char_data *ch,int initial,int bonus,int remaining)
{
  int spent,native;
  if (!epic_destiny_player_valid(ch,NULL,0) ||
      !epic_destiny_study_balance(EPIC_DESTINY(ch).destiny ?
        epic_destiny_feat_entitlement(EPIC_DESTINY(ch).xp) : 0,
        ch->player_specials->saved.destiny_feats_spent,initial,bonus,remaining,&spent,&native)) return false;
  if (spent>ch->player_specials->saved.destiny_feats_spent) {
    if (!LEVELUP(ch) || LEVELUP(ch)->destiny_pick_count!=spent-ch->player_specials->saved.destiny_feats_spent ||
        !epic_destiny_study_picks_commit(ch)) return false;
  } else if (LEVELUP(ch) && LEVELUP(ch)->destiny_pick_count) return false;
  ch->player_specials->saved.destiny_feats_spent=spent;
  GET_EPIC_FEAT_POINTS(ch)=native;
  return true;
}
