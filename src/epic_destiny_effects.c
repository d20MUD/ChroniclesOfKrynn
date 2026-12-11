#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "spells.h"
#include "handler.h"
#include "fight.h"
#include "dg_scripts.h"
#include "db.h"
#include "legendary_effects.h"
#include "legendary_techniques.h"
#include "epic_feats.h"
#include "epic_destiny_player.h"
#include "epic_destiny_runtime.h"
#include "epic_destiny_effects.h"
#include "epic_destiny_ui.h"

/* Mark only audited hostile packets, retaining the native damage result.
 * Damage callbacks can extract the attacker, so unwind only a live actor. */
int epic_destiny_hostile_packet(struct char_data *ch,struct char_data *vict,
    int amount,int attack_type,int damage_type,int offhand)
{
  long id=GET_ID(ch);
  int result;
  ++ch->destiny_hostile_depth;
  result=damage(ch,vict,amount,attack_type,damage_type,offhand);
  if(find_char(id)==ch) --ch->destiny_hostile_depth;
  return result;
}
bool epic_destiny_effects_eligible(struct char_data *ch)
{
  return ch && !IS_NPC(ch) && ch->player_specials && GET_LEVEL(ch)>=1 && GET_LEVEL(ch)<LVL_IMMORT &&
    !ch->player_specials->destiny_sql_uncertain && !ch->player_specials->destiny_respec_pending &&
    epic_destiny_player_valid(ch,NULL,0) && EPIC_DESTINY(ch).destiny &&
    (EPIC_DESTINY(ch).destiny!=DESTINY_DEATH_KNIGHT || IS_EVIL(ch)) &&
    epic_destiny_level(EPIC_DESTINY(ch).xp)>0;
}
/* A device focus must be an implement, not just any object held in a hand.
 * Include native bard and wizard implements as well as magic devices. */
