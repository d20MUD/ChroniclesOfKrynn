#include "conf.h"
#include "epic_destiny_ui.h"
#include "epic_destiny_effects.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "db.h"
#include "handler.h"
#include "feats.h"
#include "spells.h"
#include "epic_feats.h"
#include "epic_destiny_player.h"
#include "epic_destiny_runtime.h"
#include "epic_destiny_mysql.h"
#include "epic_destiny_feats.h"
#include "mysql.h"
#include "religion.h"
#include "deities.h"
#include "domains_schools.h"
#include "legendary_identity.h"
#include "spell_prep.h"
#include <errno.h>
#include <inttypes.h>
#include <limits.h>

static int feat_spell(int feat)
{
  switch(feat) {
    case FEAT_MUMMY_DUST:return SPELL_MUMMY_DUST;
    case FEAT_SUMMON_SOLAR:return SPELL_SUMMON_SOLAR;
    case FEAT_DRAGON_KNIGHT:return SPELL_DRAGON_KNIGHT;
    case FEAT_GREATER_RUIN:return SPELL_GREATER_RUIN;
    case FEAT_HELLBALL:return SPELL_HELLBALL;
    case FEAT_EPIC_MAGE_ARMOR:return SPELL_EPIC_MAGE_ARMOR;
    case FEAT_EPIC_WARDING:return SPELL_EPIC_WARDING;
    default:return 0;
  }
}
bool epic_destiny_feat_picks_valid(const struct epic_destiny_feat_pick *p,int spent)
{
  int i,j,n=0;
  if (!p || spent<0 || spent>DESTINY_FEAT_PICKS) return false;
  for(i=0;i<DESTINY_FEAT_PICKS;++i) {
    if (!p[i].feat) {
      if(p[i].rank || p[i].kind || p[i].detail || p[i].detail2) return false;
      continue;
    }
    ++n;
    if(p[i].feat<=FEAT_UNDEFINED || p[i].feat>=NUM_FEATS || p[i].rank<1 || p[i].rank>255 ||
       p[i].kind<0 || p[i].kind>DESTINY_FEAT_SPELL || p[i].detail<0 || p[i].detail>MAX_SPELLS ||
       p[i].detail2<0 || p[i].detail2>MAX_SPELLS) return false;
    for(j=0;j<i;++j) if(p[i].feat==p[j].feat && p[i].rank==p[j].rank) return false;
    if(feat_to_cfeat(p[i].feat)>=0) {
      if(p[i].kind!=DESTINY_FEAT_COMBAT || p[i].detail>=NUM_WEAPON_FAMILIES || p[i].detail2) return false;
    } else if(feat_to_sfeat(p[i].feat)>=0) {
      if(p[i].kind!=DESTINY_FEAT_SCHOOL || p[i].detail<1 || p[i].detail>=NUM_SCHOOLS || p[i].detail2) return false;
    } else if(feat_to_skfeat(p[i].feat)>=0) {
      if(p[i].kind!=DESTINY_FEAT_SKILL || p[i].detail<1 || p[i].detail>MAX_ABILITIES || p[i].detail2) return false;
    } else if(p[i].feat==FEAT_PRACTICED_SPELLCASTER) {
      if(p[i].kind!=DESTINY_FEAT_PRACTICED || p[i].detail>=NUM_CLASSES || p[i].detail2) return false;
    } else if(feat_spell(p[i].feat)) {
      if(p[i].kind!=DESTINY_FEAT_SPELL || p[i].detail!=feat_spell(p[i].feat) || p[i].detail2>99) return false;
    } else if(p[i].kind!=DESTINY_FEAT_PLAIN && p[i].kind!=DESTINY_FEAT_EPIC_CHOICE) return false;
    if(p[i].kind==DESTINY_FEAT_PLAIN && (p[i].detail || p[i].detail2)) return false;
    if(p[i].feat==FEAT_EPIC_POWER_KNOWLEDGE &&
       (p[i].rank>3 || p[i].kind!=DESTINY_FEAT_EPIC_CHOICE || !p[i].detail || !p[i].detail2)) return false;
  }
  return n==spent;
}
static bool integers(const char *s,int *v,int n)
{
  int i; char *end; intmax_t x;
  if(!s) return false;
  for(i=0;i<n;++i) {
    while(isspace((unsigned char)*s)) ++s;
    errno=0; x=strtoimax(s,&end,10);
    if(errno || end==s || x<0 || x>INT_MAX) return false;
    v[i]=(int)x; s=end;
    if(i+1<n && !isspace((unsigned char)*s)) return false;
  }
  while(isspace((unsigned char)*s)) ++s;
  return !*s;
}
bool epic_destiny_feat_read_pick(const char *s,int *index,struct epic_destiny_feat_pick *p)
{
  int v[6];
  if(!index || !p || !integers(s,v,6) || v[0]>=DESTINY_FEAT_PICKS) return false;
  *index=v[0]; p->feat=v[1];p->rank=v[2];p->kind=v[3];p->detail=v[4];p->detail2=v[5]; return true;
}
bool epic_destiny_feat_picks_encode(const struct epic_destiny_feat_pick *p,int spent,char *out,size_t size)
{
  size_t used=0; int i,n;
  if(!out || !epic_destiny_feat_picks_valid(p,spent)) return false;
  n=snprintf(out,size,"%d",spent); if(n<0 || (size_t)n>=size) return false; used=(size_t)n;
  for(i=0;i<DESTINY_FEAT_PICKS;++i) {
    n=snprintf(out+used,size-used," %d %d %d %d %d",p[i].feat,p[i].rank,p[i].kind,p[i].detail,p[i].detail2);
    if(n<0 || (size_t)n>=size-used) return false;
    used+=(size_t)n;
  }
  return true;
}
bool epic_destiny_feat_picks_decode(const char *s,struct epic_destiny_feat_pick *out,int *spent)
{
  int v[1+5*DESTINY_FEAT_PICKS],i; struct epic_destiny_feat_pick p[DESTINY_FEAT_PICKS];
  if(!out || !spent || !integers(s,v,1+5*DESTINY_FEAT_PICKS)) return false;
  for(i=0;i<DESTINY_FEAT_PICKS;++i) {
    p[i].feat=v[1+i*5];p[i].rank=v[2+i*5];p[i].kind=v[3+i*5];p[i].detail=v[4+i*5];p[i].detail2=v[5+i*5];
  }
  if(!epic_destiny_feat_picks_valid(p,v[0])) return false;
  memcpy(out,p,sizeof(p));*spent=v[0];return true;
}
void epic_destiny_study_purchase(struct char_data *ch,int feat)
{
  struct epic_destiny_feat_pick *p; int n=LEVELUP(ch)->destiny_pick_count;
  if(n<0 || n>=DESTINY_FEAT_PICKS) return;
  p=&LEVELUP(ch)->destiny_feat_picks[n];memset(p,0,sizeof(*p));
  p->feat=feat;p->rank=HAS_REAL_FEAT(ch,feat)+LEVELUP(ch)->feats[feat];
  if(feat_spell(feat)) { p->kind=DESTINY_FEAT_SPELL;p->detail=feat_spell(feat);p->detail2=GET_SKILL(ch,p->detail); }
  LEVELUP(ch)->destiny_last_pick=n+1;++LEVELUP(ch)->destiny_pick_count;
}
void epic_destiny_study_detail(struct char_data *ch,int kind,int detail,int detail2)
{
  int n=LEVELUP(ch)->destiny_last_pick;
  struct epic_destiny_feat_pick *p;
  if(n<1 || n>LEVELUP(ch)->destiny_pick_count) return;
  p=&LEVELUP(ch)->destiny_feat_picks[n-1];p->kind=kind;p->detail=detail;p->detail2=detail2;
}
bool epic_destiny_study_picks_commit(struct char_data *ch)
{
  struct epic_destiny_feat_pick merged[DESTINY_FEAT_PICKS]; int i,j=0,n;
  if(!LEVELUP(ch)) return false;
  n=LEVELUP(ch)->destiny_pick_count;
  if(n<0 || n>DESTINY_FEAT_PICKS || !epic_destiny_feat_picks_valid(LEVELUP(ch)->destiny_feat_picks,n)) return false;
  memcpy(merged,ch->player_specials->saved.destiny_feat_picks,sizeof(merged));
  for(i=0;i<DESTINY_FEAT_PICKS && j<n;++i)
    if(!merged[i].feat) merged[i]=LEVELUP(ch)->destiny_feat_picks[j++];
  if(j!=n || !epic_destiny_feat_picks_valid(merged,ch->player_specials->saved.destiny_feats_spent+n)) return false;
  memcpy(ch->player_specials->saved.destiny_feat_picks,merged,sizeof(merged));return true;
}

