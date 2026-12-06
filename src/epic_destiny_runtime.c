#include "conf.h"
#include "epic_destiny_ui.h"
#include "epic_destiny_commands.h"
#include "sysdep.h"
#include "structs.h"
#include "handler.h"
#include "utils.h"
#include "comm.h"
#include "db.h"
#include "interpreter.h"
#include "clan.h"
#include "clan_sources.h"
#include "clan_objective_runtime.h"
#include "clan_persistence.h"
#include "clan_buff_runtime.h"
#include "legendary_identity.h"
#include "epic_destiny_player.h"
#include "epic_destiny_runtime.h"
#include "hunts.h"
#include "mysql.h"
#include <inttypes.h>
#include <json-c/json.h>

#ifdef EPIC_DESTINY_EARNINGS_TEST
int64_t epic_destiny_test_now;
#endif
int64_t epic_destiny_now(void)
{
#ifdef EPIC_DESTINY_EARNINGS_TEST
  return epic_destiny_test_now;
#else
  return (int64_t)time(NULL);
#endif
}
static struct epic_destiny_actor actor_of(struct char_data *ch)
{
  struct epic_destiny_actor a = {false,false,0};
  if (!ch) { a.npc = true; return a; }
  a.npc = IS_NPC(ch); a.evil = IS_EVIL(ch); a.level = GET_LEVEL(ch); return a;
}
static bool earning(struct char_data *ch)
{
  struct epic_destiny_actor a = actor_of(ch);
  return ch && ch->player_specials && !ch->player_specials->destiny_load_failed && !ch->player_specials->destiny_respec_pending &&
    epic_destiny_can_earn(&EPIC_DESTINY(ch),&a);
}
void epic_destiny_contract_begin(void *database,struct char_data *ch,const char *uid,int category,int64_t at)
{
  char query[384];
  if (!ch || IS_NPC(ch) || !ch->player_specials ||
      !legendary_uuid_valid(uid) || at<=0 ||
      (category!=DESTINY_BOUNTIES && category!=DESTINY_EXPEDITIONS && category!=DESTINY_LOGISTICS)) return;
  snprintf(query,sizeof(query),"INSERT IGNORE INTO epic_destiny_starts VALUES(%ld,'%s',%d,%lld,%d)",
    GET_IDNUM(ch),uid,category,(long long)at,earning(ch) ? 1 : 0);
  if (mysql_query(database,query)) log("DESTINY: contract start eligibility could not be persisted for %ld",GET_IDNUM(ch));
}
static int contract_started(MYSQL *db,long id,const char *uid,int category)
{
  char query[384]; MYSQL_RES *result; MYSQL_ROW row; int ok;
  if (!legendary_uuid_valid(uid)) return 0;
  snprintf(query,sizeof(query),"SELECT 1 FROM epic_destiny_starts WHERE player_id=%ld AND source_uid='%s' AND category=%d AND eligible=1",id,uid,category);
  if (mysql_query(db,query) || !(result=mysql_store_result(db))) return -1;
  row=mysql_fetch_row(result); ok=row!=NULL; mysql_free_result(result); return ok;
}
bool epic_destiny_flush(struct char_data *ch)
{
  struct epic_destiny_earnings *s;
  bool ok = false;
  if (!ch || IS_NPC(ch) || !ch->player_specials || ch->player_specials->destiny_flush_busy) return false;
  if (ch->player_specials->destiny_respec_pending && !epic_destiny_respec_recover(ch)) return false;
  if (ch->player_specials->destiny_sql_uncertain) {
    if (!epic_destiny_player_restore(ch,NULL)) return false;
  }
  if (EPIC_DESTINY(ch).destiny==DESTINY_ARCHMAGE && EPIC_DESTINY(ch).choices[4].branch==2 &&
      (!ch->player_specials->destiny_archmage_slot_ready || ch->player_specials->saved.destiny_archmage_slot_mask!=7)) {
    if (!epic_destiny_archmage_slots_recover(ch)) {
      ch->player_specials->destiny_load_failed=true;return false;
    }
  }
  s = &DESTINY_EARN(ch);
  if (!epic_destiny_earnings_valid(s)) return false;
  if (!s->count) return true;
  ch->player_specials->destiny_flush_busy = true;
  /* Checkpoint native progress and the SQL outbox before publishing XP.
   * A failed checkpoint leaves the event queued, not acknowledged. */
  if (!save_char_checked(ch,1)) goto done;
  while (s->count) {
    struct epic_destiny_event e = s->pending[0];
    struct epic_destiny_state prepared;
    struct epic_destiny_actor a = actor_of(ch);
    enum epic_destiny_store_result r;
    int credited = 0, old_level = epic_destiny_level(EPIC_DESTINY(ch).xp), level;
    bool found;
    char file[128];
    if (!get_filename(file,sizeof(file),PLR_FILE,GET_NAME(ch)) ||
        !epic_destiny_player_seen(ch,e.receipt,&found)) goto done;
    if (!found && earning(ch) &&
        e.occurred/86400 == epic_destiny_now()/86400 &&
        epic_destiny_prepare_xp(&EPIC_DESTINY(ch),&a,e.category,e.amount,
          e.occurred,epic_destiny_now(),&prepared,&credited)) {
      r = epic_destiny_player_commit(ch,&prepared,e.receipt);
      if (r == DESTINY_STORE_ERROR || r == DESTINY_STORE_PENDING) {
        ch->player_specials->destiny_sql_uncertain = true;
        goto done;
      }
      if (r == DESTINY_STORE_COMMITTED) {
        if (credited) send_to_char(ch,"You earn %d destiny XP from %s (%d/%d today).\r\n",credited,
          epic_destiny_categories[e.category].name,EPIC_DESTINY(ch).daily_total,EPIC_DESTINY_DAILY_CAP);
        else if (e.amount && ch->player_specials->destiny_notice_after <= epic_destiny_now()) {
          send_to_char(ch,"Your %s or total daily destiny XP limit is reached. Other game rewards still apply.\r\n",
            epic_destiny_categories[e.category].name);
          ch->player_specials->destiny_notice_after = epic_destiny_now()+60;
        }
        for (level = old_level+1; level <= epic_destiny_level(EPIC_DESTINY(ch).xp); ++level) {
          if (!EPIC_DESTINY(ch).destiny) continue;
          if (!(level%2)) send_to_char(ch,"You gain a free epic feat point. Spend it in study.\r\n");
          send_to_char(ch,"Destiny level %d unlocked: %s%s.\r\n",level,
            epic_destiny_reward_name(EPIC_DESTINY(ch).destiny,level),
            epic_destiny_catalog[EPIC_DESTINY(ch).destiny].branches[level] ? " (choice pending)" : "");
        }
        if (!EPIC_DESTINY(ch).destiny && epic_destiny_level(EPIC_DESTINY(ch).xp)>old_level)
          send_to_char(ch,"Your destiny XP is banked. Choose a destiny to unlock its earned levels and benefits.\r\n");
        if(EPIC_DESTINY(ch).destiny && epic_destiny_level(EPIC_DESTINY(ch).xp)!=old_level) affect_total(ch);
      }
    } else if (!found) {
      /* Original occurrence time is immutable: never bank yesterday's
       * activity or a source that failed its level-30 eligibility check. */
      log("DESTINY: expired/ineligible event %s for %ld discarded",e.receipt,GET_IDNUM(ch));
    }
    memmove(s->pending,s->pending+1,(s->count-1)*sizeof(s->pending[0])); --s->count;
    memset(&s->pending[s->count],0,sizeof(s->pending[0]));
    if (!save_char_checked(ch,1)) {
      memmove(s->pending+1,s->pending,s->count*sizeof(s->pending[0]));
      s->pending[0] = e; ++s->count;
      goto done;
    }
  }
  ok = true;
done:
  ch->player_specials->destiny_flush_busy = false;
  return ok;
}
bool epic_destiny_queue(struct char_data *ch, const struct epic_destiny_event *e)
{
  struct epic_destiny_earnings *s;
  unsigned int i;
  if (!ch || IS_NPC(ch) || !ch->player_specials || !epic_destiny_event_valid(e)) return false;
  if (ch->player_specials->destiny_sql_uncertain && !epic_destiny_flush(ch)) return false;
  s = &DESTINY_EARN(ch);
  if (!epic_destiny_earnings_valid(s)) return false;
  for (i = 0; i < s->count; ++i) if (!strcmp(s->pending[i].receipt,e->receipt)) return epic_destiny_flush(ch);
  if (!earning(ch)) return true;
  if (s->count == DESTINY_PENDING_MAX && !epic_destiny_flush(ch)) return false;
  s->pending[s->count++] = *e;
  return epic_destiny_flush(ch);
}
void epic_destiny_work_begin(struct char_data *ch, int slot, int category, int method, int baseline)
{
  struct epic_destiny_work *w;
  if (!ch || IS_NPC(ch) || !ch->player_specials || slot < 0 || slot >= DESTINY_WORK_SLOTS) return;
  if (!earning(ch) || !epic_destiny_flush(ch)) return;
  w = &DESTINY_EARN(ch).work[slot];
  if (w->completed) return;
  memset(w,0,sizeof(*w));
  if (!legendary_uuid_generate(w->uid)) return;
  w->category = category; w->method = method; w->seconds = baseline; w->started = epic_destiny_now();
  if (!epic_destiny_player_checkpoint(ch)) memset(w,0,sizeof(*w));
}
void epic_destiny_work_complete(struct char_data *ch, int slot, int method)
{
  struct epic_destiny_work *w;
  struct epic_destiny_event e = {{0},0,0,0,0};
  if (!ch || IS_NPC(ch) || !ch->player_specials || slot < 0 || slot >= DESTINY_WORK_SLOTS) return;
  w = &DESTINY_EARN(ch).work[slot];
  if (!*w->uid || w->method != method) return;
  snprintf(e.receipt,sizeof(e.receipt),"work:%s",w->uid);
  e.category = w->category; e.amount = epic_destiny_activity_weight(w->category,1,w->seconds);
  e.started = w->started;
  if (!w->completed) w->completed = epic_destiny_now();
  e.occurred = w->completed;
  if (!e.amount) { memset(w,0,sizeof(*w)); return; }
  /* The durable pending event and cleared work token share one player checkpoint. */
  if (DESTINY_EARN(ch).count == DESTINY_PENDING_MAX) epic_destiny_flush(ch);
  if (DESTINY_EARN(ch).count < DESTINY_PENDING_MAX) {
    memset(w,0,sizeof(*w));
    if (!epic_destiny_queue(ch,&e)) log("DESTINY: work award %s queued for recovery",e.receipt);
  }
}
void epic_destiny_harvest_instant(struct char_data *ch, int base_yield)
{
  struct epic_destiny_event e = {{0},DESTINY_HARVESTING,10,0,0};
  char uid[33];
  if (base_yield <= 0 || !earning(ch) || !legendary_uuid_generate(uid)) return;
  snprintf(e.receipt,sizeof(e.receipt),"harvest:%s",uid);
  e.started = e.occurred = epic_destiny_now(); epic_destiny_queue(ch,&e);
}
void epic_destiny_quest_begin(struct char_data *ch, int slot)
{
  if (ch && !IS_NPC(ch) && slot >= 0 && slot < DESTINY_QUEST_SLOTS)
  {
    DESTINY_EARN(ch).quests[slot] = earning(ch) ? epic_destiny_now() : 0;
    if (earning(ch) && !epic_destiny_player_checkpoint(ch)) DESTINY_EARN(ch).quests[slot] = 0;
  }
}
void epic_destiny_quest_complete(struct char_data *ch, int slot, int vnum, int tier)
{
  struct epic_destiny_event e = {{0},DESTINY_QUESTS,0,0,0};
  if (!ch || IS_NPC(ch) || slot < 0 || slot >= DESTINY_QUEST_SLOTS || vnum <= 0) return;
  e.started = DESTINY_EARN(ch).quests[slot]; e.occurred = epic_destiny_now();
  e.amount = epic_destiny_activity_weight(e.category,tier,0);
  snprintf(e.receipt,sizeof(e.receipt),"quest:%d:%" PRId64,vnum,e.occurred/86400);
  if (e.started) epic_destiny_queue(ch,&e);
  DESTINY_EARN(ch).quests[slot] = 0;
}
void epic_destiny_mission_begin(struct char_data *ch)
{
  if (ch && !IS_NPC(ch)) {
    DESTINY_EARN(ch).mission = earning(ch) ? epic_destiny_now() : 0;
    if (earning(ch) && !epic_destiny_player_checkpoint(ch)) DESTINY_EARN(ch).mission = 0;
  }
}
void epic_destiny_mission_complete(struct char_data *ch, int template_id, int difficulty)
{
  struct epic_destiny_event e = {{0},DESTINY_QUESTS,0,0,0};
  if (!ch || IS_NPC(ch) || template_id < 0 || difficulty < 0 || difficulty > 5) return;
  e.started = DESTINY_EARN(ch).mission; e.occurred = epic_destiny_now();
  e.amount = epic_destiny_activity_weight(e.category,1+difficulty/2,0);
  snprintf(e.receipt,sizeof(e.receipt),"mission:%d:%" PRId64,template_id,e.occurred/86400);
  if (e.started) epic_destiny_queue(ch,&e);
  DESTINY_EARN(ch).mission = 0;
}