static bool device_implement(struct obj_data *obj)
{
  if(!obj) return false;
  switch(GET_OBJ_TYPE(obj)) {
    case ITEM_WAND:case ITEM_STAFF:case ITEM_SPELLBOOK:case ITEM_INSTRUMENT:return true;
    case ITEM_WEAPON:return GET_OBJ_VAL(obj,0)==WEAPON_TYPE_QUARTERSTAFF;
    default:return false;
  }
}
bool epic_destiny_focus_eligible(struct char_data *ch)
{
  int branch;
  if(!epic_destiny_effects_eligible(ch) || EPIC_DESTINY(ch).destiny!=DESTINY_CREATION) return false;
  branch=EPIC_DESTINY(ch).choices[1].branch;
  if(branch==1) {
    struct obj_data *weapon=GET_EQ(ch,WEAR_WIELD_1);
    if(!weapon) weapon=GET_EQ(ch,WEAR_WIELD_2H);
    if(!weapon) weapon=GET_EQ(ch,WEAR_WIELD_OFFHAND);
    return !weapon || GET_OBJ_TYPE(weapon)==ITEM_WEAPON || GET_OBJ_TYPE(weapon)==ITEM_FIREWEAPON;
  }
  if(branch==2) return GET_EQ(ch,WEAR_BODY) && GET_OBJ_TYPE(GET_EQ(ch,WEAR_BODY))==ITEM_ARMOR;
  if(branch==3) return device_implement(GET_EQ(ch,WEAR_HOLD_1)) || device_implement(GET_EQ(ch,WEAR_HOLD_2)) ||
    device_implement(GET_EQ(ch,WEAR_HOLD_2H)) || device_implement(GET_EQ(ch,WEAR_WIELD_1)) || device_implement(GET_EQ(ch,WEAR_WIELD_OFFHAND)) ||
    device_implement(GET_EQ(ch,WEAR_WIELD_2H));
  return false;
}
bool epic_destiny_companion_candidate(struct char_data *owner,struct char_data *pet)
{
  return epic_destiny_effects_eligible(owner) && pet && IS_NPC(pet) && pet->master==owner &&
    !pet->mob_specials.purchased_pet &&
    AFF_FLAGGED(pet,AFF_CHARM) && GET_HIT(pet)>0 &&
    ((MOB_FLAGGED(pet,MOB_EIDOLON) && HAS_REAL_FEAT(owner,FEAT_EIDOLON)) ||
     (get_animal_companion_mob(owner)==pet && HAS_REAL_FEAT(owner,FEAT_ANIMAL_COMPANION)) ||
     (is_dragon_rider_mount(pet) && CLASS_LEVEL(owner,CLASS_DRAGONRIDER)>0));
}
bool epic_destiny_companion_eligible(struct char_data *owner,struct char_data *pet)
{
  return epic_destiny_companion_candidate(owner,pet) && EPIC_DESTINY(owner).destiny==DESTINY_PRIMAL &&
    epic_destiny_ability_available(&EPIC_DESTINY(owner),605) && EPIC_DESTINY(owner).choices[5].branch==1 &&
    *pet->epic_pet_uuid && !strcmp(pet->epic_pet_uuid,EPIC_DESTINY(owner).companion_id);
}
void epic_destiny_companion_refresh(struct char_data *pet)
{
  bool eligible;
  if(!pet || !IS_NPC(pet)) return;
  eligible=epic_destiny_companion_eligible(pet->master,pet);
  if(eligible==pet->destiny_companion_hp_applied) return;
  GET_MAX_HIT(pet)+=eligible ? 80:-80;
  pet->destiny_companion_hp_applied=eligible;
  if(GET_MAX_HIT(pet)<1) GET_MAX_HIT(pet)=1;
  if(GET_HIT(pet)>GET_MAX_HIT(pet)) GET_HIT(pet)=GET_MAX_HIT(pet);
}
static int primal_energy(struct char_data *ch)
{
  if(!epic_destiny_effects_eligible(ch) || EPIC_DESTINY(ch).destiny!=DESTINY_PRIMAL ||
      EPIC_DESTINY(ch).choices[1].branch!=2) return 0;
  switch(EPIC_DESTINY(ch).choices[1].detail) {
    case 1:return DAM_FIRE;case 2:return DAM_COLD;case 3:return DAM_ELECTRIC;default:return 0;
  }
}
int epic_destiny_energy_resistance(struct char_data *ch,int type)
{
  if(primal_energy(ch)==type && type) return epic_destiny_level(EPIC_DESTINY(ch).xp)>=6 ? 30:15;
  if(epic_destiny_effects_eligible(ch) && EPIC_DESTINY(ch).destiny==DESTINY_DEATH_KNIGHT &&
      epic_destiny_ability_available(&EPIC_DESTINY(ch),1105) && (type==DAM_FIRE || type==DAM_COLD)) return 10;
  return 0;
}
int epic_destiny_sneak_dice(struct char_data *ch)
{
  return epic_destiny_effects_eligible(ch) && EPIC_DESTINY(ch).destiny==DESTINY_TRICKSTER &&
    epic_destiny_ability_available(&EPIC_DESTINY(ch),705) && EPIC_DESTINY(ch).choices[5].branch==1 &&
    HAS_FEAT(ch,FEAT_SNEAK_ATTACK)>0 ? 3:0;
}
static struct char_data *effect_owner(struct affected_type *af)
{
  struct char_data *owner;int milestone;
  if(af->destiny_source < -(DESTINY_LYCANTHROPE*100+10) ||
      af->destiny_source > DESTINY_LYCANTHROPE*100+10 || !af->destiny_source) return NULL;
  milestone=abs(af->destiny_source);
  for(owner=character_list;owner;owner=owner->next)
    if(!IS_NPC(owner) && GET_IDNUM(owner)==af->epic_source && owner->desc &&
        STATE(owner->desc)==CON_PLAYING && GET_HIT(owner)>0 &&
        epic_destiny_effects_eligible(owner) &&
        (milestone!=1209 || owner->destiny_form || owner->destiny_hybrid) &&
        epic_destiny_has_milestone(&EPIC_DESTINY(owner),milestone)) return owner;
  return NULL;
}
static int active_tier(struct char_data *ch,int milestone,int variant)
{
  struct affected_type *af;int tier=0;
  for(af=ch->affected;af;af=af->next)
    if(af->spell==AFFECT_EPIC_DESTINY && af->destiny_source==milestone &&
        (!variant || af->destiny_variant==variant) && af->destiny_expiry>epic_destiny_now() && effect_owner(af)) tier=MAX(tier,af->destiny_tier);
  return tier;
}
static int active(struct char_data *ch,int milestone) { return active_tier(ch,milestone,0)>0; }
bool epic_destiny_effect_active(struct char_data *ch,int milestone) { return ch && active(ch,milestone); }
int epic_destiny_death_knight_insight(struct char_data *ch,bool damage)
{
  if(!epic_destiny_effects_eligible(ch) || EPIC_DESTINY(ch).destiny!=DESTINY_DEATH_KNIGHT) return 0;
  return damage ? (active(ch,1107) ? 4:0):2;
}
void epic_destiny_champion_debuff(struct char_data *ch,struct char_data *vict)
{
  struct affected_type af,*at,*next;int source,seconds;bool blind=false;
  if(!ch || !vict || !epic_destiny_effects_eligible(ch)) return;
  if(EPIC_DESTINY(ch).destiny==DESTINY_LYCANTHROPE && !ch->destiny_form && !ch->destiny_hybrid) return;
  if(EPIC_DESTINY(ch).destiny==DESTINY_CHAMPION && epic_destiny_ability_available(&EPIC_DESTINY(ch),309))
    source=309,seconds=12;
  else if(EPIC_DESTINY(ch).destiny==DESTINY_PRIMAL && EPIC_DESTINY(ch).choices[1].branch==1 &&
      epic_destiny_ability_available(&EPIC_DESTINY(ch),609)) source=609,seconds=12;
  else if(EPIC_DESTINY(ch).destiny==DESTINY_LYCANTHROPE && active(ch,1203) && epic_destiny_ability_available(&EPIC_DESTINY(ch),1209)) source=1209,seconds=12;
  else if(EPIC_DESTINY(ch).destiny==DESTINY_TRICKSTER && epic_destiny_ability_available(&EPIC_DESTINY(ch),703)) {
    source=703;seconds=epic_destiny_ability_available(&EPIC_DESTINY(ch),709) ? 12:6;blind=true;
    if(!can_blind(vict)) return;
  } else return;
  if(savingthrow_destiny(ch,vict,SAVING_FORT,epic_destiny_save_dc(ch),0)) return;
  for(at=vict->affected;at;at=next) {
    next=at->next;
    if(at->spell==AFFECT_EPIC_DESTINY && at->destiny_source==source) affect_remove(vict,at);
  }
  new_affect(&af);af.spell=AFFECT_EPIC_DESTINY;af.duration=-1;
  if(blind) SET_BIT_AR(af.bitvector,AFF_BLIND);
  else { af.location=APPLY_HITROLL;af.modifier=-2; }
  af.destiny_source=source;
  af.epic_source=GET_IDNUM(ch);af.destiny_expiry=epic_destiny_now()+seconds;
  affect_to_char(vict,&af);
}
/* The caller has already resolved Mind Lance's single Will save. */
void epic_destiny_mind_lance_debuff(struct char_data *ch,struct char_data *vict)
{
  struct affected_type af,*at,*next;
  if(!ch || !vict || !epic_destiny_effects_eligible(ch) ||
      EPIC_DESTINY(ch).destiny!=DESTINY_MIND ||
      !epic_destiny_ability_available(&EPIC_DESTINY(ch),809)) return;
  for(at=vict->affected;at;at=next) {
    next=at->next;
    if(at->spell==AFFECT_EPIC_DESTINY && at->destiny_source==809) affect_remove(vict,at);
  }
  new_affect(&af);af.spell=AFFECT_EPIC_DESTINY;af.duration=-1;
  af.location=APPLY_HITROLL;af.modifier=-2;af.destiny_source=809;
  af.epic_source=GET_IDNUM(ch);af.destiny_expiry=epic_destiny_now()+12;
  affect_to_char(vict,&af);
}
static int discovery(struct epic_destiny_state *s,int which)
{
  static const int slots[]={1,4,7};int i,value=0;
  for(i=0;i<3;++i) if(s->choices[slots[i]].branch==which)
    value=(epic_destiny_level(s->xp)>=9 && s->choices[9].branch==i+1) ? 2 : 1;
  return value;
}
int epic_destiny_bonus(struct char_data *ch,enum destiny_benefit what,int detail)
{
  struct epic_destiny_state *s;int d,b,t,v=0;
  if(!ch) return 0;
  if(IS_NPC(ch)) return what==ED_AC && detail==BONUS_TYPE_NATURALARMOR &&
    epic_destiny_companion_eligible(ch->master,ch) ? 2:0;
  /* Group buffs also benefit unenrolled and below-30 living players. */
  if(what==ED_AC && detail==BONUS_TYPE_INSIGHT && active(ch,907)) v=2;
  if(what==ED_AC && detail==BONUS_TYPE_DEFLECTION && active_tier(ch,405,1)) v=active_tier(ch,405,1)>=9 ? 4:2;
  if(what==ED_ATTACK && active_tier(ch,405,3)) v=active_tier(ch,405,3)>=9 ? 4:2;
  if(what==ED_SAVE_RESISTANCE && active(ch,907)) v=2;
  if(what==ED_SAVE_RESISTANCE && active(ch,408)) v=MAX(v,4);
  if(!epic_destiny_effects_eligible(ch)) return v;
  s=&EPIC_DESTINY(ch);d=epic_destiny_level(s->xp);b=s->choices[1].branch;t=d>=6 ? 4:2;
  if(s->destiny==DESTINY_LICH || s->destiny==DESTINY_VAMPIRE) return MAX(v,epic_destiny_undead_bonus(ch,what,detail));
  switch(s->destiny) {
    case DESTINY_CHAMPION:
      if(what==ED_HP && d>=2) v+=120;
      if(what==ED_ATTACK && b==1) v+=t;
      if(what==ED_DAMAGE) v+=(b==1 ? t*2:0)+(d>=7 ? 8:0);
      if(what==ED_AC && ((b==2 && detail==BONUS_TYPE_INSIGHT) || (b==3 && detail==BONUS_TYPE_DODGE))) v=MAX(v,t);
      if(what==ED_DR && b==2) v=MAX(v,d>=6 ? 6:3);
      if(what==ED_WALK_PERCENT && b==3) v=d>=6 ? 40:20;
      if(what==ED_SKILL && d>=4 && detail==ABILITY_ACROBATICS) v=10;
      if(what==ED_MANEUVER && d>=4) v=4;
      if(active(ch,308)) { if(what==ED_DR) v=15;if(what==ED_SAVE_RESISTANCE) v=MAX(v,4); }
      break;
    case DESTINY_DIVINE:
      t=d>=9 ? 4:2;
      if(what==ED_AC && detail==BONUS_TYPE_DEFLECTION && b==1) v=MAX(v,t);
      if(what==ED_HEAL_PERCENT && b==2) v=d>=9 ? 20:10;
      if(what==ED_ATTACK) v+=(b==3 ? t:0)+(d>=4 && s->choices[4].branch==1 ? 2:0);
      if(what==ED_DAMAGE) v+=(b==3 ? t*2:0)+(d>=4 && s->choices[4].branch==1 ? 6:0);
      if(what==ED_SAVE_RESISTANCE && d>=2) v=MAX(v,2);
      if(d>=4 && s->choices[4].branch==2 && epic_destiny_casting_eligible(ch,0,true)) {
        if(what==ED_PENETRATION) v+=2;
        if(what==ED_DAMAGE_PERCENT) v=10;
      }
      if(active(ch,410)) {
        if(b==1 && what==ED_DR) v=15;
        if(b==3 && (what==ED_DAMAGE_PERCENT || what==ED_WEAPON_PERCENT)) v=20;
      }
      break;
    case DESTINY_ARCHMAGE:
      if(b==1 && !epic_destiny_casting_eligible(ch,s->choices[1].detail,false)) b=0;
      if(what==ED_SKILL && d>=5 && detail==ABILITY_CONCENTRATION) v=8;
      if(what==ED_DC && b==1 && detail==s->choices[1].detail) v+=d>=6 ? 2:1;
      if(what==ED_PENETRATION) {
        if(b==1 && detail==s->choices[1].detail) v+=d>=6 ? 4:2;
        if(b==2) v+=d>=6 ? 2:1;
        if(d>=7) v+=4;
      }
      if(active(ch,503) && (what==ED_DAMAGE_PERCENT || what==ED_HEAL_PERCENT)) v=active_tier(ch,503,0)>=9 ? 25:15;
      if(active(ch,510)) {
        if(what==ED_AC && detail==BONUS_TYPE_INSIGHT) v=MAX(v,4);
        if(b==2 || (b==1 && detail==s->choices[1].detail)) {
          if(what==ED_DC) v+=2;
          if(what==ED_DAMAGE_PERCENT || what==ED_HEAL_PERCENT) v=MAX(v,b==1 ? 30:20);
        }
      }
      break;
    case DESTINY_PRIMAL:
      if(what==ED_HP) v+=(d>=2 ? 80:0)+(d>=5 && s->choices[5].branch==2 ? 80:0);
      if(what==ED_ATTACK && b==1) v+=t;
      if(what==ED_DAMAGE && b==1) v+=t*2;
      if(what==ED_AC && detail==BONUS_TYPE_NATURALARMOR) v=MAX(v,MAX(b==3 ? t:0,d>=5 && s->choices[5].branch==2 ? 2:0));
      if(what==ED_DR && b==3) v=MAX(v,d>=6 ? 6:3);
      if(what==ED_WALK_PERCENT && d>=7) v=30;
      if(what==ED_SKILL && d>=7 && detail==ABILITY_SURVIVAL) v=10;
      if(active(ch,608) && what==ED_DR) v=15;
      if(active(ch,610)) {
        if(b==1 && what==ED_ATTACK) v+=4;
        if(b==1 && what==ED_DAMAGE) v+=12;
        if(b==3 && what==ED_DR) v=15;
        if(b==3 && what==ED_SAVE_RESISTANCE) v=MAX(v,4);
      }
      break;
    case DESTINY_TRICKSTER:
      if(what==ED_ATTACK && b==1) v+=t;
      if(what==ED_DAMAGE) v+=(b==1 ? t*2:0)+(d>=5 && s->choices[5].branch==2 ? 8:0);
      if(what==ED_AC && detail==BONUS_TYPE_DODGE) v+=(b==3 ? t:0)+(d>=2 ? 3:0);
      if(what==ED_SAVE_RESISTANCE && d>=2 && detail==SAVING_REFL) v=MAX(v,3);
      if(what==ED_SKILL && ((b==2 && (detail==ABILITY_BLUFF || detail==ABILITY_STEALTH)) || (b==3 && detail==ABILITY_ACROBATICS))) v=d>=6 ? 16:8;
      if(what==ED_MANEUVER && active(ch,704)) v=12;
      if(active(ch,708)) { if(what==ED_DR) v=15;if(what==ED_SAVE_INSIGHT && detail==SAVING_REFL) v=4; }
      break;
    case DESTINY_MIND:
      if(what==ED_PENETRATION && b==1) v+=t;
      if(what==ED_AC && b==2 && detail==BONUS_TYPE_INSIGHT) v=MAX(v,t);
      if(what==ED_SAVE_INSIGHT && b==3 && detail==SAVING_WILL) v=MAX(v,t);
      if(what==ED_SKILL && d>=4 && (detail==ABILITY_PERCEPTION || detail==ABILITY_SENSE_MOTIVE)) v=12;
      if(what==ED_SKILL && d>=7 && detail==ABILITY_CONCENTRATION) v=10;
      if(active(ch,810)) {
        if(what==ED_DC) v+=2;
        if(what==ED_PENETRATION) v+=4;
        if(what==ED_AC && detail==BONUS_TYPE_INSIGHT) v=MAX(v,4);
      }
      break;
    case DESTINY_CREATION:
      if(what==ED_SKILL && d>=4 && ((detail>=ABILITY_CRAFT_WOODWORKING && detail<=ABILITY_CRAFT_COOKING) || detail==ABILITY_DISABLE_DEVICE || detail==ABILITY_USE_MAGIC_DEVICE)) v=10;
      if(epic_destiny_focus_eligible(ch)) {
        t=d>=5 ? 2:1;
        if(what==ED_HP && d>=2) v+=80;
        if(what==ED_SAVE_RESISTANCE && d>=2) v=MAX(v,d>=9 ? 4:2);
        if(what==ED_DR && d>=9) v=8;
        if(what==ED_ATTACK && b==1) v+=t*2;
        if(what==ED_DAMAGE && b==1) v+=t*6;
        if(what==ED_AC && b==2 && detail==BONUS_TYPE_NATURALARMOR) v=MAX(v,t*3);
        if(what==ED_PENETRATION && b==3) v+=t*2;
        if(what==ED_DAMAGE_PERCENT && b==3) v=t*10;
        if(active(ch,910)) {
          if(what==ED_ATTACK && b==1) v+=4;
          if(what==ED_DAMAGE && b==1) v+=12;
          if(what==ED_DR && b==2) v=15;
          if(what==ED_AC && b==2 && detail==BONUS_TYPE_DEFLECTION) v=MAX(v,4);
          if(what==ED_DAMAGE_PERCENT && b==3) v=30;
          if(what==ED_DC && b==3) v+=2;
        }
      }
      break;
    case DESTINY_SEEKER:
      if(what==ED_ATTACK) v+=2*discovery(s,1);
      if(what==ED_DAMAGE) v+=4*discovery(s,1);
      if(what==ED_HP) v+=80*discovery(s,3);
      if(what==ED_AC && detail==BONUS_TYPE_INSIGHT) v=MAX(v,2*discovery(s,2));
      if(what==ED_SAVE_RESISTANCE) v=MAX(v,2*discovery(s,4));
      if(what==ED_SAVE_INSIGHT && d>=2 && (detail==SAVING_FORT || detail==SAVING_REFL || detail==SAVING_WILL)) v=MAX(v,2);
      if(what==ED_SKILL && (detail==ABILITY_PERCEPTION || detail==ABILITY_SPELLCRAFT || detail==ABILITY_USE_MAGIC_DEVICE)) v=8*discovery(s,5);
      if(what==ED_PENETRATION && epic_destiny_casting_eligible(ch,0,false)) v+=2*discovery(s,6);
      if(active(ch,1008)) {
        if(s->choices[8].branch==1 && what==ED_AC && detail==BONUS_TYPE_DODGE) v+=4;
        if(s->choices[8].branch==2 && what==ED_SAVE_RESISTANCE) v=MAX(v,6);
        if(s->choices[8].branch==3 && what==ED_SKILL && detail==ABILITY_ACROBATICS) v=MAX(v,10);
      }
      break;
    case DESTINY_LYCANTHROPE:
      /* No heritage benefits while the rank-one choice is pending. */
      if(!b || (!ch->destiny_form && !ch->destiny_hybrid)) break;
      if(what==ED_ATTACK) v+=(d>=6 ? 4:2)+(active(ch,1210) ? 4:0);
      if(what==ED_DAMAGE) v+=(d>=6 ? 8:4)+(active(ch,1210) ? 12:0)+(active(ch,1203) ? (d>=9 ? 80:40):0);
      if(what==ED_HP_PERCENT && active(ch,1202)) v=50;
      if(what==ED_AC && detail==BONUS_TYPE_NATURALARMOR && d>=4) v=MAX(v,d>=8 ? 6:4);
      if(what==ED_DR && d>=4) v=MAX(v,active(ch,1210) ? 15:d>=8 ? 8:5);
      if(what==ED_SAVE_RESISTANCE && d>=5) v=MAX(v,d>=8 ? 4:2);
      if(what==ED_SAVE_INSIGHT && d>=6 && b==1 && detail==SAVING_FORT) v=MAX(v,4);
      if(what==ED_SKILL) {
        if(detail==ABILITY_PERCEPTION) v=MAX(v,d>=5 ? 12:8);
        if(d>=5 && detail==ABILITY_SURVIVAL) v=MAX(v,8);
        if(d>=6 && ((b==2 && detail==ABILITY_STEALTH) || (b==3 && detail==ABILITY_ACROBATICS))) v=MAX(v,4);
        if(d>=6 && b==4 && detail==ABILITY_SURVIVAL) v=MAX(v,12);
      }
      break;
    case DESTINY_DEATH_KNIGHT:
      if(what==ED_HP && d>=2) v+=100;
      if(what==ED_DR && d>=2) v=MAX(v,(active(ch,1108) || active(ch,1110)) ? 10:5);
      if(active(ch,1107) && what==ED_AC && detail==BONUS_TYPE_INSIGHT) v=MAX(v,4);
      break;
    default:break; /* Undead identity/traits are deliberately phase 4. */
  }
  return v;
}
void epic_destiny_effect_add(struct char_data *owner,struct char_data *target,int milestone,int seconds,int pool)
{
  struct affected_type af,*at,*next;
  if(!epic_destiny_effects_eligible(owner) || !target || IS_NPC(target) || seconds<=0 || seconds>86400 ||
      pool<0 || pool>1000000 || !epic_destiny_ability_available(&EPIC_DESTINY(owner),milestone)) return;
  /* Pool and buff markers are separate, so replacing a ward never strips DR
   * or another benefit associated with its original activation. */
  if(pool && epic_destiny_temporary_remaining(target)>=pool) pool=0;
  for(at=target->affected;at;at=next) {
    next=at->next;
    if(at->spell!=AFFECT_EPIC_DESTINY) continue;
    if(pool && at->destiny_pool) at->destiny_pool=0;
    if(at->destiny_source==milestone && at->epic_source==GET_IDNUM(owner)) affect_remove(target,at);
  }
  memset(&af,0,sizeof(af));af.spell=AFFECT_EPIC_DESTINY;af.duration=-1;
  af.destiny_source=milestone;af.epic_source=GET_IDNUM(owner);
  if(milestone==707 || milestone==710) SET_BIT_AR(af.bitvector,AFF_INVISIBLE);
  af.destiny_variant=EPIC_DESTINY(owner).choices[1].branch;af.destiny_tier=epic_destiny_level(EPIC_DESTINY(owner).xp);
  if(milestone==405 && af.destiny_variant==2) af.destiny_next_tick=epic_destiny_now()+6;
  af.destiny_expiry=epic_destiny_now()+seconds;
  affect_to_char(target,&af);
  if(pool) { memset(af.bitvector,0,sizeof(af.bitvector));af.destiny_source=-milestone;af.destiny_pool=pool;affect_to_char(target,&af); }

}
void epic_destiny_break_invisibility(struct char_data *ch)
{
  struct affected_type *af,*next;
  if(!ch) return;
  for(af=ch->affected;af;af=next) {
    next=af->next;
    if(af->spell==AFFECT_EPIC_DESTINY && (af->destiny_source==707 || af->destiny_source==710))
      affect_remove(ch,af);
  }
}
int epic_destiny_temporary_remaining(struct char_data *ch)
{
  struct affected_type *af;int pool=0;
  if(!ch || IS_NPC(ch)) return 0;
  for(af=ch->affected;af;af=af->next) if(af->spell==AFFECT_EPIC_DESTINY && af->destiny_expiry>epic_destiny_now() && effect_owner(af)) pool=MAX(pool,af->destiny_pool);
  return pool;
}
int epic_destiny_temporary_absorb(struct char_data *ch,int damage)
{
  struct affected_type *af;int amount;
  if(damage<=0) return damage;
  for(af=ch->affected;af;af=af->next) if(af->spell==AFFECT_EPIC_DESTINY && af->destiny_expiry>epic_destiny_now() && af->destiny_pool>0 && effect_owner(af)) {
    amount=MIN(damage,af->destiny_pool);af->destiny_pool-=amount;return damage-amount;
  }
  return damage;
}
static void destiny_remove(struct char_data *ch,struct affected_type *af)
{
  if(af->destiny_source==206 && ch->master && GET_IDNUM(ch->master)==af->epic_source) stop_follower(ch);
  { int vitality=af->destiny_source==1202;
    affect_remove(ch,af);
    if(vitality) GET_HIT(ch)=MIN(GET_HIT(ch),GET_MAX_HIT(ch));
  }
}
void epic_destiny_lycan_cancel_windows(struct char_data *ch)
{
  struct affected_type *af,*next;
  if(!ch) return;
  for(af=ch->affected;af;af=next) {
    next=af->next;
    if(af->spell==AFFECT_EPIC_DESTINY && (af->destiny_source==1202 || af->destiny_source==1203 || af->destiny_source==1210)) destiny_remove(ch,af);
  }
}
static void cancel_effects(struct char_data *owner,bool remove_incoming)
{
  struct char_data *ch;struct affected_type *af,*next;
  long owner_id;
  if(!owner) return;
  owner_id=IS_NPC(owner)?0:GET_IDNUM(owner);
  epic_destiny_undead_cancel(owner);
  for(ch=character_list;ch;ch=ch->next) for(af=ch->affected;af;af=next) {
    next=af->next;
    if(af->destiny_source && ((remove_incoming && ch==owner) || (owner_id>0 && af->epic_source==owner_id))) destiny_remove(ch,af);
  }
  /* Login fixtures and extraction may have already unlinked the owner. */
  for(af=owner->affected;af;af=next) {
    next=af->next;
    if(af->destiny_source && (remove_incoming || (owner_id>0 && af->epic_source==owner_id))) destiny_remove(owner,af);
  }
}
void epic_destiny_effects_cancel(struct char_data *owner) { cancel_effects(owner,true); }
void epic_destiny_effects_cancel_owned(struct char_data *owner) { cancel_effects(owner,false); }
/* Max HP is cached by the native character system. Reconcile it whenever
 * Death Knight eligibility changes; never refill current HP. */
