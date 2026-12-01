/* Full milestone boundaries for class-independent A-path rewards. */
static void phase7a_level(struct char_data *ch,int level,int branch4)
{
  /* Synthetic boundary setup, not an XP award: production awards cannot regress XP. */
  EPIC_DESTINY(ch).xp=epic_destiny_threshold(level);
  EPIC_DESTINY(ch).choices[4].branch=branch4;
  assert(epic_destiny_player_checkpoint(ch));
}
static void check_phase7a_milestones(struct char_data *ch,struct char_data *ally)
{
  const int classes[]={CLASS_WARRIOR,CLASS_MONK,CLASS_BARD,CLASS_SUMMONER,CLASS_ARTIFICER,
    CLASS_ALCHEMIST,CLASS_DRAGONRIDER,CLASS_WIZARD,CLASS_PSIONICIST,CLASS_CLERIC,CLASS_ROGUE};
  int c,b,l,t,oldclass=GET_CLASS(ch),oldlevels[NUM_CLASSES];
  for(c=0;c<NUM_CLASSES;c++)oldlevels[c]=CLASS_LEVEL(ch,c);
  for(c=0;c<(int)(sizeof(classes)/sizeof(*classes));c++) {
    int k;
    for(k=0;k<NUM_CLASSES;k++)CLASS_LEVEL(ch,k)=0;
    CLASS_LEVEL(ch,classes[c])=30;GET_CLASS(ch)=classes[c];
    for(b=1;b<=3;b++) {
      configure(ch,DESTINY_CHAMPION,b);
      for(l=1;l<=10;l++) {
        phase7a_level(ch,l,0);t=l>=6?4:2;
        assert(epic_destiny_bonus(ch,ED_HP,0)==(l>=2?120:0));
        assert(epic_destiny_bonus(ch,ED_ATTACK,0)==(b==1?t:0));
        assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==(b==1?t*2:0)+(l>=7?8:0));
        assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_INSIGHT)==(b==2?t:0));
        assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_DODGE)==(b==3?t:0));
        assert(epic_destiny_bonus(ch,ED_DR,0)==(b==2?(l>=6?6:3):0));
        assert(epic_destiny_bonus(ch,ED_SKILL,ABILITY_ACROBATICS)==(l>=4?10:0));
        assert(epic_destiny_walk_cost(ch,11,false)==(b==3?(l>=6?7:9):11));
        assert(epic_destiny_walk_cost(ch,11,true)==11);
      }
      epic_destiny_effect_add(ch,ch,308,18,0);assert(epic_destiny_bonus(ch,ED_DR,0)==15);
      assert(epic_destiny_bonus(ch,ED_SAVE_RESISTANCE,SAVING_WILL)==4);
      epic_destiny_test_now+=18;epic_destiny_effects_pulse();
      assert(epic_destiny_bonus(ch,ED_DR,0)==(b==2?6:0));
      configure(ch,DESTINY_DIVINE,b);GET_DEITY(ch)=1;
      for(l=1;l<=10;l++) {
        phase7a_level(ch,l,l>=4?1:0);t=l>=9?4:2;
        assert(epic_destiny_bonus(ch,ED_AC,BONUS_TYPE_DEFLECTION)==(b==1?t:0));
        assert(epic_destiny_bonus(ch,ED_ATTACK,0)==(b==3?t:0)+(l>=4?2:0));
        assert(epic_destiny_bonus(ch,ED_DAMAGE,0)==(b==3?t*2:0)+(l>=4?6:0));
        assert(epic_destiny_bonus(ch,ED_HEAL_PERCENT,0)==(b==2?(l>=9?20:10):0));
        assert(epic_destiny_bonus(ch,ED_SAVE_RESISTANCE,SAVING_WILL)==(l>=2?2:0));
      }
      /* Friendly benefits reach unenrolled group members, not only destiny PCs. */
      epic_destiny_effect_add(ch,ally,405,30,0);
      if(b==1)assert(epic_destiny_bonus(ally,ED_AC,BONUS_TYPE_DEFLECTION)==4);
      if(b==3)assert(epic_destiny_bonus(ally,ED_ATTACK,0)==4);
      epic_destiny_effects_cancel(ch);
    }
  }
  for(c=0;c<NUM_CLASSES;c++) CLASS_LEVEL(ch,c)=oldlevels[c];
  GET_CLASS(ch)=oldclass;
  configure(ch,DESTINY_DIVINE,1);GET_DEITY(ch)=1;
  epic_destiny_use(ch,"3");assert(epic_destiny_temporary_remaining(ch)==200);
  assert(epic_destiny_temporary_absorb(ch,50)==0&&epic_destiny_temporary_remaining(ch)==150);
  epic_destiny_effects_cancel(ch);assert(!epic_destiny_temporary_remaining(ch));
  puts("PASS: all Champion/Divine milestone boundaries across eleven class builds, branch upgrades, Last Stand expiry, group buffs and temporary-HP consumption");
}