static bool remove_picks(struct char_data *ch,const struct epic_destiny_feat_pick *p,int spent)
{
  int i,j,counts[DESTINY_FEAT_PICKS]={0},order[DESTINY_FEAT_PICKS],n=0,remove_dr=0;
  if(!epic_destiny_feat_picks_valid(p,spent)) return false;
  for(i=0;i<DESTINY_FEAT_PICKS;++i) if(p[i].feat) {
    if(HAS_REAL_FEAT(ch,p[i].feat)<p[i].rank) return false;
    for(j=0;j<DESTINY_FEAT_PICKS;++j) if(p[i].feat==p[j].feat) ++counts[i];
    if(HAS_REAL_FEAT(ch,p[i].feat)<counts[i]) return false;
    if(p[i].feat==FEAT_DAMAGE_REDUCTION) remove_dr=1;
    if(p[i].feat==FEAT_EPIC_POWER_KNOWLEDGE) {
      int found=0;
      for(j=0;j<6;j+=2) if(EPIC_CHOICES(ch).powers[j]==p[i].detail && EPIC_CHOICES(ch).powers[j+1]==p[i].detail2) found=1;
      if(!found) return false;
    }
    order[n++]=i;
  }
  /* Higher original ranks are removed first, preserving ordinary power pairs. */
  for(i=0;i<n;++i) for(j=i+1;j<n;++j)
    if(p[order[i]].rank<p[order[j]].rank) { int t=order[i];order[i]=order[j];order[j]=t; }
  for(j=0;j<n;++j) {
    const struct epic_destiny_feat_pick *pick=&p[order[j]]; int f=pick->feat;
    int ranks=HAS_REAL_FEAT(ch,f),sub;
    SET_FEAT(ch,f,ranks-1);
    if(pick->kind==DESTINY_FEAT_COMBAT) {
      sub=feat_to_cfeat(f);REMOVE_BIT_AR(ch->char_specials.saved.combat_feats[sub],pick->detail);
    } else if(pick->kind==DESTINY_FEAT_SCHOOL) {
      sub=feat_to_sfeat(f);REMOVE_BIT(ch->char_specials.saved.school_feats[sub],1<<pick->detail);
    } else if(pick->kind==DESTINY_FEAT_SKILL) GET_SKILL_FEAT(ch,pick->detail,feat_to_skfeat(f))=false;
    else if(pick->kind==DESTINY_FEAT_PRACTICED) ch->char_specials.saved.practiced_spellcaster_classes[pick->detail]=false;
    if(pick->kind==DESTINY_FEAT_SPELL && ranks==1) SET_SKILL(ch,pick->detail,pick->detail2);
    switch(f) {
      case FEAT_GREAT_STRENGTH:--GET_REAL_STR(ch);break;
      case FEAT_GREAT_DEXTERITY:--GET_REAL_DEX(ch);break;
      case FEAT_GREAT_CONSTITUTION:--GET_REAL_CON(ch);break;
      case FEAT_GREAT_INTELLIGENCE:--GET_REAL_INT(ch);break;
      case FEAT_GREAT_WISDOM:--GET_REAL_WIS(ch);break;
      case FEAT_GREAT_CHARISMA:--GET_REAL_CHA(ch);break;
      case FEAT_EPIC_PSI_MIND:GET_REAL_MAX_PSP(ch)=MAX(0,GET_REAL_MAX_PSP(ch)-50);break;
      case FEAT_EPIC_POWER_KNOWLEDGE:
        for(i=0;i<6;i+=2) if(EPIC_CHOICES(ch).powers[i]==pick->detail && EPIC_CHOICES(ch).powers[i+1]==pick->detail2) break;
        for(;i<4;++i) EPIC_CHOICES(ch).powers[i]=EPIC_CHOICES(ch).powers[i+2];
        EPIC_CHOICES(ch).powers[4]=EPIC_CHOICES(ch).powers[5]=0;break;
      default:break;
    }
    if(ranks==1) switch(f) {
      case FEAT_EPIC_DISCIPLINE_FOCUS:EPIC_CHOICES(ch).discipline=0;break;
      case FEAT_EPIC_EFFICIENT_ITEM_CREATION:EPIC_CHOICES(ch).craft_category=0;break;
      case FEAT_EPIC_ANATOMICAL_SAVANT:EPIC_CHOICES(ch).anatomy_weapon=0;break;
      case FEAT_EPIC_EVOLVED_SUMMONS:EPIC_CHOICES(ch).summon_doctrine=0;break;
      case FEAT_LEGENDARY_COMPANION_ELEMENTAL_BOND:EPIC_CHOICES(ch).companion_element=0;break;
      case FEAT_IMPROVED_SPELL_CAPACITY:EPIC_CHOICES(ch).capacity_class=0;break;
      case FEAT_HIGH_ELF_CANTRIP:ch->player_specials->saved.high_elf_cantrip=0;break;
      case FEAT_DRAGONBORN_ANCESTRY:ch->player_specials->saved.dragonborn_draconic_ancestry=0;break;
      default:break;
    }
  }
  /* Native feat DR uses one shared aggregate instance. Preserve other sources. */
  if(remove_dr) {
    struct damage_reduction_type **at=&GET_DR(ch),*dr;
    while(*at) { dr=*at;
      if(dr->feat==FEAT_DAMAGE_REDUCTION) {
        dr->amount=HAS_REAL_FEAT(ch,FEAT_DAMAGE_REDUCTION)*3;
        if(!dr->amount) { *at=dr->next;free(dr);continue; }
      }
      at=&dr->next;
    }
  }
  return true;
}

