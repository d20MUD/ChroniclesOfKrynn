/* Real destiny rule, player, SQL, activation and effect modules. Outer native
 * services use deterministic fixtures; typed stacking uses extracted native code. */
#define main previous_destiny_runtime_main
#define epic_destiny_effects_cancel previous_cancel_stub
#define epic_destiny_effects_cancel_owned previous_cancel_owned_stub
#define epic_destiny_companion_refresh previous_companion_refresh_stub
#include "epic_destiny_player.c"
#undef main
#undef epic_destiny_effects_cancel
#undef epic_destiny_effects_cancel_owned
#undef epic_destiny_companion_refresh
#include "epic_destiny_effects.h"
#include "epic_destiny_commands.h"
#include "interpreter.h"
#include "dg_event.h"
#include "actions.h"
#include "domains_schools.h"
#include "legendary_effects.h"
#include "legendary_techniques.h"
int legendary_script_depth;
#include "shop.h"
#include "missions.h"
static int queued_attacks, champion_strikes, champion_strike_bonus;
int pending_attacks(struct char_data *ch) { (void)ch;return queued_attacks; }
struct char_data *find_char(long id)
{ struct char_data *at;for(at=character_list;at;at=at->next) if(GET_ID(at)==id) return at;return NULL; }
int hit(struct char_data *ch,struct char_data *vict,int type,int dam_type,int penalty,int attack_type)
{
  (void)type;(void)dam_type;(void)penalty;(void)attack_type;
  ++champion_strikes;champion_strike_bonus=ch->destiny_champion_strike;
  epic_destiny_champion_debuff(ch,vict);return 1;
}
/* Slot acquisition stays staged in this fixture; native slot tables are
 * exercised by the real-server acceptance test. */
int get_class_highest_circle(struct char_data *ch,int class) { (void)ch;(void)class;return 0; }
int compute_slots_by_circle(struct char_data *ch,int class,int circle) { (void)ch;(void)class;(void)circle;return 0; }
bool is_min_level_for_spell(struct char_data *ch,int class,int spell) { return CLASS_LEVEL(ch,class)>=spell_info[spell].min_level[class]; }
int invalid_align(struct char_data *ch,struct obj_data *obj)
{ return (OBJ_FLAGGED(obj,ITEM_ANTI_EVIL) && IS_EVIL(ch)) ||
    (OBJ_FLAGGED(obj,ITEM_ANTI_GOOD) && IS_GOOD(ch)) ||
    (OBJ_FLAGGED(obj,ITEM_ANTI_NEUTRAL) && IS_NEUTRAL(ch)) ||
    (OBJ_FLAGGED(obj,ITEM_ANTI_LAWFUL) && IS_LAWFUL(ch)) ||
    (OBJ_FLAGGED(obj,ITEM_ANTI_CHAOTIC) && IS_CHAOTIC(ch)); }
bool has_blindsight(struct char_data *ch) { (void)ch;return false; }
bool can_blind(struct char_data *ch) { (void)ch;return true; }
bool room_is_dark(room_rnum room) { (void)room;return false; }
bool char_has_ultra(struct char_data *ch) { (void)ch;return false; }
bool char_has_infra(struct char_data *ch) { (void)ch;return false; }
bool is_outdoors(struct char_data *ch) { (void)ch;return false; }
bool can_monster_precise_sense(struct char_data *ch,struct char_data *target) { (void)ch;(void)target;return false; }
bool can_blindsight_creature(struct char_data *ch,struct char_data *target) { (void)ch;(void)target;return false; }
const char *act(const char *str,int hide,struct char_data *ch,struct obj_data *obj,void *vict,int type) { (void)hide;(void)ch;(void)obj;(void)vict;(void)type;return str; }
bool has_true_sight(struct char_data *ch) { (void)ch;return false; }
bool can_see_hidden(struct char_data *ch,struct char_data *target) { (void)ch;(void)target;return true; }
struct config_data config_info;
static int fixture_spell_resistance;
static struct char_data *fixture_resistant_target;
int d20(struct char_data *ch) { (void)ch;return 10; }
int compute_spell_res(struct char_data *ch,struct char_data *vict,int modifier)
{ (void)ch;(void)modifier;return !fixture_resistant_target || fixture_resistant_target==vict ? fixture_spell_resistance:0; }
static bool fixture_knockdown_ward,fixture_immovable,fixture_incorporeal;
bool epic_ward_surge_active(struct char_data *ch) { (void)ch;return fixture_knockdown_ward; }
bool has_perk(struct char_data *ch,int perk) { (void)ch;(void)perk;return fixture_immovable; }
bool is_incorporeal(struct char_data *ch) { (void)ch;return fixture_incorporeal; }
static bool reachable=true,shop_allowed=true;
bool formation_melee_skill_allowed(struct char_data *ch,struct char_data *victim,bool armed) { (void)ch;(void)victim;(void)armed;return reachable; }
int ok_damage_shopkeeper(struct char_data *ch,struct char_data *victim) { (void)ch;(void)victim;return shop_allowed; }
bool is_mission_mob(struct char_data *ch,struct char_data *victim) { (void)ch;(void)victim;return true; }
static int action_uses;
static bool action_ready=true;
static bool pet_save_ok=true;
bool save_char_pets_checked(struct char_data *ch) { (void)ch;return pet_save_ok; }
struct spell_info_type spell_info[TOP_SPELL_DEFINE+1];
bool is_fear_spell(int spell) { return spell==SPELL_FEAR; }
bool is_poison_spell(int spell) { return spell==SPELL_POISON; }
int epic_mind_save_bonus(struct char_data *ch,int save,int spell) { (void)ch;(void)save;(void)spell;return 0; }
struct char_data *get_animal_companion_mob(struct char_data *ch) { (void)ch;return NULL; }
bool is_dragon_rider_mount(struct char_data *ch) { (void)ch;return false; }
#include DESTINY_TYPED_INCLUDE
void affect_to_char(struct char_data *ch,struct affected_type *af)
{
  struct affected_type *copy=malloc(sizeof(*copy));assert(copy);*copy=*af;
  int i;
  copy->next=ch->affected;ch->affected=copy;
  for(i=0;i<AF_ARRAY_MAX;++i) AFF_FLAGS(ch)[i]|=af->bitvector[i];
  if(af->location==APPLY_CON) ch->aff_abils.con+=af->modifier;
}
void affect_remove(struct char_data *ch,struct affected_type *af)
{
  struct affected_type **at=&ch->affected;
  while(*at && *at!=af) at=&(*at)->next;
  int i;struct affected_type *other;
  assert(*at);*at=af->next;
  for(i=0;i<AF_ARRAY_MAX;++i) AFF_FLAGS(ch)[i]&=~af->bitvector[i];
  for(other=ch->affected;other;other=other->next) for(i=0;i<AF_ARRAY_MAX;++i) AFF_FLAGS(ch)[i]|=other->bitvector[i];
  if(af->location==APPLY_CON) ch->aff_abils.con-=af->modifier;
  free(af);
}
const char *one_argument(const char *text,char *out,size_t size)
{
  size_t used=0;while(isspace((unsigned char)*text)) ++text;
  while(*text && !isspace((unsigned char)*text)) { if(used+1<size) out[used++]=*text;++text; }
  out[used]=0;while(isspace((unsigned char)*text)) ++text;return text;
}
struct char_data *get_char_vis(struct char_data *ch,char *name,int *number,int where)
{
  struct char_data *at;(void)number;(void)where;
  for(at=world[IN_ROOM(ch)].people;at;at=at->next_in_room) if(!strcasecmp(name,GET_NAME(at))) return at;
  return NULL;
}
bool is_action_available(struct char_data *ch,action_type type,bool msg)
{ (void)ch;(void)type;(void)msg;return action_ready; }
void start_action_cooldown(struct char_data *ch,action_type type,int duration)
{ (void)ch;(void)type;assert(duration==6*PASSES_PER_SEC);++action_uses; }
bool process_healing(struct char_data *ch,struct char_data *target,int spell,int hp,int move,int psp)
{
  (void)ch;assert(spell==0);
  GET_HIT(target)=MIN(GET_MAX_HIT(target),GET_HIT(target)+hp);
  GET_MOVE(target)=MIN(GET_MAX_MOVE(target),GET_MOVE(target)+move);
  GET_PSP(target)=MIN(GET_MAX_PSP(target),GET_PSP(target)+psp);return true;
}
void do_flee(struct char_data *ch,const char *argument,int cmd,int subcmd) { (void)ch;(void)argument;(void)cmd;(void)subcmd; }
int change_position(struct char_data *ch,int position) { GET_POS(ch)=position;return 1; }
#include "epic_destiny_undead_fixture.h"
static void configure(struct char_data *ch,int destiny,int branch)
{
  struct epic_destiny_state next=EPIC_DESTINY(ch);char receipt[64];
  epic_destiny_effects_cancel(ch);next.destiny=destiny;if(destiny!=DESTINY_VAMPIRE) next.feeding=0;next.xp=EPIC_DESTINY_MAX_XP;
  memset(next.choices,0,sizeof(next.choices));memset(next.ready,0,sizeof(next.ready));
  next.companion_id[0]=0;
  next.choices[1].branch=branch;next.deity=next.divine_energy=destiny==DESTINY_DIVINE ? 1:0;++next.award_sequence;
  assert(epic_destiny_valid(&next,NULL,0));
  snprintf(receipt,sizeof(receipt),"test:configure:%u",++sequence);
  assert(epic_destiny_player_commit(ch,&next,receipt)==DESTINY_STORE_COMMITTED);
}
static void choose(struct char_data *ch,int level,int branch)
{
  struct epic_destiny_state next;char receipt[64];
  assert(epic_destiny_prepare_choice(&EPIC_DESTINY(ch),level,branch,0,&next));
  snprintf(receipt,sizeof(receipt),"test:choice:%u",++sequence);
  assert(epic_destiny_player_commit(ch,&next,receipt)==DESTINY_STORE_COMMITTED);
}
static void phase7a_level(struct char_data *ch,int level,int branch4);
/* These passive branches promise class-independent alternatives. Verify each
 * path against real eligibility and milestone code across supported builds. */
