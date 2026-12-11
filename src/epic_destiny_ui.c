#include "conf.h"
#include "sysdep.h"
#include "structs.h"
#include "utils.h"
#include "comm.h"
#include "handler.h"
#include "interpreter.h"
#include "spells.h"
#include "spell_prep.h"
#include "domains_schools.h"
#include "religion.h"
#include "deities.h"
#include "legendary_identity.h"
#include "epic_destiny_player.h"
#include "epic_destiny_runtime.h"
#include "epic_destiny_effects.h"
#include "epic_destiny_commands.h"
#include "epic_destiny_feats.h"
#include "epic_destiny_ui.h"
#include "mob_utils.h"
#include <errno.h>

static const char *const aliases[]={"none","lich","vampire","champion","divine","archmage","primal","trickster","mind","creation","seeker","deathknight","lycanthrope"};
/* Catalog descriptions are prose, not terminal-width-aware output. Wrap them
 * independently of the player's terminal size, keeping room for indentation. */
static void display_prose(struct char_data *ch,const char *text)
{
  const char *end,*space;int length;
  while(text && *text) {
    while(*text==' ') ++text;
    if(!*text) break;
    length=(int)strlen(text);
    if(length>68) {
      end=text+68;space=end;
      while(space>text && *space!=' ') --space;
      if(space>text) end=space;
    } else end=text+length;
    send_to_char(ch,"    \tw%.*s\tn\r\n",(int)(end-text),text);
    text=end;
  }
}
static bool number(const char *s,long min,long max,long *out)
{
  char *end;long n;
  if(!s || !*s) return false;
  errno=0;n=strtol(s,&end,10);
  if(errno || *end || n<min || n>max) return false;
  *out=n;return true;
}
const char *epic_destiny_branch_help(int d,int l)
{
  switch(d*100+l) {
    case 1201:return "1 Werebear; 2 Wererat; 3 Weretiger; 4 Werewolf";
    case 107:return "1 Grave Scholar (requires known/prepared Necromancy); 2 Death's Hand";
    case 210:return "1 Blood Drain; 2 Domination; 3 Children of the Night";
    case 301:return "1 Assault; 2 Bastion; 3 Pursuit";
    case 401:return "1 Protection; 2 Restoration; 3 Judgment";
    case 404:return "1 Arms; 2 Mysteries (requires offensive casting/blast)";
    case 501:return "1 School (detail: native school ID 1-8, requires known/prepared spell); 2 Universalist";
    case 504:return "1 PSP (requires PSP); 2 Slots (detail: class ID); 3 Wellspring";
    case 601:return "1 Beast; 2 Storm (detail: 1 fire, 2 cold, 3 electricity); 3 Earth";
    case 605:return "1 Eligible companion (detail: companion name); 2 Solitary";
    case 701:return "1 Precision; 2 Deception; 3 Mobility";
    case 705:return "1 Precision Mastery (requires sneak attack); 2 Opportunist";
    case 801:return "1 Focus; 2 Insight; 3 Will";
    case 805:return "1 PSP (requires PSP); 2 Renewal";
    case 901:return "1 Weapon focus; 2 Armor focus; 3 Device focus (held/wielded wand, staff, quarterstaff, spellbook or instrument)";
    case 903:return "1 Bomb; 2 Salve; 3 Ward";
    case 1001:case 1004:case 1007:return "1 Blade; 2 Ward; 3 Vitality; 4 Resolve; 5 Lore; 6 Arcana (requires eligible casting); choose distinct discoveries";
    case 1003:return "1 Strike; 2 Mend; 3 Shelter; 4 Spark";
    case 1005:return "1 PSP (requires PSP); 2 Movement (requires movement capacity); 3 Healing";
    case 1008:return "1 Evasive; 2 Resolute; 3 Mobile";
    case 1009:return "1 Improve first discovery; 2 Improve second; 3 Improve third";
    case 1010:return "1 Second technique (detail: different technique ID 1-4); 2 Perfect Technique";
    default:return "No branch choice";
  }
}
static void inspect(struct char_data *ch,int d)
{
  int l;
  send_to_char(ch,"\r\n\tC-- \tY%s \tC--------------------------------\tn\r\n",epic_destiny_catalog[d].name);
  send_to_char(ch,"  Alias: \tW%s\tn  |  Status: %s\tn\r\n",aliases[d],
    epic_destiny_selectable(d) ? "\tGavailable":"\tystaged; selection closed");
  send_to_char(ch,"  Requires level 30%s;\r\n  selection costs no gold or ordinary XP.\r\n",
    (d==DESTINY_LICH || d==DESTINY_DEATH_KNIGHT) ? " and evil alignment":"");
  display_prose(ch,"At level 30 you can earn destiny XP before choosing a path; that XP and its levels are banked until you select this destiny. Daily limits: 1000 total, 250/category; resets at 00:00 UTC. Earned benefits survive character-level loss. A free study epic feat is earned at levels 2, 4, 6, 8, 10.");
  send_to_char(ch,"\r\n  \tCReading the milestones\tn\r\n");
  display_prose(ch,"Actions: P passive, S standard, W swift window, R lethal reaction. Times are seconds (cooldown/duration). No consumable cost unless stated.");
  display_prose(ch,"C is character level capped at 30; M is your highest permanent attribute modifier, minimum zero. Saving DC is 10 + C/2 + M.");
  send_to_char(ch,"\r\n  \tCMilestones\tn\r\n");
  for(l=1;l<=10;++l) {
    send_to_char(ch,"\r\n  \tY%2d. %s\tn  |  cumulative XP %lld\r\n",l,epic_destiny_reward_name(d,l),
      (long long)epic_destiny_threshold(l));
    display_prose(ch,epic_destiny_reward_detail(d,l));
    display_prose(ch,epic_destiny_reward_action(d,l));
    if(epic_destiny_catalog[d].branches[l]) { send_to_char(ch,"    \tCChoices:\tn\r\n");display_prose(ch,epic_destiny_branch_help(d,l)); }
  }
  send_to_char(ch,"\r\n");display_prose(ch,"Selection is confirmed explicitly. Destiny respec removes half your destiny XP while preserving daily usage and cooldowns.");
}
static bool idle(struct char_data *ch)
{
  return ch && !IS_NPC(ch) && ch->desc && STATE(ch->desc)==CON_PLAYING && !FIGHTING(ch) &&
    GET_HIT(ch)>0 && GET_POS(ch)>=POS_RESTING && !GET_CRAFT(ch).craft_duration && !ch->player_specials->destiny_flush_busy;
}
static void rebuild(struct char_data *ch)
{
  struct follow_type *f;
  affect_total(ch);epic_destiny_undead_check_equipment(ch);
  GET_HIT(ch)=MIN(GET_HIT(ch),GET_MAX_HIT(ch));GET_MOVE(ch)=MIN(GET_MOVE(ch),GET_MAX_MOVE(ch));GET_PSP(ch)=MIN(GET_PSP(ch),GET_MAX_PSP(ch));
  for(f=ch->followers;f;f=f->next) epic_destiny_companion_refresh(f->follower);
}
/* The SQL snapshot is recoverable if the subsequent pfile checkpoint fails.
 * Suppress benefits until a complete checkpoint succeeds; never replay mutations. */
