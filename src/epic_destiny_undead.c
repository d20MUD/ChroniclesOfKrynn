#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "handler.h"
#include "interpreter.h"
#include "act.h"
#include "dg_event.h"
#include "actions.h"
#include "spells.h"
#include "fight.h"
#include "mud_event.h"
#include "db.h"
#include "oasis.h"
#include "evolutions.h"
#include "domains_schools.h"
#include "legendary_identity.h"
#include "legendary_techniques.h"
#include "epic_destiny_effects.h"
#include "epic_destiny_player.h"
#include "epic_destiny_runtime.h"

static int character_level(struct char_data *ch) { return MIN(30,GET_LEVEL(ch)); }
int epic_destiny_undead_stat(struct char_data *ch,int stat)
{
  static const int lich[]={0,2,2,6,2,6},vampire[]={6,4,4,2,2,4};
  if(stat<0 || stat>5) return 0;
  if(epic_destiny_undead_level(ch,DESTINY_LICH)) return lich[stat];
  return epic_destiny_undead_level(ch,DESTINY_VAMPIRE) ? vampire[stat]:0;
}
static int permanent_modifier(struct char_data *ch)
{
  int scores[6],i,m=0;
  scores[0]=GET_REAL_STR(ch);scores[1]=GET_REAL_DEX(ch);scores[2]=GET_REAL_CON(ch);
  scores[3]=GET_REAL_INT(ch);scores[4]=GET_REAL_WIS(ch);scores[5]=GET_REAL_CHA(ch);
  for(i=0;i<6;++i) m=MAX(m,(scores[i]+epic_destiny_undead_stat(ch,i)-10)/2);
  return m;
}
static int dc(struct char_data *ch) { return 10+character_level(ch)/2+permanent_modifier(ch); }
int epic_destiny_save_dc(struct char_data *ch) { return dc(ch); }
int epic_destiny_undead_bonus(struct char_data *ch,int benefit,int detail)
{
  int l=epic_destiny_undead_level(ch,DESTINY_LICH),v=epic_destiny_undead_level(ch,DESTINY_VAMPIRE);
  if(!l && !v) return 0;
  if(benefit==ED_HP) return 10+4*character_level(ch);
  if(benefit==ED_AC && detail==BONUS_TYPE_NATURALARMOR) {
    if(l>=3) return 5;
    if(v>=3 && CAN_USE_VAMPIRE_ABILITY(ch)) return v>=10 ? 8:6;
  }
  if(benefit==ED_SAVE_RESISTANCE && l>=9) return 2;
  if(benefit==ED_SKILL) {
    if(v && !CAN_USE_VAMPIRE_ABILITY(ch)) return 0;
    if(detail==ABILITY_PERCEPTION || detail==ABILITY_SENSE_MOTIVE || detail==ABILITY_STEALTH || (v && detail==ABILITY_BLUFF)) return 8;
    if(v>=4 && detail==ABILITY_CLIMB) return 30;
  }
  if(l>=7 && EPIC_DESTINY(ch).choices[7].branch==1 && detail==NECROMANCY && (benefit==ED_DC || benefit==ED_PENETRATION)) return 2;
  return 0;
}
int epic_destiny_undead_sr(struct char_data *ch)
{ return epic_destiny_undead_level(ch,DESTINY_LICH)>=5 ? character_level(ch)+15:0; }
int epic_destiny_undead_resistance(struct char_data *ch,int type)
{
  int v;
  if(type!=DAM_COLD && type!=DAM_ELECTRIC) return 0;
  if(epic_destiny_undead_level(ch,DESTINY_LICH)>=8) return 100;
  v=epic_destiny_undead_level(ch,DESTINY_VAMPIRE);
  return v>=3 && CAN_USE_VAMPIRE_ABILITY(ch) ? (v>=10 ? 20:10):0;
}
int epic_destiny_undead_dr(struct char_data *ch,struct char_data *attacker,struct obj_data *weapon,int type)
{
  struct damage_reduction_type magic={0},silver={0};int l=epic_destiny_undead_level(ch,DESTINY_LICH),v;
  if(l>=3) return l>=8 ? 8:4;
  v=epic_destiny_undead_level(ch,DESTINY_VAMPIRE);
  if(v<3 || !CAN_USE_VAMPIRE_ABILITY(ch)) return 0;
  /* Native bypass categories are ORed. Vampire DR explicitly requires BOTH. */
  magic.bypass_cat[0]=DR_BYPASS_CAT_MAGIC;
  silver.bypass_cat[0]=DR_BYPASS_CAT_MATERIAL;silver.bypass_val[0]=MATERIAL_SILVER;
  if(attacker && weapon_bypasses_dr(weapon,&magic,attacker,type) &&
      (weapon_bypasses_dr(weapon,&silver,attacker,type) || (weapon && GET_OBJ_MATERIAL(weapon)==MATERIAL_ALCHEMAL_SILVER))) return 0;
  return v>=10 ? 15:10;
}
static bool available(struct char_data *ch)
{
  return epic_destiny_effects_eligible(ch) && ch->desc && STATE(ch->desc)==CON_PLAYING &&
    !ch->player_specials->destiny_flush_busy && GET_HIT(ch)>0 && GET_POS(ch)>=POS_FIGHTING &&
    !AFF_FLAGGED(ch,AFF_STUN) && !AFF_FLAGGED(ch,AFF_PARALYZED) && !AFF_FLAGGED(ch,AFF_DAZED);
}
static bool spend(struct char_data *ch,int level,int seconds,bool action)
{
  struct epic_destiny_state next;char uid[33],receipt[64];
  if(!epic_destiny_flush(ch) || !epic_destiny_effects_eligible(ch) || !ch->desc || STATE(ch->desc)!=CON_PLAYING || GET_HIT(ch)<=0 ||
      (action && !available(ch)) ||
      (action && !is_action_available(ch,atSTANDARD,TRUE)) ||
      !epic_destiny_prepare_activation(&EPIC_DESTINY(ch),level,epic_destiny_now(),seconds,&next) || !legendary_uuid_generate(uid)) return false;
  snprintf(receipt,sizeof(receipt),"undead:%s",uid);
  if(epic_destiny_player_commit(ch,&next,receipt)!=DESTINY_STORE_COMMITTED) return false;
  if(action) USE_STANDARD_ACTION(ch);
  return true;
}
static void tagged(struct char_data *ch,struct char_data *target,int source,int spell,int seconds,int location,int modifier,int bit)
{
  struct affected_type af;
  new_affect(&af);af.spell=spell;af.duration=-1;af.bonus_type=BONUS_TYPE_UNDEFINED;
  af.location=location;af.modifier=modifier;af.destiny_source=source;
  af.destiny_expiry=epic_destiny_now()+seconds;af.epic_source=GET_IDNUM(ch);
  if(bit>=0) SET_BIT_AR(af.bitvector,bit);
  affect_to_char(target,&af);
}
static bool saved(struct char_data *ch,struct char_data *vict,int type,int spell)
{ return savingthrow_destiny(ch,vict,type,dc(ch),spell); }
static bool blood_target(struct char_data *ch,struct char_data *vict)
{ return vict && epic_destiny_hostile_target(ch,vict,true) && can_blood_drain_target(ch,vict); }
static void blood_tick(struct char_data *ch,struct char_data *vict,bool constitution)
{
  int amount=epic_destiny_undead_level(ch,DESTINY_VAMPIRE)>=7 ? 10:5,loss;
  if(!constitution) amount=5;
  if(constitution && !saved(ch,vict,SAVING_FORT,ABILITY_BLOOD_DRAIN)) {
    loss=MIN(dice(1,4),MAX(0,GET_CON(vict)-1));
    if(loss) tagged(ch,vict,202,ABILITY_SCORE_DAMAGE,300,APPLY_CON,-loss,-1);
  }
  EPIC_DESTINY(ch).feeding=MAX(0,(int)EPIC_DESTINY(ch).feeding-25);
  epic_destiny_player_checkpoint(ch);
  process_destiny_healing(ch,ch,amount,0,0);
  vict->char_specials.drainKilled=true;
  damage(ch,vict,amount,ABILITY_BLOOD_DRAIN,DAM_BLOOD_DRAIN,FALSE); /* May extract victim: last use. */
}
static int dread_target(struct char_data *ch,struct char_data *vict,void *data)
{
  int duration=*(int *)data;
  if(!epic_destiny_hostile_target(ch,vict,false) || is_immune_fear(ch,vict,FALSE) ||
      is_immune_mind_affecting(ch,vict,FALSE) || saved(ch,vict,SAVING_WILL,RACIAL_LICH_FEAR)) return 0;
  tagged(ch,vict,104,RACIAL_LICH_FEAR,duration,APPLY_NONE,0,AFF_FEAR);do_flee(vict,"",0,0);return 1;
}
static int cooldown(struct char_data *ch,int level,int seconds)
{
  int branch=EPIC_DESTINY(ch).choices[10].branch;
  if(epic_destiny_undead_level(ch,DESTINY_VAMPIRE)>=10 &&
      ((level==2 && branch==1) || (level==6 && branch==2) || (level==5 && branch==3))) return (seconds+1)/2;
  return seconds;
}
static struct char_data *summon(struct char_data *ch,int prototype,int seconds,int flag)
{
  struct char_data *pet=read_mobile(prototype,VIRTUAL);
  if(!pet) return NULL;
  GET_LEVEL(pet)=flag==MOB_C_O_T_N ? MAX(1,character_level(ch)/2):MIN(25,character_level(ch));
  autoroll_mob(pet,TRUE,TRUE);if(flag==MOB_VAMP_SPWN) set_vampire_spawn_feats(pet);char_to_room(pet,IN_ROOM(ch));
  SET_BIT_AR(MOB_FLAGS(pet),flag);SET_BIT_AR(AFF_FLAGS(pet),AFF_CHARM);
  add_follower(pet,ch);pet->destiny_summon_owner=GET_IDNUM(ch);pet->destiny_summon_end=epic_destiny_now()+seconds;
  attach_mud_event(new_mud_event(ePURGEMOB,pet,NULL),seconds RL_SEC);
  return pet;
}
bool epic_destiny_undead_use(struct char_data *ch,const char *argument)
{
  char arg[MAX_INPUT_LENGTH],name[MAX_INPUT_LENGTH],extra[MAX_INPUT_LENGTH],*end;
  struct char_data *vict=NULL;struct obj_data *corpse=NULL;long parsed;int l,v,level,seconds=0,amount,prototype=0,flag=0;
  l=epic_destiny_undead_level(ch,DESTINY_LICH);v=epic_destiny_undead_level(ch,DESTINY_VAMPIRE);
  if(!l && !v) return false;
  argument=one_argument(argument,arg,sizeof(arg));argument=one_argument(argument,name,sizeof(name));one_argument(argument,extra,sizeof(extra));
  if(!*arg) {
    int shown=0;
    send_to_char(ch,"\r\n  \tYDestiny abilities\tn\r\n  Use: \tWdestiny use <level> [target|wolf|bat|return]\tn\r\n");
    if(v) send_to_char(ch,"  Vampire use 1 feeds outside combat.\r\n");
    send_to_char(ch,"\r\n");
    for(level=1;level<=10;++level) if((l && (level==2 || level==4) && l>=level) || (v && (level==1 || level==2 || level==4 || level==5 || level==6 || level==8 || level==9) && v>=level)) {
      send_to_char(ch,"  \tY%d.\tn \tW%s\tn  |  ready in %lld seconds\r\n",level,epic_destiny_reward_name(EPIC_DESTINY(ch).destiny,level),
        (long long)(EPIC_DESTINY(ch).ready[level]>epic_destiny_now() ? EPIC_DESTINY(ch).ready[level]-epic_destiny_now():0));
      ++shown;
    }
    if(!shown) send_to_char(ch,"  No active abilities are currently available.\r\n");
    return true;
  }
  parsed=strtol(arg,&end,10);level=(int)parsed;
  if(*end || parsed<1 || parsed>10 || *extra || (l && level>l) || (v && level>v)) goto invalid;
  if(v && level==8 && !str_cmp(name,"return")) {
    struct affected_type *af,*next;
    for(af=ch->affected;af;af=next) { next=af->next;if(af->destiny_source==208 && af->epic_source==GET_IDNUM(ch)) affect_remove(ch,af); }
    return true;
  }
  if(!available(ch) || (v && !CAN_USE_VAMPIRE_ABILITY(ch))) goto invalid;
  if(v && level==4 && !str_cmp(name,"return") && ch->destiny_form) {
    if(is_action_available(ch,atSTANDARD,TRUE)) { USE_STANDARD_ACTION(ch);wildshape_return(ch); }return true;
  }
  if(l && level==2) {
    if(!*name) vict=FIGHTING(ch);else if(!str_cmp(name,"self")) vict=ch;else vict=get_char_vis(ch,name,NULL,FIND_CHAR_ROOM);
    if(!vict || IN_ROOM(vict)!=IN_ROOM(ch) || !CAN_SEE(ch,vict)) goto invalid;
    if(IS_UNDEAD(vict)) {
      if(vict!=ch && (!is_player_grouped(ch,vict) || IS_NPC(vict))) goto invalid;
      if(GET_HIT(vict)<=0 || GET_HIT(vict)>=GET_MAX_HIT(vict)) goto invalid;
    } else if(!epic_destiny_hostile_target(ch,vict,true)) goto invalid;
    seconds=l>=7 && EPIC_DESTINY(ch).choices[7].branch==2 ? 45:60;
  } else if(l && level==4) {
    if(*name || ROOM_FLAGGED(IN_ROOM(ch),ROOM_PEACEFUL) || ROOM_FLAGGED(IN_ROOM(ch),ROOM_SINGLEFILE)) goto invalid;
    seconds=l>=9 ? 90:120;
  } else if(v && (level==1 || level==2)) {
    vict=*name ? get_char_vis(ch,name,NULL,FIND_CHAR_ROOM):FIGHTING(ch);
    if(!blood_target(ch,vict) || (level==1 && (FIGHTING(ch) || FIGHTING(vict))) ||
        (level==2 && (FIGHTING(ch)!=vict || ch->destiny_drain_end>epic_destiny_now()))) goto invalid;
    seconds=level==1 ? 6:cooldown(ch,2,60);
  } else if(v && level==4) {
    if((str_cmp(name,"wolf") && str_cmp(name,"bat")) || ch->destiny_form || IS_WILDSHAPED(ch) || GET_DISGUISE_RACE(ch) || IS_MORPHED(ch) || HAS_DISGUISE(ch)) goto invalid;
  } else if(v && (level==5 || level==9)) {
    flag=level==5 ? MOB_C_O_T_N:MOB_VAMP_SPWN;
    if(!can_add_follower_by_flag(ch,flag)) goto invalid;
    if(level==9) {
      corpse=get_obj_in_list_vis(ch,name,NULL,world[IN_ROOM(ch)].contents);
      if(!corpse || !IS_CORPSE(corpse) || !corpse->drainKilled || GET_OBJ_VAL(corpse,4)!=0 || GET_OBJ_VAL(corpse,6)<=0 || GET_OBJ_VAL(corpse,7) || IS_HOLY(IN_ROOM(ch))) goto invalid;
      prototype=MOB_CREATE_VAMPIRE_SPAWN;
    } else { if(*name) goto invalid;prototype=MOB_CHILDREN_OF_THE_NIGHT_WOLVES+rand_number(0,2); }
    if(real_mobile(prototype)==NOBODY) goto invalid;
    seconds=cooldown(ch,level,300);
  } else if(v && level==6) {
    vict=get_char_vis(ch,name,NULL,FIND_CHAR_ROOM);
    if(!vict || !IS_NPC(vict) || !IS_LIVING(vict) || !IS_SENTIENT(vict) || has_blindsight(vict) ||
        !CAN_SEE(vict,ch) || AFF_FLAGGED(vict,AFF_CHARM) || AFF_FLAGGED(ch,AFF_CHARM) ||
        GET_LEVEL(vict)>character_level(ch) || circle_follow(vict,ch) ||
        !can_add_follower(ch,GET_MOB_VNUM(vict)) || !epic_destiny_hostile_target(ch,vict,false)) goto invalid;
    seconds=cooldown(ch,6,120);
  } else if(v && level==8) { if(*name) goto invalid;seconds=120; }
  else goto invalid;
  if(!spend(ch,level,seconds,true)) { send_to_char(ch,"The ability is recovering or storage/action confirmation failed.\r\n");return true; }
  if(l && level==2) {
    amount=10+permanent_modifier(ch)+dice(character_level(ch),4)+(l>=5 ? 20:0)+(l>=7 && EPIC_DESTINY(ch).choices[7].branch==2 ? 40:0);
    if(IS_UNDEAD(vict)) process_destiny_healing(ch,vict,amount*2,0,0);
    else {
      if(!paralysis_immunity(vict) && !saved(ch,vict,SAVING_FORT,RACIAL_LICH_TOUCH)) tagged(ch,vict,102,RACIAL_LICH_TOUCH,12,APPLY_NONE,0,AFF_PARALYZED);
      damage(ch,vict,amount,RACIAL_LICH_TOUCH,DAM_NEGATIVE,FALSE);
    }
  } else if(l && level==4) { amount=l>=9 ? 18:12;aoe_effect(ch,RACIAL_LICH_FEAR,dread_target,&amount); }
  else if(level==1) blood_tick(ch,vict,false);
  else if(level==2) { ch->destiny_drain_target=GET_ID(vict);ch->destiny_drain_end=epic_destiny_now()+60;ch->destiny_drain_tick=epic_destiny_now()+6; }
  else if(level==4) {
    struct affected_type *af;ch->destiny_form=1;
    if(!wildshape_engine(ch,name,2)) ch->destiny_form=0;
    else for(af=ch->affected;af;af=af->next) if(af->spell==SKILL_WILDSHAPE) { af->duration=-1;af->destiny_source=204;af->destiny_expiry=EPIC_DESTINY_MAX_TIME;af->epic_source=GET_IDNUM(ch); }
  } else if(level==5 || level==9) {
    if(summon(ch,prototype,level==5 ? 180:600,flag) && corpse) {
      while(corpse->contains) { struct obj_data *item=corpse->contains;obj_from_obj(item);obj_to_room(item,IN_ROOM(ch)); }
      extract_obj(corpse);
    }
  } else if(level==6) {
    if(!MOB_FLAGGED(vict,MOB_NOCHARM) && !AFF_FLAGGED(vict,AFF_MIND_BLANK) && !is_immune_charm(ch,vict,FALSE) &&
        !is_immune_mind_affecting(ch,vict,FALSE) && !mag_resistance(ch,vict,0) && !saved(ch,vict,SAVING_WILL,ABILITY_VAMPIRIC_DOMINATION)) {
      if(vict->master) stop_follower(vict);
      if(FIGHTING(ch)==vict) stop_fighting(ch);
      if(FIGHTING(vict)) stop_fighting(vict);
      add_follower(vict,ch);tagged(ch,vict,206,ABILITY_VAMPIRIC_DOMINATION,60,APPLY_NONE,0,AFF_CHARM);
    }
  } else if(level==8) { tagged(ch,ch,208,SPELL_GASEOUS_FORM,60,APPLY_NONE,0,AFF_IMMATERIAL);tagged(ch,ch,208,SPELL_GASEOUS_FORM,60,APPLY_NONE,0,AFF_LEVITATE); }
  return true;
invalid:
  send_to_char(ch,"That undead destiny use is locked or invalid for your target,\r\nenvironment or current state.\r\n");return true;
}
bool epic_destiny_undead_survive(struct char_data *ch,struct char_data *vict,int amount,unsigned int origin,bool self)
{
  int l=epic_destiny_undead_level(vict,DESTINY_LICH);
  if(l<6 || !ch || ch==vict || self || origin || amount<=0 || GET_HIT(vict)<=0 || amount<GET_HIT(vict)) return false;
  if(!spend(vict,6,l>=10 ? 300:600,false)) return false;
  GET_HIT(vict)=MAX(1,l>=10 ? GET_MAX_HIT(vict):GET_MAX_HIT(vict)/2);
  send_to_char(vict,"Your phylactery flares with power, restoring your body before the lethal blow!\r\n");return true;
}
bool epic_destiny_champion_survive(struct char_data *ch,struct char_data *vict,int amount,unsigned int origin,bool self)
{
  if(!vict || !ch || ch==vict || self || origin || amount<=0 || GET_HIT(vict)<=0 || amount<GET_HIT(vict) ||
      !epic_destiny_effects_eligible(vict) || EPIC_DESTINY(vict).destiny!=DESTINY_CHAMPION ||
      !epic_destiny_ability_available(&EPIC_DESTINY(vict),310) || !spend(vict,10,900,false)) return false;
  GET_HIT(vict)=MAX(1,GET_MAX_HIT(vict)/4);
  send_to_char(vict,"Your legend endures: you rise above the killing blow!\r\n");
  return true;
}
/* These native combat skills call damage directly rather than through hit() or
 * call_magic(). Keep this list limited to IDs audited at their call sites. */