void epic_destiny_alignment_refresh(struct char_data *ch)
{
  int state;
  if(!ch || IS_NPC(ch) || !ch->player_specials || !ch->desc ||
      STATE(ch->desc)!=CON_PLAYING || ch->legendary_serializing) return;
  if(EPIC_DESTINY(ch).destiny!=DESTINY_DEATH_KNIGHT) {
    ch->destiny_alignment_state=0;
    return;
  }
  /* Track alignment independently: SQL uncertainty must not hide an oath
   * break that occurs before storage has recovered. */
  /* Include each native alignment category, including lawful/chaotic changes
   * that leave the oath intact but can change equipment restrictions. */
  state=1+(IS_EVIL(ch) ? 1:0)+(IS_GOOD(ch) ? 2:0)+
    (IS_LAWFUL(ch) ? 4:0)+(IS_CHAOTIC(ch) ? 8:0)+
    (epic_destiny_effects_eligible(ch) ? 16:0);
  if(ch->destiny_alignment_state==state) return;
  ch->destiny_alignment_state=state;
  /* Losing the oath removes owned effects immediately, including effects on
   * other characters. Restoring alignment must not revive their old timers. */
  if(!IS_EVIL(ch)) epic_destiny_effects_cancel_owned(ch);
  affect_total(ch);
  epic_destiny_death_knight_check_equipment(ch);
  GET_HIT(ch)=MIN(GET_HIT(ch),GET_MAX_HIT(ch));
  GET_MOVE(ch)=MIN(GET_MOVE(ch),GET_MAX_MOVE(ch));
  GET_PSP(ch)=MIN(GET_PSP(ch),GET_MAX_PSP(ch));
}
void epic_destiny_effects_pulse(void)
{
  struct char_data *ch;struct affected_type *af,*next;
  for(ch=character_list;ch;ch=ch->next) epic_destiny_companion_refresh(ch);
  for(ch=character_list;ch;ch=ch->next) {
    epic_destiny_alignment_refresh(ch);
    epic_destiny_undead_check_equipment(ch);
    if(!IS_NPC(ch) && ch->player_specials && EPIC_DESTINY(ch).destiny==DESTINY_LYCANTHROPE && !ch->destiny_form && !ch->destiny_hybrid) epic_destiny_lycan_cancel_windows(ch);
  }
  for(ch=character_list;ch;ch=ch->next) for(af=ch->affected;af;af=next) {
    struct char_data *owner;
    next=af->next;
    if(!af->destiny_source) continue;
    owner=effect_owner(af);
    if(owner && GET_HIT(ch)>0 && af->destiny_source==405 && af->destiny_variant==2)
      while(af->destiny_next_tick>0 && af->destiny_next_tick<=epic_destiny_now() && af->destiny_next_tick<=af->destiny_expiry) {
        af->destiny_next_tick+=6;
        process_destiny_healing(owner,ch,af->destiny_tier>=9 ? 10:5,0,0);
      }
    if(!owner || af->destiny_expiry<=epic_destiny_now() || GET_POS(ch)<=POS_DEAD ||
        (af->destiny_source==910 && !ch->legendary_serializing && !epic_destiny_focus_eligible(ch))) destiny_remove(ch,af);
  }
}
int epic_destiny_walk_cost(struct char_data *ch,int cost,bool mounted)
{
  int pct=mounted ? 0:epic_destiny_bonus(ch,ED_WALK_PERCENT,0);
  return pct && cost>0 ? MAX(1,(int)(((int64_t)cost*(100-pct)+99)/100)):cost;
}
static int save_location(int save)
{
  switch(save) {case SAVING_FORT:return APPLY_SAVING_FORT;case SAVING_REFL:return APPLY_SAVING_REFL;
    case SAVING_WILL:return APPLY_SAVING_WILL;case SAVING_POISON:return APPLY_SAVING_POISON;default:return APPLY_SAVING_DEATH;}
}
/* These native cast types resolve spells or powers. Innate effects and fixed
 * destiny DCs use CAST_INNATE and must not acquire spell-only defenses. */