bool epic_destiny_respec_recover(struct char_data *ch)
{
  MYSQL_POOL_CONN *connection;MYSQL_RES *result;MYSQL_ROW row;
  char query[256],payload[DESTINY_FEAT_RECORD_SIZE]; int64_t sequence=0;
  struct epic_destiny_feat_pick picks[DESTINY_FEAT_PICKS];int spent;
  if(!ch || IS_NPC(ch) || !ch->player_specials) return false;
  if(!EPIC_DESTINY(ch).destiny) return true;
  if(!mysql_available || !(connection=mysql_pool_acquire())) return false;
  snprintf(query,sizeof(query),"SELECT award_sequence,purchases FROM epic_destiny_respecs WHERE player_id=%ld AND award_sequence>%lld ORDER BY award_sequence LIMIT 2",GET_IDNUM(ch),(long long)ch->player_specials->saved.destiny_respec_ack);
  if(mysql_query(connection->conn,query) || !(result=mysql_store_result(connection->conn))) { mysql_pool_release(connection);return false; }
  if(mysql_num_rows(result)>1) { mysql_free_result(result);mysql_pool_release(connection);return false; }
  row=mysql_fetch_row(result);
  if(row) {
    if(!row[0] || !row[1] || strlen(row[1])>=sizeof(payload)) { mysql_free_result(result);mysql_pool_release(connection);return false; }
    sequence=strtoll(row[0],NULL,10);strcpy(payload,row[1]);
  }
  mysql_free_result(result);mysql_pool_release(connection);
  if(sequence) {
    char current[DESTINY_FEAT_RECORD_SIZE];
    if(sequence<=0 || sequence>EPIC_DESTINY(ch).award_sequence ||
        !epic_destiny_feat_picks_decode(payload,picks,&spent) ||
        !epic_destiny_feat_picks_encode(ch->player_specials->saved.destiny_feat_picks,
          ch->player_specials->saved.destiny_feats_spent,current,sizeof(current)) || strcmp(current,payload) ||
        !remove_picks(ch,picks,spent)) return false;
    if(ch->player_specials->saved.destiny_archmage_slot_class) {
      int cls=ch->player_specials->saved.destiny_archmage_slot_class-1;
      int mask=ch->player_specials->saved.destiny_archmage_slot_mask;
      ch->player_specials->destiny_archmage_slot_ready=false;
      if(!spell_prep_archmage_revoke_slots(ch,cls,mask)) return false;
      ch->player_specials->saved.destiny_archmage_slot_class=0;
      ch->player_specials->saved.destiny_archmage_slot_mask=0;
    }
    epic_destiny_effects_cancel_owned(ch);
    memset(ch->player_specials->saved.destiny_feat_picks,0,sizeof(ch->player_specials->saved.destiny_feat_picks));
    ch->player_specials->saved.destiny_feats_spent=0;
    ch->player_specials->saved.destiny_respec_ack=sequence;
    ch->player_specials->destiny_respec_pending=true;
  }
  if(ch->player_specials->destiny_respec_pending) {
    bool saved=save_char_checked(ch,1);
    if(saved) ch->player_specials->destiny_respec_pending=false;
    /* A successful checkpoint activates the destination before rebuilding.
     * A failed one instead rebuilds with pending benefits suppressed. */
    if(ch->desc && STATE(ch->desc)==CON_PLAYING) {
      int hp=GET_HIT(ch),psp=GET_PSP(ch),move=GET_MOVE(ch);
      struct follow_type *f;
      affect_total(ch);
      GET_HIT(ch)=MIN(hp,GET_MAX_HIT(ch));GET_PSP(ch)=MIN(psp,GET_MAX_PSP(ch));GET_MOVE(ch)=MIN(move,GET_MAX_MOVE(ch));
      for(f=ch->followers;f;f=f->next) epic_destiny_companion_refresh(f->follower);
    }
    if(!saved) return false;
  }
  return true;
}