#define DESTINY_ENCOUNTERS_MAX 128
#define DESTINY_PARTICIPANTS_MAX 128
struct participant { long id; int64_t at, started, enrolled; bool expedition, bounty; };
struct destiny_encounter {
  struct char_data *victim;
  char uid[33];
  bool staff, dead;
  int64_t occurred;
  unsigned int count;
  struct participant participants[DESTINY_PARTICIPANTS_MAX];
  struct destiny_encounter *next;
};
static struct destiny_encounter *encounters;
static struct char_data *owner(struct char_data *ch)
{
  int n = 0;
  if (ch && IS_NPC(ch) && !ch->master && ch->confuser_idnum > 0) {
    struct char_data *pc;
    for (pc = character_list; pc; pc = pc->next)
      if (!IS_NPC(pc) && GET_IDNUM(pc) == ch->confuser_idnum) return pc;
  }
  while (ch && IS_NPC(ch) && ch->master && n++ < 8) ch = ch->master;
  return ch && !IS_NPC(ch) ? ch : NULL;
}
static bool real_victim(struct char_data *v)
{
  return v && IS_MOB(v) && GET_MOB_VNUM(v) > 0 && GET_LEVEL(v) >= 25 &&
    !v->master && !IS_PET(v) && !AFF_FLAGGED(v,AFF_CHARM) && !MOB_FLAGGED(v,MOB_NOKILL) &&
    !v->legendary_test_encounter && !v->legendary_owned_instance &&
    !MOB_FLAGGED(v,MOB_C_FAMILIAR) && !MOB_FLAGGED(v,MOB_C_ANIMAL) &&
    !MOB_FLAGGED(v,MOB_C_MOUNT) && !MOB_FLAGGED(v,MOB_EIDOLON) &&
    !MOB_FLAGGED(v,MOB_GOLEM) && !MOB_FLAGGED(v,MOB_SUMMON_SOLAR);
}
static struct destiny_encounter *find(struct char_data *v, bool create)
{
  struct destiny_encounter *e;
  unsigned int n = 0;
  for (e = encounters; e; e = e->next) { if (e->victim == v) return e; ++n; }
  if (!create || n >= DESTINY_ENCOUNTERS_MAX || !real_victim(v)) return NULL;
  e = calloc(1,sizeof(*e)); if (!e) return NULL;
  if (!legendary_uuid_generate(e->uid)) { free(e); return NULL; }
  e->victim = v; e->next = encounters; encounters = e; return e;
}
void epic_destiny_source_forget(struct char_data *v)
{
  struct destiny_encounter **p = &encounters, *e;
  while (*p) { e = *p; if (e->victim == v) { *p = e->next; free(e); return; } p = &e->next; }
}
void epic_destiny_source_action(struct char_data *ch, struct char_data *v, int kind,
    struct char_data *ally, int amount)
{
  struct char_data *pc = owner(ch), *supported = owner(ally);
  struct destiny_encounter *e;
  unsigned int i;
  if (!pc || !real_victim(v) || amount <= 0 || IN_ROOM(pc) == NOWHERE || IN_ROOM(pc) != IN_ROOM(v)) return;
  if (ally && (!supported || IN_ROOM(supported) != IN_ROOM(v) || GET_HIT(supported) <= 0 ||
      (supported != pc && (!GROUP(pc) || GROUP(pc) != GROUP(supported))) ||
      (FIGHTING(ally) != v && FIGHTING(supported) != v && FIGHTING(v) != ally && FIGHTING(v) != supported))) return;
  if (kind < CLAN_COMBAT_DAMAGE || kind > CLAN_COMBAT_HOSTILE_HIT) return;
  if (!(e = find(v,true)) || e->dead) return;
  if (GET_LEVEL(pc) >= LVL_IMMORT) e->staff = true;
  if (!earning(pc)) return;
  for (i = 0; i < e->count; ++i) if (e->participants[i].id == GET_IDNUM(pc)) break;
  if (i == DESTINY_PARTICIPANTS_MAX) { e->staff = true; return; }
  if (i == e->count) { ++e->count; e->participants[i].id = GET_IDNUM(pc); e->participants[i].started = epic_destiny_now(); e->participants[i].enrolled=EPIC_DESTINY(pc).enrolled_at; }
  e->participants[i].at = epic_destiny_now();
}
void epic_destiny_source_support(struct char_data *ch, struct char_data *ally, int kind, int amount)
{
  struct char_data *v;
  if (!ally || IN_ROOM(ally) == NOWHERE || amount <= 0) return;
  for (v = world[IN_ROOM(ally)].people; v; v = v->next_in_room)
    if (real_victim(v)) epic_destiny_source_action(ch,v,kind,ally,amount);
}
static struct char_data *eligible(struct destiny_encounter *e, unsigned int i, struct char_data *killer)
{
  struct char_data *pc, *leader = owner(killer);
  if (!leader || GET_LEVEL(leader)>=LVL_IMMORT || e->staff || !real_victim(e->victim) || i >= e->count ||
      epic_destiny_now() < e->participants[i].at || epic_destiny_now()-e->participants[i].at > 60) return NULL;
  for (pc = character_list; pc; pc = pc->next)
    if (!IS_NPC(pc) && GET_IDNUM(pc) == e->participants[i].id) break;
  if (!earning(pc) || !pc->desc || STATE(pc->desc) != CON_PLAYING || GET_HIT(pc) <= 0 || GET_POS(pc) <= POS_DEAD || IN_ROOM(pc) != IN_ROOM(e->victim) ||
      (pc != leader && !is_player_grouped(pc,leader))) return NULL;
  return pc;
}
static int bounty_reserved(struct char_data *pc, int prototype)
{
  MYSQL_POOL_CONN *connection;
  struct json_object *o = NULL, *definition = NULL, *target = NULL, *state=NULL, *accepted=NULL, *expires=NULL, *clan=NULL, *uid=NULL;
  enum clan_repository_result r;
  int result = 0;
  if (GET_CLAN(pc) == 0 || GET_CLAN(pc) == NO_CLAN || !clan_persistence_sql_authority() ||
      !clan_buff_runtime_policy()->controls.contracts || !clan_progression_campaign_supported() ||
      clan_buff_runtime_policy()->controls.store_mode!=CLAN_STORE_MYSQL ||
      clan_buff_runtime_policy()->controls.mode!=CLAN_PROGRESSION_LIVE) return 0;
  if (!mysql_available || !(connection = mysql_pool_acquire())) return -1;
  r = clan_objective_active(connection->conn,GET_IDNUM(pc),CLAN_SOURCE_BOUNTY,&o);
  if (r == CLAN_REPO_OK && o) {
    json_object_object_get_ex(o,"definition",&definition);
    if (definition) json_object_object_get_ex(definition,"target",&target);
    json_object_object_get_ex(o,"state",&state);
    json_object_object_get_ex(o,"accepted_at",&accepted);
    json_object_object_get_ex(o,"expires_at",&expires);
    json_object_object_get_ex(o,"clan_uid",&clan);
    json_object_object_get_ex(o,"contract_uid",&uid);
    if (json_object_get_int(target)==prototype && json_object_get_int(state)==0 &&
        json_object_get_int64(accepted)<=epic_destiny_now() && json_object_get_int64(expires)>epic_destiny_now() &&
        clan_persistence_progression_access(pc,json_object_get_string(clan)))
      result=contract_started(connection->conn,GET_IDNUM(pc),json_object_get_string(uid),DESTINY_BOUNTIES);
  } else if (r != CLAN_REPO_NOT_FOUND) result = -1;
  if (o) json_object_put(o);
  mysql_pool_release(connection); return result;
}
static void death_event(struct destiny_encounter *e,unsigned int i,struct epic_destiny_event *event,bool hunt)
{
  struct char_data *v=e->victim;
  memset(event,0,sizeof(*event));
  event->category=hunt ? DESTINY_HUNTS : DESTINY_COMBAT;
  event->amount=hunt ? 125 : epic_destiny_activity_weight(DESTINY_COMBAT,
      MOB_FLAGGED(v,MOB_LEGENDARY_BOSS) ? 3 : GET_LEVEL(v)>=35 ? 2 : 1,0);
  event->started=hunt ? v->mob_specials.hunt_expires_at-HUNT_REFRESH_SECONDS : e->participants[i].started;
  event->occurred=e->occurred ? e->occurred : epic_destiny_now();
  if (hunt) snprintf(event->receipt,sizeof(event->receipt),"hunt:%ld:%lld:%d",v->mob_specials.hunt_owner_id,
      (long long)v->mob_specials.hunt_expires_at,v->mob_specials.hunt_slot);
  else snprintf(event->receipt,sizeof(event->receipt),"kill:%s",e->uid);
}
void epic_destiny_prepare_death(struct char_data *v,struct char_data *killer)
{
  struct destiny_encounter *e=find(v,false);
  MYSQL_POOL_CONN *connection;
  unsigned int i;
  char query[640];
  if (!e) return;
  if (!e->occurred) e->occurred=epic_destiny_now();
  if (!mysql_available || !(connection=mysql_pool_acquire())) { e->staff=true; return; }
  if (mysql_query(connection->conn,"START TRANSACTION")) { mysql_pool_release(connection); e->staff=true; return; }
  for (i=0;i<e->count;++i) {
    struct char_data *pc=eligible(e,i,killer);
    struct epic_destiny_event event;
    int category;
    if (!pc) continue;
    e->participants[i].bounty=bounty_reserved(pc,GET_MOB_VNUM(v))!=0;
    death_event(e,i,&event,MOB_FLAGGED(v,MOB_HUNTS_TARGET));
    if (!epic_destiny_event_valid(&event)) continue;
    category=event.category==DESTINY_HUNTS ? DESTINY_HUNTS : e->participants[i].bounty ? DESTINY_BOUNTIES : DESTINY_COMBAT;
    snprintf(query,sizeof(query),"INSERT IGNORE INTO epic_destiny_deaths(player_id,death_uid,receipt,category,amount,started_at,occurred_at,ready) VALUES(%ld,'%s','%s',%d,%d,%lld,%lld,0)",
      GET_IDNUM(pc),e->uid,event.receipt,category,event.amount,(long long)event.started,(long long)event.occurred);
    if (mysql_query(connection->conn,query)) break;
  }
  if (i<e->count || mysql_query(connection->conn,"COMMIT")) { mysql_query(connection->conn,"ROLLBACK"); e->staff=true; }
  mysql_pool_release(connection);
}
void epic_destiny_bind_death(void *database,struct char_data *v,const char *uid)
{
  struct destiny_encounter *e=find(v,false); char query[256];
  if (!e || !legendary_uuid_valid(uid)) return;
  snprintf(query,sizeof(query),"UPDATE epic_destiny_deaths SET native_uid='%s' WHERE death_uid='%s' AND native_uid IS NULL",uid,e->uid);
  if (mysql_query(database,query)) e->staff=true;
}
static bool death_ready(struct destiny_encounter *e,long id,int category)
{
  MYSQL_POOL_CONN *connection; char query[256]; bool ok;
  if (!mysql_available || !(connection=mysql_pool_acquire())) return false;
  snprintf(query,sizeof(query),"UPDATE epic_destiny_deaths SET ready=1 WHERE player_id=%ld AND death_uid='%s' AND category=%d",id,e->uid,category);
  ok=mysql_query(connection->conn,query)==0;
  mysql_pool_release(connection); return ok;
}
void epic_destiny_source_death(struct char_data *v, struct char_data *killer)
{
  struct destiny_encounter *e = find(v,false);
  unsigned int i;
  if (!e || e->dead) return;
  e->dead = true;
  if (MOB_FLAGGED(v,MOB_HUNTS_TARGET)) return; /* award only after the native SQL completion */
  for (i = 0; i < e->count; ++i) {
    struct char_data *pc = eligible(e,i,killer);
    struct epic_destiny_event event = {{0},DESTINY_COMBAT,0,0,0};
    if (!pc || e->participants[i].expedition || e->participants[i].bounty) continue;
    death_event(e,i,&event,false);
    if (!death_ready(e,GET_IDNUM(pc),DESTINY_COMBAT)) continue;
    epic_destiny_queue(pc,&event);
  }
}
void epic_destiny_hunt_complete(struct char_data *killer, struct char_data *v)
{
  struct destiny_encounter *e = find(v,false);
  unsigned int i;
  if (!e || !MOB_FLAGGED(v,MOB_HUNTS_TARGET)) return;
  for (i = 0; i < e->count; ++i) {
    struct char_data *pc = eligible(e,i,killer);
    struct epic_destiny_event event = {{0},DESTINY_HUNTS,125,0,0};
    if (!pc) continue;
    death_event(e,i,&event,true);
    if (!death_ready(e,GET_IDNUM(pc),DESTINY_HUNTS)) continue;
    epic_destiny_queue(pc,&event);
  }
}
void epic_destiny_reserve_expedition(void *database, struct char_data *v, const char *uid)
{
  MYSQL *db = database;
  MYSQL_RES *result;
  MYSQL_ROW row;
  struct destiny_encounter *e = find(v,false);
  char query[512];
  if (!e || !legendary_uuid_valid(uid)) return;
  snprintf(query,sizeof(query),"SELECT e.participants,s.player_id,s.started_at FROM clan_expedition_events e JOIN epic_destiny_starts s ON s.source_uid=e.outing_uid AND s.category=7 AND s.eligible=1 WHERE e.event_uid='%s'",uid);
  if (mysql_query(db,query) || !(result = mysql_store_result(db))) {
    unsigned int i;
    for (i=0;i<e->count;++i) e->participants[i].expedition = true;
    return;
  }
  while ((row = mysql_fetch_row(result))) {
    struct json_object *a = row[0] ? json_tokener_parse(row[0]) : NULL;
    size_t j; unsigned int i;
    if (a && json_object_is_type(a,json_type_array))
      for (j = 0; j < json_object_array_length(a); ++j)
        for (i = 0; i < e->count; ++i)
          if (e->participants[i].id == json_object_get_int64(json_object_array_get_idx(a,j)) && row[1] && row[2] &&
              e->participants[i].id==strtoll(row[1],NULL,10) && e->participants[i].enrolled<=strtoll(row[2],NULL,10)) {
            char update[256];
            e->participants[i].expedition=true;
            snprintf(update,sizeof(update),"UPDATE epic_destiny_deaths SET category=7 WHERE player_id=%ld AND death_uid='%s' AND category=1",e->participants[i].id,e->uid);
            if (mysql_query(db,update)) e->staff=true;
          }
    if (a) json_object_put(a);
  }
  mysql_free_result(result);
}
static struct json_object *get(struct json_object *o, const char *key)
{ struct json_object *v = NULL; if (o) json_object_object_get_ex(o,key,&v); return v; }
static int64_t num(struct json_object *o, const char *key) { return json_object_get_int64(get(o,key)); }
static const char *str(struct json_object *o, const char *key)
{ const char *s = json_object_get_string(get(o,key)); return s ? s : ""; }
bool epic_destiny_clan_receipt(struct char_data *ch, struct json_object *receipt)
{
  struct json_object *event = get(receipt,"event");
  struct epic_destiny_event e = {{0},0,0,0,0};
  MYSQL_POOL_CONN *connection;
  MYSQL_RES *result; MYSQL_ROW row;
  char query[512];
  const char *uid = str(event,"operation_uid"), *source = str(event,"event_uid");
  int kind = (int)num(event,"source"), eligible_start;
  bool found;
  if (!ch || IS_NPC(ch) || !ch->player_specials) return true;
  if (num(receipt,"status") != 1 || num(event,"player_id") != GET_IDNUM(ch) ||
      !legendary_uuid_valid(uid) || !legendary_uuid_valid(source)) return false;
  if (kind == CLAN_SOURCE_BOUNTY) e.category = DESTINY_BOUNTIES;
  else if (kind == CLAN_SOURCE_EXPEDITION_PERSONAL) e.category = DESTINY_EXPEDITIONS;
  else if (kind == CLAN_SOURCE_GATHERING || kind == CLAN_SOURCE_DELIVERY) e.category = DESTINY_LOGISTICS;
  else return true; /* Shared clan awards and supply's secondary receipt are not personal XP. */
  if (!earning(ch)) {
    /* An eligible start cannot bank a completion made after ordinary level
     * loss. Retain a one-way denial before acknowledging the native claim. */
    if (EPIC_DESTINY(ch).xp==EPIC_DESTINY_MAX_XP) return true;
    if (!mysql_available || !(connection=mysql_pool_acquire())) return false;
    snprintf(query,sizeof(query),"UPDATE epic_destiny_starts SET eligible=0 WHERE player_id=%ld AND source_uid='%s' AND category=%d",GET_IDNUM(ch),
      kind==CLAN_SOURCE_EXPEDITION_PERSONAL || kind==CLAN_SOURCE_DELIVERY ? source : uid,e.category);
    eligible_start=mysql_query(connection->conn,query)==0;
    mysql_pool_release(connection); return eligible_start!=0;
  }
  snprintf(e.receipt,sizeof(e.receipt),"clan:%s",uid);
  if (!epic_destiny_player_seen(ch,e.receipt,&found)) return false;
  if (found) return true;
  if (!mysql_available || !(connection = mysql_pool_acquire())) return false;
  if (kind == CLAN_SOURCE_EXPEDITION_PERSONAL)
    snprintf(query,sizeof(query),"SELECT started_at FROM clan_expedition_outings WHERE outing_uid='%s'",source);
  else if (kind == CLAN_SOURCE_DELIVERY)
    snprintf(query,sizeof(query),"SELECT c.accepted_at FROM clan_delivery_contracts c JOIN clan_delivery_operations o ON o.accepted_uid=c.accepted_uid WHERE o.operation_uid='%s' AND c.player_id=%ld",uid,GET_IDNUM(ch));
  else snprintf(query,sizeof(query),"SELECT accepted_at FROM clan_objective_contracts WHERE contract_uid='%s' AND player_id=%ld",uid,GET_IDNUM(ch));
  if (mysql_query(connection->conn,query) || !(result = mysql_store_result(connection->conn))) {
    mysql_pool_release(connection); return false;
  }
  row = mysql_fetch_row(result); if (row && row[0]) e.started = strtoll(row[0],NULL,10);
  mysql_free_result(result);
  eligible_start=contract_started(connection->conn,GET_IDNUM(ch),
      kind==CLAN_SOURCE_EXPEDITION_PERSONAL || kind==CLAN_SOURCE_DELIVERY ? source : uid,
      e.category);
  mysql_pool_release(connection);
  if (eligible_start<0) return false;
  e.occurred = num(event,"occurred_at");
  e.amount = epic_destiny_activity_weight(e.category,1,0);
  if (!eligible_start) e.amount=0;
  if (eligible_start && (kind==CLAN_SOURCE_BOUNTY || kind==CLAN_SOURCE_EXPEDITION_PERSONAL)) {
    int attributed=0;
    if (!(connection=mysql_pool_acquire())) return false;
    if (kind==CLAN_SOURCE_BOUNTY)
      snprintf(query,sizeof(query),"SELECT d.category FROM clan_objective_events e JOIN epic_destiny_deaths d ON d.native_uid=e.event_uid AND d.player_id=e.player_id WHERE e.contract_uid='%s' ORDER BY d.event_order DESC LIMIT 1",uid);
    else
      snprintf(query,sizeof(query),"SELECT d.category FROM clan_expedition_events e JOIN epic_destiny_deaths d ON d.native_uid=e.event_uid AND d.player_id=%ld WHERE e.outing_uid='%s' ORDER BY d.event_order DESC LIMIT 1",GET_IDNUM(ch),source);
    if (mysql_query(connection->conn,query) || !(result=mysql_store_result(connection->conn))) { mysql_pool_release(connection); return false; }
    row=mysql_fetch_row(result); if (row && row[0]) attributed=atoi(row[0]);
    mysql_free_result(result); mysql_pool_release(connection);
    if (attributed!=e.category) e.amount=0; /* durable precedence/no useful participation */
  }
  snprintf(e.receipt,sizeof(e.receipt),"clan:%s",uid);
  return epic_destiny_event_valid(&e) && epic_destiny_queue(ch,&e);
}
static void recover_deaths(struct char_data *ch)
{
  MYSQL_POOL_CONN *connection; MYSQL_RES *result; MYSQL_ROW row;
  struct epic_destiny_event events[32]; unsigned int n=0,i; char query[768];
  if (!earning(ch) || !mysql_available || !(connection=mysql_pool_acquire())) return;
  snprintf(query,sizeof(query),"SELECT receipt,category,amount,started_at,occurred_at FROM epic_destiny_deaths e WHERE player_id=%ld AND ready=1 AND category IN (1,5) AND occurred_at>=%lld AND NOT EXISTS (SELECT 1 FROM epic_destiny_receipts d WHERE d.player_id=e.player_id AND d.receipt=e.receipt) ORDER BY occurred_at,event_order LIMIT 32",GET_IDNUM(ch),(long long)(epic_destiny_now()/86400*86400));
  if (mysql_query(connection->conn,query) || !(result=mysql_store_result(connection->conn))) { mysql_pool_release(connection); return; }
  memset(events,0,sizeof(events));
  while (n<32 && (row=mysql_fetch_row(result))) {
    if (!row[0] || strlen(row[0])>=sizeof(events[n].receipt) || !row[1] || !row[2] || !row[3] || !row[4]) continue;
    strcpy(events[n].receipt,row[0]); events[n].category=atoi(row[1]); events[n].amount=atoi(row[2]);
    events[n].started=strtoll(row[3],NULL,10); events[n].occurred=strtoll(row[4],NULL,10); ++n;
  }
  mysql_free_result(result); mysql_pool_release(connection);
  for(i=0;i<n;++i) epic_destiny_queue(ch,&events[i]);
}
static void recover_sql(struct char_data *ch)
{
  MYSQL_POOL_CONN *connection; MYSQL_RES *result; MYSQL_ROW row;
  char query[1024], ids[32][33]; unsigned int count = 0, i;
  if (!earning(ch) || !mysql_available || !clan_persistence_sql_authority() || !(connection = mysql_pool_acquire())) return;
  snprintf(query,sizeof(query),"SELECT operation_uid FROM clan_reward_receipts WHERE player_id=%ld AND receipt_status=1 AND source_id IN (3,4,5,6) AND occurred_at_utc>=%lld AND NOT EXISTS (SELECT 1 FROM epic_destiny_receipts d WHERE d.player_id=clan_reward_receipts.player_id AND d.receipt=CONCAT('clan:',clan_reward_receipts.operation_uid)) ORDER BY occurred_at_utc,operation_uid LIMIT 32",
    GET_IDNUM(ch),(long long)(epic_destiny_now()/86400*86400));
  if (mysql_query(connection->conn,query) || !(result = mysql_store_result(connection->conn))) { mysql_pool_release(connection); return; }
  while (count < 32 && (row = mysql_fetch_row(result))) {
    if (row[0] && legendary_uuid_valid(row[0])) { strcpy(ids[count],row[0]); ++count; }
  }
  mysql_free_result(result);
  for (i = 0; i < count; ++i) {
    struct json_object *receipt = NULL;
    if (clan_reward_load(connection->conn,ids[i],&receipt) == CLAN_REPO_OK) epic_destiny_clan_receipt(ch,receipt);
    if (receipt) json_object_put(receipt);
  }
  mysql_pool_release(connection);
}
void epic_destiny_earnings_tick(void)
{
  static int64_t next;
  struct char_data *ch;
  struct destiny_encounter **p = &encounters, *e;
  if (epic_destiny_now() < next) return;
  next = epic_destiny_now()+30;
  while (*p) {
    e = *p;
    if (!e->count && !e->staff) { *p = e->next; free(e); }
    else if (e->count && epic_destiny_now()-e->participants[e->count-1].at > 600 &&
        !FIGHTING(e->victim) && GET_HIT(e->victim) >= GET_MAX_HIT(e->victim)) { *p = e->next; free(e); }
    else p = &e->next;
  }
  for (ch = character_list; ch; ch = ch->next) if (!IS_NPC(ch) && ch->desc && STATE(ch->desc) == CON_PLAYING) {
    int slot;
    epic_destiny_flush(ch);
    for (slot=0;slot<DESTINY_WORK_SLOTS;++slot)
      if (DESTINY_EARN(ch).work[slot].completed)
        epic_destiny_work_complete(ch,slot,DESTINY_EARN(ch).work[slot].method);
    recover_deaths(ch); recover_sql(ch);
  }
}
void epic_destiny_progress(struct char_data *ch)
{
  int level, i, total;
  int64_t reset, remaining;
  bool current,has_details=false;
  if (!ch || IS_NPC(ch) || !epic_destiny_player_valid(ch,NULL,0)) return;
  level = epic_destiny_level(EPIC_DESTINY(ch).xp);
  current = EPIC_DESTINY(ch).day >= epic_destiny_now()/86400;
  total = current ? EPIC_DESTINY(ch).daily_total : 0;
  reset = ((current ? EPIC_DESTINY(ch).day : epic_destiny_now()/86400)+1)*86400-epic_destiny_now();
  send_to_char(ch,"\r\n  \tYDestiny progress\tn\r\n  \tC------------------------------------------------------------\tn\r\n");
  send_to_char(ch,"  Destiny: \tW%s\tn  |  %s: \tW%d/10\tn\r\n  XP: \tW%lld / %lld\tn\r\n",
    epic_destiny_catalog[EPIC_DESTINY(ch).destiny].name,
    EPIC_DESTINY(ch).destiny ? "Level" : "Banked levels",level,(long long)EPIC_DESTINY(ch).xp,
    (long long)EPIC_DESTINY_MAX_XP);
  send_to_char(ch,"  Today: \tW%d / 1000\tn  |  Reset in %lldh %lldm %llds (00:00 UTC)\r\n",
    total,(long long)(reset/3600),(long long)(reset/60%60),(long long)(reset%60));
  if (level < 10) {
    remaining = epic_destiny_threshold(level+1)-EPIC_DESTINY(ch).xp;
    if (EPIC_DESTINY(ch).destiny)
      send_to_char(ch,"\r\n  \tCNext:\tn %s\r\n    %lld XP remaining (%lld full-cap allowances)\r\n",
        epic_destiny_reward_name(EPIC_DESTINY(ch).destiny,level+1),
        (long long)remaining,(long long)((remaining+999)/1000));
    else if (remaining > 0)
      send_to_char(ch,"\r\n  \tCNext:\tn Choose a destiny to unlock your banked levels\r\n    %lld XP to the next banked level (%lld full-cap allowances)\r\n",
        (long long)remaining,(long long)((remaining+999)/1000));
    else
      send_to_char(ch,"\r\n  \tCNext:\tn Choose a destiny to unlock your banked levels\r\n");
  }
  if (EPIC_DESTINY(ch).destiny)
    send_to_char(ch,"  Epic feat points in study: \tW%d/%d\tn (levels 2, 4, 6, 8, 10)\r\n",
      epic_destiny_player_feat_points(ch),epic_destiny_feat_entitlement(EPIC_DESTINY(ch).xp));
  else
    send_to_char(ch,"  Epic feat points: banked until you choose a destiny\r\n");
  send_to_char(ch,"\r\n  \tCDaily categories\tn\r\n");
  for (i = 1; i <= 8; ++i) send_to_char(ch,"  \tW%-20s\tn %3d/250\r\n    %s\r\n",epic_destiny_categories[i].name,
      current ? EPIC_DESTINY(ch).daily[i] : 0,epic_destiny_categories[i].activities);
  send_to_char(ch,"\r\n  \tCChoices and recovery\tn\r\n");
  for (i = 1; i <= level; ++i)
    if (epic_destiny_catalog[EPIC_DESTINY(ch).destiny].branches[i] && !EPIC_DESTINY(ch).choices[i].branch) {
      send_to_char(ch,"  \tYChoice pending\tn at level %d: %s\r\n",i,epic_destiny_reward_name(EPIC_DESTINY(ch).destiny,i));
      has_details=true;
    }
  for(i=1;i<=level;++i) {
    if(EPIC_DESTINY(ch).choices[i].branch) { send_to_char(ch,"  Level %d choice: branch %d, detail %d.\r\n",i,EPIC_DESTINY(ch).choices[i].branch,EPIC_DESTINY(ch).choices[i].detail);has_details=true; }
    if(EPIC_DESTINY(ch).ready[i]>epic_destiny_now()) { send_to_char(ch,"  Level %d recovery: %lld seconds remaining.\r\n",i,(long long)(EPIC_DESTINY(ch).ready[i]-epic_destiny_now()));has_details=true; }
  }
  if(!has_details) send_to_char(ch,"  None.\r\n");
  send_to_char(ch,"\r\n  Four category caps fill the daily total.\r\n  Native activity eligibility still applies.\r\n");
}
ACMD(do_destiny)
{
  epic_destiny_interface(ch,argument);
}