static bool destiny_spell_save(int casttype)
{
  return casttype==CAST_SPELL || casttype==CAST_POTION || casttype==CAST_WAND ||
    casttype==CAST_STAFF || casttype==CAST_SCROLL || casttype==CAST_WEAPON_SPELL ||
    casttype==CAST_DEVICE;
}
int epic_destiny_save_bonus(struct char_data *ch,int save,int spell,int casttype)
{
  int resistance=epic_destiny_bonus(ch,ED_SAVE_RESISTANCE,save),insight=epic_destiny_bonus(ch,ED_SAVE_INSIGHT,save);
  if(epic_destiny_effects_eligible(ch)) {
    int destiny=EPIC_DESTINY(ch).destiny,d=epic_destiny_level(EPIC_DESTINY(ch).xp);
    bool fear=is_fear_spell(spell) || spell==SPELL_FEAR || spell==SPELL_SCARE || spell==SPELL_DRAGONFEAR ||
      spell==PSIONIC_DEMORALIZE || spell==PSIONIC_DEADLY_FEAR || spell==PSIONIC_MOMENT_OF_TERROR ||
      spell==PSIONIC_PSYCHOSIS || spell==SPELL_SCINT_PATTERN || spell==AFFECT_AURA_OF_TERROR ||
      spell==EVOLUTION_FRIGHTFUL_EFFECT || spell==WARLOCK_FRIGHTFUL_BLAST || spell==RACIAL_LICH_FEAR;
    bool charm=spell==SPELL_CHARM || spell==SPELL_CHARM_MONSTER || spell==SPELL_MASS_CHARM_MONSTER || spell==SPELL_CHARM_ANIMAL || spell==SPELL_DOMINATE_PERSON || spell==SPELL_MASS_DOMINATION || spell==ABILITY_VAMPIRIC_DOMINATION || spell==WARLOCK_CHARM || spell==WARLOCK_BEWITCHING_BLAST;
    bool paralysis=spell==SPELL_HOLD_PERSON || spell==SPELL_HOLD_MONSTER || spell==RACIAL_LICH_TOUCH || spell==ABILITY_PARALYZING_TOUCH;
    bool stun=spell==SPELL_POWER_WORD_STUN || spell==SKILL_STUNNING_FIST || spell==SPELL_STUNNING_BARRIER || spell==SPELL_AFFECT_STUNNING_BARRIER || spell==PSIONIC_ENERGY_STUN || spell==ABILITY_STUNNING_CRITICAL;
    if(destiny==DESTINY_CHAMPION && d>=5 && (fear || paralysis || stun)) resistance=MAX(resistance,4);
    if(destiny==DESTINY_DIVINE && d>=7 && (fear || charm)) insight=MAX(insight,4);
    if(destiny==DESTINY_ARCHMAGE && d>=2 && destiny_spell_save(casttype)) resistance=MAX(resistance,4);
    if(destiny==DESTINY_PRIMAL && d>=2 && (save==SAVING_POISON || casttype==CAST_WEAPON_POISON || is_poison_spell(spell) || spell==SPELL_CONTAGION || spell==SPELL_EYEBITE)) resistance=MAX(resistance,4);
    if(destiny==DESTINY_MIND && d>=2 && (fear || charm || spell==SPELL_CONFUSION)) resistance=MAX(resistance,6);
    if(destiny==DESTINY_MIND && d>=7 && (stun || paralysis)) insight=MAX(insight,4);
    if(destiny==DESTINY_DEATH_KNIGHT && d>=5 && destiny_spell_save(casttype)) resistance=MAX(resistance,4);
  }
  return epic_typed_increment(ch,save_location(save),0,BONUS_TYPE_RESISTANCE,resistance)+
    MAX(0,epic_typed_increment(ch,save_location(save),0,BONUS_TYPE_INSIGHT,insight)-epic_mind_save_bonus(ch,save,spell));
}
bool epic_destiny_ordinary_cast(struct char_data *ch,int spell)
{
  bool blast_variant;
  if(!ch) return false;
  /* Native blast shapes and criticals resolve with their own damage IDs,
   * inside the one original Eldritch Blast cast. */
  blast_variant=ch->epic_spell_context==WARLOCK_ELDRITCH_BLAST &&
    (spell==WARLOCK_CRITICAL_ELDRITCH_BLAST || spell==WARLOCK_ELDRITCH_CHAIN ||
     spell==WARLOCK_ELDRITCH_CONE || spell==WARLOCK_ELDRITCH_DOOM || spell==WARLOCK_ELDRITCH_SPEAR);
  return ch && !IS_NPC(ch) && spell>0 && spell<=TOP_SPELL_DEFINE &&
    ch->epic_spell_depth==1 && ch->epic_cast_context==CAST_SPELL && (spell==ch->epic_spell_context || blast_variant) &&
    !ch->epic_reaction_depth && !legendary_script_depth && !IS_EPIC_SPELL(ch->epic_spell_context);
}
static int primal_energy_increase(int amount)
{
  int64_t increased=(int64_t)amount*120/100;
  return increased>INT_MAX ? INT_MAX:(int)increased;
}
int epic_destiny_energy_amount(struct char_data *ch,int spell,int type,int amount)
{
  if(amount>0 && primal_energy(ch)==type && type && epic_destiny_ordinary_cast(ch,spell) && active(ch,610))
    return primal_energy_increase(amount);
  return amount;
}
/* Called only by audited, directly activated native elemental abilities.
 * Nested attacks, spell resolution, scripted commands and reactions are not
 * ordinary player-initiated abilities and must not gain a second bonus. */