static bool publish(struct char_data *ch,const struct epic_destiny_state *next,const char *kind,long staff)
{
  char uid[33],receipt[65];enum epic_destiny_store_result result;
  if(!save_char_checked(ch,1) || !legendary_uuid_generate(uid)) return false;
  snprintf(receipt,sizeof(receipt),"%s:%ld:%s",kind,staff,uid);
  result=epic_destiny_player_commit(ch,next,receipt);
  if(result!=DESTINY_STORE_COMMITTED) return false;
  if(((EPIC_DESTINY(ch).destiny==DESTINY_ARCHMAGE && EPIC_DESTINY(ch).choices[4].branch==2 &&
      !ch->player_specials->destiny_archmage_slot_ready) ||
      (ch->player_specials->saved.destiny_archmage_slot_class &&
       (EPIC_DESTINY(ch).destiny!=DESTINY_ARCHMAGE || EPIC_DESTINY(ch).choices[4].branch!=2))) &&
      !epic_destiny_archmage_slots_recover(ch)) {
    ch->player_specials->destiny_load_failed=true;rebuild(ch);
    send_to_char(ch,"Destiny slot recovery is pending; use destiny recover.\r\n");return false;
  }
  if(!save_char_checked(ch,1)) {
    ch->player_specials->destiny_load_failed=true;rebuild(ch);
    send_to_char(ch,"Destiny change committed; character checkpoint is pending.\r\nUse destiny recover when storage is available.\r\n");return false;
  }
  rebuild(ch);return true;
}
bool epic_destiny_casting_eligible(struct char_data *ch,int school,bool offensive)
{
  int c;struct known_spell_data *known;struct prep_collection_spell_data *prepared;
  if(!ch || IS_NPC(ch) || !ch->player_specials) return false;
  if(!school && CLASS_LEVEL(ch,CLASS_WARLOCK)>0) return true;
  for(c=0;c<NUM_CLASSES;++c) if(CLASS_LEVEL(ch,c)>0) {
    for(known=ch->player_specials->saved.known_spells[c];known;known=known->next)
      if(known->spell>0 && known->spell<=MAX_SPELLS && !spell_info[known->spell].no_player && is_min_level_for_spell(ch,c,known->spell) && !IS_EPIC_SPELL(known->spell) &&
          (!school || spell_info[known->spell].schoolOfMagic==school) && (!offensive || spell_info[known->spell].violent)) return true;
    for(prepared=ch->player_specials->saved.spell_collection[c];prepared;prepared=prepared->next)
      if(prepared->spell>0 && prepared->spell<=MAX_SPELLS && !spell_info[prepared->spell].no_player && is_min_level_for_spell(ch,c,prepared->spell) && !IS_EPIC_SPELL(prepared->spell) &&
          (!school || spell_info[prepared->spell].schoolOfMagic==school) && (!offensive || spell_info[prepared->spell].violent)) return true;
    /* A prepared spell moves into this queue after casting. It remains a
     * usable class option while its normal preparation is in progress. */
    for(prepared=SPELL_PREP_QUEUE(ch,c);prepared;prepared=prepared->next)
      if(prepared->spell>0 && prepared->spell<=MAX_SPELLS && !spell_info[prepared->spell].no_player && is_min_level_for_spell(ch,c,prepared->spell) && !IS_EPIC_SPELL(prepared->spell) &&
          (!school || spell_info[prepared->spell].schoolOfMagic==school) && (!offensive || spell_info[prepared->spell].violent)) return true;
  }
  return false;
}
/* Deep Reserves must use a native class slot, not a warlock invocation,
 * psionic power, or a spell circle the chosen class cannot actually cast. */