static bool death_knight_direct_skill(int attack_type)
{
  switch(attack_type) {
    case SKILL_BODYSLAM: case SKILL_SHIELD_PUNCH: case SKILL_SHIELD_CHARGE:
    case SKILL_SHIELD_SLAM: case SKILL_HEADBUTT: case SKILL_SAP:
    case SKILL_DIRT_KICK: case SKILL_SPRINGLEAP: case SKILL_GORE: case SKILL_BITE:
    case SKILL_KICK: case SKILL_SLAM: case SKILL_DRAGON_BITE: case SKILL_EARTHSHAKER:
    case SKILL_SWARMING_ICE_RABBIT: case SKILL_FLAMES_OF_PHOENIX: case SKILL_BREATH_OF_WINTER:
    case SKILL_WAVE_OF_ROLLING_EARTH:
    case SKILL_FLOWING_RIVER: case SKILL_SWEEPING_CINDER_STRIKE: case SKILL_RUSH_OF_GALE_SPIRITS:
    case SKILL_CLENCH_OF_NORTH_WIND: case SKILL_BOMB_TOSS: case SKILL_FIST_OF_FOUR_THUNDERS:
    case RACIAL_LICH_TOUCH: case ABILITY_BLOOD_DRAIN: case BLACKGUARD_TOUCH_OF_CORRUPTION:
    case ABILITY_MIRAGE_FLARE: case PSIONIC_ENERGY_RAY:
    case AFFECT_THUNDERBOLT: case AFFECT_ELEMENTAL_RAY: case AFFECT_ELEMENTAL_BLAST:
    case AFFECT_HEAVENLY_FIRE: case AFFECT_ABYSSAL_CLAWS:
      return true;
    default: return false;
  }
}
bool epic_destiny_death_knight_survive(struct char_data *ch,struct char_data *vict,int amount,unsigned int origin,bool self,int attack_type)
{
  /* Committed destiny powers and audited direct combat skills may not have a
   * hit/cast depth. Script, administrative and environmental damage remain excluded. */
  if(!vict || !ch || ch==vict || self || origin || amount<=0 || GET_HIT(vict)<=0 || amount<GET_HIT(vict) ||
      legendary_script_depth || (!ch->epic_attack_depth && !ch->epic_spell_depth && !ch->destiny_hostile_depth && !death_knight_direct_skill(attack_type)) ||
      !epic_destiny_effects_eligible(vict) || EPIC_DESTINY(vict).destiny!=DESTINY_DEATH_KNIGHT ||
      !epic_destiny_ability_available(&EPIC_DESTINY(vict),1110) || !spend(vict,10,600,false)) return false;
  GET_HIT(vict)=1;
  /* Separate marker prevents this reaction from changing the independently
   * tracked Grave Ward cooldown or shortening an existing Grave Ward. */
  epic_destiny_effect_add(vict,vict,1110,30,100);
  send_to_char(vict,"Your dark oath defies the killing blow!\r\n");
  return true;
}
void epic_destiny_undead_slam(struct char_data *ch,struct char_data *vict,bool hit)
{
  struct affected_type *af;
  if(epic_destiny_undead_level(ch,DESTINY_VAMPIRE)<7 || !CAN_USE_VAMPIRE_ABILITY(ch)) return;
  if(!hit) { ch->destiny_slam_target=0;if(available(ch) && blood_target(ch,vict) && spend(ch,7,60,false)) ch->destiny_slam_target=GET_ID(vict);return; }
  if(ch->destiny_slam_target!=GET_ID(vict)) return;
  ch->destiny_slam_target=0;
  if(!IS_LIVING(vict) || AFF_FLAGGED(vict,AFF_DEATH_WARD) || saved(ch,vict,SAVING_WILL,AFFECT_LEVEL_DRAIN)) return;
  for(af=vict->affected;af;af=af->next) if(af->destiny_source==207) { af->destiny_expiry=epic_destiny_now()+60;af->epic_source=GET_IDNUM(ch);return; }
  tagged(ch,vict,207,AFFECT_LEVEL_DRAIN,60,APPLY_SPECIAL,1,-1);vict->char_specials.drainKilled=true;
}
void epic_destiny_undead_cancel(struct char_data *owner)
{
  struct char_data *pet,*next;
  if(!owner) return;
  owner->destiny_drain_end=owner->destiny_drain_tick=owner->destiny_drain_target=0;
  if(owner->destiny_form) wildshape_return(owner);
  owner->destiny_hybrid=0;
  if(IS_NPC(owner) || GET_IDNUM(owner)<=0) return;
  for(pet=character_list;pet;pet=next) { next=pet->next;if(IS_NPC(pet) && pet->destiny_summon_owner==GET_IDNUM(owner)) extract_char(pet); }
}
void epic_destiny_undead_pulse(void)
{
  struct char_data *ch,*next,*owner;
  for(ch=character_list;ch;ch=next) {
    next=ch->next;
    if(!IS_NPC(ch) || !ch->destiny_summon_owner) continue;
    for(owner=character_list;owner;owner=owner->next) if(!IS_NPC(owner) && GET_IDNUM(owner)==ch->destiny_summon_owner) break;
    if(!owner || !owner->desc || STATE(owner->desc)!=CON_PLAYING || !epic_destiny_undead_level(owner,DESTINY_VAMPIRE) || ch->master!=owner || ch->destiny_summon_end<=epic_destiny_now()) extract_char(ch);
  }
  for(ch=character_list;ch;ch=next) {
    next=ch->next;while(next && IS_NPC(next)) next=next->next;
    if(ch->destiny_form && epic_destiny_undead_level(ch,DESTINY_VAMPIRE)<4 &&
       (!epic_destiny_effects_eligible(ch) || EPIC_DESTINY(ch).destiny!=DESTINY_LYCANTHROPE || !EPIC_DESTINY(ch).choices[1].branch || GET_HIT(ch)<=0 || !ch->desc || STATE(ch->desc)!=CON_PLAYING)) wildshape_return(ch);
    if(ch->destiny_hybrid && (!epic_destiny_effects_eligible(ch) || EPIC_DESTINY(ch).destiny!=DESTINY_LYCANTHROPE || !EPIC_DESTINY(ch).choices[1].branch || GET_HIT(ch)<=0 || !ch->desc || STATE(ch->desc)!=CON_PLAYING)) ch->destiny_hybrid=0;
    if(IS_NPC(ch) || !epic_destiny_undead_level(ch,DESTINY_VAMPIRE) || !ch->desc || STATE(ch->desc)!=CON_PLAYING || GET_HIT(ch)<=0) continue;
    if(ch->destiny_drain_end) {
      struct char_data *vict=FIGHTING(ch);
      if(ch->destiny_drain_end<epic_destiny_now() || !vict || GET_ID(vict)!=ch->destiny_drain_target || !CAN_USE_VAMPIRE_ABILITY(ch) || !blood_target(ch,vict)) ch->destiny_drain_end=0;
      else if(ch->destiny_drain_tick<=epic_destiny_now()) { ch->destiny_drain_tick=epic_destiny_now()+6;blood_tick(ch,vict,true); }
    }
    if(!ch->destiny_undead_tick) ch->destiny_undead_tick=epic_destiny_now()+6;
    if(ch->destiny_undead_tick<=epic_destiny_now()) {
      int v=epic_destiny_undead_level(ch,DESTINY_VAMPIRE);
      ch->destiny_undead_tick=epic_destiny_now()+6;
      if(EPIC_DESTINY(ch).feeding<=100 && !ch->player_specials->destiny_sql_uncertain) { ++EPIC_DESTINY(ch).feeding;epic_destiny_player_checkpoint(ch); }
      if(v>=3 && CAN_USE_VAMPIRE_ABILITY(ch)) process_destiny_healing(ch,ch,v>=8 ? 8:5,0,0);
    }
  }
}

