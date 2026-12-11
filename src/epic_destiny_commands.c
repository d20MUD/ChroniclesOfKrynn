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
#include "actionqueues.h"
#include "dg_scripts.h"
#include "db.h"
#include "religion.h"
#include "perks.h"
#include "epic_magic.h"
#include "legendary_identity.h"
#include "epic_destiny_runtime.h"
#include "epic_destiny_player.h"
#include "epic_destiny_effects.h"
#include "epic_destiny_commands.h"

struct shared_activation { int cooldown,seconds,pool,heal,psp,move,damage;bool swift,ally,group,flee,hostile,strike,area; };
static bool describe(struct char_data *ch,int level,struct shared_activation *a)
{
  struct epic_destiny_state *s=&EPIC_DESTINY(ch);int d=epic_destiny_level(s->xp),b=s->choices[level].branch;
  memset(a,0,sizeof(*a));
  switch(s->destiny*100+level) {
    case 303:a->cooldown=30;a->damage=d>=9 ? 80:40;a->hostile=true;a->strike=true;break;
    case 308:a->cooldown=180;a->seconds=18;a->swift=true;break;
    case 403:
      if(s->choices[1].branch==1) { a->pool=d>=6 ? 200:100;a->seconds=30; }
      else if(s->choices[1].branch==2) a->heal=d>=6 ? 240:120;
      else if(s->choices[1].branch==3) { a->damage=d>=6 ? 120:60;a->hostile=true; }
      else return false;
      a->cooldown=60;a->ally=!a->hostile;break;
    case 405:if(!s->choices[1].branch) return false;
      a->group=true;a->seconds=30;a->cooldown=120;a->swift=true;break;
    case 408:a->heal=150;a->seconds=18;a->cooldown=180;a->ally=true;break;
    case 410:
      if(s->choices[1].branch<1 || s->choices[1].branch>3) return false;
      a->seconds=24;a->cooldown=300;a->swift=true;break;
    case 503:a->cooldown=120;a->seconds=d>=9 ? 24:18;a->swift=true;break;
    case 504:if(b!=3) return false;a->heal=100;a->cooldown=180;break;
    case 508:a->pool=200;a->cooldown=180;a->seconds=30;a->swift=true;break;
    case 510:a->cooldown=300;a->seconds=24;a->swift=true;break;
    case 603:if(!s->choices[1].branch) return false;
      a->cooldown=30;a->hostile=true;
      if(s->choices[1].branch==1) { a->damage=d>=9 ? 80:40;a->strike=true; }
      else { a->damage=s->choices[1].branch==2 ? (d>=9 ? 120:80):(d>=9 ? 100:60);a->area=d>=9; }
      break;
    case 604:a->heal=120;a->cooldown=120;break;
    case 608:a->pool=100;a->seconds=24;a->cooldown=180;a->swift=true;break;
    case 610:if(s->choices[1].branch==0) return false;
      a->seconds=24;a->cooldown=300;a->swift=true;break;
    case 703:a->cooldown=30;a->damage=d>=9 ? 70:30;a->hostile=true;a->strike=true;break;
    case 704:a->seconds=18;a->cooldown=90;a->swift=true;break;
    case 707:a->seconds=18;a->cooldown=120;a->swift=true;break;
    case 708:a->seconds=18;a->cooldown=180;a->swift=true;break;
    case 710:a->pool=200;a->seconds=18;a->cooldown=300;a->flee=true;break;
    case 803:a->damage=d>=9 ? 140:80;a->cooldown=30;a->hostile=true;break;
    case 805:if(b==1) { if(GET_MAX_PSP(ch)<=0) return false;a->psp=15; }
      else if(b==2) a->heal=120;else return false;
      a->cooldown=180;break;
    case 808:a->pool=200;a->seconds=30;a->cooldown=180;a->swift=true;break;
    case 810:a->seconds=24;a->cooldown=300;a->swift=true;break;
    case 903:if(b==1) { a->damage=d>=8 ? 140:80;a->hostile=true; }
      else if(b==2) a->heal=d>=8 ? 220:120;
      else if(b==3) { a->pool=d>=8 ? 220:120;a->seconds=30; }else return false;
      a->cooldown=d>=8 ? 45:60;a->ally=true;break;
    case 906:a->heal=150;a->cooldown=180;break;
    case 907:a->group=true;a->seconds=30;a->cooldown=180;break;
    case 910:if(!epic_destiny_focus_eligible(ch)) return false;
      a->seconds=24;a->cooldown=300;a->swift=true;break;
    case 1003:case 1010:
      if(level==10) { if(b!=1) return false;b=s->choices[10].detail; }
      if(b==1) { a->damage=level==3 && d>=6 ? 80:40;a->hostile=true;a->strike=true; }
      else if(b==2) a->heal=level==3 && d>=6 ? 220:120;
      else if(b==3) { a->pool=level==3 && d>=6 ? 220:120;a->seconds=30; }
      else if(b==4) { a->damage=level==3 && d>=6 ? 140:80;a->hostile=true; }else return false;
      a->cooldown=60;
      if(level==3 && d>=10 && s->choices[10].branch==2) { a->cooldown=30;if(a->heal) a->heal=300;if(a->pool) a->pool=300;
        if(a->damage) a->damage=a->strike ? 120:200; }break;
    case 1005:if(b==1) { if(GET_MAX_PSP(ch)<=0) return false;a->psp=15; }
      else if(b==2) { if(GET_MAX_MOVE(ch)<=0) return false;a->move=60; }
      else if(b==3) a->heal=120;else return false;
      a->cooldown=180;break;
    case 1008:if(!b) return false;a->flee=b==3;a->cooldown=180;a->seconds=18;a->swift=true;break;
    case 1202:if(!s->choices[1].branch) return false;a->cooldown=300;a->seconds=120;break;
    case 1203:if(!s->choices[1].branch) return false;a->cooldown=30;a->seconds=12;break;
    case 1207:if(!s->choices[1].branch) return false;a->heal=120;a->cooldown=120;break;
    case 1210:if(!s->choices[1].branch) return false;a->seconds=24;a->cooldown=300;a->swift=true;break;
    case 1103:a->cooldown=30;a->damage=d>=6 ? 70:40;a->hostile=true;a->strike=true;break;
    case 1104:a->cooldown=d>=9 ? 90:120;a->seconds=d>=9 ? 18:12;a->hostile=true;a->area=true;break;
    case 1107:a->cooldown=180;a->seconds=60;break;
    case 1108:a->cooldown=300;a->seconds=60;a->pool=100;break;
    default:return false;
  }
  if(s->destiny==DESTINY_DIVINE && s->choices[1].branch==2 && a->heal)
    a->heal=a->heal*(d>=9 ? 120:110)/100;
  return true;
}
static bool friendly(struct char_data *ch,struct char_data *target)
{
  return target && !IS_NPC(target) && target->desc && STATE(target->desc)==CON_PLAYING &&
    GET_LEVEL(target)<=30 && GET_HIT(target)>0 && GET_POS(target)>POS_DEAD &&
    IN_ROOM(ch)!=NOWHERE && IN_ROOM(ch)==IN_ROOM(target) &&
    FIGHTING(ch)!=target && FIGHTING(target)!=ch &&
    (target==ch || (CAN_SEE(ch,target) && is_player_grouped(ch,target)));
}
/* Native party membership; stable IDs decide the five non-source recipients. */
static int recipients(struct char_data *ch,struct char_data **out)
{
  struct char_data *at,*swap;int n=1,i,j;out[0]=ch;
  for(at=world[IN_ROOM(ch)].people;at;at=at->next_in_room) if(at!=ch && friendly(ch,at)) {
    if(n<6) out[n++]=at;
    else if(GET_IDNUM(at)<GET_IDNUM(out[n-1])) out[n-1]=at;
    for(i=1;i<n;++i) for(j=i+1;j<n;++j) if(GET_IDNUM(out[j])<GET_IDNUM(out[i])) { swap=out[i];out[i]=out[j];out[j]=swap; }
  }
  return n;
}
static bool restoration_echo_useful(struct char_data *ch,struct char_data *primary)
{
  struct char_data *targets[6];int i,count,echoes=0;
  if(IN_ROOM(ch)==NOWHERE || EPIC_DESTINY(ch).destiny!=DESTINY_DIVINE || EPIC_DESTINY(ch).choices[1].branch!=2 ||
      !epic_destiny_effect_active(ch,410)) return false;
  count=recipients(ch,targets);
  for(i=0;i<count && echoes<5;++i) if(targets[i]!=primary) {
    if(GET_HIT(targets[i])<GET_MAX_HIT(targets[i])) return true;
    ++echoes;
  }
  return false;
}
/* Generic destiny damage uses character level for penetration, so martial
 * characters can use their powers without acquiring a class caster level.
 * Spell-only penetration bonuses and proc hooks do not apply to these powers. */