int epic_destiny_energy_ability_amount(struct char_data *ch,int type,int amount)
{
  if(ch && amount>0 && !ch->epic_attack_depth && !ch->epic_spell_depth &&
      !ch->epic_reaction_depth && !legendary_script_depth && primal_energy(ch)==type &&
      type && active(ch,610))
    return primal_energy_increase(amount);
  return amount;
}
int epic_destiny_cast_bonus(struct char_data *ch,enum destiny_benefit what,int spell)
{
  return epic_destiny_ordinary_cast(ch,spell) ? epic_destiny_bonus(ch,what,spell_info[ch->epic_spell_context].schoolOfMagic):0;
}
static int percentage_amount(int amount,int pct)
{
  int64_t enhanced;
  if(amount<=0 || pct<=0) return amount;
  enhanced=((int64_t)amount*(100+pct))/100;
  return enhanced>INT_MAX ? INT_MAX:(int)enhanced;
}
int epic_destiny_cast_amount(struct char_data *ch,int spell,int amount,bool healing)
{
  int pct=epic_destiny_cast_bonus(ch,healing ? ED_HEAL_PERCENT:ED_DAMAGE_PERCENT,spell);
  return percentage_amount(amount,pct);
}

void epic_destiny_equipment_changed(struct char_data *ch,int pos)
{
  struct affected_type *af,*next;
  int branch;
  if(!ch || IS_NPC(ch) || !ch->player_specials || ch->legendary_serializing) return;
  branch=EPIC_DESTINY(ch).choices[1].branch;
  if(epic_destiny_focus_eligible(ch) &&
      !((branch==1 && (pos==WEAR_WIELD_1 || pos==WEAR_WIELD_OFFHAND || pos==WEAR_WIELD_2H)) ||
        (branch==2 && pos==WEAR_BODY) ||
        (branch==3 && (pos==WEAR_HOLD_1 || pos==WEAR_HOLD_2 || pos==WEAR_HOLD_2H || pos==WEAR_WIELD_1 || pos==WEAR_WIELD_OFFHAND || pos==WEAR_WIELD_2H)))) return;
  for(af=ch->affected;af;af=next) { next=af->next;
    if(af->spell==AFFECT_EPIC_DESTINY && af->destiny_source==910) affect_remove(ch,af);
  }
}