void epic_destiny_respec_command(struct char_data *ch,const char *argument)
{
  static const char *const aliases[]={"none","lich","vampire","champion","divine","archmage","primal","trickster","mind","creation","seeker","deathknight","lycanthrope"};
  char arg[MAX_INPUT_LENGTH],option[MAX_INPUT_LENGTH],confirm[MAX_INPUT_LENGTH],extra[MAX_INPUT_LENGTH],uid[33],receipt[64],payload[DESTINY_FEAT_RECORD_SIZE];
  int destiny=0,i,deity=0,energy=0;struct epic_destiny_state prepared;
  struct epic_destiny_actor actor;MYSQL_POOL_CONN *connection;enum epic_destiny_store_result r;
  argument=one_argument(argument,arg,sizeof(arg));argument=one_argument(argument,option,sizeof(option));argument=one_argument(argument,confirm,sizeof(confirm));one_argument(argument,extra,sizeof(extra));
  if(!ch || IS_NPC(ch) || !ch->desc) return;
  if(!*arg || !str_cmp(arg,"list")) {
    send_to_char(ch,"\r\n  \tRWARNING: DESTINY RESPEC COSTS HALF YOUR DESTINY XP.\tn\r\n  Your destiny level will be recalculated from the remaining XP.\r\n  Daily usage and cooldowns remain. Destiny-funded feat ranks are\r\n  removed; points available depend on your new destiny level.\r\n\r\n");
    for(i=1;i<DESTINY_COUNT;++i) send_to_char(ch,"  \tY%2d.\tn %-20s %-12s %s\tn\r\n",i,epic_destiny_catalog[i].name,aliases[i],epic_destiny_selectable(i) ? "\tGavailable":"\tystaged");
    send_to_char(ch,"\r\n  Use: \tWdestiny respec <number|alias> [positive|negative]\tn\r\n  Review the cost to receive a confirmation code.\r\n");return;
  }
  destiny=epic_destiny_lookup(arg);
  if(*option && str_cmp(option,"positive") && str_cmp(option,"negative")) {
    if(*confirm) { send_to_char(ch,"Invalid respec syntax. Request a new preview.\r\n");return; }
    strlcpy(confirm,option,sizeof(confirm));*option='\0';
  }
  if(!destiny || *extra || (destiny!=DESTINY_DIVINE && *option)) {
    send_to_char(ch,"Use destiny respec <id|alias> [positive|negative] [code].\r\n");return;
  }
  if(!epic_destiny_selectable(destiny) && destiny!=EPIC_DESTINY(ch).destiny) { send_to_char(ch,"That destination is staged; inspect it with destiny inspect.\r\n");return; }
  if(GET_LEVEL(ch)!=30 || !EPIC_DESTINY(ch).destiny || STATE(ch->desc)!=CON_PLAYING || FIGHTING(ch) ||
      GET_POS(ch)<POS_RESTING || GET_CRAFT(ch).craft_duration>0) {
    send_to_char(ch,"Destiny respec requires an enrolled level 30 character, out of\r\ncombat and not crafting or studying.\r\n");return;
  }
  if(!epic_destiny_flush(ch) || !epic_destiny_respec_recover(ch) || !epic_destiny_player_valid(ch,NULL,0)) {
    send_to_char(ch,"Destiny recovery is pending; retry when storage is available.\r\n");return;
  }
  if(destiny==DESTINY_DIVINE) {
    deity=GET_DEITY(ch);
    if(!religion_deity_valid(deity)) { send_to_char(ch,"Divine Exemplar requires a current valid patron.\r\n");return; }
    energy=!str_cmp(option,"negative") ? 2 : !str_cmp(option,"positive") ? 1 :
        EPIC_DESTINY(ch).patron_energy[deity] ? EPIC_DESTINY(ch).patron_energy[deity] :
        destiny==EPIC_DESTINY(ch).destiny && deity==EPIC_DESTINY(ch).deity ? EPIC_DESTINY(ch).divine_energy :
        deity_list[deity].alignment==ALIGNMENT_EVIL ? 2 : deity_list[deity].alignment==ALIGNMENT_GOOD ? 1:0;
    if(!energy || (deity_list[deity].alignment==ALIGNMENT_GOOD && energy!=1) ||
        (deity_list[deity].alignment==ALIGNMENT_EVIL && energy!=2)) {
      send_to_char(ch,"Choose an appropriate energy for your patron; neutral patrons\r\npermit either choice.\r\n");return;
    }
    if((EPIC_DESTINY(ch).patron_energy[deity] && EPIC_DESTINY(ch).patron_energy[deity]!=energy) ||
       (EPIC_DESTINY(ch).destiny==DESTINY_DIVINE && EPIC_DESTINY(ch).deity==deity &&
        EPIC_DESTINY(ch).divine_energy!=energy)) {
      send_to_char(ch,"Your existing patron's Invocation energy cannot be changed\r\nby this respec.\r\n");return;
    }
  }
  actor.npc=false;actor.evil=IS_EVIL(ch);actor.level=GET_LEVEL(ch);
  if(!epic_destiny_prepare_respec(&EPIC_DESTINY(ch),&actor,destiny,deity,energy,&prepared)) {
    send_to_char(ch,"That destiny is unavailable with your current alignment or patron.\r\n");return;
  }
  if(destiny==DESTINY_ARCHMAGE && !epic_destiny_casting_eligible(ch,0,false))
    send_to_char(ch,"Your current build has no eligible casting option for Archmage's\r\ncasting bonuses.\r\n");
  if(!epic_destiny_feat_picks_encode(ch->player_specials->saved.destiny_feat_picks,
      ch->player_specials->saved.destiny_feats_spent,payload,sizeof(payload))) {
    send_to_char(ch,"Destiny feat records are invalid; contact staff.\r\n");return;
  }
  if(!*confirm) {
    if(!legendary_uuid_generate(uid)) { send_to_char(ch,"Unable to generate a confirmation code; try again.\r\n");return; }
    memcpy(ch->player_specials->destiny_respec_code,uid,8);ch->player_specials->destiny_respec_code[8]='\0';
    ch->player_specials->destiny_respec_target=destiny;ch->player_specials->destiny_respec_deity=deity;
    ch->player_specials->destiny_respec_energy=energy;ch->player_specials->destiny_respec_sequence=EPIC_DESTINY(ch).award_sequence;
    ch->player_specials->destiny_respec_expires=epic_destiny_now()+300;
    if(strlcpy(ch->player_specials->destiny_respec_purchases,payload,sizeof(ch->player_specials->destiny_respec_purchases))>=sizeof(ch->player_specials->destiny_respec_purchases)) {
      *ch->player_specials->destiny_respec_code='\0';send_to_char(ch,"Unable to prepare respec confirmation; contact staff.\r\n");return;
    }
    send_to_char(ch,"\r\n  \tRWARNING: THIS RESPEC REMOVES HALF YOUR DESTINY XP.\tn\r\n  Current: %lld XP, level %d\r\n  Lost: %lld XP  |  Remaining: %lld XP, level %d\r\n  Destination: \tW%s\tn\r\n  Destiny choices and purchased destiny feat ranks will be cleared.\r\n",(long long)EPIC_DESTINY(ch).xp,epic_destiny_level(EPIC_DESTINY(ch).xp),(long long)(EPIC_DESTINY(ch).xp-prepared.xp),(long long)prepared.xp,epic_destiny_level(prepared.xp),epic_destiny_catalog[destiny].name);
    for(i=0;i<DESTINY_FEAT_PICKS;++i) if(ch->player_specials->saved.destiny_feat_picks[i].feat)
      send_to_char(ch,"  Remove one purchased rank of %s\r\n    (original rank %d).\r\n",feat_list[ch->player_specials->saved.destiny_feat_picks[i].feat].name,ch->player_specials->saved.destiny_feat_picks[i].rank);
    send_to_char(ch,"  Character levels and ordinary feat ranks remain.\r\n  To confirm within 5 minutes, enter:\r\n  \tWdestiny respec %s%s%s %s\tn\r\n",aliases[destiny],*option ? " ":"",option,ch->player_specials->destiny_respec_code);return;
  }
  if(!*ch->player_specials->destiny_respec_code || str_cmp(confirm,ch->player_specials->destiny_respec_code) ||
      ch->player_specials->destiny_respec_target!=destiny || ch->player_specials->destiny_respec_deity!=deity ||
      ch->player_specials->destiny_respec_energy!=energy || ch->player_specials->destiny_respec_sequence!=EPIC_DESTINY(ch).award_sequence ||
      strcmp(ch->player_specials->destiny_respec_purchases,payload) ||
      epic_destiny_now()>=ch->player_specials->destiny_respec_expires) {
    *ch->player_specials->destiny_respec_code='\0';
    send_to_char(ch,"Confirmation code invalid, expired, or details changed.\r\nRequest a new respec preview.\r\n");return;
  }
  *ch->player_specials->destiny_respec_code='\0';
  if(!save_char_checked(ch,1) || !legendary_uuid_generate(uid) ||
      !epic_destiny_feat_picks_encode(ch->player_specials->saved.destiny_feat_picks,ch->player_specials->saved.destiny_feats_spent,payload,sizeof(payload)) ||
      !(connection=mysql_pool_acquire())) { send_to_char(ch,"Respec could not be checkpointed; retry later.\r\n");return; }
  snprintf(receipt,sizeof(receipt),"respec:%s",uid);
  r=epic_destiny_mysql_respec(connection->conn,GET_IDNUM(ch),&EPIC_DESTINY(ch),&prepared,&DESTINY_EARN(ch),
      &ch->player_specials->destiny_revision,receipt,payload);
  mysql_pool_release(connection);
  if(r==DESTINY_STORE_PENDING) ch->player_specials->destiny_sql_uncertain=true;
  if(r!=DESTINY_STORE_COMMITTED && r!=DESTINY_STORE_DUPLICATE) { send_to_char(ch,"Respec awaits a confirmed storage result; retry recovery\r\nbefore changing choices.\r\n");return; }
  if(!epic_destiny_respec_recover(ch)) { send_to_char(ch,"Respec is committed; its character checkpoint is pending recovery.\r\n");return; }
  send_to_char(ch,"Your destiny is now %s, level %d.\r\n%d destiny epic feat points are available in study.\r\n",epic_destiny_catalog[destiny].name,epic_destiny_level(EPIC_DESTINY(ch).xp),epic_destiny_player_feat_points(ch));
}
