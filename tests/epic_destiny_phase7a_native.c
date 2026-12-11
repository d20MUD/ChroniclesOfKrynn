/* Real server objects, synthetic characters, isolated SQL. No boot/game loop or
 * player files. Native hit, damage/DR, saves and destiny activation stay real. */
#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "db.h"
#include "comm.h"
#include "handler.h"
#include "fight.h"
#include "spells.h"
#include "spell_prep.h"
#include "domains_schools.h"
#include "class.h"
#include "alchemy.h"
#include "perks.h"
#include "bloodlines.h"
#include "race.h"
#include "feats.h"
#include "assign_wpn_armor.h"
#include "dg_event.h"
#include "act.h"
#include "lists.h"
#include "dg_scripts.h"
#include "mud_event.h"
#include "actionqueues.h"
#include "epic_destiny_player.h"
#include "epic_destiny_runtime.h"
#include "epic_destiny_effects.h"
#include "epic_destiny_commands.h"
#include "epic_destiny_undead.h"
#include "epic_destiny_ui.h"
#include "evolutions.h"
#include "legendary_techniques.h"
#include "crafting_new.h"
#include "treasure.h"
#include "mysql.h"
#include "protocol.h"
#include "mudlim.h"
#include <assert.h>
int sweepingcinder_callback(struct char_data *,struct char_data *,void *);
int breathofwinter_callback(struct char_data *,struct char_data *,void *);
int waveofrollingearth_callback(struct char_data *,struct char_data *,void *);
long event_radiant_aura(void *);
void yan_maelstrom(struct char_data *);
int perform_lichdrain(struct char_data *);
struct epic_second_attack;
int handle_successful_attack(struct char_data *,struct char_data *,struct obj_data *,int,int,int,int,int,int,int,struct obj_data *,struct legendary_attack *,struct epic_second_attack *);
void init_start_char(struct char_data *);
static MYSQL_POOL_CONN connection;
static bool storage_up=true;
static bool real_character_saves=false;
static int acquisitions_before_failure=-1;
static int saves_before_failure=-1;
static time_t fixture_time=1800000000;
static void fixture_confirm_respec(struct char_data *ch,const char *command)
{
  char confirmed[MAX_INPUT_LENGTH];
  epic_destiny_interface(ch,command);
  assert(*ch->player_specials->destiny_respec_code);
  snprintf(confirmed,sizeof(confirmed),"%s %s",command,ch->player_specials->destiny_respec_code);
  epic_destiny_interface(ch,confirmed);
}
time_t __wrap_time(time_t *out){if(out)*out=fixture_time;return fixture_time;}
MYSQL_POOL_CONN *__wrap_mysql_pool_acquire(void){if(!storage_up || acquisitions_before_failure==0)return NULL;
 if(acquisitions_before_failure>0)--acquisitions_before_failure;return &connection;}
void __wrap_mysql_pool_release(MYSQL_POOL_CONN *c){(void)c;}
size_t __wrap_send_to_char(struct char_data *ch,const char *s,...){(void)ch;(void)s;return 0;}
const char *__wrap_act(const char *s,int hide,struct char_data *ch,struct obj_data *obj,void *v,int type)
{(void)hide;(void)ch;(void)obj;(void)v;(void)type;return s;}
size_t __wrap_write_to_output(struct descriptor_data *d,const char *s,...){(void)d;(void)s;return 0;}
bool __real_save_char_checked(struct char_data *ch,int mode);
bool __wrap_save_char_checked(struct char_data *ch,int mode)
{if(saves_before_failure==0)return false;if(saves_before_failure>0)--saves_before_failure;
 return real_character_saves?__real_save_char_checked(ch,mode):true;}
