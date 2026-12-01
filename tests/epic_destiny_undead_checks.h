/* Actual undead module and SQL; engine services are the deterministic fixture. */
static void check_undead(struct char_data *ch,struct char_data *ally)
{
  int d,kind,used;int64_t xp;struct char_data victim={0};struct obj_data weapon={0},corpse={0};
  struct epic_destiny_state next;
  struct affected_type ordinary={0};FILE *file;char buffer[8192];size_t size;
  GET_REAL_RACE(ch)=RACE_HUMAN;ch->real_abils.str=ch->real_abils.dex=ch->real_abils.con=18;
  ch->real_abils.intel=ch->real_abils.wis=ch->real_abils.cha=18;
  for(kind=DESTINY_LICH;kind<=DESTINY_VAMPIRE;++kind) {
    configure(ch,kind,0);xp=EPIC_DESTINY(ch).xp;
    for(d=0;d<=10;++d) {
      EPIC_DESTINY(ch).xp=INT64_C(3500)*d*(d+1);
      assert(epic_destiny_undead_level(ch,kind)==d);
      assert(epic_destiny_undead_bonus(ch,ED_HP,0)==(d ? 130:0));
      assert(epic_destiny_undead_stat(ch,3)==(d ? (kind==DESTINY_LICH ? 6:2):0));
      assert(epic_destiny_undead_bonus(ch,ED_AC,BONUS_TYPE_NATURALARMOR)==(kind==DESTINY_LICH ? (d>=3 ? 5:0):(d>=10 ? 8:d>=3 ? 6:0)));
      assert(epic_destiny_undead_bonus(ch,ED_SAVE_RESISTANCE,SAVING_WILL)==(kind==DESTINY_LICH && d>=9 ? 2:0));
      assert(epic_destiny_undead_sr(ch)==(kind==DESTINY_LICH && d>=5 ? 45:0));
      assert(epic_destiny_undead_resistance(ch,DAM_COLD)==(kind==DESTINY_LICH ? (d>=8 ? 100:0):(d>=10 ? 20:d>=3 ? 10:0)));
      assert(epic_destiny_undead_dr(ch,ally,NULL,TYPE_HIT)==(kind==DESTINY_LICH ? (d>=8 ? 8:d>=3 ? 4:0):(d>=10 ? 15:d>=3 ? 10:0)));
      assert(epic_destiny_undead_feat(ch,FEAT_TOUGHNESS)==(kind==DESTINY_VAMPIRE && d>=9));
      assert(epic_destiny_undead_feat(ch,FEAT_IMPROVED_UNARMED_STRIKE)==(kind==DESTINY_LICH && d>=2));
    }
    EPIC_DESTINY(ch).xp=xp;GET_LEVEL(ch)=29;assert(epic_destiny_undead_level(ch,kind)==10);GET_LEVEL(ch)=30;
    GET_REAL_RACE(ch)=RACE_LICH;assert(!epic_destiny_undead_level(ch,kind));GET_REAL_RACE(ch)=RACE_HUMAN;
  }
  configure(ch,DESTINY_LICH,0);choose(ch,7,2);
  GET_HIT(ch)=1;epic_destiny_use(ch,"2 self");assert(GET_HIT(ch)==395); /* 2*(10+7+120+20+40) */
  used=action_uses;epic_destiny_use(ch,"2 self");assert(action_uses==used);
  assert(EPIC_DESTINY(ch).ready[2]==epic_destiny_now()+45);
  GET_HIT(ch)=2;GET_MOVE(ch)=3;GET_PSP(ch)=4;GET_POS(ch)=POS_SLEEPING;
  assert(epic_destiny_undead_survive(ally,ch,2,0,false));assert(GET_HIT(ch)==500 && GET_MOVE(ch)==3 && GET_PSP(ch)==4);
  assert(!epic_destiny_undead_survive(ally,ch,500,0,false));
  assert(EPIC_DESTINY(ch).ready[6]==epic_destiny_now()+300);
  epic_destiny_test_now+=300;assert(!epic_destiny_undead_survive(ch,ch,500,0,true));GET_POS(ch)=POS_STANDING;
  {
    struct char_data novice={0};struct player_special_data nps={0};struct descriptor_data nd={0};
    novice.player_specials=&nps;novice.desc=&nd;STATE(&nd)=CON_PLAYING;
    novice.player.name="Novice";GET_IDNUM((&novice))=5000000020;GET_LEVEL((&novice))=30;
    GET_MAX_HIT((&novice))=500;GET_HIT((&novice))=1;GET_POS((&novice))=POS_STANDING;enroll(&novice);
    next=EPIC_DESTINY((&novice));next.destiny=DESTINY_LICH;next.xp=epic_destiny_threshold(1);++next.award_sequence;
    assert(epic_destiny_player_commit(&novice,&next,"test:lich-one")==DESTINY_STORE_COMMITTED);
    used=action_uses;epic_destiny_use(&novice,"2 self");assert(action_uses==used && !EPIC_DESTINY((&novice)).ready[2]);
    next=EPIC_DESTINY((&novice));next.xp=epic_destiny_threshold(6);++next.award_sequence;
    assert(epic_destiny_player_commit(&novice,&next,"test:lich-six")==DESTINY_STORE_COMMITTED);
    assert(epic_destiny_undead_survive(ally,&novice,1,0,false));
    assert(GET_HIT((&novice))==250 && EPIC_DESTINY((&novice)).ready[6]==epic_destiny_now()+600);
  }
  configure(ch,DESTINY_VAMPIRE,0);choose(ch,10,1);
  GET_OBJ_MATERIAL((&weapon))=MATERIAL_SILVER;
  assert(epic_destiny_undead_dr(ch,ally,&weapon,TYPE_HIT)==15);
  SET_BIT_AR(GET_OBJ_EXTRA((&weapon)),ITEM_MAGIC);
  assert(!epic_destiny_undead_dr(ch,ally,&weapon,TYPE_HIT));
  undead_sunlight=true;assert(!epic_destiny_undead_bonus(ch,ED_SKILL,ABILITY_PERCEPTION));assert(!epic_destiny_undead_dr(ch,ally,NULL,TYPE_HIT));assert(!epic_destiny_undead_resistance(ch,DAM_COLD));undead_sunlight=false;
  GET_MOB_RNUM((&victim))=NOBODY;victim.player.name=victim.player.short_descr="Victim";GET_REAL_RACE((&victim))=RACE_HUMAN;
  SET_BIT_AR(MOB_FLAGS((&victim)),MOB_ISNPC);SET_BIT_AR(MOB_FLAGS((&victim)),MOB_SENTIENT);GET_LEVEL((&victim))=20;GET_ID((&victim))=321;
  victim.aff_abils.con=18;GET_HIT((&victim))=GET_MAX_HIT((&victim))=1000;GET_POS((&victim))=POS_STANDING;
  victim.next=ally;ch->next=&victim;victim.next_in_room=ally;ch->next_in_room=&victim;
  GET_ALIGNMENT(ch)=0;FIGHTING(ch)=&victim;GET_HIT(ch)=100;
  assert(IS_VAMPIRE(ch) && IS_UNDEAD(ch));GET_DISGUISE_RACE(ch)=RACE_WOLF;
  assert(IS_VAMPIRE(ch) && IS_UNDEAD(ch));GET_DISGUISE_RACE(ch)=0;
  mysql_available=false;used=action_uses;epic_destiny_use(ch,"2");
  assert(action_uses==used && !ch->destiny_drain_end && !EPIC_DESTINY(ch).ready[2]);mysql_available=true;
  epic_destiny_use(ch,"2");assert(EPIC_DESTINY(ch).ready[2]==epic_destiny_now()+30);
  used=undead_damage_calls;epic_destiny_undead_pulse();assert(undead_damage_calls==used);
  epic_destiny_test_now+=6;epic_destiny_undead_pulse();assert(undead_damage==10 && undead_damage_calls==used+1 && undead_last_dc==32);
  epic_destiny_undead_pulse();assert(undead_damage_calls==used+1 && GET_CON((&victim))==14);
  victim.aff_abils.con=1;epic_destiny_test_now+=6;epic_destiny_undead_pulse();assert(GET_CON((&victim))==1);
  ++used;
  undead_sunlight=true;epic_destiny_test_now+=6;epic_destiny_undead_pulse();assert(!ch->destiny_drain_end && undead_damage_calls==used+1);undead_sunlight=false;
  ordinary.spell=AFFECT_LEVEL_DRAIN;ordinary.location=APPLY_SPECIAL;ordinary.modifier=2;affect_to_char(&victim,&ordinary);
  epic_destiny_undead_slam(ch,&victim,false);epic_destiny_undead_slam(ch,&victim,true);
  assert(victim.affected->destiny_source==207 && victim.affected->modifier==1);
  epic_destiny_undead_slam(ch,&victim,false);assert(!ch->destiny_slam_target);
  file=tmpfile();assert(file && test_save_affects(file,&victim));rewind(file);size=fread(buffer,1,sizeof(buffer)-1,file);buffer[size]=0;fclose(file);
  assert(strstr(buffer,"Affs:") && !strstr(buffer,"-1 1"));
  epic_destiny_effects_cancel(ch);assert(victim.affected && !victim.affected->destiny_source && !victim.affected->next);affect_remove(&victim,victim.affected);
  FIGHTING(ch)=NULL;
  GET_ALIGNMENT(ch)=1000;used=action_uses;epic_destiny_use(ch,"1 Victim");assert(action_uses==used);GET_ALIGNMENT(ch)=0;
  epic_destiny_use(ch,"6 Victim");assert(victim.master==ch && AFF_FLAGGED((&victim),AFF_CHARM));
  epic_destiny_test_now+=60;epic_destiny_effects_pulse();assert(!victim.master && !AFF_FLAGGED((&victim),AFF_CHARM));
  epic_destiny_use(ch,"4 wolf");assert(ch->destiny_form && IS_WILDSHAPED(ch));
  epic_destiny_effects_cancel(ch);assert(!ch->destiny_form && !IS_WILDSHAPED(ch));
  epic_destiny_use(ch,"8");assert(AFF_FLAGGED(ch,AFF_IMMATERIAL));
  undead_sunlight=true;epic_destiny_use(ch,"8 return");assert(!AFF_FLAGGED(ch,AFF_IMMATERIAL));undead_sunlight=false;
  epic_destiny_use(ch,"5");assert(undead_pets==1 && ch->followers);
  epic_destiny_test_now+=180;epic_destiny_undead_pulse();assert(!ch->followers);
  GET_OBJ_TYPE((&corpse))=ITEM_CONTAINER;GET_OBJ_VAL((&corpse),3)=1;
  GET_OBJ_VAL((&corpse),6)=20;corpse.drainKilled=true;world[0].contents=&corpse;
  GET_OBJ_VAL((&corpse),4)=42;used=action_uses;epic_destiny_use(ch,"9 corpse");assert(action_uses==used && !undead_corpse_consumed);
  GET_OBJ_VAL((&corpse),4)=0;epic_destiny_use(ch,"9 corpse");assert(undead_corpse_consumed && undead_pets==1);
  epic_destiny_effects_cancel(ch);assert(!ch->followers);
  configure(ch,DESTINY_LICH,0);choose(ch,7,1);
  assert(epic_destiny_undead_bonus(ch,ED_DC,NECROMANCY)==2 && !epic_destiny_undead_bonus(ch,ED_DC,EVOCATION));
  GET_HIT((&victim))=1000;epic_destiny_use(ch,"2 Victim");
  assert(undead_damage==157 && AFF_FLAGGED((&victim),AFF_PARALYZED));
  epic_destiny_test_now+=12;epic_destiny_effects_pulse();assert(!AFF_FLAGGED((&victim),AFF_PARALYZED));
  epic_destiny_use(ch,"4");assert(AFF_FLAGGED((&victim),AFF_FEAR) && EPIC_DESTINY(ch).ready[4]==epic_destiny_now()+90);
  epic_destiny_test_now+=18;epic_destiny_effects_pulse();assert(!AFF_FLAGGED((&victim),AFF_FEAR));
  epic_destiny_effects_cancel(ch);ch->next=ally;ch->next_in_room=ally;configure(ch,DESTINY_SEEKER,0);
  puts("PASS: all undead milestones, identity, level loss, SQL cooldowns, touch, rejuvenation, DR conjunction, blood ticks, native saves, drain provenance, forms, gas dismissal and summon expiry");
}
