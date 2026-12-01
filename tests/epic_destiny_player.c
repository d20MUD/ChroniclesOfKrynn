#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "db.h"
#include "mysql.h"
#include "clan_sources.h"
#include "clan_buff_runtime.h"
#include "clan_persistence.h"
#include "clan_objective_runtime.h"
#include "epic_destiny_player.h"
#include "epic_destiny_mysql.h"
#include "epic_destiny_runtime.h"
#include "hunts.h"
#include "feats.h"
#include "spells.h"
#include "handler.h"
#include "epic_feats.h"
#include "deities.h"
#include <assert.h>
#include <json-c/json.h>
static MYSQL_POOL_CONN connection;
static struct clan_progression_config policy;
static bool save_ok=true;
static int save_fail_after=-1;
static unsigned sequence;
static char messages[65536];
bool spell_prep_archmage_spent_slots(struct char_data *ch,int cls,int mask)
{ (void)ch;(void)cls;(void)mask;return false; }
bool spell_prep_archmage_revoke_slots(struct char_data *ch,int cls,int mask)
{ (void)ch;(void)cls;(void)mask;return false; }
#ifndef DESTINY_TYPED_INCLUDE
bool epic_destiny_archmage_slot_eligible(struct char_data *ch,int cls,int circle)
{ (void)ch;(void)cls;(void)circle;return false; }
#endif
struct char_data *character_list;
struct player_special_data dummy_mob;
struct feat_info feat_list[NUM_FEATS];
struct deity_info deity_list[NUM_DEITIES];
int feat_to_cfeat(int f) { return f==FEAT_WEAPON_FOCUS ? CFEAT_WEAPON_FOCUS : -1; }
int feat_to_sfeat(int f) { (void)f;return -1; }
int feat_to_skfeat(int f) { (void)f;return -1; }
int MAX(int a,int b) { return a>b?a:b; }
int MIN(int a,int b) { return a<b?a:b; }
void affect_total(struct char_data *ch) { (void)ch; }
void epic_destiny_effects_cancel(struct char_data *ch) { (void)ch; }
void epic_destiny_effects_cancel_owned(struct char_data *ch) { (void)ch; }
void epic_destiny_companion_refresh(struct char_data *ch) { (void)ch; }
bool religion_deity_valid(int deity) { return deity>0; }