bool epic_destiny_archmage_slot_eligible(struct char_data *ch,int casting_class,int circle)
{
  if(!ch || IS_NPC(ch) || !ch->player_specials || casting_class<0 || casting_class>=NUM_CLASSES ||
      casting_class==CLASS_WARLOCK ||
      (!IS_SPELLCASTER_CLASS(casting_class) && casting_class!=CLASS_BLACKGUARD) ||
      CLASS_LEVEL(ch,casting_class)<=0 || circle<1 || circle>3) return false;
  return get_class_highest_circle(ch,casting_class)>=circle &&
    compute_slots_by_circle(ch,casting_class,circle)>0;
}
static bool prerequisite(struct char_data *ch,int level,int branch,int detail)
{
  int key=EPIC_DESTINY(ch).destiny*100+level;
  if(key==705 && branch==1) return HAS_FEAT(ch,FEAT_SNEAK_ATTACK)>0;
  if(key==107 && branch==1) return epic_destiny_casting_eligible(ch,NECROMANCY,false);
  if(key==501 && branch==1) return epic_destiny_casting_eligible(ch,detail,false);
  if(key==404 && branch==2) return epic_destiny_casting_eligible(ch,0,true);
  if((key==1001 || key==1004 || key==1007) && branch==6) return epic_destiny_casting_eligible(ch,0,false);
  if((key==504 || key==805 || key==1005) && branch==1) return GET_MAX_PSP(ch)>0;
  if(key==1005 && branch==2) return GET_MAX_MOVE(ch)>0;
  if(key==504 && branch==2) return epic_destiny_archmage_slot_eligible(ch,detail,1);
  return true;
}
static void select_path(struct char_data *ch,const char *argument)
{
  char name[MAX_INPUT_LENGTH],option[MAX_INPUT_LENGTH],confirm[MAX_INPUT_LENGTH],extra[MAX_INPUT_LENGTH];
  int d,deity=0,energy=0;struct epic_destiny_actor actor;struct epic_destiny_state next;
  argument=one_argument(argument,name,sizeof(name));argument=one_argument(argument,option,sizeof(option));argument=one_argument(argument,confirm,sizeof(confirm));one_argument(argument,extra,sizeof(extra));
  d=epic_destiny_lookup(name);
  if(!d || *extra || (*option && str_cmp(option,"confirm") && str_cmp(option,"positive") && str_cmp(option,"negative")) ||
      (*confirm && str_cmp(confirm,"confirm")) || (!str_cmp(option,"confirm") && *confirm) || (d!=DESTINY_DIVINE && (*confirm || (*option && str_cmp(option,"confirm"))))) goto usage;
  if(!epic_destiny_selectable(d)) { send_to_char(ch,"That path is staged. Inspect it now; selection opens when its\r\ncomplete abilities are enabled.\r\n");return; }
  if(!idle(ch) || GET_LEVEL(ch)!=30 || GET_REAL_RACE(ch)==RACE_LICH || GET_REAL_RACE(ch)==RACE_VAMPIRE ||
      !epic_destiny_flush(ch) || !epic_destiny_player_valid(ch,NULL,0)) {
    send_to_char(ch,"Selection requires a level 30 player, out of combat/crafting/study,\r\nwith recovered destiny storage. Legacy undead races await migration.\r\n");return;
  }
  if(d==DESTINY_DIVINE) {
    deity=GET_DEITY(ch);if(!religion_deity_valid(deity)) { send_to_char(ch,"Choose a valid patron through religion first.\r\n");return; }
    energy=!str_cmp(option,"negative") ? 2:!str_cmp(option,"positive") ? 1:
      deity_list[deity].alignment==ALIGNMENT_EVIL ? 2:deity_list[deity].alignment==ALIGNMENT_GOOD ? 1:0;
    if(!energy || (deity_list[deity].alignment==ALIGNMENT_GOOD && energy!=1) ||
        (deity_list[deity].alignment==ALIGNMENT_EVIL && energy!=2)) {
      send_to_char(ch,"Choose positive energy for a good patron, negative for an evil\r\npatron, or either for a neutral patron.\r\n");return;
    }
  }
  actor.npc=false;actor.evil=IS_EVIL(ch);actor.level=GET_LEVEL(ch);
  if(!epic_destiny_prepare_selection(&EPIC_DESTINY(ch),&actor,d,epic_destiny_now(),deity,energy,&next)) {
    send_to_char(ch,"You already have a destiny or do not meet its alignment requirements.\r\nUse destiny respec to switch an existing path.\r\n");return;
  }
  if(d==DESTINY_ARCHMAGE && !epic_destiny_casting_eligible(ch,0,false))
    send_to_char(ch,"Your current build has no eligible casting option for Archmage's\r\ncasting bonuses.\r\n");
  if(str_cmp(option,"confirm") && str_cmp(confirm,"confirm")) {
    inspect(ch,d);send_to_char(ch,"To select, repeat: destiny select %s%s confirm\r\n",aliases[d],d==DESTINY_DIVINE ? (energy==1 ? " positive":" negative"):"");return;
  }
  if(publish(ch,&next,"select",0)) {
    int level=epic_destiny_level(EPIC_DESTINY(ch).xp);
    send_to_char(ch,"You have selected %s at destiny level %d, unlocking the milestones earned with your banked XP.\r\n",
      epic_destiny_catalog[d].name,level);
    if(level<10) send_to_char(ch,"Earn %lld more destiny XP for the next milestone.\r\n",
      (long long)(epic_destiny_threshold(level+1)-EPIC_DESTINY(ch).xp));
    if(epic_destiny_player_feat_points(ch)) send_to_char(ch,"You have %d epic feat point%s available in study.\r\n",
      epic_destiny_player_feat_points(ch),epic_destiny_player_feat_points(ch)==1 ? "":"s");
  }
  else send_to_char(ch,"Selection awaits a confirmed storage/checkpoint result.\r\nUse destiny recover before retrying.\r\n");
  return;
usage:send_to_char(ch,"Usage: destiny select <id|alias> [positive|negative] [confirm]\r\n");
}
static void choose(struct char_data *ch,const char *argument)
{
  char a[5][MAX_INPUT_LENGTH];long level,branch,detail=0;int i,confirm;struct epic_destiny_state next;
  struct char_data *pet=NULL;bool pet_choice;
  for(i=0;i<5;++i) argument=one_argument(argument,a[i],sizeof(a[i]));
  if(!number(a[0],1,10,&level)) { send_to_char(ch,"Use: destiny choice <level> <branch> [detail] [confirm]\r\nInspect your path for numbered branches.\r\n");return; }
  if(!*a[1]) {
    send_to_char(ch,"\r\n  \tYLevel %ld choices\tn\r\n",level);display_prose(ch,epic_destiny_branch_help(EPIC_DESTINY(ch).destiny,(int)level));
    if(EPIC_DESTINY(ch).destiny==DESTINY_ARCHMAGE && level==4)
      send_to_char(ch,"  Slot class IDs: wizard 0, cleric 1, druid 5, sorcerer 7,\r\n  paladin 8, ranger 9, bard 10, alchemist 17, blackguard 24,\r\n  inquisitor 26, summoner 27. The class must have native slots.\r\n");
    return;
  }
  if(!number(a[1],1,6,&branch) || *a[4]) goto invalid;
  pet_choice=EPIC_DESTINY(ch).destiny==DESTINY_PRIMAL && level==5 && branch==1;
  confirm=!str_cmp(a[2],"confirm") || !str_cmp(a[3],"confirm");
  if(pet_choice) {
    if(!*a[2] || !str_cmp(a[2],"confirm") ||
        !(pet=get_char_vis(ch,a[2],NULL,FIND_CHAR_ROOM)) || !epic_destiny_companion_candidate(ch,pet)) goto invalid;
  } else if(*a[2] && str_cmp(a[2],"confirm") && !number(a[2],0,37,&detail)) goto invalid;
  if(EPIC_DESTINY(ch).destiny==DESTINY_ARCHMAGE && level==4 && branch==2 &&
      (!*a[2] || !str_cmp(a[2],"confirm"))) goto invalid;
  if((*a[3] && str_cmp(a[3],"confirm")) || (!str_cmp(a[2],"confirm") && *a[3])) goto invalid;
  if(!idle(ch) || !epic_destiny_flush(ch) || !epic_destiny_player_valid(ch,NULL,0) ||
      !prerequisite(ch,(int)level,(int)branch,(int)detail) ||
      !epic_destiny_prepare_choice(&EPIC_DESTINY(ch),(int)level,(int)branch,(int)detail,&next)) goto invalid;
  if(!confirm) {
    if(pet_choice) send_to_char(ch,"Bind %s as your Primal companion.\r\nRepeat: destiny choice 5 1 %s confirm\r\n",GET_NAME(pet),a[2]);
    else { send_to_char(ch,"\r\n  \tYLevel %ld choice: branch %ld, detail %ld\tn\r\n",level,branch,detail);display_prose(ch,epic_destiny_branch_help(EPIC_DESTINY(ch).destiny,(int)level));send_to_char(ch,"  Repeat with confirm. Changing a choice requires a destiny respec.\r\n"); }
    return;
  }
  if(pet_choice) {
    if((!*pet->epic_pet_uuid && !legendary_uuid_generate(pet->epic_pet_uuid)) ||
        !legendary_uuid_valid(pet->epic_pet_uuid) || !save_char_pets_checked(ch)) {
      send_to_char(ch,"The companion could not be identified and saved;\r\nno destiny choice was committed.\r\n");return;
    }
    strlcpy(next.companion_id,pet->epic_pet_uuid,sizeof(next.companion_id));
  }
  if(publish(ch,&next,"choice",0)) send_to_char(ch,"Destiny choice saved.\r\n");
  else send_to_char(ch,"Choice awaits a confirmed storage/checkpoint result; use destiny recover.\r\n");
  return;
invalid:send_to_char(ch,"Invalid, locked or already selected choice, unmet prerequisite,\r\nor character/storage busy. Inspect your destiny and use the printed\r\nbranch/detail IDs.\r\n");
}
static void admin(struct char_data *ch,const char *argument)
{
  char name[MAX_INPUT_LENGTH],op[MAX_INPUT_LENGTH],value[MAX_INPUT_LENGTH],reason[MAX_INPUT_LENGTH],confirm[MAX_INPUT_LENGTH],extra[MAX_INPUT_LENGTH];
  struct char_data *target;struct epic_destiny_state next;long amount;int i;
  if(GET_LEVEL(ch)<LVL_IMMORT) { send_to_char(ch,"Staff only.\r\n");return; }
  argument=one_argument(argument,name,sizeof(name));argument=one_argument(argument,op,sizeof(op));
  target=get_char_vis(ch,name,NULL,FIND_CHAR_WORLD);
  if(!target || IS_NPC(target) || !target->desc || STATE(target->desc)!=CON_PLAYING) { send_to_char(ch,"Choose an online playing PC.\r\n");return; }
  if(!str_cmp(op,"inspect")) {
    send_to_char(ch,"\r\n  \tYDestiny inspection: %s\tn\r\n  valid=%d  destiny=%d  XP=%lld\r\n  sequence=%lld  SQL revision=%llu\r\n  uncertain=%d  checkpoint_failed=%d\r\n",GET_NAME(target),epic_destiny_player_valid(target,NULL,0),EPIC_DESTINY(target).destiny,(long long)EPIC_DESTINY(target).xp,(long long)EPIC_DESTINY(target).award_sequence,(unsigned long long)target->player_specials->destiny_revision,target->player_specials->destiny_sql_uncertain,target->player_specials->destiny_load_failed);
    for(i=1;i<=10;++i) send_to_char(ch,"  %d branch=%d detail=%d ready=%lld\r\n",i,EPIC_DESTINY(target).choices[i].branch,EPIC_DESTINY(target).choices[i].detail,(long long)EPIC_DESTINY(target).ready[i]);
    return;
  }
  argument=one_argument(argument,value,sizeof(value));argument=one_argument(argument,reason,sizeof(reason));argument=one_argument(argument,confirm,sizeof(confirm));one_argument(argument,extra,sizeof(extra));
  if(GET_LEVEL(ch)<LVL_IMPL || GET_LEVEL(target)>=GET_LEVEL(ch) || !idle(target) || *extra || !*reason ||
      (str_cmp(op,"grant") && str_cmp(op,"clear-choices")) || !epic_destiny_flush(target) || !epic_destiny_player_valid(target,NULL,0) || !EPIC_DESTINY(target).destiny) goto invalid;
  next=EPIC_DESTINY(target);
  if(!str_cmp(op,"grant")) { if(!number(value,1,70000,&amount) || next.xp>EPIC_DESTINY_MAX_XP-amount) goto invalid;next.xp+=amount; }
  else { if(str_cmp(value,"all")) goto invalid;memset(next.choices,0,sizeof(next.choices));next.companion_id[0]=0; }
  if(next.award_sequence==INT64_MAX) goto invalid;
  ++next.award_sequence;if(!epic_destiny_valid(&next,NULL,0)) goto invalid;
  if(str_cmp(confirm,"confirm")) { send_to_char(ch,"\r\n  \tYPreview:\tn %s %s -> %lld XP, level %d\r\n  Daily usage and cooldowns retained.\r\n  Reason: %s\r\n  Repeat with confirm.\r\n",GET_NAME(target),op,(long long)next.xp,epic_destiny_level(next.xp),reason);return; }
  log("DESTINY ADMIN INTENT staff=%ld target=%ld operation=%s before=%lld after=%lld reason=%s",GET_IDNUM(ch),GET_IDNUM(target),op,(long long)EPIC_DESTINY(target).xp,(long long)next.xp,reason);
  if(publish(target,&next,"staff",GET_IDNUM(ch))) { epic_destiny_effects_cancel_owned(target);log("DESTINY ADMIN COMMITTED staff=%ld target=%ld sequence=%lld reason=%s",GET_IDNUM(ch),GET_IDNUM(target),(long long)next.award_sequence,reason);send_to_char(ch,"Destiny repair saved and audited.\r\n"); }
  else send_to_char(ch,"Repair not fully confirmed; inspect/recover before retrying.\r\n");
  return;
invalid:send_to_char(ch,"\r\n  \tYDestiny staff commands\tn\r\n  destiny admin <online PC> inspect\r\n  destiny admin <online PC> grant <1..70000> <reason-code> [confirm]\r\n  destiny admin <online PC> clear-choices all <reason-code> [confirm]\r\n  Writes require implementor level and an idle lower-level target.\r\n  XP cannot exceed 385000.\r\n");
}
void epic_destiny_quest_offer(struct char_data *ch,int race)
{
  int d=race==RACE_LICH ? DESTINY_LICH:race==RACE_VAMPIRE ? DESTINY_VAMPIRE:0;
  if(!ch || IS_NPC(ch)) return;
  if(!d) { if(race>RACE_UNDEFINED) log("DESTINY: unsupported legacy quest race reward %d for %s",race,GET_NAME(ch));return; }
  send_to_char(ch,"Your reward reveals the %s epic destiny. Inspect it with 'destiny inspect %s'. At level 30, use 'destiny select %s' to review and explicitly confirm enrollment. Your race, classes, ordinary XP and alignment are preserved.\r\n",epic_destiny_catalog[d].name,aliases[d],aliases[d]);
  if(EPIC_DESTINY(ch).destiny) send_to_char(ch,"You already have a destiny. Independent 'destiny respec' can switch an eligible path; this reward grants no XP or automatic switch.\r\n");
}
void epic_destiny_interface(struct char_data *ch,const char *argument)
{
  char cmd[MAX_INPUT_LENGTH],arg[MAX_INPUT_LENGTH],extra[MAX_INPUT_LENGTH];int d;
  if(!ch || IS_NPC(ch) || !ch->desc || STATE(ch->desc)!=CON_PLAYING) return;
  argument=one_argument(argument,cmd,sizeof(cmd));
  if(!*cmd || !str_cmp(cmd,"status") || !str_cmp(cmd,"progress")) {
    epic_destiny_progress(ch);
    if(epic_destiny_player_valid(ch,NULL,0)) send_to_char(ch,"\r\n  \tCCommands:\tn list, inspect, select, choice, use, respec, recover\r\n  Type \tWdestiny help\tn for command syntax.\r\n");
    else send_to_char(ch,"Destiny state needs recovery; use destiny recover or contact staff.\r\n");
  } else if(!str_cmp(cmd,"list")) {
    send_to_char(ch,"\r\n  \tYDestiny paths\tn\r\n  \tC------------------------------------------------------------\tn\r\n");
    for(d=1;d<DESTINY_COUNT;++d) send_to_char(ch,"  \tY%2d.\tn %-20s %-12s %s%s\tn\r\n",d,epic_destiny_catalog[d].name,aliases[d],epic_destiny_selectable(d) ? "\tGavailable":"\tystaged",(d==DESTINY_LICH || d==DESTINY_DEATH_KNIGHT) ? ", evil only":"");
    send_to_char(ch,"\r\n  Level-30 characters can earn destiny XP before choosing a path.\r\n  XP and levels bank until a path is selected. Destiny benefits apply\r\n  after selection.\r\n  Selection costs no gold or ordinary XP. Inspect a path first.\r\n");
  } else if(!str_cmp(cmd,"inspect")) {
    argument=one_argument(argument,arg,sizeof(arg));one_argument(argument,extra,sizeof(extra));d=*arg ? epic_destiny_lookup(arg):EPIC_DESTINY(ch).destiny;
    if(d && !*extra) inspect(ch,d);else send_to_char(ch,"Use destiny inspect <id|alias>.\r\n");
  } else if(!str_cmp(cmd,"select")) select_path(ch,argument);
  else if(!str_cmp(cmd,"choice")) choose(ch,argument);
  else if(!str_cmp(cmd,"use")) epic_destiny_use(ch,argument);
  else if(!str_cmp(cmd,"respec")) epic_destiny_respec_command(ch,argument);
  else if(!str_cmp(cmd,"admin")) admin(ch,argument);
  else if(!str_cmp(cmd,"recover")) {
    if(!idle(ch)) { send_to_char(ch,"Recover outside combat, crafting and study.\r\n");return; }
    if(epic_destiny_player_restore(ch,NULL) && save_char_checked(ch,1)) { rebuild(ch);send_to_char(ch,"Destiny recovered and checkpointed.\r\n"); }
    else { ch->player_specials->destiny_load_failed=true;rebuild(ch);send_to_char(ch,"Recovery/checkpoint failed. Retry when storage is available or contact staff.\r\n"); }
  } else send_to_char(ch,"\r\n  \tYDestiny commands\tn\r\n"
    "  \tCstatus / progress\tn       View your progress and daily limits\r\n"
    "  \tClist\tn                    List destiny paths\r\n"
    "  \tCinspect <path>\tn          View a path and its milestones\r\n"
    "  \tCselect <path> [confirm]\tn Review or select a path\r\n"
    "  \tCchoice <level>\tn          View choices for a milestone\r\n"
    "  \tCchoice <level> <branch> [detail] [confirm]\tn\r\n"
    "                          Review or select a choice\r\n"
    "  \tCuse [level] [target]\tn   View or use an ability\r\n"
    "  \tCrespec\tn                  Review changing your destiny\r\n"
    "  \tCrecover\tn                 Recover pending destiny state\r\n");
}