/* Fail closed if an unexpected native branch tries a network endpoint. */
int __wrap_socket(int domain,int type,int protocol){(void)domain;(void)type;(void)protocol;errno=EPERM;return -1;}
static struct char_data *fixture(int id,bool npc)
{
  struct char_data *ch=new_char();
  ch->player.name=strdup(npc?"Destinytarget":"Destinyactor");
  GET_ID(ch)=GET_IDNUM(ch)=id;GET_LEVEL(ch)=30;GET_CLASS(ch)=CLASS_WARRIOR;
  CLASS_LEVEL(ch,CLASS_WARRIOR)=30;
#ifdef CAMPAIGN_DL
  GET_REAL_RACE(ch)=npc?RACE_TYPE_HUMANOID:DL_RACE_HUMAN;
#else
  GET_REAL_RACE(ch)=npc?RACE_TYPE_HUMANOID:RACE_HUMAN;
#endif
  GET_REAL_STR(ch)=GET_REAL_DEX(ch)=GET_REAL_CON(ch)=GET_REAL_INT(ch)=GET_REAL_WIS(ch)=GET_REAL_CHA(ch)=18;
  ch->aff_abils=ch->real_abils;
  GET_REAL_MAX_HIT(ch)=GET_MAX_HIT(ch)=GET_HIT(ch)=10000;
  GET_REAL_MAX_MOVE(ch)=GET_MAX_MOVE(ch)=GET_MOVE(ch)=200;
  GET_REAL_MAX_PSP(ch)=GET_MAX_PSP(ch)=GET_PSP(ch)=100;
  ch->real_points.size=ch->points.size=SIZE_MEDIUM;
  GET_POS(ch)=POS_STANDING;
  GET_QUEUE(ch)=create_action_queue();GET_ATTACK_QUEUE(ch)=create_attack_queue();
  ch->nr=NOBODY;
  if(npc)SET_BIT_AR(MOB_FLAGS(ch),MOB_ISNPC);
  else {ch->desc=calloc(1,sizeof(*ch->desc));ch->desc->character=ch;STATE(ch->desc)=CON_PLAYING;}
  init_condensed_combat_data(ch);
  ch->next=character_list;character_list=ch;add_to_lookup_table(GET_ID(ch),ch);char_to_room(ch,0);
  return ch;
}
static void enroll(struct char_data *ch,int level,int branch)
{
  struct epic_destiny_state next;
  struct epic_destiny_actor actor={false,false,30};
  assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_CHAMPION,fixture_time,0,0,&next));
  next.xp=epic_destiny_threshold(level);next.choices[1].branch=branch;
  assert(epic_destiny_player_commit(ch,&next,"native:enroll")==DESTINY_STORE_COMMITTED);
}
int __wrap_main(int argc,char **argv)
{
  struct char_data *ch=NULL,*vict=NULL;int base,boost,seed=140026,level,armed,id=700000;struct obj_data *weapon;
  if(argc!=2)return 2;
  logfile=stderr;CONFIG_CONFFILE="fixture-missing-config";load_config();
  global_lists=create_list();world_events=create_list();event_init();init_lookup_table();assign_races();assign_feats();load_class_list();load_weapons();load_armor();mag_assign_spells();
  mob_index=calloc(1,sizeof(*mob_index));top_of_mobt=0;mob_index[0].vnum=1;
  obj_index=calloc(1,sizeof(*obj_index));top_of_objt=0;
  zone_table=calloc(1,sizeof(*zone_table));top_of_zone_table=0;
  world=calloc(14,sizeof(*world));top_of_world=13;world[0].number=900000;world[0].zone=0;world[0].sector_type=SECT_INSIDE;world[2].number=900002;world[2].sector_type=SECT_INSIDE;world[3].number=900003;world[3].sector_type=SECT_INSIDE;world[4].number=900004;world[4].sector_type=SECT_INSIDE;world[5].number=900005;world[5].sector_type=SECT_INSIDE;world[6].number=900006;world[6].sector_type=SECT_INSIDE;
  connection.conn=mysql_init(NULL);assert(connection.conn);
  assert(mysql_real_connect(connection.conn,NULL,"root",NULL,"clan_test",0,argv[1],0));mysql_available=true;
  {
    ch=fixture(++id,false);
    assert(!char_has_ultra(ch));
    EPIC_DESTINY(ch).schema=EPIC_DESTINY_SCHEMA;
    EPIC_DESTINY(ch).destiny=DESTINY_VAMPIRE;
    EPIC_DESTINY(ch).xp=epic_destiny_threshold(3);
    assert(char_has_ultra(ch));
    EPIC_DESTINY(ch).destiny=DESTINY_NONE;
    assert(!char_has_ultra(ch));
    GET_REAL_RACE(ch)=RACE_VAMPIRE;
    assert(char_has_ultra(ch));
    puts("PASS: migrated and legacy vampire vision, without granting it to ordinary humans");
  }
  {
    struct descriptor_data descriptor={0};
    const char input[]="Veteran\xe2\x80\x99s \xe2\x80\x9cResolve\xe2\x80\x9d \xe2\x80\x93 \xe2\x80\x94";
    const char *output;int length;
    descriptor.pProtocol=ProtocolCreate();assert(descriptor.pProtocol);
    length=strlen(input);output=ProtocolOutput(&descriptor,input,&length);
    assert(!strcmp(output,"Veteran's \"Resolve\" - -") && length==(int)strlen(output));
    descriptor.pProtocol->pVariables[eMSDP_UTF_8]->ValueInt=1;
    length=strlen(input);output=ProtocolOutput(&descriptor,input,&length);
    assert(!strcmp(output,input) && length==(int)strlen(input));
    descriptor.pProtocol->pVariables[eMSDP_UTF_8]->ValueInt=0;
    length=2;output=ProtocolOutput(&descriptor,"\xe2\x80\x99",&length);
    assert(length==2 && (unsigned char)output[0]==0xe2 && (unsigned char)output[1]==0x80);
    assert(!strcmp(epic_destiny_reward_name(DESTINY_CHAMPION,5),"Veteran's Resolve"));
    ProtocolDestroy(descriptor.pProtocol);
    puts("PASS: output uses ASCII punctuation for legacy clients and preserves negotiated UTF-8");
  }
  {
    char first[]="Destinyactor the First Title",second[]="Destinyactor the Second Title";
    ch=fixture(++id,false);GET_LEVEL(ch)=LVL_IMMORT;
    do_title(ch,first,0,0);assert(!strcmp(GET_TITLE(ch),"Destinyactor the First Title"));
    GET_IMM_TITLE(ch)=strdup("A custom staff title");
    init_start_char(ch);
    assert(!strcmp(GET_TITLE(ch),"Destinyactor the First Title"));
    assert(!strcmp(GET_IMM_TITLE(ch),"A custom staff title"));
    do_title(ch,second,0,0);assert(!strcmp(GET_TITLE(ch),"Destinyactor the Second Title"));
    puts("PASS: character reset preserves player and immortal titles, and title command can change them");
  }
  {
    int staff_level;
    ch=fixture(++id,false);
    assert(!ensure_default_imm_title(ch) && !GET_IMM_TITLE(ch));
    for(staff_level=LVL_IMMORT;staff_level<=LVL_IMPL;++staff_level) {
      GET_LEVEL(ch)=staff_level;assert(ensure_default_imm_title(ch));
      assert(!strcmp(GET_IMM_TITLE(ch),"Staff") && !ensure_default_imm_title(ch));
      free(GET_IMM_TITLE(ch));GET_IMM_TITLE(ch)=NULL;
    }
    GET_LEVEL(ch)=LVL_IMMORT;GET_IMM_TITLE(ch)=strdup(" \t ");
    assert(ensure_default_imm_title(ch) && !strcmp(GET_IMM_TITLE(ch),"Staff"));
    free(GET_IMM_TITLE(ch));GET_IMM_TITLE(ch)=strdup("Custom title");
    assert(!ensure_default_imm_title(ch) && !strcmp(GET_IMM_TITLE(ch),"Custom title"));
    vict=fixture(++id,true);GET_LEVEL(vict)=LVL_IMMORT;
    assert(!ensure_default_imm_title(vict) && !GET_IMM_TITLE(vict));
    puts("PASS: staff title defaults for levels 31-34, preserves custom titles and excludes mortals and NPCs");
  }
  {
    const int paths[]={DESTINY_DEATH_KNIGHT,DESTINY_PRIMAL,DESTINY_CREATION};
    const int gains[]={20,40,40};
    const char *names[]={"Death Knight","Primal","Creation"};
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int i,old_max;
    for(i=0;i<3;++i) {
      ch=fixture(++id,false);ch->desc->pProtocol=ProtocolCreate();
      actor.evil=paths[i]==DESTINY_DEATH_KNIGHT;
      if(actor.evil) GET_ALIGNMENT(ch)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,paths[i],fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(4);
      if(paths[i]!=DESTINY_DEATH_KNIGHT) next.choices[1].branch=1;
      assert(epic_destiny_player_commit(ch,&next,"native:respec-to-champion")==DESTINY_STORE_COMMITTED);
      affect_total(ch);old_max=GET_MAX_HIT(ch);GET_HIT(ch)=old_max;
      fixture_confirm_respec(ch,"respec champion");
      assert(EPIC_DESTINY(ch).destiny==DESTINY_CHAMPION && !ch->player_specials->destiny_respec_pending);
      assert(GET_MAX_HIT(ch)==old_max+gains[i] && GET_HIT(ch)==old_max);
      printf("PASS: %s respec applies Champion capacity without a transient HP loss\n",names[i]);
    }
    ch=fixture(++id,false);ch->desc->pProtocol=ProtocolCreate();actor.evil=false;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(4);next.choices[1].branch=1;
    assert(epic_destiny_player_commit(ch,&next,"native:respec-checkpoint-failure")==DESTINY_STORE_COMMITTED);
    affect_total(ch);GET_HIT(ch)=GET_MAX_HIT(ch);saves_before_failure=1;
    fixture_confirm_respec(ch,"respec champion");
    assert(EPIC_DESTINY(ch).destiny==DESTINY_CHAMPION && ch->player_specials->destiny_respec_pending);
    old_max=GET_MAX_HIT(ch);assert(GET_HIT(ch)==old_max);
    saves_before_failure=-1;
    assert(epic_destiny_flush(ch) && !ch->player_specials->destiny_respec_pending);
    assert(GET_MAX_HIT(ch)==old_max+120 && GET_HIT(ch)==old_max);
    puts("PASS: failed respec checkpoint suppresses benefits until recovery without refilling HP");
  }
  {
    const int paths[]={DESTINY_CHAMPION,DESTINY_PRIMAL,DESTINY_TRICKSTER,DESTINY_MIND,DESTINY_CREATION,DESTINY_SEEKER};
    const int levels[]={8,4,4,5,6,5};
    const char *names[]={"Champion Last Stand","Primal Renewal","Trickster Escape Artist",
      "Mind Inner Renewal","Creation repair","Seeker healing recovery"};
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int i;int64_t ready;
    for(i=0;i<6;++i) {
      char command[8];
      ch=fixture(++id,false);
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,paths[i],fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(8);next.choices[1].branch=1;
      if(paths[i]==DESTINY_MIND) next.choices[5].branch=2;
      if(paths[i]==DESTINY_SEEKER) next.choices[5].branch=3;
      assert(epic_destiny_player_commit(ch,&next,"native:cooldown-recovery")==DESTINY_STORE_COMMITTED);
      affect_total(ch);GET_HIT(ch)=50;
      snprintf(command,sizeof(command),"%d",levels[i]);epic_destiny_use(ch,command);
      ready=EPIC_DESTINY(ch).ready[levels[i]];assert(ready>fixture_time);
      /* Simulate a stale character checkpoint after the SQL cooldown commit. */
      EPIC_DESTINY(ch).ready[levels[i]]=0;
      assert(epic_destiny_player_restore(ch,NULL) && EPIC_DESTINY(ch).ready[levels[i]]==ready);
      GET_HIT(ch)=50;event_cancel_specific(ch,eSTANDARDACTION);event_cancel_specific(ch,eSWIFTACTION);
      epic_destiny_use(ch,command);
      assert(EPIC_DESTINY(ch).ready[levels[i]]==ready && GET_HIT(ch)==50);
      printf("PASS: %s cooldown survives stale pfile recovery without replay\n",names[i]);
    }
  }
  {
    const int paths[]={DESTINY_ARCHMAGE,DESTINY_PRIMAL,DESTINY_MIND,DESTINY_CREATION,DESTINY_SEEKER};
    const int levels[]={4,4,5,6,5};
    const char *names[]={"Archmage Wellspring","Primal Recovery","Mind Renewal","Creation repair","Seeker recovery"};
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int i,move,psp;
    for(i=0;i<5;++i) {
      char command[8];
      ch=fixture(++id,false);
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,paths[i],fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(6);next.choices[1].branch=paths[i]==DESTINY_ARCHMAGE?2:1;
      if(paths[i]==DESTINY_ARCHMAGE) next.choices[4].branch=3;
      if(paths[i]==DESTINY_MIND) next.choices[5].branch=2;
      if(paths[i]==DESTINY_SEEKER) next.choices[5].branch=3;
      assert(epic_destiny_player_commit(ch,&next,"native:recovery-resources")==DESTINY_STORE_COMMITTED);
      affect_total(ch);GET_HIT(ch)=50;
      move=GET_MOVE(ch)=GET_MAX_MOVE(ch)+10;psp=GET_PSP(ch)=GET_MAX_PSP(ch)+10;
      snprintf(command,sizeof(command),"%d",levels[i]);epic_destiny_use(ch,command);
      assert(GET_HIT(ch)>50 && GET_MOVE(ch)==move && GET_PSP(ch)==psp);
      printf("PASS: %s does not alter unrelated movement or PSP\n",names[i]);
    }
    ch=fixture(++id,false);
    move=GET_MOVE(ch)=GET_MAX_MOVE(ch)+10;psp=GET_PSP(ch)=GET_MAX_PSP(ch)+10;
    assert(!process_destiny_healing(ch,ch,0,60,15));
    assert(GET_MOVE(ch)==move && GET_PSP(ch)==psp);
    GET_MOVE(ch)=GET_MAX_MOVE(ch)-1;GET_PSP(ch)=GET_MAX_PSP(ch)-1;
    assert(process_destiny_healing(ch,ch,0,60,15));
    assert(GET_MOVE(ch)==GET_MAX_MOVE(ch) && GET_PSP(ch)==GET_MAX_PSP(ch));
    puts("PASS: fixed destiny recovery preserves excess resources and caps restored resources");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    struct obj_data *focus,*other;int b,slot,with_focus,old_hit;
    for(b=1;b<=3;++b) {
      ch=fixture(++id,false);ch->desc->pProtocol=ProtocolCreate();
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_CREATION,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=b;
      assert(epic_destiny_player_commit(ch,&next,"native:creation-focus-equipment")==DESTINY_STORE_COMMITTED);
      slot=b==1?WEAR_WIELD_1:b==2?WEAR_BODY:WEAR_HOLD_1;
      focus=create_obj();focus->item_number=0;
      GET_OBJ_TYPE(focus)=b==1?ITEM_LIGHT:b==2?ITEM_ARMOR:ITEM_WAND;
      if(b!=1) { GET_EQ(ch,slot)=focus;focus->worn_by=ch;focus->worn_on=slot; }
      affect_total(ch);with_focus=GET_MAX_HIT(ch);GET_HIT(ch)=with_focus;
      epic_destiny_effect_add(ch,ch,910,24,0);assert(epic_destiny_effect_active(ch,910));
      if(b==1) equip_char(ch,focus,slot);else assert(unequip_char(ch,slot)==focus);
      assert(!epic_destiny_focus_eligible(ch) && !epic_destiny_effect_active(ch,910));
      assert(GET_MAX_HIT(ch)==with_focus-80 && GET_HIT(ch)==GET_MAX_HIT(ch));
      if(b==1) assert(unequip_char(ch,slot)==focus);else equip_char(ch,focus,slot);
      assert(epic_destiny_focus_eligible(ch) && GET_MAX_HIT(ch)==with_focus && GET_HIT(ch)==with_focus-80);
      assert(!epic_destiny_effect_active(ch,910));
      printf("PASS: Creation %s focus changes cancel overcharge and clamp without healing\n",b==1?"weapon":b==2?"armor":"device");
    }
    ch=fixture(++id,false);ch->desc->pProtocol=ProtocolCreate();
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_CREATION,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=3;
    assert(epic_destiny_player_commit(ch,&next,"native:creation-other-slot")==DESTINY_STORE_COMMITTED);
    focus=create_obj();focus->item_number=0;GET_OBJ_TYPE(focus)=ITEM_WAND;
    GET_EQ(ch,WEAR_HOLD_1)=focus;focus->worn_by=ch;focus->worn_on=WEAR_HOLD_1;
    affect_total(ch);old_hit=GET_HIT(ch)=GET_MAX_HIT(ch)+20;
    epic_destiny_effect_add(ch,ch,910,24,0);
    other=create_obj();other->item_number=0;GET_OBJ_TYPE(other)=ITEM_ARMOR;
    equip_char(ch,other,WEAR_HEAD);
    assert(epic_destiny_effect_active(ch,910) && GET_HIT(ch)==old_hit);
    assert(unequip_char(ch,WEAR_HEAD)==other && epic_destiny_effect_active(ch,910));
    puts("PASS: unrelated equipment changes preserve Creation overcharge and existing overheal");
    other=create_obj();other->item_number=0;GET_OBJ_TYPE(other)=ITEM_WAND;
    GET_EQ(ch,WEAR_HOLD_2)=other;other->worn_by=ch;other->worn_on=WEAR_HOLD_2;
    assert(unequip_char(ch,WEAR_HOLD_1)==focus);
    assert(epic_destiny_focus_eligible(ch) && !epic_destiny_effect_active(ch,910));
    assert(GET_HIT(ch)==old_hit);
    puts("PASS: removing a Creation implement cancels overcharge even when another remains");
  }
  {
    const int paths[]={DESTINY_CHAMPION,DESTINY_PRIMAL,DESTINY_CREATION,DESTINY_ARCHMAGE,DESTINY_DEATH_KNIGHT};
    const int gains[]={120,80,80,30,100};
    const char *names[]={"Champion","Primal","Creation","Archmage","Death Knight"};
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int i,baseline;
    for(i=0;i<5;++i) {
      ch=fixture(++id,false);
      actor.evil=paths[i]==DESTINY_DEATH_KNIGHT;
      if(paths[i]==DESTINY_DEATH_KNIGHT) GET_ALIGNMENT(ch)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,paths[i],fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(4);next.choices[1].branch=paths[i]==DESTINY_DEATH_KNIGHT?0:(paths[i]==DESTINY_ARCHMAGE?2:1);
      if(paths[i]==DESTINY_ARCHMAGE) next.choices[4].branch=1;
      assert(epic_destiny_player_commit(ch,&next,"native:recovery")==DESTINY_STORE_COMMITTED);
      ch->player_specials->destiny_sql_uncertain=true;
      affect_total(ch);
      baseline=paths[i]==DESTINY_ARCHMAGE?GET_MAX_PSP(ch):GET_MAX_HIT(ch);
      GET_HIT(ch)=50;GET_PSP(ch)=40;GET_MOVE(ch)=30;
      storage_up=false;
      assert(!epic_destiny_player_restore(ch,NULL) && ch->player_specials->destiny_sql_uncertain);
      storage_up=true;
      assert(epic_destiny_player_restore(ch,NULL) && !ch->player_specials->destiny_sql_uncertain);
      assert((paths[i]==DESTINY_ARCHMAGE?GET_MAX_PSP(ch):GET_MAX_HIT(ch))==baseline+gains[i]);
      assert(GET_HIT(ch)==50 && GET_PSP(ch)==40 && GET_MOVE(ch)==30);
      printf("PASS: %s recovery restores cached capacity without refilling resources\n",names[i]);
    }
    ch=fixture(++id,false);storage_up=false;
    epic_destiny_interface(ch,"recover");
    assert(ch->player_specials->destiny_load_failed);
    storage_up=true;
    puts("PASS: explicit recovery fails closed when SQL is unavailable");
  }
  {
    int i,j,wins[3]={0,0,0},sizes[]={SIZE_SMALL,SIZE_MEDIUM,SIZE_LARGE};
    ch=fixture(++id,false);vict=fixture(++id,true);
    world[13].number=900013;world[13].sector_type=SECT_INSIDE;
    char_from_room(ch);char_to_room(ch,13);char_from_room(vict);char_to_room(vict,13);
    ch->points.size=SIZE_MEDIUM;SET_FEAT(ch,FEAT_IMPROVED_TRIP,1);
    for(i=0;i<3;++i) for(j=1;j<=200;++j) {
      vict->points.size=sizes[i];GET_POS(ch)=GET_POS(vict)=POS_STANDING;
      GET_HIT(ch)=GET_HIT(vict)=10000;GET_ATTACKS_THIS_ROUND(ch)=0;
      circle_srandom(j);do_bodyslam(ch,"Destinytarget",0,0);
      if(GET_POS(vict)==POS_SITTING) ++wins[i];
      assert(FIGHTING(ch)==vict);
      if(FIGHTING(ch)) stop_fighting(ch);
      if(FIGHTING(vict)) stop_fighting(vict);
    }
    assert(wins[0]>wins[1] && wins[1]>wins[2] && wins[2]>0);
    vict->points.size=SIZE_HUGE;GET_POS(ch)=GET_POS(vict)=POS_STANDING;
    do_bodyslam(ch,"Destinytarget",0,0);
    assert(!FIGHTING(ch) && !FIGHTING(vict) && GET_POS(vict)==POS_STANDING);
    printf("PASS: bodyslam accepts smaller, equal and one-size-larger targets with decreasing success (%d/%d/%d); rejects larger targets\n",wins[0],wins[1],wins[2]);
  }
  {
    int types[]={ATTACK_TYPE_UNARMED,ATTACK_TYPE_PSIONICS,ATTACK_TYPE_ELDRITCH_BLAST,ATTACK_TYPE_PRIMARY_EVO_BITE};
    int i,attack_with,damage_with,attack_without,damage_without;
    ch=fixture(++id,false);vict=fixture(++id,true);enroll(ch,10,1);
    for(i=0;i<4;i++) {
      EPIC_DESTINY(ch).choices[1].branch=1;
      attack_with=compute_attack_bonus(ch,vict,types[i]);
      damage_with=compute_damage_bonus(ch,vict,NULL,TYPE_UNDEFINED_WTYPE,0,0,types[i]);
      EPIC_DESTINY(ch).choices[1].branch=0;
      attack_without=compute_attack_bonus(ch,vict,types[i]);
      damage_without=compute_damage_bonus(ch,vict,NULL,TYPE_UNDEFINED_WTYPE,0,0,types[i]);
      assert(attack_with-attack_without==(i==0?4:0));
      assert(damage_with-damage_without==(i==0?8:0));
    }
    puts("PASS: native martial bonuses apply to unarmed attacks, not psionic, blast or evolution attacks");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_TRICKSTER,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=1;
    assert(epic_destiny_player_commit(ch,&next,"native:trickster")==DESTINY_STORE_COMMITTED);
    epic_destiny_effect_add(ch,ch,707,18,0);assert(AFF_FLAGGED(ch,AFF_INVISIBLE));
    call_magic(ch,ch,NULL,SPELL_BLESS,0,30,CAST_INNATE);
    assert(AFF_FLAGGED(ch,AFF_INVISIBLE));
    char_from_room(vict);char_to_room(vict,1);
    assert(!call_magic(ch,vict,NULL,SPELL_HOLD_PERSON,0,30,CAST_INNATE));
    assert(AFF_FLAGGED(ch,AFF_INVISIBLE));
    char_from_room(vict);char_to_room(vict,0);
    call_magic(ch,vict,NULL,SPELL_HOLD_PERSON,0,30,CAST_INNATE);
    assert(!AFF_FLAGGED(ch,AFF_INVISIBLE));
    puts("PASS: Trickster invisibility survives a friendly spell and ends on a hostile control spell");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    struct prep_collection_spell_data queued={0};int old_school,old_min;
    ch=fixture(++id,false);CLASS_LEVEL(ch,CLASS_WIZARD)=30;
    old_school=spell_info[SPELL_MAGIC_MISSILE].schoolOfMagic;
    old_min=spell_info[SPELL_MAGIC_MISSILE].min_level[CLASS_WIZARD];
    spell_info[SPELL_MAGIC_MISSILE].schoolOfMagic=EVOCATION;
    spell_info[SPELL_MAGIC_MISSILE].min_level[CLASS_WIZARD]=1;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_ARCHMAGE,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(6);next.choices[1].branch=1;next.choices[1].detail=EVOCATION;
    assert(epic_destiny_player_commit(ch,&next,"native:archmage-queued-spell")==DESTINY_STORE_COMMITTED);
    queued.spell=SPELL_MAGIC_MISSILE;
    ch->player_specials->saved.spell_collection[CLASS_WIZARD]=&queued;
    assert(epic_destiny_casting_eligible(ch,EVOCATION,false) && epic_destiny_bonus(ch,ED_DC,EVOCATION)==2);
    ch->player_specials->saved.spell_collection[CLASS_WIZARD]=NULL;
    ch->player_specials->saved.preparation_queue[CLASS_WIZARD]=&queued;
    assert(epic_destiny_casting_eligible(ch,EVOCATION,false) && epic_destiny_bonus(ch,ED_DC,EVOCATION)==2);
    ch->player_specials->saved.preparation_queue[CLASS_WIZARD]=NULL;
    assert(!epic_destiny_casting_eligible(ch,EVOCATION,false) && !epic_destiny_bonus(ch,ED_DC,EVOCATION));
    spell_info[SPELL_MAGIC_MISSILE].schoolOfMagic=old_school;
    spell_info[SPELL_MAGIC_MISSILE].min_level[CLASS_WIZARD]=old_min;
    puts("PASS: prepared casting eligibility persists through the preparation queue");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    struct affected_type capacity;int capped;
    ch=fixture(++id,false);
    new_affect(&capacity);capacity.spell=SPELL_BLESS;capacity.location=APPLY_PSP;
    capacity.modifier=900;capacity.duration=10;affect_to_char(ch,&capacity);
    affect_total(ch);capped=GET_MAX_PSP(ch);GET_PSP(ch)=50;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_ARCHMAGE,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(4);next.choices[1].branch=2;next.choices[4].branch=1;
    assert(epic_destiny_player_commit(ch,&next,"native:archmage-psp-cap")==DESTINY_STORE_COMMITTED);
    affect_total(ch);assert(GET_MAX_PSP(ch)==capped+30 && GET_PSP(ch)==50);
    affect_total(ch);assert(GET_MAX_PSP(ch)==capped+30 && GET_PSP(ch)==50);
    puts("PASS: Archmage Deep Reserves adds capacity beyond native cap without refilling");
  }
  {
    ch=fixture(++id,false);
    assert(!epic_destiny_archmage_slot_eligible(ch,CLASS_WIZARD,1));
    assert(!epic_destiny_archmage_slot_eligible(ch,-1,1));
    assert(!epic_destiny_archmage_slot_eligible(ch,NUM_CLASSES,1));
    CLASS_LEVEL(ch,CLASS_WIZARD)=30;
    assert(epic_destiny_archmage_slot_eligible(ch,CLASS_WIZARD,1));
    assert(epic_destiny_archmage_slot_eligible(ch,CLASS_WIZARD,2));
    assert(epic_destiny_archmage_slot_eligible(ch,CLASS_WIZARD,3));
    assert(!epic_destiny_archmage_slot_eligible(ch,CLASS_WIZARD,0));
    assert(!epic_destiny_archmage_slot_eligible(ch,CLASS_WIZARD,4));
    CLASS_LEVEL(ch,CLASS_WARLOCK)=30;
    assert(!epic_destiny_archmage_slot_eligible(ch,CLASS_WARLOCK,1));
    CLASS_LEVEL(ch,CLASS_SORCERER)=1;
    assert(epic_destiny_archmage_slot_eligible(ch,CLASS_SORCERER,1));
    assert(!epic_destiny_archmage_slot_eligible(ch,CLASS_SORCERER,3));
    puts("PASS: Archmage slot prerequisites follow native class and circle availability");
  }
  {
    const int classes[]={CLASS_WIZARD,CLASS_SORCERER,CLASS_BARD,CLASS_ALCHEMIST,
      CLASS_CLERIC,CLASS_DRUID,CLASS_PALADIN,CLASS_BLACKGUARD,CLASS_RANGER,
      CLASS_INQUISITOR,CLASS_SUMMONER};
    const char *names[]={"wizard","sorcerer","bard","alchemist","cleric","druid",
      "paladin","blackguard","ranger","inquisitor","summoner"};
    int i,circle;
    for(i=0;i<(int)(sizeof(classes)/sizeof(classes[0]));++i) {
      ch=fixture(++id,false);CLASS_LEVEL(ch,classes[i])=30;
      for(circle=1;circle<=3;++circle) {
        if(!epic_destiny_archmage_slot_eligible(ch,classes[i],circle))
          fprintf(stderr,"Archmage slot ineligible: %s circle %d\n",names[i],circle);
        assert(epic_destiny_archmage_slot_eligible(ch,classes[i],circle));
      }
      printf("PASS: Archmage native slot eligibility for %s circles 1-3\n",names[i]);
    }
    ch=fixture(++id,false);CLASS_LEVEL(ch,CLASS_PSIONICIST)=30;
    assert(!epic_destiny_archmage_slot_eligible(ch,CLASS_PSIONICIST,1));
    puts("PASS: Archmage spell-slot eligibility excludes psionic powers");
  }
  {
    const int classes[]={CLASS_SORCERER,CLASS_BARD,CLASS_INQUISITOR,CLASS_SUMMONER};
    int i,circle,old_min;struct innate_magic_data *head,*entry;FILE *saved;
    for(i=0;i<4;++i) {
      ch=fixture(++id,false);CLASS_LEVEL(ch,classes[i])=30;
      innate_magic_add(ch,classes[i],1,0,17,0);head=INNATE_MAGIC(ch,classes[i]);
      assert(head && spell_prep_archmage_spent_slots(ch,classes[i],7));
      assert(INNATE_MAGIC(ch,classes[i])==head && head->prep_time==17);
      entry=head->next;
      for(circle=1;circle<=3;++circle) {
        assert(entry && entry->circle==circle && entry->prep_time>0);
        entry=entry->next;
      }
      assert(!entry);
      saved=tmpfile();assert(saved);
      save_innate_magic_by_class(saved,ch,classes[i]);
      fputs("-1 -1 -1 -1 -1\n",saved);rewind(saved);
      vict=fixture(++id,false);CLASS_LEVEL(vict,classes[i])=30;
      load_innate_magic_queue(saved,vict);fclose(saved);
      entry=INNATE_MAGIC(vict,classes[i]);assert(entry && entry->prep_time==17);
      entry=entry->next;
      for(circle=1;circle<=3;++circle) { assert(entry && entry->circle==circle);entry=entry->next; }
      assert(!entry);
    }
    ch=fixture(++id,false);CLASS_LEVEL(ch,CLASS_WIZARD)=30;
    assert(spell_prep_archmage_spent_slots(ch,CLASS_WIZARD,7) && !INNATE_MAGIC(ch,CLASS_WIZARD));
    assert(!spell_prep_archmage_spent_slots(ch,CLASS_WARLOCK,7));
    assert(!spell_prep_archmage_spent_slots(ch,CLASS_WIZARD,8));
    ch=fixture(++id,false);CLASS_LEVEL(ch,CLASS_SORCERER)=30;
    for(i=0;i<MAX_INNATE_QUEUE_SIZE-2;++i) innate_magic_add(ch,CLASS_SORCERER,1,0,10,0);
    head=INNATE_MAGIC(ch,CLASS_SORCERER);
    assert(!spell_prep_archmage_spent_slots(ch,CLASS_SORCERER,7));
    assert(INNATE_MAGIC(ch,CLASS_SORCERER)==head && count_circle_innate_magic(ch,CLASS_SORCERER,1)==MAX_INNATE_QUEUE_SIZE-2);
    assert(spell_prep_archmage_revoke_slots(ch,CLASS_SORCERER,7));
    assert(INNATE_MAGIC(ch,CLASS_SORCERER)==head && count_circle_innate_magic(ch,CLASS_SORCERER,1)==MAX_INNATE_QUEUE_SIZE-2);
    ch=fixture(++id,false);CLASS_LEVEL(ch,CLASS_WIZARD)=30;
    old_min=spell_info[SPELL_MAGIC_MISSILE].min_level[CLASS_WIZARD];
    spell_info[SPELL_MAGIC_MISSILE].min_level[CLASS_WIZARD]=1;
    base=compute_slots_by_circle(ch,CLASS_WIZARD,1);
    assert(base>0 && compute_spells_circle(ch,CLASS_WIZARD,SPELL_MAGIC_MISSILE,0,0)==1);
    for(i=0;i<base;++i) collection_add(ch,CLASS_WIZARD,SPELL_MAGIC_MISSILE,0,0,0);
    prep_queue_add(ch,CLASS_WIZARD,SPELL_MAGIC_MISSILE,0,19,0);
    assert(count_total_slots(ch,CLASS_WIZARD,1)==base+1);
    assert(spell_prep_archmage_revoke_slots(ch,CLASS_WIZARD,1));
    assert(count_total_slots(ch,CLASS_WIZARD,1)==base && !SPELL_PREP_QUEUE(ch,CLASS_WIZARD));
    assert(spell_prep_archmage_revoke_slots(ch,CLASS_WIZARD,1));
    assert(count_total_slots(ch,CLASS_WIZARD,1)==base);
    spell_info[SPELL_MAGIC_MISSILE].min_level[CLASS_WIZARD]=old_min;
    puts("PASS: Archmage spent reserves preserve existing recovery order and prepared slots require preparation");
    puts("PASS: Archmage respec removes excess queued preparation without freeing spontaneous casts");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int scenario,circle,baseline[4];char command[64];FILE *checkpoint;
    for(scenario=0;scenario<2;++scenario) {
      ch=fixture(++id,false);CLASS_LEVEL(ch,CLASS_SORCERER)=30;ch->desc->pProtocol=ProtocolCreate();
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_ARCHMAGE,fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(4);next.choices[1].branch=2;
      assert(epic_destiny_player_commit(ch,&next,"native:archmage-slots-select")==DESTINY_STORE_COMMITTED);
      for(circle=1;circle<=3;++circle) baseline[circle]=compute_slots_by_circle(ch,CLASS_SORCERER,circle);
      snprintf(command,sizeof(command),"choice 4 2 %d confirm",CLASS_SORCERER);
      if(scenario) saves_before_failure=1;
      epic_destiny_interface(ch,command);
      assert(EPIC_DESTINY(ch).choices[4].branch==2);
      if(scenario) {
        assert(ch->player_specials->destiny_load_failed && ch->player_specials->destiny_archmage_slot_pending &&
               !ch->player_specials->destiny_archmage_slot_ready);
        saves_before_failure=-1;
        assert(epic_destiny_player_restore(ch,NULL));
      }
      assert(ch->player_specials->destiny_archmage_slot_ready && ch->player_specials->saved.destiny_archmage_slot_mask==7);
      for(circle=1;circle<=3;++circle) {
        assert(compute_slots_by_circle(ch,CLASS_SORCERER,circle)==baseline[circle]+1);
        assert(count_circle_innate_magic(ch,CLASS_SORCERER,circle)==1);
      }
      assert(epic_destiny_player_restore(ch,NULL));
      for(circle=1;circle<=3;++circle) assert(count_circle_innate_magic(ch,CLASS_SORCERER,circle)==1);
      checkpoint=tmpfile();assert(checkpoint);
      save_innate_magic_by_class(checkpoint,ch,CLASS_SORCERER);
      fputs("-1 -1 -1 -1 -1\n",checkpoint);rewind(checkpoint);
      destroy_innate_magic_queue(ch);load_innate_magic_queue(checkpoint,ch);fclose(checkpoint);
      ch->player_specials->destiny_archmage_slot_ready=false;
      assert(epic_destiny_player_restore(ch,NULL));
      for(circle=1;circle<=3;++circle) {
        assert(compute_slots_by_circle(ch,CLASS_SORCERER,circle)==baseline[circle]+1);
        assert(count_circle_innate_magic(ch,CLASS_SORCERER,circle)==1);
      }
      if(scenario) {
        /* Simulate a restart from the checkpoint before the SQL choice. */
        destroy_innate_magic_queue(ch);
        ch->player_specials->saved.destiny_archmage_slot_ack=0;
        ch->player_specials->saved.destiny_archmage_slot_class=0;
        ch->player_specials->saved.destiny_archmage_slot_mask=0;
        ch->player_specials->destiny_archmage_slot_pending=false;
        ch->player_specials->destiny_archmage_slot_ready=false;
        assert(epic_destiny_player_restore(ch,NULL));
        for(circle=1;circle<=3;++circle) assert(count_circle_innate_magic(ch,CLASS_SORCERER,circle)==1);
      }
      fixture_confirm_respec(ch,"respec champion");
      assert(EPIC_DESTINY(ch).destiny==DESTINY_CHAMPION && !ch->player_specials->saved.destiny_archmage_slot_class);
      for(circle=1;circle<=3;++circle) {
        assert(compute_slots_by_circle(ch,CLASS_SORCERER,circle)==baseline[circle]);
        assert(count_circle_innate_magic(ch,CLASS_SORCERER,circle)==1);
      }
    }
    puts("PASS: Archmage slot choice, failed checkpoint, stale restart, replay and respec");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int circle,old_min;
    ch=fixture(++id,false);CLASS_LEVEL(ch,CLASS_WIZARD)=30;ch->desc->pProtocol=ProtocolCreate();
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_ARCHMAGE,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(4);next.choices[1].branch=2;
    assert(epic_destiny_player_commit(ch,&next,"native:archmage-prepared-select")==DESTINY_STORE_COMMITTED);
    base=compute_slots_by_circle(ch,CLASS_WIZARD,1);
    epic_destiny_interface(ch,"choice 4 2 0 confirm");
    assert(ch->player_specials->destiny_archmage_slot_ready && compute_slots_by_circle(ch,CLASS_WIZARD,1)==base+1);
    old_min=spell_info[SPELL_MAGIC_MISSILE].min_level[CLASS_WIZARD];
    spell_info[SPELL_MAGIC_MISSILE].min_level[CLASS_WIZARD]=1;
    for(circle=0;circle<base;++circle) collection_add(ch,CLASS_WIZARD,SPELL_MAGIC_MISSILE,0,0,0);
    prep_queue_add(ch,CLASS_WIZARD,SPELL_MAGIC_MISSILE,0,19,0);
    assert(count_total_slots(ch,CLASS_WIZARD,1)==base+1);
    fixture_confirm_respec(ch,"respec champion");
    assert(compute_slots_by_circle(ch,CLASS_WIZARD,1)==base && count_total_slots(ch,CLASS_WIZARD,1)==base &&
      !SPELL_PREP_QUEUE(ch,CLASS_WIZARD));
    spell_info[SPELL_MAGIC_MISSILE].min_level[CLASS_WIZARD]=old_min;
    ch=fixture(++id,false);CLASS_LEVEL(ch,CLASS_SORCERER)=1;ch->desc->pProtocol=ProtocolCreate();
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_ARCHMAGE,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(4);next.choices[1].branch=2;
    assert(epic_destiny_player_commit(ch,&next,"native:archmage-circle-unlock")==DESTINY_STORE_COMMITTED);
    epic_destiny_interface(ch,"choice 4 2 7 confirm");
    assert(ch->player_specials->saved.destiny_archmage_slot_mask==1);
    CLASS_LEVEL(ch,CLASS_SORCERER)=30;
    assert(epic_destiny_flush(ch) && ch->player_specials->saved.destiny_archmage_slot_mask==7);
    for(circle=1;circle<=3;++circle) assert(count_circle_innate_magic(ch,CLASS_SORCERER,circle)==1);
    puts("PASS: prepared respec reconciles excess and later circles start spent");
  }
  {
    const int classes[]={CLASS_WIZARD,CLASS_SORCERER,CLASS_BARD,CLASS_ALCHEMIST,CLASS_WARLOCK,
      CLASS_CLERIC,CLASS_DRUID,CLASS_PALADIN,CLASS_BLACKGUARD,CLASS_RANGER,CLASS_INQUISITOR,
      CLASS_SUMMONER,CLASS_PSIONICIST};
    const char *names[]={"wizard","sorcerer","bard","alchemist","warlock",
      "cleric","druid","paladin","blackguard","ranger","inquisitor","summoner","psionicist"};
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int i,l,spell;char receipt[64];
    for(i=0;i<(int)(sizeof(classes)/sizeof(classes[0]));++i) {
      ch=fixture(++id,false);CLASS_LEVEL(ch,classes[i])=30;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_ARCHMAGE,fixture_time,0,0,&next));
      assert(epic_destiny_player_commit(ch,&next,"native:archmage-class-select")==DESTINY_STORE_COMMITTED);
      spell=classes[i]==CLASS_WARLOCK?WARLOCK_ELDRITCH_BLAST:SPELL_MAGIC_MISSILE;
      for(l=1;l<=10;++l) {
        next=EPIC_DESTINY(ch);next.xp=epic_destiny_threshold(l);next.choices[1].branch=2;++next.award_sequence;
        snprintf(receipt,sizeof(receipt),"native:archmage-class-%d",l);
        assert(epic_destiny_player_commit(ch,&next,receipt)==DESTINY_STORE_COMMITTED);
        assert(epic_destiny_bonus(ch,ED_PENETRATION,0)==(l>=7?6:l>=6?2:1));
        assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_CONCENTRATION)==(l>=5?8:0));
        assert(epic_destiny_save_bonus(ch,SAVING_WILL,SPELL_MAGIC_MISSILE,CAST_SPELL)==(l>=2?4:0));
        assert(!epic_destiny_save_bonus(ch,SAVING_WILL,SPELL_MAGIC_MISSILE,CAST_INNATE));
        ch->epic_spell_depth=1;ch->epic_spell_context=spell;ch->epic_cast_context=CAST_SPELL;
        if(l>=3) {
          epic_destiny_effect_add(ch,ch,503,l>=9?24:18,0);
          assert(epic_destiny_cast_amount(ch,spell,100,false)==(l>=9?125:115));
          assert(epic_destiny_cast_amount(ch,spell,100,true)==(l>=9?125:115));
        }
        if(l>=10) {
          epic_destiny_effect_add(ch,ch,510,24,0);
          assert(epic_destiny_cast_amount(ch,spell,100,false)==125);
          assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_INSIGHT)==4);
          assert(epic_destiny_cast_bonus(ch,ED_DC,spell)==2);
        }
        ch->epic_spell_depth=0;epic_destiny_effects_cancel(ch);
      }
      printf("PASS: Archmage milestones and ordinary-cast windows across %s levels 1-10\n",names[i]);
    }
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int i,without,with,flips=0;
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_ARCHMAGE,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;
    assert(epic_destiny_player_commit(ch,&next,"native:archmage-blast")==DESTINY_STORE_COMMITTED);
    CLASS_LEVEL(ch,CLASS_WARLOCK)=30;SET_FEAT(ch,FEAT_ELDRITCH_BLAST,5);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    epic_destiny_effect_add(ch,ch,503,24,0);epic_destiny_effect_add(ch,ch,510,24,0);
    ch->epic_spell_depth=1;ch->epic_spell_context=WARLOCK_ELDRITCH_BLAST;
    for(i=1;i<=100;i++) {
      ch->epic_cast_context=CAST_INNATE;circle_srandom(i);
      without=savingthrow_full(ch,vict,SAVING_REFL,0,CAST_INNATE,5,NOSCHOOL,WARLOCK_ELDRITCH_CONE);
      ch->epic_cast_context=CAST_SPELL;circle_srandom(i);
      with=savingthrow_full(ch,vict,SAVING_REFL,0,CAST_INNATE,5,NOSCHOOL,WARLOCK_ELDRITCH_CONE);
      assert(!with || without);if(without && !with) ++flips;
    }
    assert(flips>0);
    ch->epic_cast_context=CAST_INNATE;circle_srandom(seed);GET_HIT(vict)=10000;
    mag_damage(30,ch,vict,NULL,WARLOCK_ELDRITCH_CONE,0,SAVING_REFL,CAST_INNATE);
    without=10000-GET_HIT(vict);
    ch->epic_cast_context=CAST_SPELL;circle_srandom(seed);GET_HIT(vict)=10000;
    mag_damage(30,ch,vict,NULL,WARLOCK_ELDRITCH_CONE,0,SAVING_REFL,CAST_INNATE);
    with=10000-GET_HIT(vict);
    assert(without>0 && with>without);
    vict=fixture(++id,false);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_ARCHMAGE,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;
    assert(epic_destiny_player_commit(vict,&next,"native:archmage-defense")==DESTINY_STORE_COMMITTED);
    vict->player_specials->destiny_sql_uncertain=true;
    without=compute_mag_saves(vict,SAVING_REFL,0);
    vict->player_specials->destiny_sql_uncertain=false;
    with=compute_mag_saves(vict,SAVING_REFL,0);
    assert(with==without); /* Spell-only resistance is not an unconditional save. */
    {
      const int spell_sources[]={CAST_SPELL,CAST_POTION,CAST_WAND,CAST_STAFF,CAST_SCROLL,CAST_WEAPON_SPELL,CAST_DEVICE};
      const int other_sources[]={CAST_INNATE,CAST_WEAPON_POISON,CAST_TRAP,CAST_FOOD_DRINK,CAST_BOMB,CAST_CRUELTY,CAST_WALL};
      for(i=0;i<(int)(sizeof(spell_sources)/sizeof(spell_sources[0]));++i)
        assert(epic_destiny_save_bonus(vict,SAVING_WILL,SPELL_MAGIC_MISSILE,spell_sources[i])==4);
      for(i=0;i<(int)(sizeof(other_sources)/sizeof(other_sources[0]));++i)
        assert(!epic_destiny_save_bonus(vict,SAVING_WILL,SPELL_MAGIC_MISSILE,other_sources[i]));
      puts("PASS: Archmage spell defense covers seven cast sources without applying to innate effects or traps");
    }
    flips=0;
    for(i=1;i<=100;i++) {
      vict->player_specials->destiny_sql_uncertain=true;circle_srandom(i);
      without=savingthrow_full(ch,vict,SAVING_REFL,0,CAST_INNATE,5,NOSCHOOL,WARLOCK_ELDRITCH_CONE);
      vict->player_specials->destiny_sql_uncertain=false;circle_srandom(i);
      with=savingthrow_full(ch,vict,SAVING_REFL,0,CAST_INNATE,5,NOSCHOOL,WARLOCK_ELDRITCH_CONE);
      assert(!without || with);if(!without && with) ++flips;
    }
    assert(flips>0);
    ch->epic_spell_depth=0;
    puts("PASS: shaped Eldritch Blast uses Archmage damage, save DC and defender spell saves through native innate resolution");
    puts("PASS: Archmage spell resistance is absent from generic saving throws");
    {
      struct affected_type rage;
      new_affect(&rage);rage.spell=SKILL_RAGE;rage.duration=10;affect_to_char(vict,&rage);
      SET_FEAT(vict,FEAT_EATER_OF_MAGIC,1);GET_HIT(vict)=10;
    }
    ch->player_specials->saved.persistent_spell_active=true;
    flips=0;
    for(i=1;i<=20;i++) {
      circle_srandom(i);
      if(savingthrow_destiny(ch,vict,SAVING_WILL,1,0)) ++flips;
      assert(ch->player_specials->saved.persistent_spell_active);
      assert(GET_HIT(vict)==10);
    }
    assert(flips>0);ch->player_specials->saved.persistent_spell_active=false;
    puts("PASS: fixed-DC destiny saves do not consume Persistent Spell or trigger spell-only healing");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    bool saved;
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_MIND,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;next.choices[5].branch=1;
    assert(epic_destiny_player_commit(ch,&next,"native:mind")==DESTINY_STORE_COMMITTED);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    epic_destiny_use(ch,"10");assert(epic_destiny_effect_active(ch,810));
    circle_srandom(seed);saved=savingthrow_destiny(ch,vict,SAVING_WILL,epic_destiny_save_dc(ch),0);
    circle_srandom(seed);epic_destiny_use(ch,"3");
    assert(GET_HIT(vict)==10000-(saved?90:180));
    assert(EPIC_DESTINY(ch).ready[3]==fixture_time+30);
    fixture_time+=30;event_cancel_specific(ch,eSTANDARDACTION);SET_BIT_AR(AFF_FLAGS(vict),AFF_MIND_BLANK);
    GET_HIT(vict)=10000;epic_destiny_use(ch,"3");
    assert(GET_HIT(vict)==10000 && EPIC_DESTINY(ch).ready[3]==fixture_time+30);
    REMOVE_BIT_AR(AFF_FLAGS(vict),AFF_MIND_BLANK);
    fixture_time+=30;event_cancel_specific(ch,eSTANDARDACTION);
    GET_PSP(ch)=GET_MAX_PSP(ch);epic_destiny_use(ch,"5");assert(!EPIC_DESTINY(ch).ready[5]);
    GET_PSP(ch)=MAX(0,GET_MAX_PSP(ch)-10);epic_destiny_use(ch,"5");
    assert(GET_PSP(ch)==GET_MAX_PSP(ch) && EPIC_DESTINY(ch).ready[5]==fixture_time+180);
    puts("PASS: native Mind Lance, capstone damage, immunity and bounded PSP recovery");
  }
  for(level=3;level<=9;level+=6) {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    bool saved;int amount=level==3?80:140;
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_MIND,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(level);next.choices[1].branch=2;
    assert(epic_destiny_player_commit(ch,&next,"native:mind-boundary")==DESTINY_STORE_COMMITTED);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);saved=savingthrow_destiny(ch,vict,SAVING_WILL,epic_destiny_save_dc(ch),0);
    circle_srandom(seed);epic_destiny_use(ch,"3");
    assert(GET_HIT(vict)==10000-(saved?amount/2:amount));
    if(level==9 && !saved) assert(vict->affected && vict->affected->destiny_source==809);
    if(level==3 || saved) assert(!vict->affected);
    printf("PASS: native level-%d Mind Lance damage and save outcome\n",level);
  }
  for(level=3;level<=10;level+=(level==3?3:4)) for(armed=0;armed<=1;++armed) {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int amount=level==3?40:level==6?80:120;
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_SEEKER,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(level);next.choices[1].branch=1;next.choices[3].branch=1;
    if(level==10) next.choices[10].branch=2;
    assert(epic_destiny_player_commit(ch,&next,"native:seeker-strike")==DESTINY_STORE_COMMITTED);
    SET_FEAT(ch,FEAT_SIMPLE_WEAPON_PROFICIENCY,1);
    if(armed) {
      weapon=create_obj();weapon->item_number=0;GET_OBJ_TYPE(weapon)=ITEM_WEAPON;GET_OBJ_VAL(weapon,0)=WEAPON_TYPE_LONG_SWORD;
      GET_OBJ_SIZE(weapon)=SIZE_MEDIUM;GET_EQ(ch,WEAR_WIELD_1)=weapon;weapon->worn_by=ch;weapon->worn_on=WEAR_WIELD_1;
    }
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);base=10000-GET_HIT(vict);
    assert(base>0);GET_HIT(vict)=10000;GET_ATTACKS_THIS_ROUND(ch)=0;circle_srandom(seed);
    epic_destiny_use(ch,"3");boost=10000-GET_HIT(vict);
    assert(boost==base+amount && EPIC_DESTINY(ch).ready[3]==fixture_time+(level==10?30:60));
    printf("PASS: native %s level-%d Seeker Strike +%d\n",armed?"weapon":"unarmed",level,amount);
  }
  for(level=3;level<=10;level+=(level==3?3:4)) {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    bool saved;int amount=level==3?80:level==6?140:200;
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_SEEKER,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(level);next.choices[1].branch=1;next.choices[3].branch=4;
    if(level==10) next.choices[10].branch=2;
    assert(epic_destiny_player_commit(ch,&next,"native:seeker-spark")==DESTINY_STORE_COMMITTED);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);saved=savingthrow_destiny(ch,vict,SAVING_REFL,epic_destiny_save_dc(ch),0);
    circle_srandom(seed);epic_destiny_use(ch,"3");
    assert(GET_HIT(vict)==10000-(saved?amount/2:amount));
    printf("PASS: native level-%d Seeker Spark and Reflex save\n",level);
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(5);next.choices[1].branch=1;next.choices[5].branch=1;
    strcpy(next.companion_id,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    assert(epic_destiny_player_commit(ch,&next,"native:primal-companion")==DESTINY_STORE_COMMITTED);
    SET_FEAT(ch,FEAT_EIDOLON,1);SET_BIT_AR(MOB_FLAGS(vict),MOB_EIDOLON);SET_BIT_AR(AFF_FLAGS(vict),AFF_CHARM);
    vict->master=ch;strcpy(vict->epic_pet_uuid,next.companion_id);
    GET_REAL_MAX_HIT(vict)=GET_MAX_HIT(vict)=100;GET_HIT(vict)=70;
    epic_destiny_companion_refresh(vict);
    assert(GET_MAX_HIT(vict)==180 && GET_HIT(vict)==70 && epic_destiny_bonus(vict,ED_AC,BONUS_TYPE_NATURALARMOR)==2);
    affect_total(vict);assert(GET_MAX_HIT(vict)==180 && GET_HIT(vict)==70);
    affect_total(vict);assert(GET_MAX_HIT(vict)==180 && GET_HIT(vict)==70);
    vict->mob_specials.purchased_pet=1;epic_destiny_companion_refresh(vict);
    assert(GET_MAX_HIT(vict)==100 && !epic_destiny_bonus(vict,ED_AC,BONUS_TYPE_NATURALARMOR));
    vict->mob_specials.purchased_pet=0;epic_destiny_companion_refresh(vict);assert(GET_MAX_HIT(vict)==180);
    vict->master=NULL;epic_destiny_companion_refresh(vict);assert(GET_MAX_HIT(vict)==100);
    puts("PASS: native Primal companion stat rebuild, ownership and purchased-pet exclusion");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    struct follow_type *follower=calloc(1,sizeof(*follower));
    ch=fixture(++id,false);vict=fixture(++id,true);ch->desc->pProtocol=ProtocolCreate();
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(5);next.choices[1].branch=1;next.choices[5].branch=1;
    strcpy(next.companion_id,"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
    assert(epic_destiny_player_commit(ch,&next,"native:primal-companion-recovery")==DESTINY_STORE_COMMITTED);
    SET_FEAT(ch,FEAT_EIDOLON,1);SET_BIT_AR(MOB_FLAGS(vict),MOB_EIDOLON);SET_BIT_AR(AFF_FLAGS(vict),AFF_CHARM);
    vict->master=ch;strcpy(vict->epic_pet_uuid,next.companion_id);
    follower->follower=vict;follower->next=ch->followers;ch->followers=follower;
    GET_REAL_MAX_HIT(vict)=GET_MAX_HIT(vict)=100;GET_HIT(vict)=70;
    epic_destiny_companion_refresh(vict);assert(GET_MAX_HIT(vict)==180);
    ch->player_specials->destiny_sql_uncertain=true;epic_destiny_companion_refresh(vict);
    assert(GET_MAX_HIT(vict)==100 && epic_destiny_player_restore(ch,NULL));
    assert(GET_MAX_HIT(vict)==180 && GET_HIT(vict)==70);
    GET_HIT(vict)=180;fixture_confirm_respec(ch,"respec champion");
    assert(EPIC_DESTINY(ch).destiny==DESTINY_CHAMPION && GET_MAX_HIT(vict)==100 && GET_HIT(vict)==100);
    puts("PASS: Primal companion capacity follows SQL recovery and respec immediately");
  }
  for(level=3;level<=9;level+=6) for(armed=0;armed<=1;++armed) {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int amount=level==3?30:70;
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_TRICKSTER,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(level);next.choices[1].branch=1;
    assert(epic_destiny_player_commit(ch,&next,"native:trickster-strike")==DESTINY_STORE_COMMITTED);
    SET_FEAT(ch,FEAT_SIMPLE_WEAPON_PROFICIENCY,1);
    if(armed) {
      weapon=create_obj();weapon->item_number=0;GET_OBJ_TYPE(weapon)=ITEM_WEAPON;GET_OBJ_VAL(weapon,0)=WEAPON_TYPE_LONG_SWORD;
      GET_OBJ_SIZE(weapon)=SIZE_MEDIUM;GET_EQ(ch,WEAR_WIELD_1)=weapon;weapon->worn_by=ch;weapon->worn_on=WEAR_WIELD_1;
    }
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);base=10000-GET_HIT(vict);
    assert(base>0);GET_HIT(vict)=10000;GET_ATTACKS_THIS_ROUND(ch)=0;circle_srandom(seed);
    epic_destiny_use(ch,"3");boost=10000-GET_HIT(vict);
    assert(boost==base+amount && EPIC_DESTINY(ch).ready[3]==fixture_time+30);
    fixture_time+=30;event_cancel_specific(ch,eSTANDARDACTION);
    SET_BIT_AR(MOB_FLAGS(vict),MOB_NOBLIND);GET_HIT(vict)=10000;GET_ATTACKS_THIS_ROUND(ch)=0;
    if(AFF_FLAGGED(vict,AFF_BLIND)) epic_destiny_effects_cancel(ch);
    circle_srandom(seed);epic_destiny_use(ch,"3");
    assert(10000-GET_HIT(vict)==base+amount && !AFF_FLAGGED(vict,AFF_BLIND));
    printf("PASS: native %s level-%d Dirty Trick +%d, including blind immunity\n",armed?"weapon":"unarmed",level,amount);
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_TRICKSTER,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(5);next.choices[1].branch=1;next.choices[5].branch=1;
    assert(epic_destiny_player_commit(ch,&next,"native:trickster-precision")==DESTINY_STORE_COMMITTED);
    SET_FEAT(ch,FEAT_SNEAK_ATTACK,1);SET_BIT_AR(AFF_FLAGS(vict),AFF_FLAT_FOOTED);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    EPIC_DESTINY(ch).choices[5].branch=0;
    circle_srandom(seed);hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);base=10000-GET_HIT(vict);
    assert(base>0);GET_HIT(vict)=10000;GET_ATTACKS_THIS_ROUND(ch)=0;EPIC_DESTINY(ch).choices[5].branch=1;
    circle_srandom(seed);hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);boost=10000-GET_HIT(vict);
    assert(boost-base>=3 && boost-base<=18);
    printf("PASS: native Trickster precision adds 3d6 on an eligible sneak attack (%d)\n",boost-base);
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_TRICKSTER,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=3;
    assert(epic_destiny_player_commit(ch,&next,"native:trickster-escape")==DESTINY_STORE_COMMITTED);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    epic_destiny_use(ch,"10");
    assert(IN_ROOM(ch)==0 && AFF_FLAGGED(ch,AFF_INVISIBLE) && epic_destiny_temporary_remaining(ch)==200 &&
           EPIC_DESTINY(ch).ready[10]==fixture_time+300);
    puts("PASS: native Impossible Escape retains defenses when no exit exists");
  }
  {
    int i,paths[]={DESTINY_MIND,DESTINY_CREATION,DESTINY_SEEKER,DESTINY_PRIMAL};
    for(i=0;i<4;++i) {
      struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
      ch=fixture(++id,false);vict=fixture(++id,true);
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,paths[i],fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(3);next.choices[1].branch=paths[i]==DESTINY_PRIMAL?2:1;
      if(paths[i]==DESTINY_PRIMAL) next.choices[1].detail=1;
      if(paths[i]==DESTINY_CREATION) next.choices[3].branch=1;
      if(paths[i]==DESTINY_SEEKER) next.choices[3].branch=4;
      assert(epic_destiny_player_commit(ch,&next,"native:destiny-spell-resistance")==DESTINY_STORE_COMMITTED);
      FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;GET_SPELL_RES(vict)=99;
      epic_destiny_use(ch,"3");
      assert(GET_HIT(vict)==10000 && !vict->affected && EPIC_DESTINY(ch).ready[3]>fixture_time);
    }
    puts("PASS: native spell resistance blocks generic destiny damage without refunding cooldowns");
  }
  for(level=3;level<=8;level+=5) {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    bool saved;int amount=level==3?80:140,cooldown=level==3?60:45;
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_CREATION,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(level);next.choices[1].branch=1;next.choices[3].branch=1;
    assert(epic_destiny_player_commit(ch,&next,"native:creation-bomb")==DESTINY_STORE_COMMITTED);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);saved=savingthrow_destiny(ch,vict,SAVING_REFL,epic_destiny_save_dc(ch),0);
    circle_srandom(seed);epic_destiny_use(ch,"3");
    assert(GET_HIT(vict)==10000-(saved?amount/2:amount));
    fixture_time+=cooldown;event_cancel_specific(ch,eSTANDARDACTION);
    GET_HIT(vict)=10000;GET_RESISTANCES(vict,DAM_FIRE)=100;
    epic_destiny_use(ch,"3");assert(GET_HIT(vict)==10000 && EPIC_DESTINY(ch).ready[3]==fixture_time+cooldown);
    printf("PASS: native level-%d Creation Bomb, Reflex save and fire immunity\n",level);
  }
  for(level=3;level<=9;level+=6) for(armed=0;armed<=1;++armed) {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int amount=level==3?40:80;
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(level);next.choices[1].branch=1;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-beast")==DESTINY_STORE_COMMITTED);
    SET_FEAT(ch,FEAT_SIMPLE_WEAPON_PROFICIENCY,1);
    if(armed) {
      weapon=create_obj();weapon->item_number=0;GET_OBJ_TYPE(weapon)=ITEM_WEAPON;GET_OBJ_VAL(weapon,0)=WEAPON_TYPE_LONG_SWORD;
      GET_OBJ_SIZE(weapon)=SIZE_MEDIUM;GET_EQ(ch,WEAR_WIELD_1)=weapon;weapon->worn_by=ch;weapon->worn_on=WEAR_WIELD_1;
    }
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);base=10000-GET_HIT(vict);
    assert(base>0);GET_HIT(vict)=10000;GET_ATTACKS_THIS_ROUND(ch)=0;circle_srandom(seed);
    epic_destiny_use(ch,"3");boost=10000-GET_HIT(vict);
    assert(boost==base+amount && EPIC_DESTINY(ch).ready[3]==fixture_time+30);
    printf("PASS: native %s level-%d Primal Beast strike +%d\n",armed?"weapon":"unarmed",level,amount);
  }
  for(level=3;level<=9;level+=6) {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    bool saved,fort=false;int amount=level==3?60:100;
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(level);next.choices[1].branch=3;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-earth")==DESTINY_STORE_COMMITTED);
    char_from_room(ch);char_to_room(ch,1);char_from_room(vict);char_to_room(vict,1);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);saved=savingthrow_destiny(ch,vict,SAVING_REFL,epic_destiny_save_dc(ch),0);
    if(level==9) fort=savingthrow_destiny(ch,vict,SAVING_FORT,epic_destiny_save_dc(ch),0);
    circle_srandom(seed);epic_destiny_use(ch,"3");
    assert(GET_HIT(vict)==10000-(saved?amount/2:amount));
    assert(GET_POS(vict)==(level==9 && !fort?POS_SITTING:POS_FIGHTING));
    if(level==9) {
      fixture_time+=30;event_cancel_specific(ch,eSTANDARDACTION);
      SET_BIT_AR(MOB_FLAGS(vict),MOB_NOBASH);GET_HIT(vict)=10000;GET_POS(vict)=POS_FIGHTING;
      circle_srandom(seed);epic_destiny_use(ch,"3");
      assert(GET_HIT(vict)<10000 && GET_POS(vict)==POS_FIGHTING);
    }
    printf("PASS: native level-%d Primal Earth saves, damage and knockdown protection\n",level);
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;next.choices[1].detail=1;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-storm-avatar")==DESTINY_STORE_COMMITTED);
    CLASS_LEVEL(ch,CLASS_WIZARD)=30;FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    epic_destiny_effect_add(ch,ch,610,24,0);ch->epic_spell_depth=1;ch->epic_spell_context=SPELL_FIREBALL;
    ch->epic_cast_context=CAST_INNATE;circle_srandom(seed);
    mag_damage(30,ch,vict,NULL,SPELL_FIREBALL,0,SAVING_REFL,CAST_SPELL);base=10000-GET_HIT(vict);
    GET_HIT(vict)=10000;ch->epic_cast_context=CAST_SPELL;circle_srandom(seed);
    mag_damage(30,ch,vict,NULL,SPELL_FIREBALL,0,SAVING_REFL,CAST_SPELL);boost=10000-GET_HIT(vict);
    assert(base>0 && boost>base);ch->epic_spell_depth=0;
    puts("PASS: native Primal Storm avatar enhances its selected element on ordinary casts");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;next.choices[1].detail=1;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-ability-avatar")==DESTINY_STORE_COMMITTED);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);sweepingcinder_callback(ch,vict,NULL);base=10000-GET_HIT(vict);
    affect_from_char(vict,SKILL_SWEEPING_CINDER_STRIKE);GET_HIT(vict)=10000;
    epic_destiny_effect_add(ch,ch,610,24,0);circle_srandom(seed);sweepingcinder_callback(ch,vict,NULL);boost=10000-GET_HIT(vict);
    assert(base>0 && boost==base*120/100);
    affect_from_char(vict,SKILL_SWEEPING_CINDER_STRIKE);GET_HIT(vict)=10000;
    EPIC_DESTINY(ch).choices[1].detail=2;epic_destiny_effects_cancel(ch);
    circle_srandom(seed);breathofwinter_callback(ch,vict,NULL);base=10000-GET_HIT(vict);
    affect_from_char(vict,SKILL_BREATH_OF_WINTER);GET_HIT(vict)=10000;
    epic_destiny_effect_add(ch,ch,610,24,0);circle_srandom(seed);breathofwinter_callback(ch,vict,NULL);boost=10000-GET_HIT(vict);
    assert(base>0 && boost==base*120/100);
    puts("PASS: native Storm Avatar boosts activated fire and cold abilities once");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;next.choices[1].detail=1;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-dragonborn")==DESTINY_STORE_COMMITTED);
    SET_FEAT(ch,FEAT_DRAGONBORN_BREATH,1);GET_DRAGONBORN_ANCESTRY(ch)=DRACONIC_HERITAGE_RED;
    char_from_room(ch);char_to_room(ch,2);char_from_room(vict);char_to_room(vict,2);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);do_dragonborn_breath_weapon(ch,"",0,0);base=10000-GET_HIT(vict);
    assert(base>0);GET_HIT(vict)=10000;event_cancel_specific(ch,eSTANDARDACTION);
    epic_destiny_effect_add(ch,ch,610,24,0);circle_srandom(seed);
    do_dragonborn_breath_weapon(ch,"",0,0);boost=10000-GET_HIT(vict);
    assert(boost==base*120/100);
    puts("PASS: native dragonborn breath receives Storm Avatar once");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;next.choices[1].detail=1;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-alchemy")==DESTINY_STORE_COMMITTED);
    SET_FEAT(ch,FEAT_BOMBS,10);CLASS_LEVEL(ch,CLASS_ALCHEMIST)=30;
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);perform_bomb_direct_damage(ch,vict,BOMB_NORMAL);base=10000-GET_HIT(vict);
    assert(base>0);GET_HIT(vict)=10000;epic_destiny_effect_add(ch,ch,610,24,0);
    circle_srandom(seed);perform_bomb_direct_damage(ch,vict,BOMB_NORMAL);boost=10000-GET_HIT(vict);
    assert(boost>base);
    GET_HIT(vict)=10000;circle_srandom(seed);perform_bomb_direct_damage(ch,vict,BOMB_FROST);base=10000-GET_HIT(vict);
    GET_HIT(vict)=10000;epic_destiny_effects_cancel(ch);circle_srandom(seed);
    perform_bomb_direct_damage(ch,vict,BOMB_FROST);boost=10000-GET_HIT(vict);
    assert(base>0 && boost==base);
    puts("PASS: native alchemist bombs receive only the selected Storm Avatar energy bonus");
  }
  {
    struct char_data *splash;struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);splash=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;next.choices[1].detail=1;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-bomb-splash")==DESTINY_STORE_COMMITTED);
    SET_FEAT(ch,FEAT_BOMBS,20);CLASS_LEVEL(ch,CLASS_ALCHEMIST)=30;SET_BIT_AR(PRF_FLAGS(ch),PRF_AOE_BOMBS);
    char_from_room(ch);char_to_room(ch,3);char_from_room(vict);char_to_room(vict,3);char_from_room(splash);char_to_room(splash,3);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=GET_POS(splash)=POS_FIGHTING;
    circle_srandom(seed);perform_bomb_splash_damage(ch,vict,BOMB_NORMAL);base=10000-GET_HIT(splash);
    assert(base>0 && GET_HIT(vict)==10000);GET_HIT(splash)=10000;epic_destiny_effect_add(ch,ch,610,24,0);
    circle_srandom(seed);perform_bomb_splash_damage(ch,vict,BOMB_NORMAL);boost=10000-GET_HIT(splash);
    assert(boost>base && GET_HIT(vict)==10000);
    puts("PASS: native alchemist bomb splash receives Storm Avatar once");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;next.choices[1].detail=3;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-thunderbolt")==DESTINY_STORE_COMMITTED);
    CLASS_LEVEL(ch,CLASS_SORCERER)=30;SET_FEAT(ch,FEAT_SORCERER_BLOODLINE_STORMBORN,1);SET_FEAT(ch,FEAT_THUNDERBOLT,1);
    char_from_room(ch);char_to_room(ch,4);char_from_room(vict);char_to_room(vict,4);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);do_bloodline(ch,"thunderbolt",0,0);base=10000-GET_HIT(vict);
    assert(base>0);GET_HIT(vict)=10000;event_cancel_specific(ch,eSTANDARDACTION);affect_from_char(vict,AFFECT_THUNDERBOLT);
    epic_destiny_effect_add(ch,ch,610,24,0);circle_srandom(seed);
    do_bloodline(ch,"thunderbolt",0,0);boost=10000-GET_HIT(vict);
    assert(boost>base && boost<base*120/100);
    puts("PASS: native Storm Avatar boosts only Thunderbolt's electric portion");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;next.choices[1].detail=1;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-elemental-bloodline")==DESTINY_STORE_COMMITTED);
    CLASS_LEVEL(ch,CLASS_SORCERER)=30;SET_FEAT(ch,FEAT_SORCERER_BLOODLINE_ELEMENTAL,1);
    SET_FEAT(ch,FEAT_ELEMENTAL_RAY,1);SET_FEAT(ch,FEAT_ELEMENTAL_BLAST,1);GET_BLOODLINE_SUBTYPE(ch)=BLOODLINE_ELEMENT_FIRE;
    char_from_room(ch);char_to_room(ch,5);char_from_room(vict);char_to_room(vict,5);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);do_bloodline(ch,"elemental-ray",0,0);base=10000-GET_HIT(vict);
    assert(base>0);GET_HIT(vict)=10000;event_cancel_specific(ch,eSWIFTACTION);
    epic_destiny_effect_add(ch,ch,610,24,0);circle_srandom(seed);
    do_bloodline(ch,"elemental-ray",0,0);boost=10000-GET_HIT(vict);assert(boost>base);
    epic_destiny_effects_cancel(ch);GET_HIT(vict)=10000;circle_srandom(seed);
    do_bloodline(ch,"elemental-blast",0,0);base=10000-GET_HIT(vict);
    assert(base>0);GET_HIT(vict)=10000;event_cancel_specific(ch,eSTANDARDACTION);
    affect_from_char(vict,AFFECT_ELEMENTAL_VULNERABILITY);epic_destiny_effect_add(ch,ch,610,24,0);circle_srandom(seed);
    do_bloodline(ch,"elemental-blast",0,0);boost=10000-GET_HIT(vict);assert(boost>base);
    puts("PASS: native Storm Avatar enhances Elemental Ray and Elemental Blast");
  }
  {
    int i,domains[]={DOMAIN_FIRE,DOMAIN_WATER,DOMAIN_AIR},feats[]={FEAT_FIRE_BOLT,FEAT_ICICLE,FEAT_LIGHTNING_ARC};
    void (*commands[])(struct char_data *,const char *,int,int)={do_firebolt,do_icicle,do_lightningarc};
    assign_domains();
    for(i=0;i<3;++i) {
      struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
      ch=fixture(++id,false);vict=fixture(++id,true);
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=2;next.choices[1].detail=i+1;
      assert(epic_destiny_player_commit(ch,&next,"native:primal-domain")==DESTINY_STORE_COMMITTED);
      CLASS_LEVEL(ch,CLASS_CLERIC)=30;GET_1ST_DOMAIN(ch)=domains[i];SET_FEAT(ch,feats[i],1);
      FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
      circle_srandom(seed);commands[i](ch,"",0,0);base=10000-GET_HIT(vict);
      assert(base>0);GET_HIT(vict)=10000;event_cancel_specific(ch,eSTANDARDACTION);
      epic_destiny_effect_add(ch,ch,610,24,0);circle_srandom(seed);commands[i](ch,"",0,0);
      boost=10000-GET_HIT(vict);assert(boost==base*120/100);
    }
    puts("PASS: native fire, cold and lightning domain powers receive Storm Avatar");
  }
  for(level=3;level<=9;level+=6) for(armed=1;armed<=3;++armed) {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,true);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(level);next.choices[1].branch=2;next.choices[1].detail=armed;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-storm")==DESTINY_STORE_COMMITTED);
    char_from_room(ch);char_to_room(ch,1);char_from_room(vict);char_to_room(vict,1);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    circle_srandom(seed);epic_destiny_use(ch,"3");base=10000-GET_HIT(vict);
    assert((base==(level==3?80:120) || base==(level==3?40:60)) && EPIC_DESTINY(ch).ready[3]==fixture_time+30);
    printf("PASS: native level-%d Primal Storm energy %d and Reflex damage\n",level,armed);
  }
  for(level=3;level<=9;level+=6) for(armed=0;armed<=1;armed++) {
  ch=fixture(++id,false);vict=fixture(++id,true);enroll(ch,level,1);
  SET_FEAT(ch,FEAT_SIMPLE_WEAPON_PROFICIENCY,1);
  if(armed) {
    weapon=create_obj();weapon->item_number=0;GET_OBJ_TYPE(weapon)=ITEM_WEAPON;GET_OBJ_VAL(weapon,0)=WEAPON_TYPE_LONG_SWORD;
    GET_OBJ_SIZE(weapon)=SIZE_MEDIUM;GET_EQ(ch,WEAR_WIELD_1)=weapon;weapon->worn_by=ch;weapon->worn_on=WEAR_WIELD_1;
  }
  FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
  storage_up=false;epic_destiny_use(ch,"3");
  assert(GET_HIT(vict)==10000 && !EPIC_DESTINY(ch).ready[3] && !ch->destiny_champion_strike);
  storage_up=true;
  SET_BIT_AR(ROOM_FLAGS(0),ROOM_PEACEFUL);epic_destiny_use(ch,"3");
  assert(GET_HIT(vict)==10000 && !EPIC_DESTINY(ch).ready[3]);REMOVE_BIT_AR(ROOM_FLAGS(0),ROOM_PEACEFUL);
  circle_srandom(seed);base=GET_HIT(vict);hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);base-=GET_HIT(vict);
  assert(base>0);
  GET_HIT(vict)=10000;GET_ATTACKS_THIS_ROUND(ch)=0;circle_srandom(seed);epic_destiny_use(ch,"3");boost=10000-GET_HIT(vict);
  assert(boost==base+(level==3?40:80) && !ch->destiny_champion_strike && EPIC_DESTINY(ch).ready[3]==fixture_time+30);
  epic_destiny_use(ch,"3");assert(GET_HIT(vict)==10000-boost);
  printf("PASS: native %s level-%d Signature Strike adds exactly %d once (%d -> %d), SQL failure, peaceful target and cooldown\n",armed?"weapon":"unarmed",level,level==3?40:80,base,boost);
  }
  {
    struct epic_destiny_state next=EPIC_DESTINY(ch);
    next.xp=epic_destiny_threshold(10);++next.award_sequence;
    assert(epic_destiny_player_commit(ch,&next,"native:level10")==DESTINY_STORE_COMMITTED);
    GET_HIT(ch)=40;GET_MOVE(ch)=3;GET_PSP(ch)=4;
    damage(vict,ch,400,TYPE_UNDEFINED,DAM_HOLY,ATTACK_TYPE_PRIMARY);
    assert(GET_HIT(ch)==GET_MAX_HIT(ch)/4 && GET_MOVE(ch)==3 && GET_PSP(ch)==4);
    assert(EPIC_DESTINY(ch).ready[10]==fixture_time+900);
    assert(!epic_destiny_champion_survive(vict,ch,GET_HIT(ch),0,false));
    puts("PASS: native lethal damage invokes durable Champion survival once without refilling resources");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    int scenario;
    for(scenario=0;scenario<3;++scenario) {
      struct char_perk_data *perk;
      ch=fixture(++id,false);vict=fixture(++id,false);GET_ALIGNMENT(ch)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(6);
      assert(epic_destiny_player_commit(ch,&next,"native:death-knight-other-survival")==DESTINY_STORE_COMMITTED);
      if(scenario!=1) {
        perk=calloc(1,sizeof(*perk));perk->perk_id=PERK_ARTIFICER_SOULBOUND_INFUSION;
        perk->next=vict->player_specials->saved.perks;vict->player_specials->saved.perks=perk;
        CLASS_LEVEL(vict,CLASS_ARTIFICER)=1;vict->player_specials->saved.num_inventions=1;
      }
      if(scenario!=2) {
        perk=calloc(1,sizeof(*perk));perk->perk_id=PERK_BLACKGUARD_UNDYING_VIGOR;
        perk->next=vict->player_specials->saved.perks;vict->player_specials->saved.perks=perk;
      }
      CONFIG_PK_ALLOWED=1;SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
      FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
      GET_HIT(vict)=1;SET_FEAT(ch,FEAT_SIMPLE_WEAPON_PROFICIENCY,1);circle_srandom(seed);
      hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);
      assert(GET_HIT(vict)==1 && GET_POS(vict)>POS_DEAD);
      assert((char_has_mud_event(vict,eUNDYING_VIGOR)!=NULL)==(scenario==1));
      assert(vict->player_specials->saved.num_inventions==0);
      assert((vict->player_specials->saved.soulbound_infusion_cooldown>fixture_time)==(scenario!=1));
      printf("PASS: Death Knight hit honors %s survival without an extra packet\n",scenario==0?"Soulbound before Undying Vigor":scenario==1?"Undying Vigor":"Soulbound Infusion");
    }
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    int scenario,physical;struct affected_type thunder;
    for(scenario=0;scenario<3;++scenario) {
      struct char_perk_data *perk;
      ch=fixture(++id,false);vict=fixture(++id,false);GET_ALIGNMENT(ch)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(6);
      assert(epic_destiny_player_commit(ch,&next,"native:survival-riders")==DESTINY_STORE_COMMITTED);
      weapon=create_obj();weapon->item_number=0;GET_OBJ_TYPE(weapon)=ITEM_WEAPON;
      GET_OBJ_VAL(weapon,0)=WEAPON_TYPE_LONG_SWORD;GET_OBJ_SIZE(weapon)=SIZE_MEDIUM;
      GET_EQ(ch,WEAR_WIELD_1)=weapon;weapon->worn_by=ch;weapon->worn_on=WEAR_WIELD_1;
      SET_FEAT(ch,FEAT_SIMPLE_WEAPON_PROFICIENCY,1);
      CONFIG_PK_ALLOWED=1;SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
      FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
      GET_RESISTANCES(vict,DAM_NEGATIVE)=100;circle_srandom(seed);
      hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);
      physical=10000-GET_HIT(vict);assert(physical>0);
      perk=calloc(1,sizeof(*perk));perk->perk_id=PERK_ARTIFICER_SOULBOUND_INFUSION;
      perk->next=vict->player_specials->saved.perks;vict->player_specials->saved.perks=perk;
      CLASS_LEVEL(vict,CLASS_ARTIFICER)=1;vict->player_specials->saved.num_inventions=1;
      new_affect(&thunder);thunder.spell=AFFECT_THUNDERSTAFF;thunder.duration=10;affect_to_char(ch,&thunder);
      if(scenario==0) {
        GET_HIT(vict)=10000;GET_ATTACKS_THIS_ROUND(ch)=0;circle_srandom(seed);
        hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);
        assert(10000-GET_HIT(vict)>physical && vict->player_specials->saved.num_inventions==1);
      }
      GET_RESISTANCES(vict,DAM_NEGATIVE)=0;GET_ATTACKS_THIS_ROUND(ch)=0;
      GET_HIT(vict)=scenario==0?1:physical+(scenario==1?2:14);
      circle_srandom(seed);
      if(scenario==2) epic_destiny_use(ch,"3");
      else hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);
      assert(GET_HIT(vict)==1 && GET_POS(vict)>POS_DEAD && !vict->player_specials->saved.num_inventions);
      assert(vict->player_specials->saved.soulbound_infusion_cooldown>fixture_time);
      if(scenario==2) assert(EPIC_DESTINY(ch).ready[3]==fixture_time+30);
      printf("PASS: survival on %s blocks the same hit's Thunderstaff rider\n",scenario==0?"weapon damage":scenario==1?"oath damage":"Death Strike damage");
    }
  }
  {
    const int paths[]={DESTINY_CHAMPION,DESTINY_PRIMAL,DESTINY_TRICKSTER};
    const char *names[]={"Signature Strike","Beast strike","Dirty Trick"};
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int scenario;
    for(scenario=0;scenario<3;++scenario) {
      ch=fixture(++id,false);vict=fixture(++id,false);
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,paths[scenario],fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(9);next.choices[1].branch=1;
      assert(epic_destiny_player_commit(ch,&next,"native:avoided-strike-debuff")==DESTINY_STORE_COMMITTED);
      CONFIG_PK_ALLOWED=1;SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
      SET_FEAT(ch,FEAT_SIMPLE_WEAPON_PROFICIENCY,1);SET_FEAT(vict,FEAT_DEFENSIVE_ROLL,1);
      FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;GET_HIT(vict)=1;
      circle_srandom(seed);epic_destiny_use(ch,"3");
      assert(GET_HIT(vict)==1 && char_has_mud_event(vict,eD_ROLL));
      assert(!affected_by_spell(vict,AFFECT_EPIC_DESTINY) && !AFF_FLAGGED(vict,AFF_BLIND));
      assert(EPIC_DESTINY(ch).ready[3]==fixture_time+30);
      printf("PASS: %s does not apply its debuff after a defensive roll\n",names[scenario]);
    }
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    int scenario,roll_seed;struct affected_type *af;
    world[12].number=900012;world[12].sector_type=SECT_INSIDE;
    for(scenario=0;scenario<4;++scenario) {
      ch=fixture(++id,false);vict=fixture(++id,true);GET_ALIGNMENT(ch)=-1000;
      char_from_room(ch);char_to_room(ch,12);char_from_room(vict);char_to_room(vict,12);
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(scenario==0?4:9);
      assert(epic_destiny_player_commit(ch,&next,"native:dread-immunity")==DESTINY_STORE_COMMITTED);
      if(scenario==0 || scenario==1) SET_BIT_AR(AFF_FLAGS(vict),AFF_BRAVERY);
      if(scenario==2) SET_BIT_AR(AFF_FLAGS(vict),AFF_MIND_BLANK);
      for(roll_seed=1;roll_seed<1000;++roll_seed) {
        circle_srandom(roll_seed);
        if(!savingthrow_destiny(ch,vict,SAVING_WILL,epic_destiny_save_dc(ch),scenario==3?RACIAL_LICH_FEAR:0)) break;
      }
      assert(roll_seed<1000);circle_srandom(roll_seed);
      epic_destiny_use(ch,"4");
      assert(EPIC_DESTINY(ch).ready[4]==fixture_time+(scenario==0?120:90));
      af=vict->affected;
      while(af && !(af->spell==AFFECT_EPIC_DESTINY && af->destiny_source==1104)) af=af->next;
      if(scenario==0 || scenario==2) assert(!af);
      else if(scenario==1) assert(af && af->modifier==-2 && !AFF_FLAGGED(vict,AFF_FEAR));
      else assert(af && AFF_FLAGGED(vict,AFF_FEAR));
      char_from_room(ch);char_to_room(ch,0);char_from_room(vict);char_to_room(vict,0);
      printf("PASS: native Dread %s\n",scenario==0?"respects fear immunity before level 9":scenario==1?"uses its separate fear-immune fallback":scenario==2?"respects mind-affecting immunity":"applies fear on a failed save");
    }
  }
  {
    int levels[]={0,1,2,4,5,7,8,9,10},i,j,types[]={ATTACK_TYPE_UNARMED,ATTACK_TYPE_PSIONICS,ATTACK_TYPE_ELDRITCH_BLAST,ATTACK_TYPE_PRIMARY_EVO_BITE};
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};char receipt[64];
    ch=fixture(++id,false);vict=fixture(++id,true);GET_ALIGNMENT(ch)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    assert(epic_destiny_player_commit(ch,&next,"native:death-knight-boundary-select")==DESTINY_STORE_COMMITTED);
    for(i=0;i<(int)(sizeof(levels)/sizeof(levels[0]));++i) {
      level=levels[i];next=EPIC_DESTINY(ch);next.xp=epic_destiny_threshold(level);++next.award_sequence;
      snprintf(receipt,sizeof(receipt),"native:death-knight-boundary-%d",level);
      assert(epic_destiny_player_commit(ch,&next,receipt)==DESTINY_STORE_COMMITTED);
      assert(epic_destiny_death_knight_identity(ch)==(level>=1));
      assert(epic_destiny_bonus(ch,ED_HP,0)==(level>=2?100:0));
      assert(epic_destiny_bonus(ch,ED_DR,0)==(level>=2?5:0));
      assert(epic_destiny_energy_resistance(ch,DAM_FIRE)==(level>=5?10:0));
      assert(epic_destiny_energy_resistance(ch,DAM_COLD)==(level>=5?10:0));
      assert(epic_destiny_save_bonus(ch,SAVING_WILL,SPELL_MAGIC_MISSILE,CAST_SPELL)==(level>=5?4:0));
      assert(epic_destiny_save_bonus(ch,SAVING_WILL,SPELL_MAGIC_MISSILE,CAST_INNATE)==0);
      assert(epic_destiny_save_bonus(ch,SAVING_WILL,SPELL_MAGIC_MISSILE,CAST_WAND)==(level>=5?4:0));
      assert(epic_destiny_save_bonus(ch,SAVING_WILL,SPELL_MAGIC_MISSILE,CAST_SCROLL)==(level>=5?4:0));
      assert(epic_destiny_save_bonus(ch,SAVING_WILL,SPELL_MAGIC_MISSILE,CAST_DEVICE)==(level>=5?4:0));
      assert(epic_destiny_save_bonus(ch,SAVING_WILL,SPELL_MAGIC_MISSILE,CAST_TRAP)==0);
      assert(epic_destiny_ability_available(&EPIC_DESTINY(ch),1110)==(level>=10));
      for(j=0;j<4;++j) {
        base=compute_attack_bonus(ch,vict,types[j]);ch->player_specials->destiny_sql_uncertain=true;
        boost=compute_attack_bonus(ch,vict,types[j]);ch->player_specials->destiny_sql_uncertain=false;
        assert(base-boost==(level>=1 && j==0 ? 2:0));
      }
      if(level>=7) {
        epic_destiny_effect_add(ch,ch,1107,60,0);
        assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_INSIGHT)==4 && epic_destiny_death_knight_insight(ch,true)==4);
      }
      if(level>=8) {
        epic_destiny_effect_add(ch,ch,1108,60,100);
        assert(epic_destiny_bonus(ch,ED_DR,0)==10 && epic_destiny_temporary_remaining(ch)==100);
      }
      epic_destiny_effects_cancel(ch);
    }
    puts("PASS: Death Knight milestone boundaries, martial attack scope and defensive benefits");
  }
  for(level=3;level<=6;level+=3) for(armed=0;armed<=1;armed++) {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    ch=fixture(++id,false);vict=fixture(++id,true);GET_ALIGNMENT(ch)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(level);
    assert(epic_destiny_player_commit(ch,&next,"native:death-knight")==DESTINY_STORE_COMMITTED);
    SET_FEAT(ch,FEAT_SIMPLE_WEAPON_PROFICIENCY,1);
    if(armed) {
      weapon=create_obj();weapon->item_number=0;GET_OBJ_TYPE(weapon)=ITEM_WEAPON;GET_OBJ_VAL(weapon,0)=WEAPON_TYPE_LONG_SWORD;
      GET_OBJ_SIZE(weapon)=SIZE_MEDIUM;GET_EQ(ch,WEAR_WIELD_1)=weapon;weapon->worn_by=ch;weapon->worn_on=WEAR_WIELD_1;
    }
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    GET_HIT(ch)=100;circle_srandom(seed);base=GET_HIT(vict);
    hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);base-=GET_HIT(vict);
    assert(base>4);GET_HIT(vict)=10000;GET_HIT(ch)=100;GET_ATTACKS_THIS_ROUND(ch)=0;
    circle_srandom(seed);epic_destiny_use(ch,"3");boost=10000-GET_HIT(vict);
    assert(boost==base+(level==3?40:70) && !ch->destiny_death_strike);
    assert(GET_HIT(ch)==(level==3?100:135));
    assert(EPIC_DESTINY(ch).ready[3]==fixture_time+30);
    fixture_time+=30;event_cancel_specific(ch,eSTANDARDACTION);GET_RESISTANCES(vict,DAM_NEGATIVE)=100;
    GET_HIT(vict)=10000;GET_HIT(ch)=100;GET_ATTACKS_THIS_ROUND(ch)=0;circle_srandom(seed);
    hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);base=10000-GET_HIT(vict);
    GET_HIT(vict)=10000;GET_HIT(ch)=100;GET_ATTACKS_THIS_ROUND(ch)=0;circle_srandom(seed);
    epic_destiny_use(ch,"3");assert(10000-GET_HIT(vict)==base && GET_HIT(ch)==100);
    if(level==6) {
      fixture_time+=30;event_cancel_specific(ch,eSTANDARDACTION);GET_RESISTANCES(vict,DAM_NEGATIVE)=50;
      GET_HIT(vict)=10000;GET_HIT(ch)=100;GET_ATTACKS_THIS_ROUND(ch)=0;circle_srandom(seed);
      epic_destiny_use(ch,"3");assert(GET_HIT(ch)==117);
      /* Hostile negative-energy packets follow undead resistance and cannot
       * turn an injured enemy into a healing target. */
      fixture_time+=30;event_cancel_specific(ch,eSTANDARDACTION);
      GET_RESISTANCES(vict,DAM_NEGATIVE)=0;GET_REAL_RACE(vict)=RACE_TYPE_UNDEAD;
      GET_HIT(vict)=5000;GET_HIT(ch)=100;GET_ATTACKS_THIS_ROUND(ch)=0;circle_srandom(seed);
      hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);base=5000-GET_HIT(vict);
      GET_HIT(vict)=5000;GET_HIT(ch)=100;GET_ATTACKS_THIS_ROUND(ch)=0;circle_srandom(seed);
      epic_destiny_use(ch,"3");boost=5000-GET_HIT(vict);
      assert(boost==base+18 && GET_HIT(vict)<5000 && GET_HIT(ch)==109);
    }
    printf("PASS: native %s Death Strike level %d, damage and healing\n",armed?"weapon":"unarmed",level);
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct char_data *pet;
    ch=fixture(++id,false);vict=fixture(++id,false);pet=fixture(++id,true);GET_ALIGNMENT(ch)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(3);
    assert(epic_destiny_player_commit(ch,&next,"native:death-strike-pvp")==DESTINY_STORE_COMMITTED);
    CONFIG_PK_ALLOWED=1;FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    pet->master=vict;
    epic_destiny_use(ch,"3");assert(GET_HIT(vict)==10000 && !EPIC_DESTINY(ch).ready[3]);
    assert(!epic_destiny_hostile_target(ch,pet,true));
    SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);
    epic_destiny_use(ch,"3");assert(GET_HIT(vict)==10000 && !EPIC_DESTINY(ch).ready[3]);
    assert(!epic_destiny_hostile_target(ch,pet,true));
    SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    assert(epic_destiny_hostile_target(ch,pet,true));
    circle_srandom(seed);epic_destiny_use(ch,"3");
    assert(GET_HIT(vict)<10000 && EPIC_DESTINY(ch).ready[3]==fixture_time+30);
    puts("PASS: Death Strike checks both PvP flags and pet ownership before spending cooldown");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    int evil_max,neutral_max,current;struct obj_data *restricted;
    ch=fixture(++id,false);GET_ALIGNMENT(ch)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(ch,&next,"native:death-knight-alignment")==DESTINY_STORE_COMMITTED);
    epic_destiny_alignment_refresh(ch);evil_max=GET_MAX_HIT(ch);current=GET_HIT(ch)=MAX(1,evil_max-120);
    vict=fixture(++id,false);
    epic_destiny_effect_add(ch,ch,1108,60,100);
    epic_destiny_effect_add(ch,vict,1104,18,0);
    ch->desc->pProtocol=ProtocolCreate();
    restricted=create_obj();restricted->item_number=0;
    SET_BIT_AR(GET_OBJ_EXTRA(restricted),ITEM_ANTI_NEUTRAL);
    GET_EQ(ch,WEAR_BODY)=restricted;restricted->worn_by=ch;restricted->worn_on=WEAR_BODY;
    assert(epic_destiny_temporary_remaining(ch)==100 && affected_by_spell(vict,AFFECT_EPIC_DESTINY));
    set_alignment(ch,TRUE_NEUTRAL);neutral_max=GET_MAX_HIT(ch);
    assert(!GET_EQ(ch,WEAR_BODY) && restricted->carried_by==ch);
    assert(evil_max==neutral_max+100 && GET_HIT(ch)==current && !epic_destiny_death_knight_identity(ch) &&
           !epic_destiny_temporary_remaining(ch) && !affected_by_spell(vict,AFFECT_EPIC_DESTINY));
    set_alignment(ch,LAWFUL_EVIL);
    assert(GET_MAX_HIT(ch)==evil_max && GET_HIT(ch)==current && epic_destiny_death_knight_identity(ch) &&
           !epic_destiny_temporary_remaining(ch));
    GET_HIT(ch)=evil_max;GET_ALIGNMENT(ch)=0;epic_destiny_alignment_refresh(ch);
    assert(GET_MAX_HIT(ch)==neutral_max && GET_HIT(ch)==neutral_max);
    GET_ALIGNMENT(ch)=-1000;epic_destiny_alignment_refresh(ch);
    ch->player_specials->destiny_sql_uncertain=true;epic_destiny_alignment_refresh(ch);
    assert(GET_MAX_HIT(ch)==neutral_max && GET_HIT(ch)==neutral_max && !epic_destiny_death_knight_identity(ch));
    ch->player_specials->destiny_sql_uncertain=false;epic_destiny_alignment_refresh(ch);
    assert(GET_MAX_HIT(ch)==evil_max && GET_HIT(ch)==neutral_max && epic_destiny_death_knight_identity(ch));
    epic_destiny_effect_add(ch,ch,1108,60,100);
    assert(affected_by_spell(ch,AFFECT_EPIC_DESTINY));
    ch->player_specials->destiny_sql_uncertain=true;epic_destiny_alignment_refresh(ch);
    set_alignment(ch,TRUE_NEUTRAL);
    assert(!affected_by_spell(ch,AFFECT_EPIC_DESTINY));
    ch->player_specials->destiny_sql_uncertain=false;set_alignment(ch,LAWFUL_EVIL);
    assert(!epic_destiny_temporary_remaining(ch) && GET_MAX_HIT(ch)==evil_max);
    puts("PASS: Death Knight alignment and storage eligibility transitions recalculate maximum HP without healing");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    int maximum;
    ch=fixture(++id,true);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(1);
    assert(epic_destiny_player_commit(vict,&next,"native:death-knight-negative-spell")==DESTINY_STORE_COMMITTED);
    maximum=GET_MAX_HIT(vict);GET_HIT(vict)=maximum-30;
    circle_srandom(seed);mag_damage(30,ch,vict,NULL,MOB_ABILITY_CORRUPTION,0,SAVING_FORT,CAST_INNATE);
    assert(GET_HIT(vict)>maximum-30 && GET_HIT(vict)<=maximum);
    GET_HIT(vict)=maximum+20;circle_srandom(seed);
    mag_damage(30,ch,vict,NULL,MOB_ABILITY_CORRUPTION,0,SAVING_FORT,CAST_INNATE);
    assert(GET_HIT(vict)==maximum+20);
    GET_HIT(vict)=0;GET_POS(vict)=POS_INCAP;circle_srandom(seed);
    mag_damage(30,ch,vict,NULL,MOB_ABILITY_CORRUPTION,0,SAVING_FORT,CAST_INNATE);
    assert(GET_HIT(vict)>0 && GET_POS(vict)>POS_INCAP);
    assert(IS_UNDEAD(vict) && is_immune_mind_affecting(ch,vict,FALSE) &&
           !can_poison(vict) && is_immune_to_crits(ch,vict));
    GET_HIT(vict)=maximum;circle_srandom(seed);
    mag_damage(30,ch,vict,NULL,SPELL_DISRUPT_UNDEAD,0,SAVING_FORT,CAST_INNATE);
    assert(GET_HIT(vict)<maximum);
    GET_ALIGNMENT(vict)=0;GET_HIT(vict)=maximum-30;circle_srandom(seed);
    assert(!IS_UNDEAD(vict) && !is_immune_mind_affecting(ch,vict,FALSE) &&
           can_poison(vict) && !is_immune_to_crits(ch,vict));
    mag_damage(30,ch,vict,NULL,MOB_ABILITY_CORRUPTION,0,SAVING_FORT,CAST_INNATE);
    assert(GET_HIT(vict)<maximum-30);
    GET_HIT(vict)=maximum;circle_srandom(seed);
    mag_damage(30,ch,vict,NULL,SPELL_DISRUPT_UNDEAD,0,SAVING_FORT,CAST_INNATE);
    assert(GET_HIT(vict)==maximum);
    puts("PASS: negative energy heals eligible Death Knights, preserves overheal and damages after oath loss");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct char_data *ally,*recipient;int scenario;
    for(scenario=0;scenario<2;++scenario) {
      ch=fixture(++id,false);ally=fixture(++id,false);recipient=fixture(++id,false);
      ch->desc->pProtocol=ProtocolCreate();GET_ALIGNMENT(ch)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;
      assert(epic_destiny_player_commit(ch,&next,"native:owned-cleanup")==DESTINY_STORE_COMMITTED);
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ally),&actor,DESTINY_CREATION,fixture_time,0,0,&next));
      next.xp=epic_destiny_threshold(7);next.choices[1].branch=1;
      assert(epic_destiny_player_commit(ally,&next,"native:incoming-ward")==DESTINY_STORE_COMMITTED);
      epic_destiny_effect_add(ally,ch,907,30,0);epic_destiny_effect_add(ch,recipient,1104,12,0);
      assert(epic_destiny_effect_active(ch,907) && epic_destiny_effect_active(recipient,1104));
      if(scenario==0) fixture_confirm_respec(ch,"respec champion");
      else { epic_destiny_alignment_refresh(ch);set_alignment(ch,TRUE_NEUTRAL); }
      assert(epic_destiny_effect_active(ch,907) && !affected_by_spell(recipient,AFFECT_EPIC_DESTINY));
      if(scenario==0) assert(EPIC_DESTINY(ch).destiny==DESTINY_CHAMPION);
      else assert(!epic_destiny_death_knight_identity(ch));
      printf("PASS: Death Knight %s preserves an ally's buff while removing owned effects\n",scenario==0?"respec":"oath loss");
    }
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct obj_data *restricted,*permitted;int base_psp;
    ch=fixture(++id,false);GET_ALIGNMENT(ch)=-460;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(ch,&next,"native:death-knight-lawful-gear")==DESTINY_STORE_COMMITTED);
    ch->desc->pProtocol=ProtocolCreate();epic_destiny_alignment_refresh(ch);base_psp=GET_MAX_PSP(ch);
    restricted=create_obj();restricted->item_number=0;
    SET_BIT_AR(GET_OBJ_EXTRA(restricted),ITEM_ANTI_CHAOTIC);
    restricted->affected[0].location=APPLY_PSP;restricted->affected[0].modifier=100;
    GET_EQ(ch,WEAR_BODY)=restricted;restricted->worn_by=ch;restricted->worn_on=WEAR_BODY;
    permitted=create_obj();permitted->item_number=0;
    GET_EQ(ch,WEAR_HEAD)=permitted;permitted->worn_by=ch;permitted->worn_on=WEAR_HEAD;
    affect_total(ch);assert(GET_MAX_PSP(ch)>base_psp);GET_PSP(ch)=GET_MAX_PSP(ch);
    set_alignment(ch,CHAOTIC_EVIL);
    assert(epic_destiny_death_knight_identity(ch) && !GET_EQ(ch,WEAR_BODY) &&
           restricted->carried_by==ch && GET_EQ(ch,WEAR_HEAD)==permitted &&
           GET_MAX_PSP(ch)==base_psp && GET_PSP(ch)==base_psp);
    puts("PASS: Death Knight alignment changes preserve eligible gear and clamp resources after removal");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    ch=fixture(++id,false);vict=fixture(++id,true);GET_ALIGNMENT(ch)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(ch,&next,"native:deathless")==DESTINY_STORE_COMMITTED);
    ch->player_specials->destiny_sql_uncertain=true;base=compute_mag_saves(ch,SAVING_WILL,0);
    ch->player_specials->destiny_sql_uncertain=false;boost=compute_mag_saves(ch,SAVING_WILL,0);
    assert(base==boost);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    GET_HIT(ch)=40;vict->epic_attack_depth=1;
    damage(vict,ch,400,TYPE_UNDEFINED,DAM_HOLY,ATTACK_TYPE_PRIMARY);
    assert(GET_HIT(ch)==1 && EPIC_DESTINY(ch).ready[10]==fixture_time+600 &&
           !EPIC_DESTINY(ch).ready[8] && epic_destiny_temporary_remaining(ch)==100 &&
           epic_destiny_bonus(ch,ED_DR,0)==10);
    puts("PASS: native Deathless Champion commits its cooldown and grants a separate ward");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    const int types[]={DAM_PUNCTURE,DAM_FORCE};int i;
    for(i=0;i<2;++i) {
      ch=fixture(++id,false);vict=fixture(++id,true);GET_ALIGNMENT(ch)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;
      assert(epic_destiny_player_commit(ch,&next,"native:deathless-direct-packet")==DESTINY_STORE_COMMITTED);
      FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
      GET_HIT(ch)=1;
      epic_destiny_hostile_packet(vict,ch,400,TYPE_UNDEFINED,types[i],FALSE);
      assert(GET_HIT(ch)==1 && EPIC_DESTINY(ch).ready[10]==fixture_time+600 && !vict->destiny_hostile_depth);
    }
    puts("PASS: audited arrow and force damage packets trigger Deathless Champion and unwind their context");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct char_perk_data *perk;int scenario;
    for(scenario=0;scenario<3;++scenario) {
      ch=fixture(++id,false);vict=fixture(++id,true);GET_ALIGNMENT(ch)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;
      assert(epic_destiny_player_commit(ch,&next,"native:deathless-competing-survival")==DESTINY_STORE_COMMITTED);
      if(scenario==0) SET_FEAT(ch,FEAT_LICH_REJUV,1);
      else {
        perk=calloc(1,sizeof(*perk));
        perk->perk_id=scenario==1?PERK_ARTIFICER_SOULBOUND_INFUSION:PERK_BLACKGUARD_UNDYING_VIGOR;
        perk->next=ch->player_specials->saved.perks;ch->player_specials->saved.perks=perk;
        if(scenario==1) { CLASS_LEVEL(ch,CLASS_ARTIFICER)=1;ch->player_specials->saved.num_inventions=1; }
      }
      SET_FEAT(ch,FEAT_FIGHT_TO_THE_DEATH,1);
      SET_FEAT(ch,FEAT_RELENTLESS_ENDURANCE,1);
      SET_FEAT(ch,FEAT_DIEHARD,1);
      FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
      GET_HIT(ch)=40;vict->epic_attack_depth=1;
      damage(vict,ch,400,TYPE_UNDEFINED,DAM_HOLY,ATTACK_TYPE_PRIMARY);
      if(scenario==0) assert(char_has_mud_event(ch,eLICH_REJUV) && !EPIC_DESTINY(ch).ready[10]);
      else assert(GET_HIT(ch)==1 && EPIC_DESTINY(ch).ready[10]==fixture_time+600 &&
                  !char_has_mud_event(ch,eUNDYING_VIGOR) &&
                  !ch->player_specials->saved.soulbound_infusion_cooldown &&
                  !GET_FIGHT_TO_THE_DEATH_COOLDOWN(ch));
    }
    puts("PASS: legacy rejuvenation precedes Deathless Champion, which precedes Soulbound, Undying Vigor and death-position survival feats");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct char_data *paladin;struct char_perk_data *perk;struct group_data *group;
    ch=fixture(++id,false);vict=fixture(++id,true);paladin=fixture(++id,false);GET_ALIGNMENT(ch)=-1000;
    ch->desc->pProtocol=ProtocolCreate();paladin->desc->pProtocol=ProtocolCreate();
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(ch,&next,"native:deathless-divine-sacrifice")==DESTINY_STORE_COMMITTED);
    perk=calloc(1,sizeof(*perk));perk->perk_id=PERK_PALADIN_DIVINE_SACRIFICE;paladin->player_specials->saved.perks=perk;
    if(!group_list) group_list=create_list();
    group=create_group(ch);join_group(paladin,group);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    GET_HIT(ch)=40;vict->epic_attack_depth=1;
    damage(vict,ch,400,TYPE_UNDEFINED,DAM_HOLY,ATTACK_TYPE_PRIMARY);
    assert(GET_HIT(ch)==40 && !EPIC_DESTINY(ch).ready[10] && char_has_mud_event(paladin,eDIVINE_SACRIFICE));
    leave_group(paladin);leave_group(ch);
    puts("PASS: Divine Sacrifice intercepts the hit before Deathless Champion");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct char_data *paladin;struct char_perk_data *perk;struct group_data *group;
    ch=fixture(++id,false);vict=fixture(++id,true);paladin=fixture(++id,false);GET_ALIGNMENT(ch)=-1000;
    ch->desc->pProtocol=ProtocolCreate();paladin->desc->pProtocol=ProtocolCreate();
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(ch,&next,"native:execution-divine-sacrifice")==DESTINY_STORE_COMMITTED);
    perk=calloc(1,sizeof(*perk));perk->perk_id=PERK_PALADIN_DIVINE_SACRIFICE;paladin->player_specials->saved.perks=perk;
    group=create_group(ch);join_group(paladin,group);GET_HIT(ch)=40;
    assert(combat_death_knight_survive_execution(vict,ch,DAM_HOLY));
    assert(GET_HIT(ch)==40 && !EPIC_DESTINY(ch).ready[10] && char_has_mud_event(paladin,eDIVINE_SACRIFICE));
    leave_group(paladin);leave_group(ch);
    puts("PASS: Divine Sacrifice precedes Deathless Champion on an execution");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct char_perk_data *perk;int scenario;
    for(scenario=0;scenario<6;++scenario) {
      ch=fixture(++id,true);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;
      if(scenario>=3) next.ready[10]=fixture_time+600;
      assert(epic_destiny_player_commit(vict,&next,"native:deathless-execution")==DESTINY_STORE_COMMITTED);
      if(scenario==0) SET_FEAT(vict,FEAT_DEFENSIVE_ROLL,1);
      if(scenario==1) SET_FEAT(vict,FEAT_LICH_REJUV,1);
      if(scenario==3 || scenario==4) {
        perk=calloc(1,sizeof(*perk));perk->perk_id=scenario==3?PERK_ARTIFICER_SOULBOUND_INFUSION:PERK_BLACKGUARD_UNDYING_VIGOR;
        perk->next=vict->player_specials->saved.perks;vict->player_specials->saved.perks=perk;
        if(scenario==3) { CLASS_LEVEL(vict,CLASS_ARTIFICER)=1;vict->player_specials->saved.num_inventions=1; }
      }
      if(scenario==5) SET_FEAT(vict,FEAT_FIGHT_TO_THE_DEATH,1);
      GET_HIT(vict)=40;circle_srandom(seed);
      assert(combat_death_knight_survive_execution(ch,vict,DAM_BLUDGEON));
      assert(GET_HIT(vict)>0 && GET_POS(vict)>POS_DEAD && !ch->destiny_hostile_depth);
      if(scenario==0) assert(char_has_mud_event(vict,eD_ROLL) && !EPIC_DESTINY(vict).ready[10]);
      if(scenario==1) assert(char_has_mud_event(vict,eLICH_REJUV) && !EPIC_DESTINY(vict).ready[10]);
      if(scenario==2) assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600);
      if(scenario==3) assert(vict->player_specials->saved.soulbound_infusion_cooldown>fixture_time);
      if(scenario==4) assert(char_has_mud_event(vict,eUNDYING_VIGOR));
      if(scenario==5) assert(GET_FIGHT_TO_THE_DEATH_COOLDOWN(vict)>0);
    }
    ch=fixture(++id,true);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;next.ready[10]=fixture_time+600;
    assert(epic_destiny_player_commit(vict,&next,"native:execution-no-survival")==DESTINY_STORE_COMMITTED);
    GET_HIT(vict)=40;GET_POS(vict)=POS_FIGHTING;
    assert(!combat_death_knight_survive_execution(ch,vict,DAM_BLUDGEON));
    assert(GET_HIT(vict)==40 && GET_POS(vict)==POS_FIGHTING);
    legendary_script_depth++;
    assert(!combat_death_knight_survive_execution(ch,vict,DAM_BLUDGEON));
    legendary_script_depth--;
    ch=fixture(++id,true);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:execution-storage-failure")==DESTINY_STORE_COMMITTED);
    GET_HIT(vict)=40;storage_up=false;
    assert(!combat_death_knight_survive_execution(ch,vict,DAM_BLUDGEON));
    assert(GET_HIT(vict)==40 && !EPIC_DESTINY(vict).ready[10]);storage_up=true;
    puts("PASS: execution survival checks preserve native priority and fallbacks on Death Knights");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct affected_type af;struct obj_data *arrow;int scenario,skill;
    for(scenario=0;scenario<3;++scenario) {
      ch=fixture(++id,false);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;
      assert(epic_destiny_player_commit(vict,&next,"native:deathless-execution-attack")==DESTINY_STORE_COMMITTED);
      skill=scenario==0?SKILL_QUIVERING_PALM:scenario==1?ABILITY_AFFECT_TRUE_JUDGEMENT:SKILL_DEATH_ARROW;
      new_affect(&af);af.spell=skill;af.duration=5;affect_to_char(ch,&af);
      GET_JUDGEMENT_TARGET(ch)=vict;GET_SAVE(vict,SAVING_FORT)=-1000;
      GET_HIT(vict)=40;ch->epic_attack_depth=1;
      FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
      arrow=create_obj();arrow->item_number=0;set_ammo_object(arrow,AMMO_TYPE_ARROW);
      circle_srandom(seed);
      handle_successful_attack(ch,vict,NULL,20,TYPE_UNDEFINED,TYPE_UNDEFINED,15,0,
                               scenario==2?ATTACK_TYPE_RANGED:ATTACK_TYPE_PRIMARY,DAM_BLUDGEON,
                               scenario==2?arrow:NULL,NULL,NULL);
      assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 &&
             !affected_by_spell(ch,skill) && ch->epic_attack_dodged);
    }
    puts("PASS: Quivering Palm, True Judgment and Death Arrow execution attacks stop after Deathless Champion");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct char_perk_data *perk;char argument[MAX_INPUT_LENGTH];
    ch=fixture(++id,false);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
    char_from_room(ch);char_to_room(ch,13);char_from_room(vict);char_to_room(vict,13);
    free(vict->player.name);vict->player.name=strdup("Knighttarget");
    world[13].light=1;CONFIG_USE_INTRO_SYSTEM=0;CONFIG_PK_ALLOWED=1;SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:turn-undead-execution")==DESTINY_STORE_COMMITTED);
    perk=calloc(1,sizeof(*perk));perk->perk_id=PERK_CLERIC_DESTROY_UNDEAD;ch->player_specials->saved.perks=perk;
    SET_FEAT(ch,FEAT_TURN_UNDEAD,1);CLASS_LEVEL(ch,CLASS_CLERIC)=40;
    GET_HIT(vict)=40;strcpy(argument,"Knighttarget");do_turnundead(ch,argument,0,0);
    assert(GET_HIT(vict)==40 && !EPIC_DESTINY(vict).ready[10]);
    SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);circle_srandom(seed);strcpy(argument,"Knighttarget");
    do_turnundead(ch,argument,0,0);
    assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600);
    char_from_room(ch);char_to_room(ch,0);char_from_room(vict);char_to_room(vict,0);
    puts("PASS: turn-undead checks PvP consent and its destruction is intercepted by Deathless Champion");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct char_perk_data *perk;struct obj_data *bow,*pouch,*ammo;struct char_data *protected;char argument[MAX_INPUT_LENGTH];
    ch=fixture(++id,false);vict=fixture(++id,false);world[13].light=1;
    char_from_room(ch);char_to_room(ch,13);char_from_room(vict);char_to_room(vict,13);
    GET_ALIGNMENT(vict)=-1000;CONFIG_PK_ALLOWED=1;
    SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:arrowstorm-command")==DESTINY_STORE_COMMITTED);
    perk=calloc(1,sizeof(*perk));perk->perk_id=PERK_RANGER_ARROW_STORM;ch->player_specials->saved.perks=perk;
    bow=create_obj();bow->item_number=0;GET_OBJ_TYPE(bow)=ITEM_WEAPON;GET_OBJ_VAL(bow,0)=WEAPON_TYPE_SHORT_BOW;
    GET_EQ(ch,WEAR_WIELD_2H)=bow;bow->worn_by=ch;bow->worn_on=WEAR_WIELD_2H;
    pouch=create_obj();pouch->item_number=0;GET_OBJ_TYPE(pouch)=ITEM_AMMO_POUCH;
    GET_EQ(ch,WEAR_AMMO_POUCH)=pouch;pouch->worn_by=ch;pouch->worn_on=WEAR_AMMO_POUCH;
    ammo=create_obj();ammo->item_number=0;set_ammo_object(ammo,AMMO_TYPE_ARROW);obj_to_obj(ammo,pouch);
    assert(can_fire_ammo(ch,TRUE));
    protected=fixture(++id,false);char_from_room(protected);char_to_room(protected,13);GET_HIT(protected)=100;
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;GET_HIT(vict)=1;
    argument[0]='\0';do_arrowstorm(ch,argument,0,0);
    assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 && char_has_mud_event(ch,eARROW_STORM));
    assert(GET_HIT(protected)==100);
    char_from_room(protected);char_to_room(protected,0);
    char_from_room(ch);char_to_room(ch,0);char_from_room(vict);char_to_room(vict,0);
    puts("PASS: full Arrow Storm command triggers Deathless Champion and consumes its cooldown");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct char_perk_data *perk;char argument[MAX_INPUT_LENGTH];
    ch=fixture(++id,false);vict=fixture(++id,false);
    char_from_room(ch);char_to_room(ch,13);char_from_room(vict);char_to_room(vict,13);
    free(vict->player.name);vict->player.name=strdup("Knighttarget");
    GET_ALIGNMENT(vict)=-1000;CONFIG_PK_ALLOWED=1;
    SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:judgment-command")==DESTINY_STORE_COMMITTED);
    perk=calloc(1,sizeof(*perk));perk->perk_id=PERK_INQUISITOR_INEXORABLE_JUDGMENT;ch->player_specials->saved.perks=perk;
    GET_LEVEL(ch)=LVL_IMMORT;CLASS_LEVEL(ch,CLASS_INQUISITOR)=30;GET_SAVE(vict,SAVING_WILL)=-1000;
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;GET_HIT(vict)=1;
    REMOVE_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    strcpy(argument,"Knighttarget");do_inexorable_judgment(ch,argument,0,0);
    assert(GET_HIT(vict)==1 && !EPIC_DESTINY(vict).ready[10] && !char_has_mud_event(ch,eINEXORABLE_JUDGMENT_USED));
    SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    strcpy(argument,"Knighttarget");circle_srandom(seed);do_inexorable_judgment(ch,argument,0,0);
    assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 && char_has_mud_event(ch,eINEXORABLE_JUDGMENT_USED));
    char_from_room(ch);char_to_room(ch,0);char_from_room(vict);char_to_room(vict,0);
    puts("PASS: full Inexorable Judgment command triggers Deathless Champion and consumes its daily use");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    struct char_perk_data *perk;struct char_data *golem;char argument[MAX_INPUT_LENGTH];
    ch=fixture(++id,false);vict=fixture(++id,false);golem=fixture(++id,true);
    char_from_room(ch);char_to_room(ch,13);char_from_room(vict);char_to_room(vict,13);char_from_room(golem);char_to_room(golem,13);
    free(vict->player.name);vict->player.name=strdup("Knighttarget");
    GET_ALIGNMENT(vict)=-1000;CONFIG_PK_ALLOWED=1;CONFIG_CRAFTING_SYSTEM=CRAFTING_SYSTEM_MOTES;
    SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:golem-command")==DESTINY_STORE_COMMITTED);
    perk=calloc(1,sizeof(*perk));perk->perk_id=PERK_ARTIFICER_ARCANA_SIEGE_FRAME;ch->player_specials->saved.perks=perk;
    GET_LEVEL(ch)=LVL_IMMORT;CLASS_LEVEL(ch,CLASS_ARTIFICER)=30;SET_BIT_AR(MOB_FLAGS(golem),MOB_GOLEM);SET_BIT_AR(AFF_FLAGS(golem),AFF_CHARM);
    add_follower(golem,ch);GET_LEVEL(golem)=30;GET_HITROLL(golem)=120;
    FIGHTING(golem)=vict;FIGHTING(vict)=golem;GET_POS(golem)=GET_POS(vict)=POS_FIGHTING;GET_HIT(vict)=1;
    REMOVE_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    strcpy(argument,"golem slam Knighttarget north");do_newcraft(ch,argument,0,SCMD_NEWCRAFT_CREATE);
    assert(GET_HIT(vict)==1 && !EPIC_DESTINY(vict).ready[10] && !ch->player_specials->saved.siege_frame_slam_cooldown);
    SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    strcpy(argument,"golem slam Knighttarget north");circle_srandom(seed);do_newcraft(ch,argument,0,SCMD_NEWCRAFT_CREATE);
    assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 && ch->player_specials->saved.siege_frame_slam_cooldown>fixture_time);
    char_from_room(ch);char_to_room(ch,0);char_from_room(vict);char_to_room(vict,0);char_from_room(golem);char_to_room(golem,0);
    puts("PASS: full craft golem slam command triggers Deathless Champion and consumes its cooldown");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    ch=fixture(++id,true);vict=fixture(++id,false);
    char_from_room(ch);char_to_room(ch,13);char_from_room(vict);char_to_room(vict,13);
    GET_ALIGNMENT(vict)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:deathless-special-proc")==DESTINY_STORE_COMMITTED);
    GET_HIT(vict)=1;circle_srandom(seed);yan_maelstrom(ch);
    assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 && !ch->destiny_hostile_depth);
    char_from_room(ch);char_to_room(ch,0);char_from_room(vict);char_to_room(vict,0);
    puts("PASS: native monster special attack triggers Deathless Champion without an attack-depth context");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};int attempts;
    ch=fixture(++id,true);vict=fixture(++id,false);
    char_from_room(ch);char_to_room(ch,13);char_from_room(vict);char_to_room(vict,13);
    GET_ALIGNMENT(vict)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:deathless-lichdrain")==DESTINY_STORE_COMMITTED);
    GET_HIT(vict)=40;FIGHTING(ch)=vict;circle_srandom(seed);
    for(attempts=0;attempts<100 && !perform_lichdrain(ch);++attempts) {}
    assert(attempts<100 && GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600);
    char_from_room(ch);char_to_room(ch,0);char_from_room(vict);char_to_room(vict,0);
    puts("PASS: legacy direct-HP lich drain triggers Deathless Champion");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    ch=fixture(++id,false);vict=fixture(++id,true);GET_ALIGNMENT(ch)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(ch,&next,"native:deathless-ordering")==DESTINY_STORE_COMMITTED);
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    GET_HIT(ch)=40;vict->epic_attack_depth=1;SET_FEAT(ch,FEAT_DEFENSIVE_ROLL,1);
    damage(vict,ch,400,TYPE_UNDEFINED,DAM_BLUDGEON,ATTACK_TYPE_PRIMARY);
    assert(GET_HIT(ch)==40 && char_has_mud_event(ch,eD_ROLL) &&
           !EPIC_DESTINY(ch).ready[10] && !epic_destiny_temporary_remaining(ch));
    SET_FEAT(ch,FEAT_DEFENSIVE_ROLL,0);
    assert(!epic_destiny_death_knight_survive(ch,ch,400,0,true,TYPE_UNDEFINED));
    assert(!epic_destiny_death_knight_survive(vict,ch,39,0,false,TYPE_UNDEFINED));
    legendary_script_depth++;
    assert(!epic_destiny_death_knight_survive(vict,ch,400,0,false,TYPE_UNDEFINED));
    legendary_script_depth--;
    storage_up=false;
    assert(!epic_destiny_death_knight_survive(vict,ch,400,0,false,TYPE_UNDEFINED));
    storage_up=true;
    assert(GET_HIT(ch)==40 && !EPIC_DESTINY(ch).ready[10] && !epic_destiny_temporary_remaining(ch));
    puts("PASS: Defensive Roll precedes Deathless Champion; self, nonlethal, scripted and uncommitted hits do not activate it");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    int i,skills[]={SKILL_BODYSLAM,SKILL_SHIELD_PUNCH,SKILL_SHIELD_CHARGE,SKILL_SHIELD_SLAM,
      SKILL_HEADBUTT,SKILL_SAP,SKILL_DIRT_KICK,SKILL_SPRINGLEAP,SKILL_GORE,SKILL_BITE,
      SKILL_KICK,SKILL_SLAM,SKILL_DRAGON_BITE,SKILL_EARTHSHAKER,SKILL_SWARMING_ICE_RABBIT,
      SKILL_FLAMES_OF_PHOENIX,SKILL_BREATH_OF_WINTER,SKILL_WAVE_OF_ROLLING_EARTH,SKILL_FLOWING_RIVER,SKILL_SWEEPING_CINDER_STRIKE,
      SKILL_RUSH_OF_GALE_SPIRITS,SKILL_CLENCH_OF_NORTH_WIND,SKILL_BOMB_TOSS,SKILL_FIST_OF_FOUR_THUNDERS,
      RACIAL_LICH_TOUCH,ABILITY_BLOOD_DRAIN,BLACKGUARD_TOUCH_OF_CORRUPTION,
      ABILITY_MIRAGE_FLARE,PSIONIC_ENERGY_RAY,
      AFFECT_THUNDERBOLT,AFFECT_ELEMENTAL_RAY,AFFECT_ELEMENTAL_BLAST,AFFECT_HEAVENLY_FIRE,AFFECT_ABYSSAL_CLAWS};
    for(i=0;i<(int)(sizeof(skills)/sizeof(skills[0]));++i) {
      ch=fixture(++id,false);vict=fixture(++id,true);GET_ALIGNMENT(ch)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;
      assert(epic_destiny_player_commit(ch,&next,"native:deathless-direct-skill")==DESTINY_STORE_COMMITTED);
      FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;GET_HIT(ch)=40;
      assert(!vict->epic_attack_depth && !vict->epic_spell_depth);
      damage(vict,ch,400,skills[i],DAM_BLUDGEON,FALSE);
      assert(GET_HIT(ch)==1 && EPIC_DESTINY(ch).ready[10]==fixture_time+600 && epic_destiny_temporary_remaining(ch)==100);
    }
    puts("PASS: Deathless Champion reacts to audited direct hostile combat skills");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor defender={false,true,30};
    ch=fixture(++id,false);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&defender,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:deathless-earth-wave")==DESTINY_STORE_COMMITTED);
    CLASS_LEVEL(ch,CLASS_MONK)=30;CONFIG_PK_ALLOWED=1;FIGHTING(ch)=vict;FIGHTING(vict)=ch;
    GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;GET_HIT(vict)=1;
    circle_srandom(seed);waveofrollingearth_callback(ch,vict,NULL);
    assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 &&
           epic_destiny_temporary_remaining(vict)==100);
    puts("PASS: Deathless Champion survives a monk's rolling earth attack");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor defender={false,true,30};
    ch=fixture(++id,false);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&defender,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:deathless-abyssal-claws")==DESTINY_STORE_COMMITTED);
    CLASS_LEVEL(ch,CLASS_SORCERER)=30;SET_FEAT(ch,FEAT_SORCERER_BLOODLINE_ABYSSAL,1);
    SET_FEAT(ch,FEAT_ABYSSAL_CLAWS,1);GET_REAL_STR(ch)=50;ch->aff_abils=ch->real_abils;
    SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    CONFIG_PK_ALLOWED=1;FIGHTING(ch)=vict;FIGHTING(vict)=ch;
    GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;GET_HIT(vict)=1;
    circle_srandom(seed);do_bloodline(ch,"abyssal-claws",0,0);
    assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 &&
           epic_destiny_temporary_remaining(vict)>0);
    puts("PASS: Deathless Champion survives an abyssal bloodline claw attack");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor defender={false,true,30};
    struct affected_type aura;struct mud_event_data event={0};
    ch=fixture(++id,false);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&defender,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:deathless-radiant-aura")==DESTINY_STORE_COMMITTED);
    new_affect(&aura);aura.spell=SKILL_RADIANT_AURA;aura.duration=10;affect_to_char(ch,&aura);
    world[11].number=900011;world[11].sector_type=SECT_INSIDE;
    char_from_room(ch);char_to_room(ch,11);char_from_room(vict);char_to_room(vict,11);
    event.pStruct=ch;GET_HIT(vict)=1;SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    event_radiant_aura(&event);
    assert(GET_HIT(vict)==1 && !EPIC_DESTINY(vict).ready[10]);
    SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);circle_srandom(seed);event_radiant_aura(&event);
    assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 &&
           epic_destiny_temporary_remaining(vict)==100 && !ch->destiny_hostile_depth);
    puts("PASS: radiant aura respects PvP consent and triggers Deathless Champion");
  }
  {
    int i,domains[]={DOMAIN_FIRE,DOMAIN_WATER,DOMAIN_AIR,DOMAIN_EARTH};
    int feats[]={FEAT_FIRE_BOLT,FEAT_ICICLE,FEAT_LIGHTNING_ARC,FEAT_ACID_DART};
    void (*commands[])(struct char_data *,const char *,int,int)={do_firebolt,do_icicle,do_lightningarc,do_aciddart};
    struct epic_destiny_state next;struct epic_destiny_actor defender={false,true,30};
    for(i=0;i<4;++i) {
      ch=fixture(++id,false);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&defender,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;
      assert(epic_destiny_player_commit(vict,&next,"native:deathless-domain")==DESTINY_STORE_COMMITTED);
      CLASS_LEVEL(ch,CLASS_CLERIC)=30;GET_1ST_DOMAIN(ch)=domains[i];SET_FEAT(ch,feats[i],1);
      CONFIG_PK_ALLOWED=1;FIGHTING(ch)=vict;FIGHTING(vict)=ch;
      GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;GET_HIT(vict)=1;
      commands[i](ch,"",0,0);
      assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 &&
             epic_destiny_temporary_remaining(vict)==100 && !ch->destiny_hostile_depth);
    }
    puts("PASS: Deathless Champion survives all four direct domain attacks");
  }
  {
    int i;struct epic_destiny_state next;struct epic_destiny_actor defender={false,true,30};
    void (*commands[])(struct char_data *,const char *,int,int)={do_dragonborn_breath_weapon,do_sorcerer_breath_weapon,do_breathe};
    for(i=0;i<3;++i) {
      ch=fixture(++id,i==2);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&defender,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;
      assert(epic_destiny_player_commit(vict,&next,"native:deathless-breath")==DESTINY_STORE_COMMITTED);
      if(i==0) { SET_FEAT(ch,FEAT_DRAGONBORN_BREATH,1);GET_DRAGONBORN_ANCESTRY(ch)=DRACONIC_HERITAGE_RED; }
      if(i==1) { SET_FEAT(ch,FEAT_DRACONIC_HERITAGE_BREATHWEAPON,1);CLASS_LEVEL(ch,CLASS_SORCERER)=30;GET_BLOODLINE_SUBTYPE(ch)=DRACONIC_HERITAGE_RED; }
      if(i==2) GET_REAL_RACE(ch)=RACE_TYPE_DRAGON;
      world[7+i].number=900007+i;world[7+i].sector_type=SECT_INSIDE;
      char_from_room(ch);char_to_room(ch,7+i);char_from_room(vict);char_to_room(vict,7+i);
      CONFIG_PK_ALLOWED=1;FIGHTING(ch)=vict;FIGHTING(vict)=ch;
      GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;GET_HIT(vict)=1;
      circle_srandom(seed);commands[i](ch,"",0,0);
      assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 &&
             epic_destiny_temporary_remaining(vict)==100 && !ch->destiny_hostile_depth);
    }
    puts("PASS: Deathless Champion survives dragonborn, draconic bloodline and dragon breath");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor defender={false,true,30};
    struct affected_type mutagen;int attempt;
    ch=fixture(++id,false);vict=fixture(++id,false);GET_ALIGNMENT(vict)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&defender,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:deathless-chimeric")==DESTINY_STORE_COMMITTED);
    add_char_perk(ch,PERK_ALCHEMIST_CHIMERIC_TRANSMUTATION,CLASS_ALCHEMIST);
    new_affect(&mutagen);mutagen.spell=SKILL_MUTAGEN;mutagen.duration=10;affect_to_char(ch,&mutagen);
    world[10].number=900010;world[10].sector_type=SECT_INSIDE;
    char_from_room(ch);char_to_room(ch,10);char_from_room(vict);char_to_room(vict,10);
    CONFIG_PK_ALLOWED=1;FIGHTING(ch)=vict;FIGHTING(vict)=ch;
    GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;GET_HIT(vict)=1;
    for(attempt=0;attempt<200 && !EPIC_DESTINY(vict).ready[10];++attempt) {
      ch->player_specials->saved.chimeric_breath_used=FALSE;
      event_cancel_specific(ch,eSWIFTACTION);
      circle_srandom(seed+attempt);do_chimericbreath(ch,"",0,0);
    }
    assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 &&
           epic_destiny_temporary_remaining(vict)==100 && !ch->destiny_hostile_depth);
    epic_destiny_hostile_packet(ch,vict,60,SPELL_FIRE_BREATHE,DAM_FIRE,FALSE);
    assert(GET_HIT(vict)==1 && epic_destiny_temporary_remaining(vict)>0 &&
           epic_destiny_temporary_remaining(vict)<100);
    puts("PASS: Deathless Champion survives chimeric breath and its ward absorbs another hostile packet");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    ch=fixture(++id,false);vict=fixture(++id,false);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(9);next.choices[1].branch=2;next.choices[1].detail=1;
    assert(epic_destiny_player_commit(ch,&next,"native:primal-area-pvp")==DESTINY_STORE_COMMITTED);
    world[12].number=900012;world[12].sector_type=SECT_INSIDE;
    char_from_room(ch);char_to_room(ch,12);char_from_room(vict);char_to_room(vict,12);
    CONFIG_PK_ALLOWED=1;epic_destiny_use(ch,"3");
    assert(GET_HIT(vict)==10000 && !EPIC_DESTINY(ch).ready[3]);
    SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    circle_srandom(seed);epic_destiny_use(ch,"3");
    assert(GET_HIT(vict)<10000 && EPIC_DESTINY(ch).ready[3]==fixture_time+30);
    puts("PASS: hostile destiny area powers require PvP consent before committing cooldown");
  }
  {
    struct char_data *other;struct epic_destiny_state next;
    struct epic_destiny_actor attacker={false,false,30},defender={false,true,30};
    ch=fixture(++id,false);vict=fixture(++id,false);other=fixture(++id,true);GET_ALIGNMENT(vict)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&attacker,DESTINY_PRIMAL,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(9);next.choices[1].branch=2;next.choices[1].detail=1;
    assert(epic_destiny_player_commit(ch,&next,"native:destiny-hostile-source")==DESTINY_STORE_COMMITTED);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(vict),&defender,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(vict,&next,"native:destiny-hostile-defender")==DESTINY_STORE_COMMITTED);
    char_from_room(ch);char_to_room(ch,6);char_from_room(vict);char_to_room(vict,6);char_from_room(other);char_to_room(other,6);
    CONFIG_PK_ALLOWED=1;SET_BIT_AR(PRF_FLAGS(ch),PRF_PVP);SET_BIT_AR(PRF_FLAGS(vict),PRF_PVP);
    FIGHTING(ch)=other;FIGHTING(vict)=other;FIGHTING(other)=ch;
    GET_POS(ch)=GET_POS(vict)=GET_POS(other)=POS_FIGHTING;GET_HIT(vict)=1;
    epic_destiny_use(ch,"3");
    assert(GET_HIT(vict)==1 && EPIC_DESTINY(vict).ready[10]==fixture_time+600 &&
           epic_destiny_temporary_remaining(vict)==100 && !ch->destiny_hostile_depth);
    puts("PASS: Deathless Champion survives hostile destiny area damage while both combatants fight other targets");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,true,30};
    ch=fixture(++id,false);vict=fixture(++id,false);GET_ALIGNMENT(ch)=-1000;
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_DEATH_KNIGHT,fixture_time,0,0,&next));
    next.xp=EPIC_DESTINY_MAX_XP;
    assert(epic_destiny_player_commit(ch,&next,"native:death-knight-order")==DESTINY_STORE_COMMITTED);
    enroll(vict,10,1);CONFIG_PK_ALLOWED=1;
    FIGHTING(ch)=vict;FIGHTING(vict)=ch;GET_POS(ch)=GET_POS(vict)=POS_FIGHTING;
    GET_HIT(vict)=1;GET_MAX_HIT(vict)=8;circle_srandom(seed);
    hit(ch,vict,TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);
    assert(GET_HIT(vict)==2 && EPIC_DESTINY(vict).ready[10]==fixture_time+900);
    puts("PASS: one physical hit cannot trigger survival and then apply a Death Knight packet");
  }
  {
    const int races[]={0,RACE_BROWN_BEAR,RACE_RAT,RACE_TIGER,RACE_WOLF};
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int b;
    for(b=1;b<=4;++b) {
      ch=fixture(++id,false);
      assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_LYCANTHROPE,fixture_time,0,0,&next));
      next.xp=EPIC_DESTINY_MAX_XP;next.choices[1].branch=b;
      assert(epic_destiny_player_commit(ch,&next,"native:lycan-form")==DESTINY_STORE_COMMITTED);
      epic_destiny_use(ch,"1 hybrid");assert(ch->destiny_hybrid && !IS_WILDSHAPED(ch));
      event_cancel_specific(ch,eSTANDARDACTION);
      epic_destiny_use(ch,"1 animal");assert(!ch->destiny_hybrid && ch->destiny_form && GET_DISGUISE_RACE(ch)==races[b]);
      event_cancel_specific(ch,eSTANDARDACTION);
      epic_destiny_use(ch,"1 humanoid");assert(!ch->destiny_form && !ch->destiny_hybrid && !GET_DISGUISE_RACE(ch));
    }
    puts("PASS: four lycanthrope animal and hybrid form transitions");
  }
  {
    struct epic_destiny_state next;struct epic_destiny_actor actor={false,false,30};
    int oldmax;
    ch=fixture(++id,false);
    assert(epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,DESTINY_LYCANTHROPE,fixture_time,0,0,&next));
    next.xp=epic_destiny_threshold(2);
    assert(epic_destiny_player_commit(ch,&next,"native:lycan-vitality")==DESTINY_STORE_COMMITTED);
    affect_total(ch);oldmax=GET_MAX_HIT(ch);GET_HIT(ch)=oldmax/2;
    base=GET_HIT(ch);
    epic_destiny_interface(ch,"choice 1 1 confirm");
    assert(EPIC_DESTINY(ch).choices[1].branch==1);
    assert(GET_MAX_HIT(ch)==oldmax && GET_HIT(ch)==base);
    epic_destiny_use(ch,"1 hybrid");event_cancel_specific(ch,eSTANDARDACTION);
    epic_destiny_use(ch,"2");
    assert(GET_MAX_HIT(ch)==oldmax+oldmax/2 && GET_HIT(ch)==base+base/2);
    assert(EPIC_DESTINY(ch).ready[2]==fixture_time+300);
    affect_total(ch);assert(GET_HIT(ch)==base+base/2 && GET_MAX_HIT(ch)==oldmax+oldmax/2);
    GET_HIT(ch)=GET_MAX_HIT(ch);fixture_time+=120;epic_destiny_effects_pulse();
    assert(GET_MAX_HIT(ch)==oldmax && GET_HIT(ch)==oldmax && !epic_destiny_effect_active(ch,1202));
    assert(EPIC_DESTINY(ch).ready[2]==fixture_time+180);
    event_cancel_specific(ch,eSTANDARDACTION);epic_destiny_use(ch,"1 humanoid");
    assert(GET_MAX_HIT(ch)==oldmax && !epic_destiny_bonus(ch,ED_ATTACK,0));
    puts("PASS: lycanthrope vitality activates once, expires and preserves cooldown");
  }
  mysql_close(connection.conn);return 0;
}