int epic_destiny_merge_ac(struct char_data *ch,int type,int existing,bool dexterity)
{
  int bonus=epic_destiny_bonus(ch,ED_AC,type);
  if(bonus<=0) return existing;
  if(type==BONUS_TYPE_DODGE) return existing+(dexterity ? bonus:0);
  return existing<0 ? existing+bonus:MAX(existing,bonus);
}

int epic_destiny_maneuver(struct char_data *ch,int maneuver)
{
  if(maneuver!=COMBAT_MANEUVER_TYPE_KNOCKDOWN && maneuver!=COMBAT_MANEUVER_TYPE_GRAPPLE &&
      maneuver!=COMBAT_MANEUVER_TYPE_INIT_GRAPPLE && maneuver!=COMBAT_MANEUVER_TYPE_REVERSAL &&
      maneuver!=COMBAT_MANEUVER_TYPE_PIN) return 0;
  return epic_typed_increment(ch,APPLY_SPECIAL,maneuver,BONUS_TYPE_INSIGHT,
      epic_destiny_bonus(ch,ED_MANEUVER,maneuver));
}

int epic_destiny_weapon_amount(struct char_data *ch,int amount)
{
  int pct=epic_destiny_bonus(ch,ED_WEAPON_PERCENT,0);
  return percentage_amount(amount,pct);
}

bool epic_destiny_hostile_target(struct char_data *owner,struct char_data *target,bool melee)
{
  struct char_data *player_target;
  int depth=0;
  if(!epic_destiny_effects_eligible(owner) ||
      !legendary_target_legal(owner,target,LEG_TARGET_ENEMY)) return false;
  /* Follow pets to their player owner. Check native PvP consent before the
   * activation commits a cooldown, while ordinary mobs remain attackable on
   * non-PvP servers. legendary_target_legal also rejects malformed chains. */
  player_target=target;
  while(IS_NPC(player_target) && player_target->master) {
    if(++depth>32) return false;
    player_target=player_target->master;
  }
  if(!IS_NPC(player_target) && !pvp_ok(owner,player_target,false)) return false;
  return !melee || formation_melee_skill_allowed(owner,target,true);
}