static void check_cross_class_paths(struct char_data *ch)
{
  const int classes[]={CLASS_WARRIOR,CLASS_MONK,CLASS_BARD,CLASS_SUMMONER,CLASS_ARTIFICER,
    CLASS_ALCHEMIST,CLASS_DRAGONRIDER,CLASS_WIZARD,CLASS_PSIONICIST,CLASS_CLERIC,CLASS_ROGUE};
  const int paths[]={DESTINY_MIND,DESTINY_PRIMAL,DESTINY_TRICKSTER,DESTINY_CREATION,DESTINY_SEEKER,DESTINY_DEATH_KNIGHT};
  const char *names[]={"Mind","Primal","Trickster","Creation","Seeker","Death Knight"};
  const int levels[]={1,6,10};
  int saved[NUM_CLASSES],oldclass=GET_CLASS(ch),oldalign=GET_ALIGNMENT(ch),p,c,l,k,t;
  for(k=0;k<NUM_CLASSES;++k) saved[k]=CLASS_LEVEL(ch,k);
  for(p=0;p<6;++p) {
    for(c=0;c<=(int)(sizeof(classes)/sizeof(*classes));++c) {
      for(k=0;k<NUM_CLASSES;++k) CLASS_LEVEL(ch,k)=0;
      if(c==(int)(sizeof(classes)/sizeof(*classes))) {
        GET_CLASS(ch)=CLASS_WARRIOR;CLASS_LEVEL(ch,CLASS_WARRIOR)=15;CLASS_LEVEL(ch,CLASS_WIZARD)=15;
      } else { CLASS_LEVEL(ch,classes[c])=30;GET_CLASS(ch)=classes[c]; }
      GET_ALIGNMENT(ch)=-1000;
      configure(ch,paths[p],paths[p]==DESTINY_MIND ? 2:paths[p]==DESTINY_DEATH_KNIGHT ? 0:1);
      for(l=0;l<3;++l) {
        phase7a_level(ch,levels[l],0);t=levels[l]>=6 ? 4:2;
        switch(paths[p]) {
          case DESTINY_MIND:assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_INSIGHT)==t);break;
          case DESTINY_PRIMAL:assert(epic_destiny_bonus(ch,ED_ATTACK,0)==t && epic_destiny_bonus(ch,ED_DAMAGE,0)==t*2);break;
          case DESTINY_TRICKSTER:assert(epic_destiny_bonus(ch,ED_ATTACK,0)==t && epic_destiny_bonus(ch,ED_DAMAGE,0)==t*2);break;
          case DESTINY_CREATION:assert(epic_destiny_focus_eligible(ch) && epic_destiny_bonus(ch,ED_ATTACK,0)==(levels[l]>=5?4:2));break;
          case DESTINY_SEEKER:assert(epic_destiny_bonus(ch,ED_ATTACK,0)==2 && epic_destiny_bonus(ch,ED_DAMAGE,0)==4);break;
          case DESTINY_DEATH_KNIGHT:assert(epic_destiny_death_knight_identity(ch) && epic_destiny_death_knight_insight(ch,false)==2);break;
        }
      }
    }
    printf("PASS: %s milestone alternatives across eleven classes and a multiclass build\n",names[p]);
  }
  for(k=0;k<NUM_CLASSES;++k) CLASS_LEVEL(ch,k)=saved[k];
  GET_CLASS(ch)=oldclass;GET_ALIGNMENT(ch)=oldalign;
}
 #include "epic_destiny_undead_checks.h"
