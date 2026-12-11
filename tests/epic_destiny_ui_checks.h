#include "epic_destiny_ui.h"
/* Existing interface scenarios exercise later milestones after many respecs.
 * Restore their fixture XP through the real store after checking each cost. */
static void fixture_respec(struct char_data *ch,const char *command)
{
  static int receipt_id;
  char confirm[MAX_INPUT_LENGTH],receipt[64];int64_t before=EPIC_DESTINY(ch).xp;
  int64_t sequence=EPIC_DESTINY(ch).award_sequence;
  struct epic_destiny_state next;
  epic_destiny_interface(ch,command);
  if(!*ch->player_specials->destiny_respec_code) return;
  snprintf(confirm,sizeof(confirm),"%s %s",command,ch->player_specials->destiny_respec_code);
  epic_destiny_interface(ch,confirm);
  if(EPIC_DESTINY(ch).award_sequence==sequence) return;
  assert(EPIC_DESTINY(ch).xp==before/2);
  next=EPIC_DESTINY(ch);next.xp=before;++next.award_sequence;
  snprintf(receipt,sizeof(receipt),"test:restore-xp-%d",++receipt_id);
  assert(epic_destiny_player_commit(ch,&next,receipt)==DESTINY_STORE_COMMITTED);
}
static void check_destiny_display_width(const char *output)
{
  int width=0;
  for(;*output;++output) {
    if(*output=='\t' && output[1]) { ++output;continue; }
    if(*output=='\r') continue;
    if(*output=='\n') { assert(width<=72);width=0; }
    else ++width;
  }
  assert(width<=72);
}
static void check_destiny_interface(void)
{
  struct char_data player={0},staff={0},*old_list=character_list,*old_people=world[0].people;
  struct player_special_data ps={0},ss={0};struct descriptor_data pd={0},sd={0};
  struct epic_destiny_state next;struct known_spell_data known={0};
  int d,i;int64_t seq,ready,xp;struct obj_data robe={0};
  player.player_specials=&ps;staff.player_specials=&ss;player.desc=&pd;staff.desc=&sd;
  STATE(&pd)=STATE(&sd)=CON_PLAYING;player.player.name="Interface";staff.player.name="Staff";
  GET_IDNUM((&player))=5000000040;GET_IDNUM((&staff))=5000000041;
  GET_LEVEL((&player))=30;GET_LEVEL((&staff))=LVL_IMPL;
  GET_REAL_RACE((&player))=RACE_HUMAN;GET_ALIGNMENT((&player))=-1000;
  GET_EXP((&player))=123456;GET_HIT((&player))=GET_MAX_HIT((&player))=500;
  GET_POS((&player))=POS_STANDING;GET_POS((&staff))=POS_STANDING;
  character_list=world[0].people=&staff;staff.next=staff.next_in_room=&player;
  epic_destiny_init(&EPIC_DESTINY((&player)));assert(epic_destiny_player_restore(&player,NULL));
  assert(!epic_destiny_lookup("2junk") && epic_destiny_lookup("Vampire")==2 && !epic_destiny_lookup("999999999999999999999"));
  for(d=1;d<DESTINY_COUNT;++d) {
    char command[32];snprintf(command,sizeof(command),"inspect %d",d);messages[0]=0;
    epic_destiny_interface(&player,command);
    assert(strstr(messages,"cumulative XP 385000") && strstr(messages,"selection costs no gold"));
    assert(strstr(messages,"\tY") && strstr(messages,"\tn"));
    check_destiny_display_width(messages);
    for(i=1;i<=10;++i) assert(*epic_destiny_reward_detail(d,i) && *epic_destiny_reward_action(d,i));
  }
  messages[0]=0;epic_destiny_interface(&player,"list");check_destiny_display_width(messages);
  messages[0]=0;epic_destiny_interface(&player,"help");check_destiny_display_width(messages);
  messages[0]=0;epic_destiny_interface(&player,"status");check_destiny_display_width(messages);
  messages[0]=0;epic_destiny_interface(&player,"respec");check_destiny_display_width(messages);
  assert(epic_destiny_lookup("lycanthrope")==DESTINY_LYCANTHROPE && epic_destiny_selectable(DESTINY_LYCANTHROPE));
  assert(epic_destiny_lookup("deathknight")==DESTINY_DEATH_KNIGHT &&
         epic_destiny_lookup("11")==DESTINY_DEATH_KNIGHT && epic_destiny_selectable(DESTINY_DEATH_KNIGHT));
  messages[0]=0;epic_destiny_interface(&player,"select vampire");assert(!EPIC_DESTINY((&player)).destiny && strstr(messages,"repeat: destiny select vampire confirm"));
  epic_destiny_interface(&player,"select vampire positive confirm");assert(!EPIC_DESTINY((&player)).destiny);
  epic_destiny_interface(&player,"select vampire confirm junk");assert(!EPIC_DESTINY((&player)).destiny);
  GET_LEVEL((&player))=29;epic_destiny_interface(&player,"select vampire confirm");assert(!EPIC_DESTINY((&player)).destiny);GET_LEVEL((&player))=30;
  save_ok=false;epic_destiny_interface(&player,"select vampire confirm");assert(!EPIC_DESTINY((&player)).destiny);save_ok=true;
  query("CREATE TRIGGER destiny_ui_reject BEFORE INSERT ON epic_destiny_receipts FOR EACH ROW SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT='fixture failure'");
  epic_destiny_interface(&player,"select vampire confirm");assert(!EPIC_DESTINY((&player)).destiny);
  query("DROP TRIGGER destiny_ui_reject");
  GET_ALIGNMENT((&player))=0;epic_destiny_interface(&player,"select deathknight confirm");assert(!EPIC_DESTINY((&player)).destiny);GET_ALIGNMENT((&player))=-1000;
  epic_destiny_interface(&player,"select vampire confirm");assert(EPIC_DESTINY((&player)).destiny==DESTINY_VAMPIRE && !EPIC_DESTINY((&player)).xp);
  seq=EPIC_DESTINY((&player)).award_sequence;epic_destiny_interface(&player,"select lich confirm");assert(EPIC_DESTINY((&player)).award_sequence==seq);
  epic_destiny_quest_offer(&player,RACE_LICH);assert(GET_REAL_RACE((&player))==RACE_HUMAN && GET_LEVEL((&player))==30 && GET_EXP((&player))==123456 && GET_ALIGNMENT((&player))==-1000 && EPIC_DESTINY((&player)).award_sequence==seq);
  epic_destiny_interface(&player,"admin Interface grant 70000 test confirm");assert(!EPIC_DESTINY((&player)).xp);
  epic_destiny_interface(&staff,"admin Interface grant 70000 test");assert(!EPIC_DESTINY((&player)).xp);
  epic_destiny_interface(&staff,"admin Interface grant 70001 test confirm");assert(!EPIC_DESTINY((&player)).xp);
  for(i=0;i<5;++i) { messages[0]=0;epic_destiny_interface(&staff,"admin Interface grant 70000 test confirm"); }
  assert(EPIC_DESTINY((&player)).xp==350000 && !EPIC_DESTINY((&player)).daily_total);
  epic_destiny_interface(&player,"choice 10 1 confirm");assert(!EPIC_DESTINY((&player)).choices[10].branch);
  epic_destiny_interface(&staff,"admin Interface grant 35000 test confirm");assert(EPIC_DESTINY((&player)).xp==385000);
  messages[0]=0;epic_destiny_interface(&player,"choice 10");check_destiny_display_width(messages);
  messages[0]=0;epic_destiny_interface(&player,"use");check_destiny_display_width(messages);
  messages[0]=0;epic_destiny_interface(&player,"status");check_destiny_display_width(messages);
  epic_destiny_interface(&staff,"admin Interface grant 1 test confirm");assert(EPIC_DESTINY((&player)).xp==385000);
  epic_destiny_interface(&player,"choice 10 1");assert(!EPIC_DESTINY((&player)).choices[10].branch);
  save_fail_after=1;epic_destiny_interface(&player,"choice 10 1 confirm");
  assert(ps.destiny_load_failed && EPIC_DESTINY((&player)).choices[10].branch==1);
  assert(!epic_destiny_undead_level(&player,DESTINY_VAMPIRE));save_fail_after=-1;
  epic_destiny_interface(&player,"recover");assert(!ps.destiny_load_failed && EPIC_DESTINY((&player)).choices[10].branch==1);
  seq=EPIC_DESTINY((&player)).award_sequence;epic_destiny_interface(&player,"choice 10 2 confirm");assert(EPIC_DESTINY((&player)).award_sequence==seq);
  assert(epic_destiny_prepare_activation(&EPIC_DESTINY((&player)),2,epic_destiny_now(),60,&next));
  assert(epic_destiny_player_commit(&player,&next,"test:ui-cooldown")==DESTINY_STORE_COMMITTED);
  next=EPIC_DESTINY((&player));next.day=epic_destiny_now()/86400;next.daily_total=next.daily[DESTINY_COMBAT]=100;++next.award_sequence;
  assert(epic_destiny_player_commit(&player,&next,"test:ui-daily")==DESTINY_STORE_COMMITTED);
  ready=next.ready[2];xp=next.xp;seq=next.award_sequence;
  epic_destiny_interface(&player,"respec lich");assert(EPIC_DESTINY((&player)).award_sequence==seq);
  assert(*player.player_specials->destiny_respec_code && strstr(messages,"HALF YOUR DESTINY XP"));
  epic_destiny_interface(&player,"respec lich confirm");
  assert(EPIC_DESTINY((&player)).award_sequence==seq && EPIC_DESTINY((&player)).xp==xp);
  {
    char attempt[80],code[9];
    epic_destiny_interface(&player,"respec lich");
    strcpy(code,player.player_specials->destiny_respec_code);
    player.player_specials->destiny_respec_expires=epic_destiny_now();
    snprintf(attempt,sizeof(attempt),"respec lich %s",code);
    epic_destiny_interface(&player,attempt);
    assert(EPIC_DESTINY((&player)).award_sequence==seq && !*player.player_specials->destiny_respec_code);
    epic_destiny_interface(&player,"respec lich");
    strcpy(code,player.player_specials->destiny_respec_code);
    snprintf(attempt,sizeof(attempt),"respec champion %s",code);
    epic_destiny_interface(&player,attempt);
    assert(EPIC_DESTINY((&player)).award_sequence==seq && !*player.player_specials->destiny_respec_code);
  }
  SET_BIT_AR(GET_OBJ_EXTRA((&robe)),ITEM_VAMPIRE_ONLY);GET_EQ((&player),WEAR_BODY)=&robe;
  assert(epic_destiny_undead_item_allowed(&player,&robe));
  fixture_respec(&player,"respec lich");assert(EPIC_DESTINY((&player)).destiny==DESTINY_LICH && EPIC_DESTINY((&player)).xp==xp && EPIC_DESTINY((&player)).ready[2]==ready && EPIC_DESTINY((&player)).daily_total==100 && !EPIC_DESTINY((&player)).choices[10].branch);
  epic_destiny_effects_pulse();assert(!GET_EQ((&player),WEAR_BODY) && player.carrying==&robe && !epic_destiny_undead_item_allowed(&player,&robe));
  epic_destiny_interface(&player,"choice 7 1 confirm");assert(!EPIC_DESTINY((&player)).choices[7].branch);
  CLASS_LEVEL((&player),CLASS_WIZARD)=30;known.spell=SPELL_MAGIC_MISSILE;ps.saved.known_spells[CLASS_WIZARD]=&known;spell_info[SPELL_MAGIC_MISSILE].schoolOfMagic=NECROMANCY;
  epic_destiny_interface(&player,"choice 7 1 confirm");assert(EPIC_DESTINY((&player)).choices[7].branch==1);
  epic_destiny_interface(&staff,"admin Interface clear-choices all repair confirm");assert(!EPIC_DESTINY((&player)).choices[7].branch && EPIC_DESTINY((&player)).ready[2]==ready && EPIC_DESTINY((&player)).daily_total==100);
  epic_destiny_interface(&player,"respec archmage invalidcode");assert(EPIC_DESTINY((&player)).destiny==DESTINY_LICH);
  GET_HIT((&staff))=100;FIGHTING((&player))=&staff;epic_destiny_interface(&player,"recover");assert(!ps.destiny_load_failed);FIGHTING((&player))=NULL;
  messages[0]=0;epic_destiny_interface(&staff,"admin Interface inspect");assert(strstr(messages,"SQL revision=") && strstr(messages,"branch="));check_destiny_display_width(messages);
  /* Phase 7A release: both paths selectable, later paths remain staged. */
  assert(epic_destiny_selectable(DESTINY_CHAMPION) && epic_destiny_selectable(DESTINY_DIVINE));
  assert(epic_destiny_selectable(DESTINY_ARCHMAGE) && epic_destiny_selectable(DESTINY_MIND) && epic_destiny_selectable(DESTINY_SEEKER));
  GET_DEITY((&player))=2;deity_list[2].alignment=ALIGNMENT_NEUTRAL;
  fixture_respec(&player,"respec divine negative");
  assert(EPIC_DESTINY((&player)).destiny==DESTINY_DIVINE && EPIC_DESTINY((&player)).divine_energy==2);
  assert(EPIC_DESTINY((&player)).patron_energy[2]==2 && EPIC_DESTINY((&player)).ready[2]==ready && EPIC_DESTINY((&player)).daily_total==100);
  epic_destiny_interface(&player,"choice 1 3 confirm");assert(EPIC_DESTINY((&player)).choices[1].branch==3);
  spell_info[SPELL_MAGIC_MISSILE].violent=true;
  epic_destiny_interface(&player,"choice 4 2 confirm");assert(EPIC_DESTINY((&player)).choices[4].branch==2);
  fixture_respec(&player,"respec champion");assert(EPIC_DESTINY((&player)).destiny==DESTINY_CHAMPION);
  epic_destiny_interface(&player,"recover");
  seq=EPIC_DESTINY((&player)).award_sequence;
  fixture_respec(&player,"respec divine positive");assert(EPIC_DESTINY((&player)).award_sequence==seq);
  fixture_respec(&player,"respec divine");
  assert(EPIC_DESTINY((&player)).destiny==DESTINY_DIVINE && EPIC_DESTINY((&player)).divine_energy==2);
  assert(EPIC_DESTINY((&player)).xp==xp && EPIC_DESTINY((&player)).ready[2]==ready && EPIC_DESTINY((&player)).daily_total==100);
  /* Martial builds can choose Arms but not an unimplemented Mysteries branch. */
  ps.saved.known_spells[CLASS_WIZARD]=NULL;CLASS_LEVEL((&player),CLASS_WIZARD)=0;
  epic_destiny_interface(&player,"choice 4 2 confirm");assert(!EPIC_DESTINY((&player)).choices[4].branch);
  epic_destiny_interface(&player,"choice 4 1 confirm");assert(EPIC_DESTINY((&player)).choices[4].branch==1);
  /* Aligned patrons choose their fixed energy and reject the opposite. */
  GET_DEITY((&player))=3;deity_list[3].alignment=ALIGNMENT_GOOD;
  seq=EPIC_DESTINY((&player)).award_sequence;
  fixture_respec(&player,"respec divine negative");assert(EPIC_DESTINY((&player)).award_sequence==seq);
  fixture_respec(&player,"respec divine");assert(EPIC_DESTINY((&player)).divine_energy==1 && EPIC_DESTINY((&player)).deity==3);
  GET_DEITY((&player))=4;deity_list[4].alignment=ALIGNMENT_EVIL;
  seq=EPIC_DESTINY((&player)).award_sequence;
  fixture_respec(&player,"respec divine positive");assert(EPIC_DESTINY((&player)).award_sequence==seq);
  fixture_respec(&player,"respec divine");assert(EPIC_DESTINY((&player)).divine_energy==2 && EPIC_DESTINY((&player)).deity==4);
  fixture_respec(&player,"respec mind");assert(EPIC_DESTINY((&player)).destiny==DESTINY_MIND);
  assert(EPIC_DESTINY((&player)).xp==xp && EPIC_DESTINY((&player)).ready[2]==ready && EPIC_DESTINY((&player)).daily_total==100);
  epic_destiny_interface(&player,"choice 1 2 confirm");assert(EPIC_DESTINY((&player)).choices[1].branch==2);
  epic_destiny_interface(&player,"choice 5 1 confirm");assert(!EPIC_DESTINY((&player)).choices[5].branch);
  epic_destiny_interface(&player,"choice 5 2 confirm");assert(EPIC_DESTINY((&player)).choices[5].branch==2);
  fixture_respec(&player,"respec deathknight");assert(EPIC_DESTINY((&player)).destiny==DESTINY_DEATH_KNIGHT);
  fixture_respec(&player,"respec seeker");assert(EPIC_DESTINY((&player)).destiny==DESTINY_SEEKER);
  assert(EPIC_DESTINY((&player)).xp==xp && EPIC_DESTINY((&player)).ready[2]==ready && EPIC_DESTINY((&player)).daily_total==100);
  epic_destiny_interface(&player,"choice 1 1 confirm");assert(EPIC_DESTINY((&player)).choices[1].branch==1);
  epic_destiny_interface(&player,"choice 4 1 confirm");assert(!EPIC_DESTINY((&player)).choices[4].branch);
  epic_destiny_interface(&player,"choice 4 6 confirm");assert(!EPIC_DESTINY((&player)).choices[4].branch);
  epic_destiny_interface(&player,"choice 4 2 confirm");assert(EPIC_DESTINY((&player)).choices[4].branch==2);
  epic_destiny_interface(&player,"choice 3 1 confirm");assert(EPIC_DESTINY((&player)).choices[3].branch==1);
  epic_destiny_interface(&player,"choice 10 1 1 confirm");assert(!EPIC_DESTINY((&player)).choices[10].branch);
  epic_destiny_interface(&player,"choice 10 1 4 confirm");assert(EPIC_DESTINY((&player)).choices[10].detail==4);
  assert(epic_destiny_selectable(DESTINY_CREATION));
  fixture_respec(&player,"respec creation");assert(EPIC_DESTINY((&player)).destiny==DESTINY_CREATION);
  assert(EPIC_DESTINY((&player)).xp==xp && EPIC_DESTINY((&player)).ready[2]==ready && EPIC_DESTINY((&player)).daily_total==100);
  epic_destiny_interface(&player,"choice 1 3 confirm");assert(EPIC_DESTINY((&player)).choices[1].branch==3);
  epic_destiny_interface(&player,"choice 3 2 confirm");assert(EPIC_DESTINY((&player)).choices[3].branch==2);
  assert(epic_destiny_selectable(DESTINY_TRICKSTER));
  fixture_respec(&player,"respec trickster");assert(EPIC_DESTINY((&player)).destiny==DESTINY_TRICKSTER);
  assert(EPIC_DESTINY((&player)).xp==xp && EPIC_DESTINY((&player)).ready[2]==ready && EPIC_DESTINY((&player)).daily_total==100);
  epic_destiny_interface(&player,"choice 1 3 confirm");assert(EPIC_DESTINY((&player)).choices[1].branch==3);
  epic_destiny_interface(&player,"choice 5 1 confirm");assert(!EPIC_DESTINY((&player)).choices[5].branch);
  epic_destiny_interface(&player,"choice 5 2 confirm");assert(EPIC_DESTINY((&player)).choices[5].branch==2);
  fixture_respec(&player,"respec creation");fixture_respec(&player,"respec trickster");
  SET_FEAT((&player),FEAT_SNEAK_ATTACK,1);epic_destiny_interface(&player,"choice 5 1 confirm");
  assert(EPIC_DESTINY((&player)).choices[5].branch==1);SET_FEAT((&player),FEAT_SNEAK_ATTACK,0);
  assert(epic_destiny_selectable(DESTINY_PRIMAL));
  fixture_respec(&player,"respec primal");assert(EPIC_DESTINY((&player)).destiny==DESTINY_PRIMAL);
  assert(EPIC_DESTINY((&player)).xp==xp && EPIC_DESTINY((&player)).ready[2]==ready && EPIC_DESTINY((&player)).daily_total==100);
  epic_destiny_interface(&player,"choice 1 2 confirm");assert(!EPIC_DESTINY((&player)).choices[1].branch);
  epic_destiny_interface(&player,"choice 1 2 3 confirm");
  assert(EPIC_DESTINY((&player)).choices[1].branch==2 && EPIC_DESTINY((&player)).choices[1].detail==3);
  epic_destiny_interface(&player,"choice 5 1 confirm");assert(!EPIC_DESTINY((&player)).choices[5].branch);
  epic_destiny_interface(&player,"choice 5 2 confirm");assert(EPIC_DESTINY((&player)).choices[5].branch==2);
  epic_destiny_effects_cancel(&player);character_list=old_list;world[0].people=old_people;
  puts("PASS: destiny catalog, strict parsing, preview/confirmation, staged paths, SQL/save failures and recovery, quest preservation, staff bounds, branch prerequisites, cooldown/daily-preserving respec and repair");
}