static bool destiny_damage_resisted(struct char_data *ch,struct char_data *vict)
{
  int resistance;
  if(HAS_FEAT(vict,FEAT_IRON_GOLEM_IMMUNITY) || HAS_FEAT(vict,FEAT_STONE_GOLEM_IMMUNITY) ||
      HAS_FEAT(vict,FEAT_WOOD_GOLEM_IMMUNITY)) return true;
  resistance=compute_spell_res(ch,vict,0);
  if(resistance<=0) return false;
  return d20(ch)+MIN(30,GET_LEVEL(ch))<resistance;
}
struct primal_strike_data { int amount,type,dc;bool earth; };
static int area_target_candidate(struct char_data *ch,struct char_data *vict,void *data)
{
  (void)data;
  return epic_destiny_hostile_target(ch,vict,false) ? 1:0;
}
static int primal_strike_target(struct char_data *ch,struct char_data *vict,void *data)
{
  struct primal_strike_data *p=data;int amount=p->amount;
  if(!epic_destiny_hostile_target(ch,vict,false)) return 0;
  if(destiny_damage_resisted(ch,vict)) return 1;
  if(savingthrow_destiny(ch,vict,SAVING_REFL,p->dc,0)) amount/=2;
  /* Preserve the native knockdown protections without adding a second combat
   * maneuver roll to this ability's specified Fortitude save. */
  if(p->earth && GET_POS(vict)>POS_SITTING && !epic_ward_surge_active(vict) &&
      !has_perk(vict,PERK_FIGHTER_IMMOVABLE_OBJECT) && !IS_INCORPOREAL(vict) &&
      !HAS_SUBRACE(vict,SUBRACE_SWARM) && !(IS_NPC(vict) && MOB_FLAGGED(vict,MOB_NOBASH)) &&
      !savingthrow_destiny(ch,vict,SAVING_FORT,p->dc,0)) {
    change_position(vict,POS_SITTING);USE_MOVE_ACTION(vict);
  }
  epic_destiny_hostile_packet(ch,vict,amount,TYPE_UNDEFINED,p->type,FALSE);
  return 1;
}
struct dread_data { int dc,seconds;bool improved; };
static int death_knight_dread_target(struct char_data *ch,struct char_data *vict,void *data)
{
  struct dread_data *d=data;struct affected_type af,*at,*next;bool feared;
  if(!epic_destiny_hostile_target(ch,vict,false) || is_immune_mind_affecting(ch,vict,FALSE)) return 0;
  feared=!is_immune_fear(ch,vict,FALSE) && !savingthrow_destiny(ch,vict,SAVING_WILL,d->dc,RACIAL_LICH_FEAR);
  if(!feared && (!d->improved || savingthrow_destiny(ch,vict,SAVING_WILL,d->dc,0))) return 0;
  for(at=vict->affected;at;at=next) {
    next=at->next;
    if(at->spell==AFFECT_EPIC_DESTINY && at->destiny_source==1104) affect_remove(vict,at);
  }
  new_affect(&af);af.spell=AFFECT_EPIC_DESTINY;af.duration=-1;af.destiny_source=1104;
  af.epic_source=GET_IDNUM(ch);af.destiny_expiry=epic_destiny_now()+(feared ? d->seconds:12);
  if(feared) SET_BIT_AR(af.bitvector,AFF_FEAR);
  else { af.location=APPLY_HITROLL;af.modifier=-2; }
  affect_to_char(vict,&af);
  return 1;
}
static bool lycanthrope_shape(struct char_data *ch,const char *argument)
{
  static const char *const animals[]={"", "brown bear", "rat", "tiger", "wolf"};
  static const char *const hybrids[]={"", "werebear", "wererat", "weretiger", "werewolf"};
  char level[MAX_INPUT_LENGTH],form[MAX_INPUT_LENGTH],extra[MAX_INPUT_LENGTH];int b;
  struct affected_type *af;
  if(!ch || IS_NPC(ch) || !ch->player_specials || EPIC_DESTINY(ch).destiny!=DESTINY_LYCANTHROPE) return false;
  argument=one_argument(argument,level,sizeof(level));argument=one_argument(argument,form,sizeof(form));one_argument(argument,extra,sizeof(extra));
  if(str_cmp(level,"1")) return false;
  if(!epic_destiny_flush(ch) || !epic_destiny_effects_eligible(ch) ||
     EPIC_DESTINY(ch).choices[1].branch<1 || EPIC_DESTINY(ch).choices[1].branch>4 || !ch->desc || STATE(ch->desc)!=CON_PLAYING ||
     GET_HIT(ch)<=0 || GET_POS(ch)<POS_FIGHTING || AFF_FLAGGED(ch,AFF_STUN) || AFF_FLAGGED(ch,AFF_PARALYZED) || AFF_FLAGGED(ch,AFF_DAZED) || *extra ||
     (str_cmp(form,"animal") && str_cmp(form,"hybrid") && str_cmp(form,"humanoid") && str_cmp(form,"return"))) {
    send_to_char(ch,"Use destiny use 1 animal, hybrid, or humanoid when able to change shape.\r\n");return true;
  }
  b=EPIC_DESTINY(ch).choices[1].branch;
  if(!ch->destiny_form && !ch->destiny_hybrid && (IS_WILDSHAPED(ch) || GET_DISGUISE_RACE(ch) || IS_MORPHED(ch) || HAS_DISGUISE(ch) || IS_ALTER_SELF(ch) || IS_IRDA_FORM(ch) || IS_SIVAK_FORM(ch))) {
    send_to_char(ch,"Return to your normal shape first.\r\n");return true;
  }
  if(!is_action_available(ch,atSTANDARD,TRUE)) return true;
  USE_STANDARD_ACTION(ch);
  if(ch->destiny_form) wildshape_return(ch);
  ch->destiny_hybrid=0;
  if(!str_cmp(form,"hybrid")) {
    ch->destiny_hybrid=1;
    send_to_char(ch,"You assume your %s hybrid form.\r\n",hybrids[b]);
    act("$n assumes a beastlike hybrid form.",FALSE,ch,0,0,TO_ROOM);
  } else if(!str_cmp(form,"animal")) {
    ch->destiny_form=1;
    if(!wildshape_engine(ch,animals[b],3)) ch->destiny_form=0;
    else for(af=ch->affected;af;af=af->next) if(af->spell==SKILL_WILDSHAPE) { af->duration=-1;af->destiny_source=1201;af->destiny_expiry=EPIC_DESTINY_MAX_TIME;af->epic_source=GET_IDNUM(ch); }
  } else {
    epic_destiny_lycan_cancel_windows(ch);
    send_to_char(ch,"You return to your humanoid form.\r\n");act("$n returns to humanoid form.",FALSE,ch,0,0,TO_ROOM);
  }
  affect_total(ch);GET_HIT(ch)=MIN(GET_HIT(ch),GET_MAX_HIT(ch));
  return true;
}
void epic_destiny_use(struct char_data *ch,const char *argument)
{
  if(lycanthrope_shape(ch,argument) || epic_destiny_undead_use(ch,argument)) return;
  char levelarg[MAX_INPUT_LENGTH],targetarg[MAX_INPUT_LENGTH],extra[MAX_INPUT_LENGTH],uid[33],receipt[64],*end;
  struct shared_activation a;struct char_data *targets[6];struct epic_destiny_state prepared;
  enum epic_destiny_store_result result;int level,cooldown_level,i,n=1;long parsed;int64_t now;
  argument=one_argument(argument,levelarg,sizeof(levelarg));argument=one_argument(argument,targetarg,sizeof(targetarg));one_argument(argument,extra,sizeof(extra));
  if(!ch || IS_NPC(ch) || !ch->desc || STATE(ch->desc)!=CON_PLAYING) return;
  if(!*levelarg) {
    int shown=0;
    send_to_char(ch,"\r\n  \tYDestiny abilities\tn\r\n  Use: \tWdestiny use <milestone level> [target]\tn\r\n\r\n");
    if(epic_destiny_effects_eligible(ch)) for(level=1;level<=10;++level)
      if(epic_destiny_ability_available(&EPIC_DESTINY(ch),EPIC_DESTINY(ch).destiny*100+level) && describe(ch,level,&a)) {
        send_to_char(ch,"  \tY%d.\tn \tW%s\tn\r\n     %s action | cooldown %ds | ready in %llds\r\n",level,
          epic_destiny_reward_name(EPIC_DESTINY(ch).destiny,level),a.swift ? "swift":"standard",a.cooldown,
          (long long)(EPIC_DESTINY(ch).ready[EPIC_DESTINY(ch).destiny==DESTINY_SEEKER && level==10 ? 3:level]>epic_destiny_now() ?
            EPIC_DESTINY(ch).ready[EPIC_DESTINY(ch).destiny==DESTINY_SEEKER && level==10 ? 3:level]-epic_destiny_now():0));
        ++shown;
      }
    if(EPIC_DESTINY(ch).destiny==DESTINY_LYCANTHROPE && EPIC_DESTINY(ch).choices[1].branch) { send_to_char(ch,"  1. Change shape: destiny use 1 animal|hybrid|humanoid\r\n");++shown; }
    if(!shown) send_to_char(ch,"  No active abilities are currently available.\r\n");
    return;
  }
  parsed=strtol(levelarg,&end,10);
  if(*end || parsed<1 || parsed>10 || *extra) { send_to_char(ch,"Use a milestone level from 1 to 10, optionally followed by one target.\r\n");return; }
  level=(int)parsed;
  cooldown_level=EPIC_DESTINY(ch).destiny==DESTINY_SEEKER && level==10 ? 3:level;
  if(!epic_destiny_flush(ch) || !epic_destiny_effects_eligible(ch) || GET_HIT(ch)<=0 ||
      GET_POS(ch)<POS_FIGHTING || AFF_FLAGGED(ch,AFF_STUN) || AFF_FLAGGED(ch,AFF_PARALYZED) || AFF_FLAGGED(ch,AFF_DAZED) ||
      !epic_destiny_ability_available(&EPIC_DESTINY(ch),EPIC_DESTINY(ch).destiny*100+level) || !describe(ch,level,&a)) {
    send_to_char(ch,"That destiny ability is unavailable. Choose its required branch\r\nand meet its conditions first.\r\n");return;
  }
  if(EPIC_DESTINY(ch).destiny==DESTINY_LYCANTHROPE && !ch->destiny_form && !ch->destiny_hybrid) {
    send_to_char(ch,"You must be in animal or hybrid form to use that ability.\r\n");return;
  }
  if(EPIC_DESTINY(ch).destiny==DESTINY_DIVINE &&
      (!religion_deity_valid(EPIC_DESTINY(ch).deity) || GET_DEITY(ch)!=EPIC_DESTINY(ch).deity)) {
    send_to_char(ch,"Reconcile your patron before invoking this destiny.\r\n");return;
  }
  targets[0]=ch;
  if(a.hostile) {
    targets[0]=*targetarg ? get_char_vis(ch,targetarg,NULL,FIND_CHAR_ROOM):FIGHTING(ch);
    if(a.area && !*targetarg) {
      if(IN_ROOM(ch)==NOWHERE || !aoe_effect(ch,-1,area_target_candidate,NULL)) {
        send_to_char(ch,"There are no eligible enemies in this room.\r\n");return;
      }
    } else if(!epic_destiny_hostile_target(ch,targets[0],a.strike) ||
              (a.area && !aoeOK(ch,targets[0],-1))) {
      send_to_char(ch,"Choose a legal visible enemy in this room.\r\n");return;
    }
  } else if(*targetarg) {
    if(!a.ally || !(targets[0]=get_char_vis(ch,targetarg,NULL,FIND_CHAR_ROOM)) || !friendly(ch,targets[0])) {
      send_to_char(ch,"Choose yourself or a visible living grouped player in this room.\r\n");return;
    }
  }
  if(a.strike && (ch->epic_attack_depth || pending_attacks(ch) ||
      ((AFF_FLAGGED(ch,AFF_STAGGERED) || !is_action_available(ch,atMOVE,FALSE)) && GET_ATTACKS_THIS_ROUND(ch)>=1))) {
    send_to_char(ch,"You cannot make that strike right now.\r\n");return;
  }
  if(a.group) { if(IN_ROOM(ch)==NOWHERE) return;n=recipients(ch,targets); }
  if((a.heal && GET_HIT(targets[0])>=GET_MAX_HIT(targets[0]) && !a.seconds &&
      !(level==3 && restoration_echo_useful(ch,targets[0]))) ||
      (a.psp && GET_PSP(ch)>=GET_MAX_PSP(ch)) || (a.move && GET_MOVE(ch)>=GET_MAX_MOVE(ch)) ||
      (a.pool && !a.heal && a.seconds && (level==3 || level==8 || (level==10 && EPIC_DESTINY(ch).destiny==DESTINY_SEEKER)) &&
       epic_destiny_temporary_remaining(targets[0])>=a.pool && EPIC_DESTINY(ch).destiny!=DESTINY_PRIMAL &&
       EPIC_DESTINY(ch).destiny!=DESTINY_DEATH_KNIGHT)) {
    send_to_char(ch,"That use would be entirely wasted.\r\n");return;
  }
  now=epic_destiny_now();
  if(EPIC_DESTINY(ch).ready[cooldown_level]>now) { send_to_char(ch,"That destiny ability is still recovering (%lld seconds).\r\n",(long long)(EPIC_DESTINY(ch).ready[cooldown_level]-now));return; }
  if(!is_action_available(ch,a.swift ? atSWIFT:atSTANDARD,TRUE)) return;
  if(!epic_destiny_prepare_activation(&EPIC_DESTINY(ch),cooldown_level,now,a.cooldown,&prepared) || !legendary_uuid_generate(uid)) return;
  snprintf(receipt,sizeof(receipt),"ability:%s",uid);
  /* The durable cooldown is the point of no return. Unknown commit: no effect,
   * recover SQL first. Once committed, misses/resists/failures never refund. */
  result=epic_destiny_player_commit(ch,&prepared,receipt);
  if(result!=DESTINY_STORE_COMMITTED) {
    send_to_char(ch,"The ability could not be confirmed in storage. No effect was applied;\r\nrecovery may retain its cooldown.\r\n");return;
  }
  if(a.swift) USE_SWIFT_ACTION(ch);else USE_STANDARD_ACTION(ch);
  if(a.hostile) {
    int amount=a.damage;
    int type;
    if(EPIC_DESTINY(ch).destiny==DESTINY_DEATH_KNIGHT && level==4) {
      struct dread_data d={epic_destiny_save_dc(ch),a.seconds,epic_destiny_level(EPIC_DESTINY(ch).xp)>=9};
      send_to_char(ch,"You invoke %s.\r\n",epic_destiny_reward_name(DESTINY_DEATH_KNIGHT,level));
      aoe_effect(ch,-1,death_knight_dread_target,&d);
      return;
    }
    if(a.strike) {
      long id=GET_ID(ch);
      bool death_strike=EPIC_DESTINY(ch).destiny==DESTINY_DEATH_KNIGHT;
      if(death_strike) ch->destiny_death_strike=amount;
      else ch->destiny_champion_strike=amount;
      send_to_char(ch,"You invoke %s.\r\n",epic_destiny_reward_name(EPIC_DESTINY(ch).destiny,level));
      hit(ch,targets[0],TYPE_UNDEFINED,DAM_RESERVED_DBC,0,ATTACK_TYPE_PRIMARY);
      if(find_char(id)==ch) { ch->destiny_champion_strike=0;ch->destiny_death_strike=0; }
      return;
    }
    if(EPIC_DESTINY(ch).destiny!=DESTINY_PRIMAL && destiny_damage_resisted(ch,targets[0])) {
      send_to_char(ch,"Your target resists your destiny power.\r\n");return;
    }
    if(EPIC_DESTINY(ch).destiny==DESTINY_MIND && level==3) {
      bool saved;
      send_to_char(ch,"You invoke %s.\r\n",epic_destiny_reward_name(DESTINY_MIND,level));
      if(is_immune_mind_affecting(ch,targets[0],TRUE)) return;
      if(epic_destiny_effect_active(ch,810)) amount+=40;
      saved=savingthrow_destiny(ch,targets[0],SAVING_WILL,epic_destiny_save_dc(ch),0);
      if(saved) amount/=2;
      else epic_destiny_mind_lance_debuff(ch,targets[0]);
      epic_destiny_hostile_packet(ch,targets[0],amount,TYPE_UNDEFINED,DAM_MENTAL,FALSE);
      return;
    }
    if(EPIC_DESTINY(ch).destiny==DESTINY_PRIMAL && level==3) {
      int aspect=EPIC_DESTINY(ch).choices[1].branch,energy=EPIC_DESTINY(ch).choices[1].detail;
      struct primal_strike_data p={amount,aspect==3 ? DAM_BLUDGEON:
        energy==1 ? DAM_FIRE:energy==2 ? DAM_COLD:DAM_ELECTRIC,epic_destiny_save_dc(ch),aspect==3 && a.area};
      send_to_char(ch,"You invoke %s.\r\n",epic_destiny_reward_name(DESTINY_PRIMAL,level));
      if(a.area) aoe_effect(ch,-1,primal_strike_target,&p);
      else primal_strike_target(ch,targets[0],&p);
      return;
    }
    if(EPIC_DESTINY(ch).destiny==DESTINY_CREATION || EPIC_DESTINY(ch).destiny==DESTINY_SEEKER) {
      if(savingthrow_destiny(ch,targets[0],SAVING_REFL,epic_destiny_save_dc(ch),0)) amount/=2;
      send_to_char(ch,"You invoke %s.\r\n",epic_destiny_reward_name(EPIC_DESTINY(ch).destiny,level));
      epic_destiny_hostile_packet(ch,targets[0],amount,TYPE_UNDEFINED,DAM_FIRE,FALSE);
      return;
    }
    type=EPIC_DESTINY(ch).divine_energy==1 ? DAM_HOLY:DAM_UNHOLY;
    if(savingthrow_destiny(ch,targets[0],SAVING_WILL,epic_destiny_save_dc(ch),0)) amount/=2;
    send_to_char(ch,"You invoke %s.\r\n",epic_destiny_reward_name(DESTINY_DIVINE,level));
    epic_destiny_hostile_packet(ch,targets[0],amount,TYPE_UNDEFINED,type,FALSE);
    return;
  }
  { int vitality_hp=GET_HIT(ch);
  for(i=0;i<n;++i) {
    if(a.seconds) epic_destiny_effect_add(ch,targets[i],EPIC_DESTINY(ch).destiny*100+level,a.seconds,a.pool);
    if(a.heal || a.psp || a.move) process_destiny_healing(ch,targets[i],a.heal,a.move,a.psp);
  }
  if(EPIC_DESTINY(ch).destiny==DESTINY_LYCANTHROPE && level==2)
    GET_HIT(ch)=(int)MIN((int64_t)GET_MAX_HIT(ch),(int64_t)vitality_hp+vitality_hp/2);
  }
  if(EPIC_DESTINY(ch).destiny==DESTINY_DIVINE && level==3 &&
      EPIC_DESTINY(ch).choices[1].branch==2 && IN_ROOM(ch)!=NOWHERE && epic_destiny_effect_active(ch,410)) {
    struct char_data *others[6];int count=recipients(ch,others),echoes=0;
    for(i=0;i<count && echoes<5;++i) if(others[i]!=targets[0]) {
      process_destiny_healing(ch,others[i],a.heal/2,0,0);
      ++echoes;
    }
  }
  if(a.flee) do_flee(ch,"",0,0);
  send_to_char(ch,"You invoke %s.\r\n",epic_destiny_reward_name(EPIC_DESTINY(ch).destiny,level));
}