#include "epic_destiny_ui_checks.h"
#include "epic_destiny_phase7a_checks.h"
static void check_lycanthrope_passives(struct char_data *ch)
{
  int b,l;
  for(b=1;b<=4;++b) {
    configure(ch,DESTINY_LYCANTHROPE,b);ch->destiny_hybrid=1;
    for(l=1;l<=10;++l) {
      phase7a_level(ch,l,0);
      assert(epic_destiny_bonus(ch,ED_ATTACK,0)==(l>=6 ? 4:2));
      assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==(l>=6 ? 8:4));
      assert(epic_destiny_bonus(ch,ED_HP_PERCENT,0)==0);
      assert(epic_destiny_bonus(ch,ED_DR,0)==(l>=8 ? 8:l>=4 ? 5:0));
      assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_NATURALARMOR)==(l>=8 ? 6:l>=4 ? 4:0));
      assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_PERCEPTION)==(l>=5 ? 12:8));
      assert(epic_destiny_bonus(ch,ED_SAVE_RESISTANCE,SAVING_FORT)==(l>=8 ? 4:l>=5 ? 2:0));
      assert(epic_destiny_bonus(ch,ED_SAVE_INSIGHT,SAVING_FORT)==(l>=6 && b==1 ? 4:0));
      assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_STEALTH)==(l>=6 && b==2 ? 4:0));
      assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_ACROBATICS)==(l>=6 && b==3 ? 4:0));
      assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_SURVIVAL)==(l>=6 && b==4 ? 12:l>=5 ? 8:0));
    }
  }
  configure(ch,DESTINY_LYCANTHROPE,1);ch->destiny_hybrid=0;
  assert(!epic_destiny_bonus(ch,ED_ATTACK,0) && !epic_destiny_bonus(ch,ED_HP_PERCENT,0));
}
static void check_lycanthrope_abilities(struct char_data *ch)
{
  static const int races[]={0,RACE_BROWN_BEAR,RACE_RAT,RACE_TIGER,RACE_WOLF};
  int b,used;
  for(b=1;b<=4;++b) {
    configure(ch,DESTINY_LYCANTHROPE,b);GET_HIT(ch)=50;GET_MAX_HIT(ch)=500;
    used=action_uses;
    epic_destiny_use(ch,"1 hybrid");assert(ch->destiny_hybrid && action_uses==used+1);
    epic_destiny_use(ch,"1 animal");assert(!ch->destiny_hybrid && ch->destiny_form && GET_DISGUISE_RACE(ch)==races[b]);
    epic_destiny_use(ch,"1 humanoid");assert(!ch->destiny_hybrid && !ch->destiny_form && !GET_DISGUISE_RACE(ch));
    epic_destiny_use(ch,"3");assert(!epic_destiny_effect_active(ch,1203));
    epic_destiny_use(ch,"1 hybrid");
    epic_destiny_use(ch,"2");assert(epic_destiny_effect_active(ch,1202) && epic_destiny_bonus(ch,ED_HP_PERCENT,0)==50 && EPIC_DESTINY(ch).ready[2]==epic_destiny_now()+300);
    epic_destiny_use(ch,"3");assert(epic_destiny_effect_active(ch,1203));
    assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==88);
    assert(EPIC_DESTINY(ch).ready[3]==epic_destiny_now()+30);
    epic_destiny_use(ch,"10");assert(epic_destiny_effect_active(ch,1210));
    assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==100 && epic_destiny_bonus(ch,ED_DR,0)==15);
    epic_destiny_use(ch,"7");assert(GET_HIT(ch)==195);
    epic_destiny_use(ch,"1 humanoid");assert(!epic_destiny_effect_active(ch,1202) && !epic_destiny_effect_active(ch,1203) && !epic_destiny_bonus(ch,ED_DAMAGE,0));
    epic_destiny_effects_cancel(ch);
  }
}
static void check_staged_passive_boundaries(struct char_data *ch)
{
  int level,t;
  configure(ch,DESTINY_PRIMAL,3);
  for(level=1;level<=10;++level) {
    phase7a_level(ch,level,0);t=level>=6?4:2;
    assert(epic_destiny_bonus(ch,ED_HP,0)==(level>=2?80:0));
    assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_NATURALARMOR)==t);
    assert(epic_destiny_bonus(ch,ED_DR,0)==(level>=6?6:3));
    assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_SURVIVAL)==(level>=7?10:0));
    /* Existing +3 resistance from the fixture leaves a +1 typed increment. */
    assert(epic_destiny_save_bonus(ch,SAVING_FORT,SPELL_EYEBITE,CAST_SPELL)==(level>=2?1:0));
  }
  configure(ch,DESTINY_TRICKSTER,3);
  for(level=1;level<=10;++level) {
    phase7a_level(ch,level,0);t=level>=6?4:2;
    assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_DODGE)==t+(level>=2?3:0));
    assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_ACROBATICS)==(level>=6?16:8));
    assert(epic_destiny_bonus(ch,ED_SAVE_RESISTANCE,SAVING_REFL)==(level>=2?3:0));
  }
  configure(ch,DESTINY_MIND,1);
  for(level=1;level<=10;++level) {
    phase7a_level(ch,level,0);
    assert(epic_destiny_bonus(ch,ED_PENETRATION,0)==(level>=6?4:2));
    assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_PERCEPTION)==(level>=4?12:0));
    assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_CONCENTRATION)==(level>=7?10:0));
  }
  configure(ch,DESTINY_CREATION,1);
  for(level=1;level<=10;++level) {
    phase7a_level(ch,level,0);t=level>=5?2:1;
    assert(epic_destiny_bonus(ch,ED_ATTACK,0)==2*t);
    assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==6*t);
    assert(epic_destiny_bonus(ch,ED_HP,0)==(level>=2?80:0));
    assert(epic_destiny_bonus(ch,ED_DR,0)==(level>=9?8:0));
    assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_USE_MAGIC_DEVICE)==(level>=4?10:0));
  }
  configure(ch,DESTINY_PRIMAL,1);
  assert(epic_destiny_save_bonus(ch,SAVING_FORT,0,CAST_WEAPON_POISON)==1);
  assert(epic_destiny_save_bonus(ch,SAVING_FORT,SPELL_CONTAGION,CAST_SPELL)==1);
  assert(epic_destiny_save_bonus(ch,SAVING_FORT,SPELL_EYEBITE,CAST_SPELL)==1);
  puts("PASS: Primal, Trickster, Mind and Creation passive milestone boundaries");
}
static void check_mind_path(struct char_data *ch)
{
  int b,level,t,used;int oldmax=GET_MAX_PSP(ch),oldpsp=GET_PSP(ch);
  for(b=1;b<=3;++b) {
    configure(ch,DESTINY_MIND,b);
    for(level=1;level<=10;++level) {
      phase7a_level(ch,level,0);t=level>=6?4:2;
      assert(epic_destiny_bonus(ch,ED_PENETRATION,0)==(b==1?t:0));
      assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_INSIGHT)==(b==2?t:0));
      assert(epic_destiny_bonus(ch,ED_SAVE_INSIGHT,SAVING_WILL)==(b==3?t:0));
      assert(epic_destiny_save_bonus(ch,SAVING_WILL,SPELL_FEAR,CAST_SPELL)==
        (b==3?t:0)+(level>=2?6:0));
      assert(epic_destiny_save_bonus(ch,SAVING_WILL,SPELL_POWER_WORD_STUN,CAST_SPELL)==
        MAX(b==3?t:0,level>=7?4:0));
    }
  }
  configure(ch,DESTINY_MIND,1);choose(ch,5,1);
  GET_MAX_PSP(ch)=100;GET_PSP(ch)=100;used=action_uses;
  epic_destiny_use(ch,"5");assert(action_uses==used && !EPIC_DESTINY(ch).ready[5]);
  GET_PSP(ch)=92;epic_destiny_use(ch,"5");
  assert(GET_PSP(ch)==100 && EPIC_DESTINY(ch).ready[5]==epic_destiny_now()+180);
  epic_destiny_use(ch,"10");assert(epic_destiny_effect_active(ch,810));
  assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_INSIGHT)==4 && epic_destiny_bonus(ch,ED_DC,0)==2 &&
      epic_destiny_bonus(ch,ED_PENETRATION,0)==8);
  epic_destiny_test_now+=24;epic_destiny_effects_pulse();assert(!epic_destiny_effect_active(ch,810));
  GET_MAX_PSP(ch)=oldmax;GET_PSP(ch)=oldpsp;
  puts("PASS: Ascendant Mind discipline, contextual saves, recovery and capstone boundaries");
}
static void check_seeker_techniques(struct char_data *ch,struct char_data *ally)
{
  struct char_data enemy={0};struct epic_destiny_state next;char receipt[64];
  int level,technique,second,used,amount,old_hit=GET_HIT(ch),old_max=GET_MAX_HIT(ch);
  SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_POS((&enemy))=POS_STANDING;
  ally->next=ally->next_in_room=&enemy;FIGHTING(ch)=&enemy;undead_resists=false;
  for(level=3;level<=10;level+=(level==3?3:4)) for(technique=1;technique<=4;++technique) {
    configure(ch,DESTINY_SEEKER,1);phase7a_level(ch,level,0);choose(ch,3,technique);
    if(level==10) choose(ch,10,2);
    GET_HIT(ch)=20;GET_HIT((&enemy))=10000;champion_strikes=0;undead_damage=0;
    used=action_uses;epic_destiny_use(ch,"3");assert(action_uses==used+1);
    if(technique==1) {
      amount=level==3?40:level==6?80:120;
      assert(champion_strikes==1 && champion_strike_bonus==amount);
    } else if(technique==2) {
      amount=level==3?120:level==6?220:300;
      assert(GET_HIT(ch)==20+amount);
    } else if(technique==3) {
      amount=level==3?120:level==6?220:300;
      assert(epic_destiny_temporary_remaining(ch)==amount);
    } else {
      amount=level==3?80:level==6?140:200;
      assert(undead_damage==amount && undead_damage_type==DAM_FIRE && GET_HIT((&enemy))==10000-amount);
    }
    assert(EPIC_DESTINY(ch).ready[3]==epic_destiny_now()+(level==10?30:60));
    epic_destiny_use(ch,"3");assert(action_uses==used+1);
  }
  for(technique=1;technique<=4;++technique) for(second=1;second<=4;++second) if(technique!=second) {
    configure(ch,DESTINY_SEEKER,1);choose(ch,3,technique);
    assert(epic_destiny_prepare_choice(&EPIC_DESTINY(ch),10,1,second,&next));
    snprintf(receipt,sizeof(receipt),"test:seeker-pair:%u",++sequence);
    assert(epic_destiny_player_commit(ch,&next,receipt)==DESTINY_STORE_COMMITTED);
    GET_HIT(ch)=20;GET_HIT((&enemy))=10000;used=action_uses;
    epic_destiny_use(ch,"3");assert(action_uses==used+1);
    assert(EPIC_DESTINY(ch).ready[3]==epic_destiny_now()+60);
    epic_destiny_use(ch,"10");assert(action_uses==used+1);
    epic_destiny_test_now+=60;epic_destiny_effects_pulse();
    GET_HIT(ch)=20;GET_HIT((&enemy))=10000;champion_strikes=0;undead_damage=0;
    epic_destiny_use(ch,"10");assert(action_uses==used+2);
    if(second==1) assert(champion_strikes==1 && champion_strike_bonus==40);
    if(second==2) assert(GET_HIT(ch)==140);
    if(second==3) assert(epic_destiny_temporary_remaining(ch)==120);
    if(second==4) assert(undead_damage==80 && GET_HIT((&enemy))==9920);
    assert(EPIC_DESTINY(ch).ready[3]==epic_destiny_now()+60);
    epic_destiny_use(ch,"3");assert(action_uses==used+2);
  }
  epic_destiny_effects_cancel(ch);GET_HIT(ch)=old_hit;GET_MAX_HIT(ch)=old_max;
  FIGHTING(ch)=NULL;ally->next=ally->next_in_room=NULL;
  puts("PASS: all Seeker technique upgrades and second-technique shared cooldown pairings");
}
static void check_seeker_choices(struct char_data *ch)
{
  int b,mult,used,oldclass=CLASS_LEVEL(ch,CLASS_WARLOCK),oldhit=GET_HIT(ch),oldpsp=GET_PSP(ch),oldmove=GET_MOVE(ch);
  for(b=1;b<=6;++b) {
    configure(ch,DESTINY_SEEKER,b);CLASS_LEVEL(ch,CLASS_WARLOCK)=b==6?1:oldclass;
    phase7a_level(ch,1,0);
    for(mult=1;mult<=2;++mult) {
      if(mult==2) { phase7a_level(ch,9,0);choose(ch,9,1); }
      assert(epic_destiny_bonus(ch,ED_ATTACK,0)==(b==1?2*mult:0));
      assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==(b==1?4*mult:0));
      assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_INSIGHT)==(b==2?2*mult:0));
      assert(epic_destiny_bonus(ch,ED_HP,0)==(b==3?80*mult:0));
      assert(epic_destiny_bonus(ch,ED_SAVE_RESISTANCE,SAVING_WILL)==(b==4?2*mult:0));
      assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_SPELLCRAFT)==(b==5?8*mult:0));
      assert(epic_destiny_bonus(ch,ED_PENETRATION,0)==(b==6?2*mult:0));
    }
  }
  CLASS_LEVEL(ch,CLASS_WARLOCK)=oldclass;
  for(b=1;b<=3;++b) {
    configure(ch,DESTINY_SEEKER,1);choose(ch,5,b);
    GET_HIT(ch)=GET_MAX_HIT(ch);GET_PSP(ch)=GET_MAX_PSP(ch);GET_MOVE(ch)=GET_MAX_MOVE(ch);
    used=action_uses;epic_destiny_use(ch,"5");assert(action_uses==used && !EPIC_DESTINY(ch).ready[5]);
    if(b==1) GET_PSP(ch)=MAX(0,GET_MAX_PSP(ch)-10);
    if(b==2) GET_MOVE(ch)=MAX(0,GET_MAX_MOVE(ch)-10);
    if(b==3) GET_HIT(ch)=MAX(1,GET_MAX_HIT(ch)-10);
    epic_destiny_use(ch,"5");assert(action_uses==used+1 && EPIC_DESTINY(ch).ready[5]==epic_destiny_now()+180);
    assert(GET_HIT(ch)==GET_MAX_HIT(ch) && GET_PSP(ch)==GET_MAX_PSP(ch) && GET_MOVE(ch)==GET_MAX_MOVE(ch));
  }
  for(b=1;b<=3;++b) {
    configure(ch,DESTINY_SEEKER,1);choose(ch,8,b);epic_destiny_use(ch,"8");
    assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_DODGE)==(b==1?4:0));
    assert(epic_destiny_bonus(ch,ED_SAVE_RESISTANCE,SAVING_WILL)==(b==2?6:0));
    assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_ACROBATICS)==(b==3?10:0));
    epic_destiny_test_now+=18;epic_destiny_effects_pulse();assert(!epic_destiny_effect_active(ch,1008));
  }
  epic_destiny_effects_cancel(ch);GET_HIT(ch)=oldhit;GET_PSP(ch)=oldpsp;GET_MOVE(ch)=oldmove;
  puts("PASS: Seeker discovery doubling, recovery alternatives and prepared windows");
}
static void check_trickster_path(struct char_data *ch,struct char_data *ally)
{
  struct char_data enemy={0};int b,level,t,used;
  SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_POS((&enemy))=POS_STANDING;
  for(b=1;b<=3;++b) {
    configure(ch,DESTINY_TRICKSTER,b);
    for(level=1;level<=10;++level) {
      phase7a_level(ch,level,0);t=level>=6?4:2;
      assert(epic_destiny_bonus(ch,ED_ATTACK,0)==(b==1?t:0));
      assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==(b==1?2*t:0));
      assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_DODGE)==(b==3?t:0)+(level>=2?3:0));
      assert(epic_destiny_bonus(ch,ED_SAVE_RESISTANCE,SAVING_REFL)==(level>=2?3:0));
      assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_BLUFF)==(b==2?(level>=6?16:8):0));
      assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_ACROBATICS)==(b==3?(level>=6?16:8):0));
    }
    choose(ch,5,2);assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==(b==1?16:8));
    epic_destiny_use(ch,"8");assert(epic_destiny_bonus(ch,ED_DR,0)==15 && epic_destiny_bonus(ch,ED_SAVE_INSIGHT,SAVING_REFL)==4);
    epic_destiny_test_now+=18;epic_destiny_effects_pulse();assert(!epic_destiny_effect_active(ch,708));
  }
  ally->next=ally->next_in_room=&enemy;FIGHTING(ch)=&enemy;
  for(level=3;level<=9;level+=6) {
    configure(ch,DESTINY_TRICKSTER,1);phase7a_level(ch,level,0);GET_HIT((&enemy))=500;
    undead_resists=false;champion_strikes=0;used=action_uses;epic_destiny_use(ch,"3");
    assert(action_uses==used+1 && champion_strikes==1 && champion_strike_bonus==(level==3?30:70));
    assert(AFF_FLAGGED((&enemy),AFF_BLIND) && EPIC_DESTINY(ch).ready[3]==epic_destiny_now()+30);
    epic_destiny_test_now+=level==3?6:12;epic_destiny_effects_pulse();assert(!enemy.affected);
    epic_destiny_test_now+=30;undead_resists=true;epic_destiny_use(ch,"3");assert(!enemy.affected);
  }
  undead_resists=false;epic_destiny_effects_cancel(ch);FIGHTING(ch)=NULL;ally->next=ally->next_in_room=NULL;
  puts("PASS: Trickster edges, Opportunist, defenses and Dirty Trick milestones");
}
static void check_primal_path(struct char_data *ch)
{
  struct epic_destiny_state next;int b,level,t,used,oldhit=GET_HIT(ch);
  for(b=1;b<=3;++b) {
    configure(ch,DESTINY_PRIMAL,b==2?1:b);
    if(b==2) {
      next=EPIC_DESTINY(ch);next.choices[1].branch=2;next.choices[1].detail=1;++next.award_sequence;
      assert(epic_destiny_player_commit(ch,&next,"test:primal-milestones")==DESTINY_STORE_COMMITTED);
    }
    for(level=1;level<=10;++level) {
      phase7a_level(ch,level,0);if(level==5) choose(ch,5,2);t=level>=6?4:2;
      assert(epic_destiny_bonus(ch,ED_ATTACK,0)==(b==1?t:0));
      assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==(b==1?2*t:0));
      assert(epic_destiny_bonus(ch,ED_HP,0)==(level>=2?80:0)+(level>=5?80:0));
      assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_NATURALARMOR)==(b==3?t:(level>=5?2:0)));
      assert(epic_destiny_bonus(ch,ED_DR,0)==(b==3?(level>=6?6:3):0));
      assert(epic_destiny_energy_resistance(ch,DAM_FIRE)==(b==2?(level>=6?30:15):0));
      assert(!epic_destiny_energy_resistance(ch,DAM_COLD));
      assert(epic_destiny_walk_cost(ch,11,false)==(level>=7?8:11));
      assert(epic_destiny_walk_cost(ch,11,true)==11);
      assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_SURVIVAL)==(level>=7?10:0));
    }
    epic_destiny_use(ch,"8");assert(epic_destiny_bonus(ch,ED_DR,0)==15 && epic_destiny_temporary_remaining(ch)==100);
    epic_destiny_test_now+=24;epic_destiny_effects_pulse();assert(!epic_destiny_effect_active(ch,608) && !epic_destiny_temporary_remaining(ch));
    epic_destiny_use(ch,"10");assert(epic_destiny_effect_active(ch,610));
    assert(epic_destiny_bonus(ch,ED_ATTACK,0)==(b==1?8:0));
    assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==(b==1?20:0));
    assert(epic_destiny_bonus(ch,ED_DR,0)==(b==3?15:0));
    assert(epic_destiny_bonus(ch,ED_SAVE_RESISTANCE,SAVING_WILL)==(b==3?4:0));
    epic_destiny_test_now+=24;epic_destiny_effects_pulse();assert(!epic_destiny_effect_active(ch,610));
    GET_HIT(ch)=GET_MAX_HIT(ch);used=action_uses;epic_destiny_use(ch,"4");
    assert(action_uses==used && !EPIC_DESTINY(ch).ready[4]);
    GET_HIT(ch)=20;epic_destiny_use(ch,"4");assert(GET_HIT(ch)==140 && EPIC_DESTINY(ch).ready[4]==epic_destiny_now()+120);
  }
  epic_destiny_effects_cancel(ch);GET_HIT(ch)=oldhit;
  puts("PASS: Primal aspects, solitary bond, recovery, guardian and avatar milestones");
}
static void check_primal_knockdown_protections(struct char_data *ch,struct char_data *ally)
{
  struct char_data enemy={0};int i;
  SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_POS((&enemy))=POS_FIGHTING;
  ally->next=ally->next_in_room=&enemy;FIGHTING(ch)=&enemy;undead_resists=false;
  for(i=0;i<6;++i) {
    configure(ch,DESTINY_PRIMAL,3);GET_HIT((&enemy))=10000;GET_POS((&enemy))=POS_FIGHTING;
    fixture_knockdown_ward=i==0;fixture_immovable=i==1;fixture_incorporeal=i==2;
    if(i==3) SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_NOBASH);
    if(i==4) GET_SUBRACE((&enemy),0)=SUBRACE_SWARM;
    epic_destiny_use(ch,"3");
    assert(GET_HIT((&enemy))==9900 && GET_POS((&enemy))==(i==5?POS_SITTING:POS_FIGHTING));
    assert(EPIC_DESTINY(ch).ready[3]==epic_destiny_now()+30);
    REMOVE_BIT_AR(MOB_FLAGS((&enemy)),MOB_NOBASH);GET_SUBRACE((&enemy),0)=0;
  }
  fixture_knockdown_ward=fixture_immovable=fixture_incorporeal=false;
  FIGHTING(ch)=NULL;ally->next=ally->next_in_room=NULL;
  puts("PASS: Primal Earth deals damage while respecting native knockdown protections");
}
static void check_destiny_spell_resistance(struct char_data *ch,struct char_data *ally)
{
  struct char_data enemy={0};int i,used;
  int paths[]={DESTINY_DIVINE,DESTINY_PRIMAL,DESTINY_MIND,DESTINY_CREATION,DESTINY_SEEKER};
  SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_POS((&enemy))=POS_STANDING;
  ally->next=ally->next_in_room=&enemy;FIGHTING(ch)=&enemy;fixture_spell_resistance=99;
  for(i=0;i<5;++i) {
    struct epic_destiny_state next;
    configure(ch,paths[i],paths[i]==DESTINY_DIVINE?3:1);
    if(paths[i]==DESTINY_PRIMAL) {
      next=EPIC_DESTINY(ch);next.choices[1].branch=2;next.choices[1].detail=1;++next.award_sequence;
      assert(epic_destiny_player_commit(ch,&next,"test:primal-resistance")==DESTINY_STORE_COMMITTED);
    }
    if(paths[i]==DESTINY_CREATION) choose(ch,3,1);
    if(paths[i]==DESTINY_SEEKER) choose(ch,3,4);
    GET_HIT((&enemy))=10000;undead_damage=0;used=action_uses;
    epic_destiny_use(ch,"3");
    assert(action_uses==used+1 && EPIC_DESTINY(ch).ready[3]>epic_destiny_now());
    assert(GET_HIT((&enemy))==10000 && !undead_damage && !enemy.affected);
  }
  /* Equal penetration succeeds; bonuses meant for ordinary casts are not
   * needed to make the generic power usable by a martial character. */
  fixture_spell_resistance=40;configure(ch,DESTINY_CREATION,1);choose(ch,3,1);
  GET_HIT((&enemy))=10000;undead_damage=0;undead_resists=false;epic_destiny_use(ch,"3");
  assert(undead_damage==140 && GET_HIT((&enemy))==9860);
  fixture_spell_resistance=0;SET_FEAT((&enemy),FEAT_IRON_GOLEM_IMMUNITY,1);
  configure(ch,DESTINY_CREATION,1);choose(ch,3,1);GET_HIT((&enemy))=10000;undead_damage=0;
  epic_destiny_use(ch,"3");assert(!undead_damage && GET_HIT((&enemy))==10000 && EPIC_DESTINY(ch).ready[3]>epic_destiny_now());
  SET_FEAT((&enemy),FEAT_IRON_GOLEM_IMMUNITY,0);
  {
    struct char_data other={0};struct epic_destiny_state next;
    SET_BIT_AR(MOB_FLAGS((&other)),MOB_ISNPC);GET_POS((&other))=POS_STANDING;
    GET_HIT((&other))=GET_HIT((&enemy))=10000;enemy.next=enemy.next_in_room=&other;
    configure(ch,DESTINY_PRIMAL,1);next=EPIC_DESTINY(ch);
    next.choices[1].branch=2;next.choices[1].detail=1;++next.award_sequence;
    assert(epic_destiny_player_commit(ch,&next,"test:primal-area-resistance")==DESTINY_STORE_COMMITTED);
    fixture_spell_resistance=99;fixture_resistant_target=&enemy;undead_resists=false;
    epic_destiny_use(ch,"3");
    assert(GET_HIT((&enemy))==10000 && GET_HIT((&other))==9880);
    fixture_resistant_target=NULL;enemy.next=enemy.next_in_room=NULL;
  }
  fixture_spell_resistance=0;FIGHTING(ch)=NULL;ally->next=ally->next_in_room=NULL;
  puts("PASS: generic destiny damage respects spell resistance and spends its cooldown");
}
static void check_creation_path(struct char_data *ch,struct char_data *ally)
{
  struct obj_data focus={0};struct char_data enemy={0};
  int b,level,t,slot,device,amount,used,oldhit=GET_HIT(ch),allyhit=GET_HIT(ally);
  SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_POS((&enemy))=POS_STANDING;
  for(b=1;b<=3;++b) {
    configure(ch,DESTINY_CREATION,b);slot=b==2?WEAR_BODY:WEAR_HOLD_1;
    if(b!=1) { GET_OBJ_TYPE((&focus))=b==2?ITEM_ARMOR:ITEM_WAND;GET_EQ(ch,slot)=&focus; }
    for(level=1;level<=10;++level) {
      phase7a_level(ch,level,0);t=level>=5?2:1;
      assert(epic_destiny_bonus(ch,ED_ATTACK,0)==(b==1?2*t:0));
      assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==(b==1?6*t:0));
      assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_NATURALARMOR)==(b==2?3*t:0));
      assert(epic_destiny_bonus(ch,ED_PENETRATION,0)==(b==3?2*t:0));
      assert(epic_destiny_bonus(ch,ED_DAMAGE_PERCENT,0)==(b==3?10*t:0));
      assert(epic_destiny_bonus(ch,ED_HP,0)==(level>=2?80:0));
      assert(epic_destiny_bonus(ch,ED_SAVE_RESISTANCE,SAVING_WILL)==(level>=2?(level>=9?4:2):0));
      assert(epic_destiny_bonus(ch,ED_DR,0)==(level>=9?8:0));
      assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_CRAFT_COOKING)==(level>=4?10:0));
      assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_DISABLE_DEVICE)==(level>=4?10:0));
    }
    epic_destiny_use(ch,"10");assert(epic_destiny_effect_active(ch,910));
    assert(epic_destiny_bonus(ch,ED_ATTACK,0)==(b==1?8:0));
    assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==(b==1?24:0));
    assert(epic_destiny_bonus(ch,ED_DR,0)==(b==2?15:8));
    assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_DEFLECTION)==(b==2?4:0));
    assert(epic_destiny_bonus(ch,ED_DAMAGE_PERCENT,0)==(b==3?30:0));
    assert(epic_destiny_bonus(ch,ED_DC,0)==(b==3?2:0));
    if(b!=1) GET_EQ(ch,slot)=NULL;
    epic_destiny_equipment_changed(ch,b==1?WEAR_WIELD_1:slot);
    assert(!epic_destiny_effect_active(ch,910) && EPIC_DESTINY(ch).ready[10]==epic_destiny_now()+300);
  }
  ally->next=ally->next_in_room=&enemy;FIGHTING(ch)=&enemy;
  for(level=3;level<=8;level+=5) for(device=1;device<=3;++device) {
    configure(ch,DESTINY_CREATION,1);phase7a_level(ch,level,0);choose(ch,3,device);
    GET_HIT(ally)=20;GET_HIT((&enemy))=10000;undead_resists=false;used=action_uses;
    epic_destiny_use(ch,device==1?"3":"3 Ally");assert(action_uses==used+1);
    amount=level==3?120:220;
    if(device==1) assert(undead_damage==(level==3?80:140) && undead_damage_type==DAM_FIRE);
    if(device==2) assert(GET_HIT(ally)==20+amount);
    if(device==3) assert(epic_destiny_temporary_remaining(ally)==amount);
    assert(EPIC_DESTINY(ch).ready[3]==epic_destiny_now()+(level==3?60:45));
    epic_destiny_use(ch,device==1?"3":"3 Ally");assert(action_uses==used+1);
  }
  configure(ch,DESTINY_CREATION,1);GET_HIT(ch)=GET_MAX_HIT(ch);used=action_uses;
  epic_destiny_use(ch,"6");assert(action_uses==used && !EPIC_DESTINY(ch).ready[6]);
  GET_HIT(ch)=20;epic_destiny_use(ch,"6");assert(GET_HIT(ch)==170 && EPIC_DESTINY(ch).ready[6]==epic_destiny_now()+180);
  epic_destiny_effects_cancel(ch);GET_HIT(ch)=oldhit;GET_HIT(ally)=allyhit;
  FIGHTING(ch)=NULL;ally->next=ally->next_in_room=NULL;
  puts("PASS: Creation focus milestones, overcharge cancellation, devices and repair");
}
int main(int argc,char **argv)
{
  struct char_data ch={0},ally={0};struct player_special_data ps={0},aps={0};
  struct descriptor_data desc={0},ad={0};struct room_data rooms[1]={{0}};
  struct group_data group={0};struct affected_type normal={0};
  int used;int64_t ready;
  assert(argc==2);connection.conn=mysql_init(NULL);
  assert(mysql_real_connect(connection.conn,NULL,"root","","clan_test",0,argv[1],0));
  world=rooms;character_list=&ch;ch.next=&ally;rooms[0].people=&ch;ch.next_in_room=&ally;
  ch.player_specials=&ps;ally.player_specials=&aps;ch.desc=&desc;ally.desc=&ad;
  ch.player.name="Effects";ally.player.name="Ally";GET_IDNUM((&ch))=5000000007;GET_IDNUM((&ally))=5000000008;
  GET_LEVEL((&ch))=30;GET_LEVEL((&ally))=20;STATE(&desc)=STATE(&ad)=CON_PLAYING;
  GET_HIT((&ch))=50;GET_MAX_HIT((&ch))=500;GET_HIT((&ally))=50;GET_MAX_HIT((&ally))=500;
  GET_MAX_PSP((&ch))=100;GET_MAX_MOVE((&ch))=100;
  GET_POS((&ch))=GET_POS((&ally))=POS_STANDING;
  {
    struct char_data temporary={0};
    struct char_data *ordinary=read_mobile(1,0);
    struct affected_type unowned={0};
    unowned.destiny_source=201;unowned.epic_source=0;
    affect_to_char(&ally,&unowned);
    epic_destiny_effects_cancel(&temporary);
    assert(character_list==ordinary && ally.affected);
    affect_remove(&ally,ally.affected);
    extract_char(ordinary);
  }
  ch.group=ally.group=&group;epic_destiny_test_now=1800000000;enroll(&ch);
  configure(&ch,DESTINY_CHAMPION,2);
  assert(epic_destiny_bonus(&ch,ED_HP,0)==120 && epic_destiny_bonus(&ch,ED_AC,BONUS_TYPE_INSIGHT)==4);
  assert(epic_destiny_save_bonus(&ch,SAVING_WILL,RACIAL_LICH_FEAR,0)==4);
  assert(epic_destiny_bonus(&ch,ED_DR,0)==6 && !epic_destiny_bonus(&ally,ED_HP,0));
  assert(epic_destiny_merge_ac(&ally,BONUS_TYPE_SIZE,-2,true)==-2);
  assert(epic_destiny_merge_ac(&ch,BONUS_TYPE_INSIGHT,6,true)==6);
  assert(epic_destiny_merge_ac(&ch,BONUS_TYPE_INSIGHT,-2,true)==2);
  {
    struct char_data pet={0};
    SET_BIT_AR(MOB_FLAGS((&pet)),MOB_ISNPC);GET_HIT((&pet))=50;GET_POS((&pet))=POS_STANDING;
    assert(epic_destiny_hostile_target(&ch,&pet,false));
    reachable=false;assert(!epic_destiny_hostile_target(&ch,&pet,true));reachable=true;
    SET_BIT_AR(ROOM_FLAGS(0),ROOM_PEACEFUL);assert(!epic_destiny_hostile_target(&ch,&pet,false));REMOVE_BIT_AR(ROOM_FLAGS(0),ROOM_PEACEFUL);
    SET_BIT_AR(MOB_FLAGS((&pet)),MOB_NOKILL);assert(!epic_destiny_hostile_target(&ch,&pet,false));REMOVE_BIT_AR(MOB_FLAGS((&pet)),MOB_NOKILL);
    pet.master=&ally;assert(!epic_destiny_hostile_target(&ch,&pet,false));pet.master=NULL;
    shop_allowed=false;assert(!epic_destiny_hostile_target(&ch,&pet,false));shop_allowed=true;
  }
  normal.spell=SPELL_BLESS;normal.location=APPLY_SAVING_FORT;normal.bonus_type=BONUS_TYPE_RESISTANCE;normal.modifier=3;
  affect_to_char(&ch,&normal);
  epic_destiny_use(&ch,"8");assert(action_uses==1);
  ready=EPIC_DESTINY((&ch)).ready[8];assert(ready==epic_destiny_now()+180);
  assert(epic_destiny_bonus(&ch,ED_DR,0)==15 && epic_destiny_save_bonus(&ch,SAVING_FORT,0,0)==1);
  epic_destiny_use(&ch,"8");assert(action_uses==1 && EPIC_DESTINY((&ch)).ready[8]==ready);
  epic_destiny_effects_cancel(&ch);assert(ch.affected && ch.affected->spell==SPELL_BLESS);
  assert(epic_destiny_bonus(&ch,ED_DR,0)==6 && EPIC_DESTINY((&ch)).ready[8]==ready);
  epic_destiny_test_now+=180;mysql_available=false;epic_destiny_use(&ch,"8");
  assert(action_uses==1 && epic_destiny_bonus(&ch,ED_DR,0)==6);mysql_available=true;
  assert(epic_destiny_player_restore(&ch,NULL));epic_destiny_use(&ch,"8");assert(action_uses==2);
  epic_destiny_test_now+=18;assert(epic_destiny_bonus(&ch,ED_DR,0)==6);epic_destiny_effects_pulse();
  configure(&ch,DESTINY_CHAMPION,2);used=action_uses;
  query("CREATE TRIGGER destiny_block_ability BEFORE INSERT ON epic_destiny_receipts FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='fixture failure'");
  epic_destiny_use(&ch,"8");assert(action_uses==used && !EPIC_DESTINY((&ch)).ready[8]);
  query("DROP TRIGGER destiny_block_ability");
  configure(&ch,DESTINY_ARCHMAGE,2);
  CLASS_LEVEL((&ch),CLASS_WIZARD)=30;
  epic_destiny_interface(&ch,"choice 4 2 1 confirm");
  assert(!EPIC_DESTINY((&ch)).choices[4].branch);
  CLASS_LEVEL((&ch),CLASS_WIZARD)=0;
  {
    struct epic_destiny_state next=EPIC_DESTINY((&ch));
    struct known_spell_data known={0},*old_known=ch.player_specials->saved.known_spells[CLASS_WIZARD];
    int old_level=CLASS_LEVEL((&ch),CLASS_WIZARD);
    next.choices[1].branch=1;next.choices[1].detail=EVOCATION;++next.award_sequence;
    assert(epic_destiny_player_commit(&ch,&next,"test:archmage-school")==DESTINY_STORE_COMMITTED);
    known.spell=SPELL_MAGIC_MISSILE;known.next=old_known;
    ch.player_specials->saved.known_spells[CLASS_WIZARD]=&known;
    CLASS_LEVEL((&ch),CLASS_WIZARD)=30;spell_info[SPELL_MAGIC_MISSILE].schoolOfMagic=EVOCATION;
    assert(epic_destiny_bonus(&ch,ED_DC,EVOCATION)==2);
    CLASS_LEVEL((&ch),CLASS_WIZARD)=0;
    assert(!epic_destiny_bonus(&ch,ED_DC,EVOCATION));
    CLASS_LEVEL((&ch),CLASS_WIZARD)=old_level;
    ch.player_specials->saved.known_spells[CLASS_WIZARD]=old_known;
    configure(&ch,DESTINY_ARCHMAGE,2);
  }
  action_ready=false;used=action_uses;epic_destiny_use(&ch,"3");assert(action_uses==used && !EPIC_DESTINY((&ch)).ready[3]);action_ready=true;
  epic_destiny_use(&ch,"3");assert(action_uses==used+1);
  ch.epic_spell_depth=1;ch.epic_cast_context=CAST_SPELL;ch.epic_spell_context=SPELL_MAGIC_MISSILE;spell_info[SPELL_MAGIC_MISSILE].schoolOfMagic=EVOCATION;
  assert(epic_destiny_cast_amount(&ch,SPELL_MAGIC_MISSILE,100,false)==125);
  assert(epic_destiny_cast_amount(&ch,SPELL_MAGIC_MISSILE,INT_MAX,false)==INT_MAX);
  epic_destiny_use(&ch,"10");assert(epic_destiny_cast_amount(&ch,SPELL_MAGIC_MISSILE,100,false)==125); /* highest, not sum */
  {
    int i,shapes[]={WARLOCK_ELDRITCH_BLAST,WARLOCK_CRITICAL_ELDRITCH_BLAST,WARLOCK_ELDRITCH_CHAIN,
      WARLOCK_ELDRITCH_CONE,WARLOCK_ELDRITCH_DOOM,WARLOCK_ELDRITCH_SPEAR};
    ch.epic_spell_context=WARLOCK_ELDRITCH_BLAST;
    for(i=0;i<6;++i) assert(epic_destiny_cast_amount(&ch,shapes[i],100,false)==125);
    assert(epic_destiny_cast_amount(&ch,SPELL_MAGIC_MISSILE,100,false)==100);
    legendary_script_depth=1;
    assert(epic_destiny_cast_amount(&ch,WARLOCK_ELDRITCH_CONE,100,false)==100);
    legendary_script_depth=0;
    ch.epic_spell_context=SPELL_MAGIC_MISSILE;
  }
  ch.epic_cast_context=CAST_WAND;assert(epic_destiny_cast_amount(&ch,SPELL_MAGIC_MISSILE,100,false)==100);
  ch.epic_cast_context=CAST_SPELL;ch.epic_spell_depth=2;assert(!epic_destiny_cast_bonus(&ch,ED_PENETRATION,SPELL_MAGIC_MISSILE));
  ch.epic_spell_depth=0;epic_destiny_use(&ch,"8");
  assert(epic_destiny_temporary_remaining(&ch)==200 && epic_destiny_temporary_absorb(&ch,50)==0);
  {
    FILE *pfile=tmpfile();char saved[8192];size_t size;
    assert(pfile && test_save_affects(pfile,&ch));rewind(pfile);
    size=fread(saved,1,sizeof(saved)-1,pfile);saved[size]=0;fclose(pfile);
    assert(strstr(saved,"Affs:") && !strstr(saved,"\n1349 "));
    assert(epic_destiny_temporary_remaining(&ch)==150);
  }

  epic_destiny_effect_add(&ch,&ch,508,24,100);assert(epic_destiny_temporary_remaining(&ch)==150);
  epic_destiny_effect_add(&ch,&ch,508,30,220);assert(epic_destiny_temporary_remaining(&ch)==220);
  assert(epic_destiny_temporary_absorb(&ch,300)==80 && !epic_destiny_temporary_remaining(&ch));
  epic_destiny_effects_cancel(&ch);assert(epic_destiny_player_restore(&ch,NULL));
  assert(EPIC_DESTINY((&ch)).ready[8]>epic_destiny_now() && !epic_destiny_temporary_remaining(&ch));
  configure(&ch,DESTINY_CREATION,1);epic_destiny_use(&ch,"7");
  assert(epic_destiny_bonus(&ally,ED_AC,BONUS_TYPE_INSIGHT)==2 && epic_destiny_bonus(&ally,ED_SAVE_RESISTANCE,SAVING_WILL)==2);
  epic_destiny_effects_cancel(&ch);assert(!ally.affected && ch.affected->spell==SPELL_BLESS);
  {
    int warlock_level=CLASS_LEVEL((&ch),CLASS_WARLOCK);
    configure(&ch,DESTINY_DIVINE,1);choose(&ch,4,2);
    CLASS_LEVEL((&ch),CLASS_WARLOCK)=1;
    assert(epic_destiny_bonus(&ch,ED_PENETRATION,0)==2);
    CLASS_LEVEL((&ch),CLASS_WARLOCK)=0;
    assert(!epic_destiny_bonus(&ch,ED_PENETRATION,0));
    CLASS_LEVEL((&ch),CLASS_WARLOCK)=warlock_level;
  }
  {
    struct char_data *extra=calloc(7,sizeof(*extra));
    struct player_special_data *special=calloc(7,sizeof(*special));
    assert(extra && special);configure(&ch,DESTINY_CREATION,1);
    ally.next=&extra[6];ally.next_in_room=&extra[6];
    for(used=0;used<7;++used) {
      extra[used].player_specials=&special[used];extra[used].desc=&ad;extra[used].group=&group;
      GET_LEVEL((&extra[used]))=20;GET_IDNUM((&extra[used]))=100+used;
      GET_HIT((&extra[used]))=50;GET_POS((&extra[used]))=POS_STANDING;
      if(used) extra[used].next=extra[used].next_in_room=&extra[used-1];
    }
    epic_destiny_use(&ch,"7");
    for(used=0;used<7;++used) assert(epic_destiny_bonus(&extra[used],ED_AC,BONUS_TYPE_INSIGHT)==(used<5 ? 2:0));
    assert(!epic_destiny_bonus(&ally,ED_AC,BONUS_TYPE_INSIGHT));
    epic_destiny_effects_cancel(&ch);
    configure(&ch,DESTINY_DIVINE,3);GET_DEITY((&ch))=1;epic_destiny_use(&ch,"5");
    for(used=0;used<7;++used) assert(epic_destiny_bonus(&extra[used],ED_ATTACK,0)==(used<5?4:0));
    assert(!epic_destiny_bonus(&ally,ED_ATTACK,0));epic_destiny_effects_cancel(&ch);
    configure(&ch,DESTINY_DIVINE,2);GET_DEITY((&ch))=1;
    for(used=0;used<7;++used) GET_MAX_HIT((&extra[used]))=500;
    GET_HIT((&ch))=20;epic_destiny_use(&ch,"10");epic_destiny_use(&ch,"3");
    for(used=0;used<7;++used) assert(GET_HIT((&extra[used]))==(used<5?194:50));
    epic_destiny_effects_cancel(&ch);ally.next=ally.next_in_room=NULL;free(extra);free(special);
  }
  configure(&ch,DESTINY_MIND,2);choose(&ch,5,2);GET_HIT((&ch))=GET_MAX_HIT((&ch));
  used=action_uses;epic_destiny_use(&ch,"5");assert(action_uses==used && !EPIC_DESTINY((&ch)).ready[5]);
  GET_HIT((&ch))=20;epic_destiny_use(&ch,"5");assert(GET_HIT((&ch))==140 && action_uses==used+1);
  configure(&ch,DESTINY_CREATION,1);epic_destiny_use(&ch,"10");
  assert(epic_destiny_bonus(&ch,ED_ATTACK,0)==8);
  epic_destiny_equipment_changed(&ch,WEAR_WIELD_1);
  assert(epic_destiny_bonus(&ch,ED_ATTACK,0)==4 && EPIC_DESTINY((&ch)).ready[10]>epic_destiny_now());
  {
    struct obj_data implement={0};int i,types[]={ITEM_WAND,ITEM_STAFF,ITEM_SPELLBOOK,ITEM_INSTRUMENT};
    configure(&ch,DESTINY_CREATION,3);GET_EQ((&ch),WEAR_HOLD_1)=&implement;
    GET_OBJ_TYPE((&implement))=ITEM_FOOD;
    assert(!epic_destiny_focus_eligible(&ch) && !epic_destiny_bonus(&ch,ED_HP,0));
    for(i=0;i<4;++i) {
      GET_OBJ_TYPE((&implement))=types[i];
      assert(epic_destiny_focus_eligible(&ch) && epic_destiny_bonus(&ch,ED_HP,0)==80);
    }
    GET_OBJ_TYPE((&implement))=ITEM_WEAPON;GET_OBJ_VAL((&implement),0)=WEAPON_TYPE_LONG_SWORD;
    assert(!epic_destiny_focus_eligible(&ch));
    GET_OBJ_VAL((&implement),0)=WEAPON_TYPE_QUARTERSTAFF;assert(epic_destiny_focus_eligible(&ch));
    epic_destiny_use(&ch,"10");assert(epic_destiny_bonus(&ch,ED_DAMAGE_PERCENT,0)==30);
    GET_EQ((&ch),WEAR_HOLD_1)=NULL;epic_destiny_equipment_changed(&ch,WEAR_HOLD_1);
    GET_EQ((&ch),WEAR_HOLD_1)=&implement;
    assert(epic_destiny_bonus(&ch,ED_DAMAGE_PERCENT,0)==20 && EPIC_DESTINY((&ch)).ready[10]>epic_destiny_now());
    GET_EQ((&ch),WEAR_HOLD_1)=NULL;
    GET_EQ((&ch),WEAR_WIELD_OFFHAND)=&implement;assert(epic_destiny_focus_eligible(&ch));
    GET_EQ((&ch),WEAR_WIELD_OFFHAND)=NULL;
  }
  configure(&ch,DESTINY_CHAMPION,3);
  assert(epic_destiny_merge_ac(&ch,BONUS_TYPE_DODGE,3,true)==7 && epic_destiny_merge_ac(&ch,BONUS_TYPE_DODGE,3,false)==3);
  assert(epic_destiny_walk_cost(&ch,11,false)==7 && epic_destiny_walk_cost(&ch,11,true)==11);
  GET_LEVEL((&ch))=29;assert(epic_destiny_bonus(&ch,ED_HP,0)==120);GET_LEVEL((&ch))=30;
  GET_HIT((&ch))=40;
  assert(!epic_destiny_champion_survive(&ally,&ch,39,0,false));
  assert(!epic_destiny_champion_survive(&ally,&ch,40,1,false));
  assert(epic_destiny_champion_survive(&ally,&ch,40,0,false));
  assert(GET_HIT((&ch))==125 && EPIC_DESTINY((&ch)).ready[10]==epic_destiny_now()+900);
  assert(!epic_destiny_champion_survive(&ally,&ch,125,0,false));
  {
    struct char_data enemy={0};
    SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_HIT((&enemy))=500;GET_POS((&enemy))=POS_STANDING;
    ally.next=&enemy;FIGHTING((&ch))=&enemy;undead_resists=false;
    queued_attacks=1;epic_destiny_use(&ch,"3");assert(!champion_strikes && !EPIC_DESTINY((&ch)).ready[3]);
    queued_attacks=0;epic_destiny_use(&ch,"3");
    assert(champion_strikes==1 && champion_strike_bonus==80 && !ch.destiny_champion_strike);
    assert(enemy.affected && enemy.affected->destiny_source==309 && enemy.affected->modifier==-2);
    epic_destiny_test_now+=12;epic_destiny_effects_pulse();assert(!enemy.affected);
    FIGHTING((&ch))=NULL;ally.next=NULL;
  }
  {
    struct char_data enemy={0};
    configure(&ch,DESTINY_MIND,1);
    SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_HIT((&enemy))=1000;GET_POS((&enemy))=POS_STANDING;
    ally.next=&enemy;FIGHTING((&ch))=&enemy;undead_resists=false;undead_immune=false;
    epic_destiny_use(&ch,"3");
    assert(undead_damage==140 && undead_damage_type==DAM_MENTAL && GET_HIT((&enemy))==860);
    assert(enemy.affected && enemy.affected->destiny_source==809 && enemy.affected->modifier==-2);
    epic_destiny_test_now+=12;epic_destiny_effects_pulse();assert(!enemy.affected);
    epic_destiny_test_now+=18;undead_resists=true;epic_destiny_use(&ch,"3");
    assert(undead_damage==70 && GET_HIT((&enemy))==790 && !enemy.affected);
    epic_destiny_test_now+=30;undead_immune=true;epic_destiny_use(&ch,"3");
    assert(GET_HIT((&enemy))==790 && !enemy.affected);
    undead_immune=false;undead_resists=false;FIGHTING((&ch))=NULL;ally.next=NULL;
  }
  {
    struct char_data enemy={0};
    SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_HIT((&enemy))=1000;GET_POS((&enemy))=POS_STANDING;
    ally.next=&enemy;
    configure(&ch,DESTINY_CREATION,1);choose(&ch,3,1);FIGHTING((&ch))=&enemy;
    undead_resists=false;epic_destiny_use(&ch,"3");
    assert(undead_damage==140 && undead_damage_type==DAM_FIRE && GET_HIT((&enemy))==860);
    epic_destiny_test_now+=45;undead_resists=true;epic_destiny_use(&ch,"3");
    assert(undead_damage==70 && GET_HIT((&enemy))==790);
    configure(&ch,DESTINY_SEEKER,1);choose(&ch,3,4);FIGHTING((&ch))=&enemy;
    undead_resists=false;epic_destiny_use(&ch,"3");
    assert(undead_damage==140 && undead_damage_type==DAM_FIRE && GET_HIT((&enemy))==650);
    configure(&ch,DESTINY_SEEKER,1);choose(&ch,3,1);FIGHTING((&ch))=&enemy;
    champion_strikes=0;epic_destiny_use(&ch,"3");
    assert(champion_strikes==1 && champion_strike_bonus==80);
    {
      struct epic_destiny_state next;
      assert(epic_destiny_prepare_choice(&EPIC_DESTINY((&ch)),10,1,4,&next));
      assert(epic_destiny_player_commit(&ch,&next,"test:second-technique")==DESTINY_STORE_COMMITTED);
      epic_destiny_use(&ch,"10");assert(GET_HIT((&enemy))==650);
      epic_destiny_test_now+=60;epic_destiny_use(&ch,"10");
      assert(undead_damage==80 && GET_HIT((&enemy))==570);
      champion_strikes=0;epic_destiny_use(&ch,"3");assert(!champion_strikes);
    }
    FIGHTING((&ch))=NULL;ally.next=NULL;undead_resists=false;
  }
  configure(&ch,DESTINY_TRICKSTER,1);epic_destiny_use(&ch,"4");
  assert(epic_destiny_maneuver(&ch,COMBAT_MANEUVER_TYPE_GRAPPLE)==12);
  assert(!epic_destiny_maneuver(&ch,COMBAT_MANEUVER_TYPE_DISARM));
  epic_destiny_use(&ch,"7");assert(AFF_FLAGGED((&ch),AFF_INVISIBLE));
  epic_destiny_break_invisibility(&ch);assert(!AFF_FLAGGED((&ch),AFF_INVISIBLE));
  epic_destiny_use(&ch,"10");assert(AFF_FLAGGED((&ch),AFF_INVISIBLE));
  epic_destiny_break_invisibility(&ch);assert(!AFF_FLAGGED((&ch),AFF_INVISIBLE));
  assert(epic_destiny_temporary_remaining(&ch)==200);
  SET_FEAT((&ch),FEAT_SNEAK_ATTACK,1);choose(&ch,5,1);
  assert(epic_destiny_sneak_dice(&ch)==3);
  SET_FEAT((&ch),FEAT_SNEAK_ATTACK,0);assert(!epic_destiny_sneak_dice(&ch));
  {
    configure(&ch,DESTINY_DEATH_KNIGHT,0);GET_ALIGNMENT((&ch))=-1000;
    assert(IS_UNDEAD((&ch)) && !IS_LICH((&ch)) && !IS_VAMPIRE((&ch)));
    assert(epic_destiny_bonus(&ch,ED_HP,0)==100 && epic_destiny_bonus(&ch,ED_DR,0)==5);
    assert(epic_destiny_energy_resistance(&ch,DAM_FIRE)==10 && epic_destiny_energy_resistance(&ch,DAM_COLD)==10);
    assert(epic_destiny_save_bonus(&ch,SAVING_WILL,SPELL_MAGIC_MISSILE,CAST_SPELL)==4);
    epic_destiny_use(&ch,"7");assert(epic_destiny_bonus(&ch,ED_AC,BONUS_TYPE_INSIGHT)==4);
    epic_destiny_use(&ch,"8");assert(epic_destiny_bonus(&ch,ED_DR,0)==10 && epic_destiny_temporary_remaining(&ch)==100);
    {
      struct char_data enemy={0};
      SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_HIT((&enemy))=500;GET_POS((&enemy))=POS_STANDING;
      used=action_uses;epic_destiny_use(&ch,"4");
      assert(!EPIC_DESTINY((&ch)).ready[4] && action_uses==used);
      ally.next=ally.next_in_room=&enemy;FIGHTING((&ch))=NULL;undead_resists=false;
      epic_destiny_use(&ch,"4");assert(AFF_FLAGGED((&enemy),AFF_FEAR) && undead_last_save_spell==RACIAL_LICH_FEAR);
      epic_destiny_test_now+=18;epic_destiny_effects_pulse();assert(!enemy.affected);
      epic_destiny_test_now+=72;undead_fear_immune=true;epic_destiny_use(&ch,"4");
      assert(enemy.affected && enemy.affected->modifier==-2 && !AFF_FLAGGED((&enemy),AFF_FEAR));
      assert(undead_last_save_spell==0);
      epic_destiny_test_now+=12;epic_destiny_effects_pulse();assert(!enemy.affected);
      epic_destiny_test_now+=78;undead_fear_immune=false;
      undead_scripted_saves[0]=1;undead_scripted_saves[1]=0;undead_save_count=2;undead_save_index=0;
      epic_destiny_use(&ch,"4");
      assert(undead_save_index==2 && undead_save_spells[0]==RACIAL_LICH_FEAR && undead_save_spells[1]==0);
      assert(enemy.affected && enemy.affected->modifier==-2 && !AFF_FLAGGED((&enemy),AFF_FEAR));
      undead_save_count=undead_save_index=0;
      epic_destiny_test_now+=12;epic_destiny_effects_pulse();assert(!enemy.affected);
      FIGHTING((&ch))=NULL;ally.next=ally.next_in_room=NULL;
    }
    GET_ALIGNMENT((&ch))=1000;
    assert(!IS_UNDEAD((&ch)) && !epic_destiny_effects_eligible(&ch) && !epic_destiny_bonus(&ch,ED_HP,0));
    epic_destiny_effects_pulse();assert(!epic_destiny_temporary_remaining(&ch));
    GET_ALIGNMENT((&ch))=-1000;
    GET_HIT((&ch))=40;FIGHTING((&ally))=&ch;ally.epic_attack_depth=1;
    assert(!epic_destiny_death_knight_survive(&ch,&ch,40,0,true,TYPE_UNDEFINED));
    assert(!epic_destiny_death_knight_survive(&ally,&ch,40,1,false,TYPE_UNDEFINED));
    ally.epic_attack_depth=0;
    assert(!epic_destiny_death_knight_survive(&ally,&ch,40,0,false,TYPE_UNDEFINED));
    legendary_script_depth=1;
    assert(!epic_destiny_death_knight_survive(&ally,&ch,40,0,false,SKILL_HEADBUTT));
    ally.destiny_hostile_depth=1;
    assert(!epic_destiny_death_knight_survive(&ally,&ch,40,0,false,TYPE_UNDEFINED));
    legendary_script_depth=0;mysql_available=false;
    assert(!epic_destiny_death_knight_survive(&ally,&ch,40,0,false,TYPE_UNDEFINED));
    assert(GET_HIT((&ch))==40 && !EPIC_DESTINY((&ch)).ready[10]);
    mysql_available=true;ally.destiny_hostile_depth=0;
    assert(!epic_destiny_death_knight_survive(&ally,&ch,40,1,false,SKILL_HEADBUTT));
    ally.epic_attack_depth=1;
    legendary_script_depth=1;
    assert(!epic_destiny_death_knight_survive(&ally,&ch,40,0,false,TYPE_UNDEFINED));
    legendary_script_depth=0;
    mysql_available=false;
    assert(!epic_destiny_death_knight_survive(&ally,&ch,40,0,false,TYPE_UNDEFINED) && GET_HIT((&ch))==40 && !EPIC_DESTINY((&ch)).ready[10]);
    mysql_available=true;
    assert(epic_destiny_death_knight_survive(&ally,&ch,40,0,false,TYPE_UNDEFINED));
    assert(GET_HIT((&ch))==1 && epic_destiny_bonus(&ch,ED_DR,0)==10 &&
           epic_destiny_temporary_remaining(&ch)==100 && EPIC_DESTINY((&ch)).ready[10]==epic_destiny_now()+600);
    assert(!epic_destiny_death_knight_survive(&ally,&ch,1,0,false,TYPE_UNDEFINED));
    epic_destiny_test_now+=30;epic_destiny_effects_pulse();
    assert(epic_destiny_bonus(&ch,ED_DR,0)==5 && !epic_destiny_temporary_remaining(&ch));
    ally.epic_attack_depth=0;FIGHTING((&ally))=NULL;
  }
  configure(&ch,DESTINY_TRICKSTER,1);
  {
    struct char_data enemy={0};
    SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_HIT((&enemy))=500;GET_POS((&enemy))=POS_STANDING;
    ally.next=&enemy;FIGHTING((&ch))=&enemy;undead_resists=false;champion_strikes=0;
    epic_destiny_use(&ch,"3");
    assert(champion_strikes==1 && champion_strike_bonus==70 && AFF_FLAGGED((&enemy),AFF_BLIND));
    epic_destiny_test_now+=12;epic_destiny_effects_pulse();assert(!enemy.affected);
    configure(&ch,DESTINY_PRIMAL,1);FIGHTING((&ch))=&enemy;champion_strikes=0;
    epic_destiny_use(&ch,"3");
    assert(champion_strikes==1 && champion_strike_bonus==80 && enemy.affected && enemy.affected->destiny_source==609);
    epic_destiny_test_now+=12;epic_destiny_effects_pulse();assert(!enemy.affected);
    FIGHTING((&ch))=NULL;ally.next=NULL;
  }
  {
    struct epic_destiny_state next;
    configure(&ch,DESTINY_PRIMAL,1);next=EPIC_DESTINY((&ch));
    next.choices[1].branch=2;next.choices[1].detail=1;++next.award_sequence;
    assert(epic_destiny_player_commit(&ch,&next,"test:storm-aspect")==DESTINY_STORE_COMMITTED);
    assert(epic_destiny_energy_resistance(&ch,DAM_FIRE)==30);
    assert(!epic_destiny_energy_resistance(&ch,DAM_COLD));
    epic_destiny_use(&ch,"10");ch.epic_spell_depth=1;ch.epic_cast_context=CAST_SPELL;
    ch.epic_spell_context=SPELL_MAGIC_MISSILE;
    assert(epic_destiny_energy_amount(&ch,SPELL_MAGIC_MISSILE,DAM_FIRE,100)==120);
    assert(epic_destiny_energy_amount(&ch,SPELL_MAGIC_MISSILE,DAM_FIRE,INT_MAX)==INT_MAX);
    assert(epic_destiny_energy_amount(&ch,SPELL_MAGIC_MISSILE,DAM_COLD,100)==100);
    assert(epic_destiny_energy_ability_amount(&ch,DAM_FIRE,100)==100); /* spell resolution is not a separate ability */
    ch.epic_spell_depth=0;
    assert(epic_destiny_energy_ability_amount(&ch,DAM_FIRE,100)==120);
    assert(epic_destiny_energy_ability_amount(&ch,DAM_FIRE,INT_MAX)==INT_MAX);
    assert(epic_destiny_energy_ability_amount(&ch,DAM_COLD,100)==100);
    legendary_script_depth=1;assert(epic_destiny_energy_ability_amount(&ch,DAM_FIRE,100)==100);legendary_script_depth=0;
    ch.epic_attack_depth=1;assert(epic_destiny_energy_ability_amount(&ch,DAM_FIRE,100)==100);ch.epic_attack_depth=0;
    ch.epic_reaction_depth=1;assert(epic_destiny_energy_ability_amount(&ch,DAM_FIRE,100)==100);ch.epic_reaction_depth=0;
    ch.epic_spell_depth=1;
    ch.epic_spell_context=WARLOCK_ELDRITCH_BLAST;
    assert(epic_destiny_energy_amount(&ch,WARLOCK_ELDRITCH_CONE,DAM_FIRE,100)==120);
    ch.epic_spell_depth=2;
    assert(epic_destiny_energy_amount(&ch,WARLOCK_ELDRITCH_CONE,DAM_FIRE,100)==100);
    ch.epic_spell_depth=0;
    {
      struct char_data enemy={0};
      SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_HIT((&enemy))=500;GET_POS((&enemy))=POS_STANDING;
      ally.next_in_room=&enemy;FIGHTING((&ch))=NULL;undead_resists=false;
      epic_destiny_use(&ch,"3");
      assert(GET_HIT((&enemy))==380 && undead_damage_type==DAM_FIRE);
      next=EPIC_DESTINY((&ch));next.choices[1].branch=3;next.choices[1].detail=0;
      next.ready[3]=0;++next.award_sequence;
      assert(epic_destiny_player_commit(&ch,&next,"test:earth-aspect")==DESTINY_STORE_COMMITTED);
      epic_destiny_use(&ch,"3");
      assert(GET_HIT((&enemy))==280 && undead_damage_type==DAM_BLUDGEON && GET_POS((&enemy))==POS_SITTING);
      FIGHTING((&ch))=NULL;ally.next_in_room=NULL;
    }
  }
  {
    struct char_data pet={0};struct follow_type follower={0};
    configure(&ch,DESTINY_PRIMAL,1);SET_FEAT((&ch),FEAT_EIDOLON,1);
    pet.player.name=pet.player.short_descr="Eidolon";SET_BIT_AR(MOB_FLAGS((&pet)),MOB_ISNPC);SET_BIT_AR(MOB_FLAGS((&pet)),MOB_EIDOLON);
    SET_BIT_AR(AFF_FLAGS((&pet)),AFF_CHARM);pet.master=&ch;GET_HIT((&pet))=GET_MAX_HIT((&pet))=100;
    GET_POS((&pet))=POS_STANDING;follower.follower=&pet;ch.followers=&follower;
    ally.next=ally.next_in_room=&pet;
    pet_save_ok=false;epic_destiny_interface(&ch,"choice 5 1 Eidolon confirm");
    assert(!EPIC_DESTINY((&ch)).choices[5].branch && GET_MAX_HIT((&pet))==100);
    pet_save_ok=true;epic_destiny_interface(&ch,"choice 5 1 Eidolon confirm");
    assert(EPIC_DESTINY((&ch)).choices[5].branch==1 && *EPIC_DESTINY((&ch)).companion_id);
    assert(GET_MAX_HIT((&pet))==180 && GET_HIT((&pet))==100);
    assert(epic_destiny_bonus(&pet,ED_AC,BONUS_TYPE_NATURALARMOR)==2);
    epic_destiny_companion_refresh(&pet);assert(GET_MAX_HIT((&pet))==180);
    pet.mob_specials.purchased_pet=1;epic_destiny_companion_refresh(&pet);
    assert(GET_MAX_HIT((&pet))==100 && !epic_destiny_bonus(&pet,ED_AC,BONUS_TYPE_NATURALARMOR));
    pet.mob_specials.purchased_pet=0;epic_destiny_companion_refresh(&pet);
    assert(GET_MAX_HIT((&pet))==180 && GET_HIT((&pet))==100);
    GET_HIT((&pet))=170;pet.master=NULL;epic_destiny_companion_refresh(&pet);
    assert(GET_MAX_HIT((&pet))==100 && GET_HIT((&pet))==100);
    ch.followers=NULL;ally.next=ally.next_in_room=NULL;SET_FEAT((&ch),FEAT_EIDOLON,0);
  }
  configure(&ch,DESTINY_DIVINE,2);
  EPIC_DESTINY((&ch)).deity=1;EPIC_DESTINY((&ch)).divine_energy=1;GET_DEITY((&ch))=1;
  assert(epic_destiny_player_checkpoint(&ch));
  GET_HIT((&ch))=GET_HIT((&ally))=20;epic_destiny_use(&ch,"5");
  epic_destiny_test_now+=5;epic_destiny_effects_pulse();assert(GET_HIT((&ally))==20);
  for(used=0;used<5;++used) { epic_destiny_test_now+=used ? 6:1;epic_destiny_effects_pulse(); }
  assert(GET_HIT((&ally))==70 && GET_HIT((&ch))==70 && !ally.affected);
  GET_HIT((&ch))=GET_HIT((&ally))=20;
  epic_destiny_use(&ch,"10");assert(epic_destiny_effect_active(&ch,410));
  epic_destiny_use(&ch,"3 Ally");
  assert(GET_HIT((&ally))==308 && GET_HIT((&ch))==164);
  GET_HIT((&ch))=GET_HIT((&ally))=20;
  epic_destiny_use(&ch,"8 Ally");assert(GET_HIT((&ally))==200 && GET_HIT((&ch))==20);
  configure(&ch,DESTINY_DIVINE,2);GET_DEITY((&ch))=1;
  GET_HIT((&ch))=20;GET_HIT((&ally))=GET_MAX_HIT((&ally));
  epic_destiny_use(&ch,"10");epic_destiny_use(&ch,"3 Ally");
  assert(GET_HIT((&ch))==164 && GET_HIT((&ally))==GET_MAX_HIT((&ally)));
  configure(&ch,DESTINY_DIVINE,3);GET_DEITY((&ch))=1;
  {
    struct char_data enemy={0};
    SET_BIT_AR(MOB_FLAGS((&enemy)),MOB_ISNPC);GET_HIT((&enemy))=500;GET_POS((&enemy))=POS_STANDING;
    FIGHTING((&ch))=&enemy;undead_resists=false;epic_destiny_use(&ch,"3");
    assert(undead_damage==120 && undead_damage_type==DAM_HOLY && GET_HIT((&enemy))==380);
    epic_destiny_use(&ch,"3");assert(GET_HIT((&enemy))==380);
    epic_destiny_test_now+=60;undead_resists=true;epic_destiny_use(&ch,"3");
    assert(undead_damage==60 && GET_HIT((&enemy))==320);undead_resists=false;
    EPIC_DESTINY((&ch)).deity=2;EPIC_DESTINY((&ch)).divine_energy=2;
    EPIC_DESTINY((&ch)).patron_energy[2]=2;GET_DEITY((&ch))=2;
    assert(epic_destiny_player_checkpoint(&ch));epic_destiny_test_now+=60;
    epic_destiny_use(&ch,"3");assert(undead_damage==120 && undead_damage_type==DAM_UNHOLY && GET_HIT((&enemy))==200);
    FIGHTING((&ch))=NULL;
  }
  configure(&ch,DESTINY_DIVINE,3);GET_DEITY((&ch))=1;epic_destiny_use(&ch,"10");
  assert(epic_destiny_weapon_amount(&ch,100)==120 && epic_destiny_weapon_amount(&ch,INT_MAX)==INT_MAX);
  ch.epic_spell_depth=1;ch.epic_cast_context=CAST_SPELL;ch.epic_spell_context=SPELL_MAGIC_MISSILE;
  assert(epic_destiny_cast_amount(&ch,SPELL_MAGIC_MISSILE,100,false)==120);ch.epic_spell_depth=0;
  GET_DEITY((&ch))=0;used=action_uses;epic_destiny_use(&ch,"8");
  assert(action_uses==used && epic_destiny_bonus(&ch,ED_SAVE_RESISTANCE,SAVING_WILL)==2);
  configure(&ch,DESTINY_PRIMAL,1);choose(&ch,5,1);
  {
    struct char_data pet={0};
    SET_BIT_AR(MOB_FLAGS((&pet)),MOB_ISNPC);SET_BIT_AR(MOB_FLAGS((&pet)),MOB_EIDOLON);
    SET_BIT_AR(AFF_FLAGS((&pet)),AFF_CHARM);pet.master=&ch;GET_HIT((&pet))=50;
    strcpy(pet.epic_pet_uuid,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");strcpy(EPIC_DESTINY((&ch)).companion_id,pet.epic_pet_uuid);
    HAS_REAL_FEAT((&ch),FEAT_EIDOLON)=1;
    assert(epic_destiny_companion_eligible(&ch,&pet));pet.master=&ally;assert(!epic_destiny_companion_eligible(&ch,&pet));
    EPIC_DESTINY((&ch)).companion_id[0]=0;
  }
  {
    int warlock_level=CLASS_LEVEL((&ch),CLASS_WARLOCK);
    configure(&ch,DESTINY_SEEKER,6);
    CLASS_LEVEL((&ch),CLASS_WARLOCK)=1;
    assert(epic_destiny_bonus(&ch,ED_PENETRATION,0)==2);
    CLASS_LEVEL((&ch),CLASS_WARLOCK)=0;
    assert(epic_destiny_bonus(&ch,ED_PENETRATION,0)==0);
    CLASS_LEVEL((&ch),CLASS_WARLOCK)=warlock_level;
  }
  configure(&ch,DESTINY_SEEKER,3);choose(&ch,4,1);choose(&ch,7,4);choose(&ch,9,1);
  assert(epic_destiny_bonus(&ch,ED_HP,0)==160 && epic_destiny_bonus(&ch,ED_ATTACK,0)==2);
  check_undead(&ch,&ally);
  check_lycanthrope_passives(&ch);
  check_lycanthrope_abilities(&ch);
  check_destiny_interface();
  check_phase7a_milestones(&ch,&ally);
  check_staged_passive_boundaries(&ch);
  check_mind_path(&ch);
  check_seeker_techniques(&ch,&ally);
  check_seeker_choices(&ch);
  check_creation_path(&ch,&ally);
  check_trickster_path(&ch,&ally);
  check_destiny_spell_resistance(&ch,&ally);
  check_primal_path(&ch);
  check_primal_knockdown_protections(&ch,&ally);
  check_cross_class_paths(&ch);
  epic_destiny_effects_cancel(&ch);affect_remove(&ch,ch.affected);mysql_close(connection.conn);
  puts("PASS: shared destiny bonuses, typed stacking, SQL-first activations, expiry, wards, group ownership, recovery, casting isolation and movement");return 0;
}