struct room_data *world;
struct index_data *mob_index;
mob_rnum top_of_mobt;
bool mysql_available=true;
MYSQL_POOL_CONN *mysql_pool_acquire(void) { return mysql_available ? &connection : NULL; }
void mysql_pool_release(MYSQL_POOL_CONN *c) { assert(c==&connection); }
void basic_mud_log(const char *format,...) { (void)format; }
int get_filename(char *out,size_t size,int mode,const char *name)
{ (void)mode; (void)name; return snprintf(out,size,"unused")>0; }
size_t send_to_char(struct char_data *ch,const char *fmt,...)
{
  va_list ap; int n; size_t used=strlen(messages); (void)ch;
  va_start(ap,fmt); n=vsnprintf(messages+used,sizeof(messages)-used,fmt,ap); va_end(ap);
  return n<0 ? 0 : (size_t)n;
}
bool save_char_checked(struct char_data *ch,int mode)
{ (void)mode;if(save_fail_after==0) return false;if(save_fail_after>0) --save_fail_after;return save_ok && epic_destiny_player_checkpoint(ch); }
bool legendary_uuid_generate(char out[33]) { snprintf(out,33,"%032x",++sequence); return true; }
bool legendary_uuid_valid(const char *s) { size_t i; if(!s || strlen(s)!=32) return false; for(i=0;i<32;++i) if(!isxdigit((unsigned char)s[i])) return false; return true; }
int is_player_grouped(struct char_data *a,struct char_data *b) { return a==b || (GROUP(a) && GROUP(a)==GROUP(b)); }
const struct clan_progression_config *clan_buff_runtime_policy(void) { return &policy; }
bool clan_persistence_sql_authority(void) { return false; }
bool clan_progression_campaign_supported(void) { return true; }
bool clan_persistence_progression_access(struct char_data *ch,const char *uid) { (void)ch;(void)uid;return true; }
enum clan_repository_result clan_objective_active(MYSQL *db,int64_t id,int family,struct json_object **o)
{ (void)db; (void)id; (void)family; *o=NULL; return CLAN_REPO_NOT_FOUND; }
enum clan_repository_result clan_reward_load(MYSQL *db,const char *uid,struct json_object **o)
{ (void)db; (void)uid; *o=NULL; return CLAN_REPO_NOT_FOUND; }
static void enroll(struct char_data *ch)
{
  struct epic_destiny_actor actor={false,true,30}; struct epic_destiny_state next;
  epic_destiny_init(&EPIC_DESTINY(ch)); assert(epic_destiny_player_restore(ch,NULL));
  assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_CHAMPION,epic_destiny_now(),0,0,&next));
  assert(epic_destiny_player_commit(ch,&next,"enroll")==DESTINY_STORE_COMMITTED);
}
static void query(const char *q)
{ if (mysql_query(connection.conn,q)) { fprintf(stderr,"%s\n",mysql_error(connection.conn)); abort(); } }
static void clan_award(struct char_data *ch,int source,const char *uid,const char *event_uid)
{
  char body[512]; struct json_object *r;
  snprintf(body,sizeof(body),"{\"status\":1,\"event\":{\"player_id\":%ld,\"source\":%d,\"operation_uid\":\"%s\",\"event_uid\":\"%s\",\"occurred_at\":%lld}}",GET_IDNUM(ch),source,uid,event_uid,(long long)epic_destiny_now());
  r=json_tokener_parse(body); assert(r && epic_destiny_clan_receipt(ch,r));
  assert(epic_destiny_clan_receipt(ch,r)); json_object_put(r);
}
static int64_t xp(struct char_data *ch) { return EPIC_DESTINY(ch).xp; }
static void kill(struct char_data *ch,struct char_data *v)
{
  epic_destiny_prepare_death(v,ch); epic_destiny_source_death(v,ch);
  epic_destiny_source_death(v,ch); epic_destiny_source_forget(v);
}
int main(int argc,char **argv)
{
  struct char_data ch={0},ally={0},v={0};
  struct player_special_data ps={0},aps={0};
  struct descriptor_data d={0},ad={0}; struct group_data group={0};
  struct level_data study={0};
  struct room_data rooms[1]={{0}}; struct index_data mobs[1]={{0}};
  struct epic_destiny_event e={{0},DESTINY_COMBAT,10,0,0}; int64_t before;
  int i;
  assert(argc==2); connection.conn=mysql_init(NULL);
  assert(mysql_real_connect(connection.conn,NULL,"root","","clan_test",0,argv[1],0));
  ch.player_specials=&ps; ally.player_specials=&aps; ch.desc=&d; ally.desc=&ad;
  STATE(&d)=STATE(&ad)=CON_PLAYING; ch.player.name="DestinyTest"; ally.player.name="DestinyAlly";
  GET_LEVEL((&ch))=GET_LEVEL((&ally))=30; GET_IDNUM((&ch))=5000000007; GET_IDNUM((&ally))=5000000008;
  GET_HIT((&ch))=GET_HIT((&ally))=100; GET_POS((&ch))=GET_POS((&ally))=POS_STANDING;
  GET_MAX_HIT((&ch))=GET_MAX_HIT((&ally))=100;
  GET_REAL_RACE((&ch))=RACE_HUMAN; GET_EXP((&ch))=123456;
  epic_destiny_test_now=1800000000;
  enroll(&ch); enroll(&ally);
  epic_destiny_work_begin(&ch,0,DESTINY_CRAFTING,123,60); epic_destiny_test_now+=60;
  epic_destiny_work_complete(&ch,0,123); epic_destiny_work_complete(&ch,0,123);
  assert(xp(&ch)==10 && !DESTINY_EARN((&ch)).count);
  epic_destiny_work_begin(&ch,0,DESTINY_CRAFTING,123,60); epic_destiny_test_now+=60;
  save_ok=false; epic_destiny_work_complete(&ch,0,123);
  assert(xp(&ch)==10 && DESTINY_EARN((&ch)).count==1);
  save_ok=true; assert(epic_destiny_flush(&ch) && xp(&ch)==20);
  assert(epic_destiny_flush(&ch) && xp(&ch)==20);
  epic_destiny_quest_begin(&ch,0); epic_destiny_test_now++;
  epic_destiny_quest_complete(&ch,0,1234,1); assert(xp(&ch)==70);
  epic_destiny_quest_begin(&ch,0); epic_destiny_quest_complete(&ch,0,1234,3);
  assert(xp(&ch)==70); /* Same authored quest, same day, even if tier changes. */
  epic_destiny_mission_begin(&ch); epic_destiny_mission_complete(&ch,9,5); assert(xp(&ch)==220);
  epic_destiny_mission_begin(&ch); epic_destiny_mission_complete(&ch,10,5);
  assert(xp(&ch)==270 && EPIC_DESTINY((&ch)).daily[DESTINY_QUESTS]==250);
  epic_destiny_harvest_instant(&ch,0); assert(xp(&ch)==270);
  epic_destiny_harvest_instant(&ch,1000); assert(xp(&ch)==280);
  /* Completion recorded yesterday cannot be saved up and paid today. */
  epic_destiny_work_begin(&ch,0,DESTINY_CRAFTING,123,60);
  save_ok=false; epic_destiny_work_complete(&ch,0,123); save_ok=true;
  epic_destiny_test_now=(epic_destiny_now()/86400+1)*86400;
  assert(epic_destiny_flush(&ch) && xp(&ch)==280 && !DESTINY_EARN((&ch)).count);
  /* Runtime combat collector is independent of clan/legendary eligibility. */
  world=rooms; mob_index=mobs; mobs[0].vnum=1001; top_of_mobt=0;
  SET_BIT_AR(MOB_FLAGS((&v)),MOB_ISNPC); v.nr=0; IN_ROOM((&v))=IN_ROOM((&ch))=IN_ROOM((&ally))=0;
  GET_LEVEL((&v))=30; GET_MAX_HIT((&v))=GET_HIT((&v))=1000;
  character_list=&ch; ch.next=&ally; rooms[0].people=&ch; ch.next_in_room=&ally; ally.next_in_room=&v;
  GROUP((&ch))=GROUP((&ally))=&group; FIGHTING((&ch))=&v;
  before=xp(&ch);
  epic_destiny_source_action(&ch,&v,CLAN_COMBAT_DAMAGE,NULL,10);
  epic_destiny_source_support(&ally,&ch,CLAN_COMBAT_HEAL,10);
  kill(&ch,&v); assert(xp(&ch)==before+10 && xp(&ally)==10);
  /* Idle, remote, owned and staff-assisted kills do not qualify. */
  epic_destiny_source_action(&ch,&v,CLAN_COMBAT_DAMAGE,NULL,10); epic_destiny_test_now+=61;
  before=xp(&ch); kill(&ch,&v); assert(xp(&ch)==before);
  v.master=&ch; epic_destiny_source_action(&ch,&v,CLAN_COMBAT_DAMAGE,NULL,10); kill(&ch,&v); assert(xp(&ch)==before); v.master=NULL;
  epic_destiny_source_action(&ch,&v,CLAN_COMBAT_DAMAGE,NULL,10);
  GET_LEVEL((&ally))=LVL_IMMORT; epic_destiny_source_action(&ally,&v,CLAN_COMBAT_DAMAGE,NULL,1);
  kill(&ch,&v); assert(xp(&ch)==before); GET_LEVEL((&ally))=30;
  /* Hunt kill pays only after the native completion, once per participant. */
  SET_BIT_AR(MOB_FLAGS((&v)),MOB_HUNTS_TARGET);
  v.mob_specials.hunt_owner_id=GET_IDNUM((&ch)); v.mob_specials.hunt_slot=1;
  v.mob_specials.hunt_expires_at=epic_destiny_now()+HUNT_REFRESH_SECONDS;
  epic_destiny_source_action(&ch,&v,CLAN_COMBAT_DAMAGE,NULL,10);
  epic_destiny_prepare_death(&v,&ch); epic_destiny_source_death(&v,&ch); assert(xp(&ch)==before);
  epic_destiny_hunt_complete(&ch,&v); epic_destiny_hunt_complete(&ch,&v);
  assert(xp(&ch)==before+125); epic_destiny_source_forget(&v);
  /* Native SQL claim adapters reuse durable receipt identities, separately
   * from clan currency amounts and without paying shared/supply duplicates. */
  query("CREATE TABLE clan_objective_contracts(contract_uid CHAR(32), player_id BIGINT, accepted_at BIGINT)");
  query("INSERT INTO clan_objective_contracts VALUES('aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',5000000007,1800000000),('bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb',5000000007,1800000000)");
  query("CREATE TABLE clan_objective_events(contract_uid CHAR(32),event_uid CHAR(32),player_id BIGINT,occurred_at BIGINT)");
  query("INSERT INTO clan_objective_events VALUES('aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa','77777777777777777777777777777777',5000000007,1800000000)");
  query("INSERT INTO epic_destiny_deaths VALUES(5000000007,'77777777777777777777777777777777','77777777777777777777777777777777','kill:provenance',4,10,1800000000,1800000000,0,NULL)");
  epic_destiny_contract_begin(connection.conn,&ch,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",DESTINY_BOUNTIES,epic_destiny_now());
  epic_destiny_contract_begin(connection.conn,&ch,"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",DESTINY_LOGISTICS,epic_destiny_now());
  before=xp(&ch);
  clan_award(&ch,CLAN_SOURCE_BOUNTY,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
  clan_award(&ch,CLAN_SOURCE_GATHERING,"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb","bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
  assert(xp(&ch)==before+150);
  query("CREATE TABLE clan_expedition_outings(outing_uid CHAR(32), started_at BIGINT)");
  query("INSERT INTO clan_expedition_outings VALUES('cccccccccccccccccccccccccccccccc',1800000000)");
  query("CREATE TABLE clan_expedition_events(outing_uid CHAR(32),event_uid CHAR(32),participants JSON,occurred_at BIGINT)");
  query("INSERT INTO clan_expedition_events VALUES('cccccccccccccccccccccccccccccccc','88888888888888888888888888888888','[5000000007]',1800000000)");
  query("INSERT INTO epic_destiny_deaths VALUES(5000000007,'88888888888888888888888888888888','88888888888888888888888888888888','kill:expedition-provenance',7,10,1800000000,1800000000,0,NULL)");
  epic_destiny_contract_begin(connection.conn,&ch,"cccccccccccccccccccccccccccccccc",DESTINY_EXPEDITIONS,epic_destiny_now());
  clan_award(&ch,CLAN_SOURCE_EXPEDITION_PERSONAL,"dddddddddddddddddddddddddddddddd","cccccccccccccccccccccccccccccccc");
  assert(xp(&ch)==before+275);
  query("CREATE TABLE clan_delivery_contracts(accepted_uid CHAR(32), player_id BIGINT, accepted_at BIGINT)");
  query("CREATE TABLE clan_delivery_operations(operation_uid CHAR(32), accepted_uid CHAR(32))");
  query("INSERT INTO clan_delivery_contracts VALUES('eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee',5000000007,1800000000)");
  query("INSERT INTO clan_delivery_operations VALUES('ffffffffffffffffffffffffffffffff','eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee')");
  epic_destiny_contract_begin(connection.conn,&ch,"eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee",DESTINY_LOGISTICS,epic_destiny_now());
  clan_award(&ch,CLAN_SOURCE_DELIVERY,"ffffffffffffffffffffffffffffffff","eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee");
  assert(xp(&ch)==before+325);
  clan_award(&ch,CLAN_SOURCE_SUPPLY_ORDER,"99999999999999999999999999999999","99999999999999999999999999999999");
  assert(xp(&ch)==before+325);
  query("INSERT INTO clan_objective_contracts VALUES('66666666666666666666666666666666',5000000007,1800000000)");
  GET_LEVEL((&ch))=29;
  epic_destiny_contract_begin(connection.conn,&ch,"66666666666666666666666666666666",DESTINY_LOGISTICS,epic_destiny_now());
  GET_LEVEL((&ch))=30;
  epic_destiny_contract_begin(connection.conn,&ch,"66666666666666666666666666666666",DESTINY_LOGISTICS,epic_destiny_now());
  before=xp(&ch);
  clan_award(&ch,CLAN_SOURCE_GATHERING,"66666666666666666666666666666666","66666666666666666666666666666666");
  assert(xp(&ch)==before);
  query("INSERT INTO clan_objective_contracts VALUES('55555555555555555555555555555555',5000000007,1800000000)");
  epic_destiny_contract_begin(connection.conn,&ch,"55555555555555555555555555555555",DESTINY_LOGISTICS,epic_destiny_now());
  GET_LEVEL((&ch))=29;
  clan_award(&ch,CLAN_SOURCE_GATHERING,"55555555555555555555555555555555","55555555555555555555555555555555");
  GET_LEVEL((&ch))=30;
  clan_award(&ch,CLAN_SOURCE_GATHERING,"55555555555555555555555555555555","55555555555555555555555555555555");
  assert(xp(&ch)==before);
  /* All caps persist across a fresh SQL hydration. */
  before=xp(&ch);
  for(i=0;i<50;++i) epic_destiny_harvest_instant(&ch,500);
  assert(EPIC_DESTINY((&ch)).daily[DESTINY_HARVESTING]==250);
  assert(epic_destiny_player_restore(&ch,NULL) && xp(&ch)==before+250);
  assert(GET_EXP((&ch))==123456 && GET_REAL_RACE((&ch))==RACE_HUMAN && GET_HIT((&ch))==100);
  epic_destiny_progress(&ch); assert(strstr(messages,"00:00 UTC") && strstr(messages,"Harvesting"));
  /* Invalid/pre-enrollment/future events cannot alter progress. */
  strcpy(e.receipt,"future"); e.started=epic_destiny_now(); e.occurred=epic_destiny_now()+10;
  before=xp(&ch); assert(epic_destiny_queue(&ch,&e) && xp(&ch)==before);
  LEVELUP((&ch))=&study;
  /* Each even destiny level supplies one study point. Entitlement is derived
   * from XP, while spending shares the pfile checkpoint with selected feats. */
  for(i=1;i<=10;++i) {
    int bonus;
    EPIC_DESTINY((&ch)).xp=epic_destiny_threshold(i);
    bonus=epic_destiny_player_feat_points(&ch);
    assert(bonus==(i%2 ? 0 : 1));
    GET_EPIC_FEAT_POINTS((&ch))=2;
    assert(epic_destiny_player_finish_study(&ch,2+bonus,bonus,2+bonus)); /* cancel/no spending */
    assert(epic_destiny_player_feat_points(&ch)==bonus && GET_EPIC_FEAT_POINTS((&ch))==2);
    if (bonus) {
      study.destiny_pick_count=0;
      study.feats[FEAT_EPIC_TOUGHNESS]=1;
      epic_destiny_study_purchase(&ch,FEAT_EPIC_TOUGHNESS);
    }
    assert(epic_destiny_player_finish_study(&ch,2+bonus,bonus,2));
    if (bonus) { ++HAS_REAL_FEAT((&ch),FEAT_EPIC_TOUGHNESS);study.feats[FEAT_EPIC_TOUGHNESS]=0;study.destiny_pick_count=0; }

    assert(epic_destiny_player_feat_points(&ch)==0 && GET_EPIC_FEAT_POINTS((&ch))==2);
    assert(epic_destiny_player_finish_study(&ch,2,0,2));
    assert(epic_destiny_player_feat_points(&ch)==0);
  }
  assert(ps.saved.destiny_feats_spent==5);
  ps.saved.destiny_feats_spent=0; /* native respec clears learned feats too */
  memset(ps.saved.destiny_feat_picks,0,sizeof(ps.saved.destiny_feat_picks));
  assert(epic_destiny_player_feat_points(&ch)==5);
  study.destiny_pick_count=0;
  for(i=0;i<5;++i) { study.feats[FEAT_EPIC_TOUGHNESS]=i+1;epic_destiny_study_purchase(&ch,FEAT_EPIC_TOUGHNESS); }
  assert(epic_destiny_player_finish_study(&ch,7,5,0));
  HAS_REAL_FEAT((&ch),FEAT_EPIC_TOUGHNESS)+=5;study.destiny_pick_count=0;LEVELUP((&ch))=NULL;
  assert(ps.saved.destiny_feats_spent==5 && GET_EPIC_FEAT_POINTS((&ch))==0);
  /* A committed switch survives failed pfile acknowledgement and removes only
   * the five ED purchases; the five ordinary ranks remain. */
  {
    struct epic_destiny_state prepared;
    struct player_special_data_saved before_saved;
    struct epic_destiny_actor actor={false,30,true};
    char payload[DESTINY_FEAT_RECORD_SIZE];
    int64_t oldxp=xp(&ch), oldday=EPIC_DESTINY((&ch)).day;
    assert(epic_destiny_player_checkpoint(&ch));
    before_saved=ps.saved;
    assert(epic_destiny_feat_picks_encode(ps.saved.destiny_feat_picks,5,payload,sizeof(payload)));
    actor.npc=false;actor.level=30;actor.evil=true;
    assert(epic_destiny_prepare_respec(&EPIC_DESTINY((&ch)),&actor,DESTINY_VAMPIRE,0,0,&prepared));
    assert(epic_destiny_mysql_respec(connection.conn,GET_IDNUM((&ch)),&EPIC_DESTINY((&ch)),&prepared,
      &DESTINY_EARN((&ch)),&ps.destiny_revision,"respec:test",payload)==DESTINY_STORE_COMMITTED);
    save_ok=false;
    assert(!epic_destiny_respec_recover(&ch));
    assert(HAS_REAL_FEAT((&ch),FEAT_EPIC_TOUGHNESS)==5 && ps.saved.destiny_feats_spent==0);
    assert(ps.destiny_respec_pending && xp(&ch)==oldxp/2 && EPIC_DESTINY((&ch)).day==oldday);
    /* Restart from the last durable pfile, with the SQL switch committed. */
    ps.saved=before_saved;ps.destiny_respec_pending=false;
    HAS_REAL_FEAT((&ch),FEAT_EPIC_TOUGHNESS)=10;
    save_ok=true;
    assert(epic_destiny_player_restore(&ch,NULL));
    assert(epic_destiny_respec_recover(&ch) && !ps.destiny_respec_pending);
    assert(epic_destiny_respec_recover(&ch) && HAS_REAL_FEAT((&ch),FEAT_EPIC_TOUGHNESS)==5);
    assert(epic_destiny_player_feat_points(&ch)==epic_destiny_feat_entitlement(oldxp/2) && EPIC_DESTINY((&ch)).destiny==DESTINY_VAMPIRE);
  }
  /* Subchoice and native stat/resource side effects are undone selectively. */
  {
    struct epic_destiny_state prepared;
    struct epic_destiny_actor actor;
    struct epic_destiny_feat_pick *p=ps.saved.destiny_feat_picks;
    char payload[DESTINY_FEAT_RECORD_SIZE];
    actor.npc=false;actor.level=30;actor.evil=true;
    p[0].feat=FEAT_WEAPON_FOCUS;p[0].rank=2;p[0].kind=DESTINY_FEAT_COMBAT;p[0].detail=2;
    HAS_REAL_FEAT((&ch),FEAT_WEAPON_FOCUS)=2;
    SET_BIT_AR(ch.char_specials.saved.combat_feats[CFEAT_WEAPON_FOCUS],1);
    SET_BIT_AR(ch.char_specials.saved.combat_feats[CFEAT_WEAPON_FOCUS],2);
    p[1].feat=FEAT_GREAT_STRENGTH;p[1].rank=1;HAS_REAL_FEAT((&ch),FEAT_GREAT_STRENGTH)=1;GET_REAL_STR((&ch))=21;
    p[2].feat=FEAT_EPIC_PSI_MIND;p[2].rank=2;HAS_REAL_FEAT((&ch),FEAT_EPIC_PSI_MIND)=2;GET_REAL_MAX_PSP((&ch))=200;
    p[3].feat=FEAT_PRACTICED_SPELLCASTER;p[3].rank=2;p[3].kind=DESTINY_FEAT_PRACTICED;p[3].detail=1;
    HAS_REAL_FEAT((&ch),FEAT_PRACTICED_SPELLCASTER)=2;
    ch.char_specials.saved.practiced_spellcaster_classes[0]=true;
    ch.char_specials.saved.practiced_spellcaster_classes[1]=true;
    p[4].feat=FEAT_EPIC_TOUGHNESS;p[4].rank=6;HAS_REAL_FEAT((&ch),FEAT_EPIC_TOUGHNESS)=6;
    EPIC_DESTINY((&ch)).xp=EPIC_DESTINY_MAX_XP;
    ps.saved.destiny_feats_spent=5;
    assert(epic_destiny_feat_picks_encode(p,5,payload,sizeof(payload)));
    assert(epic_destiny_player_checkpoint(&ch));
    assert(epic_destiny_prepare_respec(&EPIC_DESTINY((&ch)),&actor,DESTINY_ARCHMAGE,0,0,&prepared));
    assert(epic_destiny_mysql_respec(connection.conn,GET_IDNUM((&ch)),&EPIC_DESTINY((&ch)),&prepared,
      &DESTINY_EARN((&ch)),&ps.destiny_revision,"respec:subchoices",payload)==DESTINY_STORE_COMMITTED);
    assert(epic_destiny_respec_recover(&ch));
    assert(HAS_REAL_FEAT((&ch),FEAT_WEAPON_FOCUS)==1);
    assert(IS_SET_AR(ch.char_specials.saved.combat_feats[CFEAT_WEAPON_FOCUS],1));
    assert(!IS_SET_AR(ch.char_specials.saved.combat_feats[CFEAT_WEAPON_FOCUS],2));
    assert(GET_REAL_STR((&ch))==20 && GET_REAL_MAX_PSP((&ch))==150);
    assert(ch.char_specials.saved.practiced_spellcaster_classes[0] && !ch.char_specials.saved.practiced_spellcaster_classes[1]);
    assert(HAS_REAL_FEAT((&ch),FEAT_EPIC_TOUGHNESS)==5);
  }
  ps.destiny_load_failed=true; assert(!epic_destiny_player_valid(&ch,NULL,0));
  mysql_close(connection.conn);
  puts("PASS: native destiny adapter, work/retry, quests/missions, participation/support, hunt precedence, UTC expiry, caps and progress UI");
  return 0;
}