void epic_destiny_undead_check_equipment(struct char_data *ch)
{
  int slot;struct obj_data *obj;
  if(!ch || IS_NPC(ch) || !ch->desc || STATE(ch->desc)!=CON_PLAYING || ch->legendary_serializing || !epic_destiny_player_valid(ch,NULL,0)) return;
  for(slot=0;slot<NUM_WEARS;++slot) if((obj=GET_EQ(ch,slot)) && !epic_destiny_undead_item_allowed(ch,obj)) {
    obj_to_char(unequip_char(ch,slot),ch);
    send_to_char(ch,"An item's Lich/Vampire restriction conflicts with your current destiny identity; it has been moved to your inventory.\r\n");
  }
}

/* Alignment changes can invalidate gear already worn. Use the same rules as
 * equip_char and retain the item in inventory rather than dropping it. */
void epic_destiny_death_knight_check_equipment(struct char_data *ch)
{
  int slot;struct obj_data *obj;
  if(!ch || IS_NPC(ch) || GET_LEVEL(ch)>=LVL_IMPL || !ch->desc ||
      STATE(ch->desc)!=CON_PLAYING || ch->legendary_serializing) return;
  for(slot=0;slot<NUM_WEARS;++slot) if((obj=GET_EQ(ch,slot)) && invalid_align(ch,obj)) {
    obj_to_char(unequip_char(ch,slot),ch);
    send_to_char(ch,"An item no longer matches your alignment and has been moved to your inventory.\r\n");
  }
}
