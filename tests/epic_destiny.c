#define _GNU_SOURCE
#include "epic_destiny.h"
#include "epic_destiny_persistence.h"
#include <assert.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const struct epic_destiny_actor mortal = {false,true,30};
static const int64_t now = INT64_C(1800000000);
static void same(const struct epic_destiny_state *a, const struct epic_destiny_state *b)
{
  char left[EPIC_DESTINY_RECORD_SIZE], right[EPIC_DESTINY_RECORD_SIZE];
  size_t l, r;
  assert(epic_destiny_encode(a,left,sizeof(left),&l));
  assert(epic_destiny_encode(b,right,sizeof(right),&r));
  assert(l == r && !memcmp(left,right,l));
}
static struct epic_destiny_state enrolled(int id)
{
  struct epic_destiny_state s, next;
  epic_destiny_init(&s);
  assert(epic_destiny_prepare_selection(&s,&mortal,id,now,
      id == DESTINY_DIVINE ? 1 : 0,id == DESTINY_DIVINE ? 1 : 0,&next));
  return next;
}
static void core_rules(void)
{
  struct epic_destiny_state s, next, untouched;
  struct epic_destiny_actor actor = mortal;
  int i, j, id, credited = -1;
  int64_t days = 0;
  epic_destiny_init(&s);
  assert(epic_destiny_valid(&s,NULL,0));
  assert(epic_destiny_can_earn(&s,&mortal));
  assert(!epic_destiny_has_milestone(&s,101));
  assert(!epic_destiny_has_milestone(&s,0));
  for (i = 0; i <= 10; ++i) {
    days += 7*i;
    assert(epic_destiny_threshold(i) == days*1000);
    assert(epic_destiny_level(epic_destiny_threshold(i)) == i);
    if (i) assert(epic_destiny_level(epic_destiny_threshold(i)-1) == i-1);
  }
  assert(epic_destiny_threshold(-1) == -1 && epic_destiny_threshold(INT_MAX) == -1);
  assert(epic_destiny_level(-1) == -1 && epic_destiny_level(INT64_MAX) == -1);
  /* A level-30 player can bank XP before selection; the path unlocks all
   * earned levels when chosen and keeps the original eligibility timestamp. */
  {
    int day, category;
    int64_t at=now, eligible_at=now;
    epic_destiny_init(&s);
    for(day=0;day<7;++day) {
      for(category=DESTINY_COMBAT;category<=DESTINY_BOUNTIES;++category) {
        assert(epic_destiny_prepare_xp(&s,&mortal,category,250,at,at,&next,&credited));
        assert(credited==250);s=next;
      }
      at += INT64_C(86400);
    }
    assert(epic_destiny_level(s.xp)==1 && s.destiny==DESTINY_NONE);
    assert(!epic_destiny_has_milestone(&s,101));
    assert(epic_destiny_prepare_selection(&s,&mortal,DESTINY_CHAMPION,at,0,0,&next));
    assert(next.xp==s.xp && next.day==s.day && next.enrolled_at==eligible_at);
    assert(epic_destiny_has_milestone(&next,DESTINY_CHAMPION*100+1));
  }
  for (id = 1; id < DESTINY_COUNT; ++id) {
    next = enrolled(id);
    assert(next.xp == 0 && next.award_sequence == 1 && s.destiny == DESTINY_NONE);
    assert(epic_destiny_can_earn(&next,&mortal));
    assert(!epic_destiny_can_enroll(&next,&mortal,id));
    next.xp = EPIC_DESTINY_MAX_XP;
    for (i = 1; i <= 10; ++i) {
      assert(epic_destiny_milestone_id(id,i) == id*100+i);
      assert(epic_destiny_has_milestone(&next,id*100+i));
    }
    assert(!epic_destiny_has_milestone(&next,id*100+11));
    assert(!epic_destiny_can_earn(&next,&mortal));
  }
  actor.level = 29; assert(!epic_destiny_can_enroll(&s,&actor,DESTINY_CHAMPION));
  actor.level = 31; assert(!epic_destiny_can_enroll(&s,&actor,DESTINY_CHAMPION));
  actor.level = 30; actor.npc = true; assert(!epic_destiny_can_enroll(&s,&actor,DESTINY_CHAMPION));
  actor = mortal; actor.evil = false;
  /* The enrollment model groups good and neutral together as non-evil.
   * Exercise the full catalog for both categories, including staged paths. */
  for (id = 1; id < DESTINY_COUNT; ++id) {
    assert(epic_destiny_can_enroll(&s,&actor,id) ==
           (id != DESTINY_LICH && id != DESTINY_DEATH_KNIGHT));
    actor.evil = true;
    assert(epic_destiny_can_enroll(&s,&actor,id));
    actor.evil = false;
  }
  assert(!epic_destiny_can_enroll(&s,&actor,DESTINY_LICH));
  assert(!epic_destiny_can_enroll(&s,&actor,DESTINY_DEATH_KNIGHT));
  assert(epic_destiny_can_enroll(&s,&actor,DESTINY_VAMPIRE));
  s = enrolled(DESTINY_LICH); assert(epic_destiny_can_earn(&s,&actor));
  actor.level = 29; assert(!epic_destiny_can_earn(&s,&actor));
  /* Entire 385-day schedule through the production cap arithmetic. */
  s = enrolled(DESTINY_CHAMPION);
  for (i = 0; i < 385; ++i) {
    for (j = 1; j <= 4; ++j) {
      assert(epic_destiny_prepare_xp(&s,&mortal,j,INT64_MAX,now+i*INT64_C(86400),
          now+i*INT64_C(86400),&next,&credited));
      assert(credited == 250); s = next;
    }
    assert(s.daily_total == 1000 && s.xp == (i+1)*INT64_C(1000));
    if (i != 384) {
      assert(epic_destiny_prepare_xp(&s,&mortal,5,125,now+i*INT64_C(86400),
          now+i*INT64_C(86400),&next,&credited));
      assert(credited == 0); s = next;
    }
  }
  assert(s.xp == EPIC_DESTINY_MAX_XP && epic_destiny_level(s.xp) == 10);
  assert(!epic_destiny_prepare_xp(&s,&mortal,1,1,now,now,&next,&credited));
  s = enrolled(DESTINY_MIND);
  assert(epic_destiny_prepare_xp(&s,&mortal,1,240,now,now,&next,&credited)); s = next;
  assert(epic_destiny_prepare_xp(&s,&mortal,1,100,now,now,&next,&credited));
  assert(credited == 10); s = next;
  assert(epic_destiny_prepare_xp(&s,&mortal,2,1,now,now,&next,&credited));
  assert(credited == 1); s = next;
  untouched = next;
  assert(!epic_destiny_prepare_xp(&s,&mortal,2,-1,now,now,&next,&credited)); same(&next,&untouched);
  assert(!epic_destiny_prepare_xp(&s,&mortal,9,1,now,now,&next,&credited));
  assert(!epic_destiny_prepare_xp(&s,&mortal,1,1,now+1,now,&next,&credited));
  assert(epic_destiny_prepare_xp(&s,&mortal,1,1,now-1,now,&next,&credited));
  assert(!epic_destiny_prepare_xp(&s,&mortal,1,1,now,now+86400,&next,&credited));
  assert(!epic_destiny_prepare_xp(&s,&mortal,1,1,now-86400,now-86400,&next,&credited));
  s.xp = EPIC_DESTINY_MAX_XP-3;
  assert(epic_destiny_prepare_xp(&s,&mortal,2,100,now,now,&next,&credited)); assert(credited == 3);
  s.award_sequence = INT64_MAX;
  assert(!epic_destiny_prepare_xp(&s,&mortal,2,1,now,now,&next,&credited));
}
static void validation(void)
{
  struct epic_destiny_state s = enrolled(DESTINY_SEEKER), copy;
  s.xp = EPIC_DESTINY_MAX_XP;
  s.choices[1].branch = 1; s.choices[4].branch = 2; s.choices[7].branch = 3;
  s.choices[3].branch = 1; s.choices[9].branch = 3;
  s.choices[10].branch = 1; s.choices[10].detail = 2;
  assert(epic_destiny_valid(&s,NULL,0)); copy = s;
  s.choices[4].branch = 1; assert(!epic_destiny_valid(&s,NULL,0)); s = copy;
  s.choices[10].detail = 1; assert(!epic_destiny_valid(&s,NULL,0)); s = copy;
  s.choices[2].branch = 1; assert(!epic_destiny_valid(&s,NULL,0)); s = copy;
  s.ready[2] = -1; assert(!epic_destiny_valid(&s,NULL,0)); s = copy;
  s.ready[2] = INT64_MAX; assert(!epic_destiny_valid(&s,NULL,0)); s = copy;
  s.schema = 2; assert(!epic_destiny_valid(&s,NULL,0)); s = copy;
  s.day = 1; s.daily[1] = 100; assert(!epic_destiny_valid(&s,NULL,0)); s = copy;
  s.daily[9] = 1; s.daily_total = 1; s.day = 1; assert(!epic_destiny_valid(&s,NULL,0));
  {
    struct epic_destiny_state chosen;
    s = enrolled(DESTINY_CHAMPION);
    assert(!epic_destiny_prepare_choice(&s,1,1,0,&chosen));
    s.xp = 7000;
    assert(!epic_destiny_ability_available(&s,301));
    assert(epic_destiny_prepare_choice(&s,1,1,0,&chosen));
    assert(epic_destiny_ability_available(&chosen,301));
    assert(chosen.choices[1].branch == 1 && !s.choices[1].branch);
    assert(!epic_destiny_prepare_choice(&chosen,1,2,0,&s));
  }
  s = enrolled(DESTINY_ARCHMAGE); s.xp = 70000;
  s.choices[1].branch = 1; s.choices[1].detail = 8;
  s.choices[4].branch = 2; s.choices[4].detail = 37;
  assert(epic_destiny_valid(&s,NULL,0));
  s.choices[4].detail = 38; assert(!epic_destiny_valid(&s,NULL,0));
  s = enrolled(DESTINY_LICH); s.xp = EPIC_DESTINY_LEGACY_XP;
  s.migration_version = 1; s.migration_race = 45;
  s.migration_credit = EPIC_DESTINY_LEGACY_XP; s.legacy_below_30 = true;
  assert(epic_destiny_valid(&s,NULL,0));
  assert(epic_destiny_level(s.xp) == 3 && EPIC_DESTINY_MAX_XP-s.xp == 343000);
  s.migration_race = 46; assert(epic_destiny_valid(&s,NULL,0));
  s.migration_race = 44; assert(!epic_destiny_valid(&s,NULL,0));
}
static bool read_record(const char *data, size_t n, struct epic_destiny_state *s)
{
  FILE *f = fmemopen((void *)data,n,"r");
  char header[80], error[160];
  bool ok;
  assert(f);
  if (!fgets(header,sizeof(header),f) || strncmp(header,"Dest: ",6)) { fclose(f); return false; }
  ok = epic_destiny_read(f,header+6,s,error,sizeof(error)); fclose(f); return ok;
}
static void ascii_records(void)
{
  struct epic_destiny_state s, restored, untouched;
  char data[EPIC_DESTINY_RECORD_SIZE], changed[EPIC_DESTINY_RECORD_SIZE];
  size_t n;
  int id;
  for (id = 0; id < DESTINY_COUNT; ++id) {
    if (id) s = enrolled(id); else epic_destiny_init(&s);
    assert(epic_destiny_encode(&s,data,sizeof(data),&n));
    epic_destiny_init(&restored);
    assert(read_record(data,n,&restored)); same(&s,&restored);
    /* A later normal player field belongs to the caller, not this block. */
    strcat(data,"Name: Example\n");
    assert(read_record(data,strlen(data),&restored)); same(&s,&restored);
  }
  /* Unselected XP must survive the same pfile codec used at reboot. */
  epic_destiny_init(&s);
  {
    struct epic_destiny_state next;
    int credited;
    assert(epic_destiny_prepare_xp(&s,&mortal,DESTINY_COMBAT,125,now,now,&next,&credited));
    assert(credited==125);s=next;
  }
  assert(s.destiny==DESTINY_NONE && s.xp==125);
  assert(epic_destiny_encode(&s,data,sizeof(data),&n));
  assert(read_record(data,n,&restored));same(&s,&restored);
  s = enrolled(DESTINY_PRIMAL); s.xp = EPIC_DESTINY_MAX_XP;
  s.choices[1].branch = 2; s.choices[1].detail = 3; s.choices[5].branch = 1;
  strcpy(s.companion_id,"0123456789abcdef0123456789abcdef"); s.ready[3] = now+300;
  s.day = now/86400; s.daily[2] = 250; s.daily_total = 250;
  assert(epic_destiny_encode(&s,data,sizeof(data),&n));
  assert(read_record(data,n,&restored)); same(&s,&restored);
  untouched = restored;
  assert(!read_record(data,n-5,&restored)); same(&restored,&untouched);
  strcpy(changed,data); changed[6] = '2';
  assert(!read_record(changed,n,&restored)); same(&restored,&untouched);
  strcpy(changed,data); strstr(changed,"Dcor:")[6] = '9';
  assert(!read_record(changed,n,&restored)); same(&restored,&untouched);
  strcpy(changed,data); strstr(changed,"Dlev: 2")[6] = '1';
  assert(!read_record(changed,n,&restored));
  strcpy(changed,data); *strstr(changed,"Dend:") = '\0';
  assert(!read_record(changed,strlen(changed),&restored));
  assert(!epic_destiny_encode(&s,changed,10,&n));
  {
    const char *overflow = "Dest: 1\nDcor: 1 999999999999999999999999999999999 1 0 0 0\n";
    assert(!read_record(overflow,strlen(overflow),&restored));
  }
}
static void destiny_feats(void)
{
  int level,earned,spent,base,left,ns,np,bonus,total;
  for(level=0;level<=10;++level)
    assert(epic_destiny_feat_entitlement(epic_destiny_threshold(level))==level/2);
  for(earned=0;earned<=5;++earned) for(spent=0;spent<=earned;++spent)
    for(base=0;base<=10;++base) {
      bonus=earned-spent; total=base+bonus;
      for(left=0;left<=total;++left) {
        int used=total-left, from_bonus=used<bonus ? used : bonus;
        assert(epic_destiny_study_balance(earned,spent,total,bonus,left,&ns,&np));
        assert(ns==spent+from_bonus && np==left-(bonus-from_bonus));
      }
    }
  assert(!epic_destiny_study_balance(5,6,1,1,0,&ns,&np));
  assert(!epic_destiny_study_balance(5,0,4,5,0,&ns,&np));
  assert(!epic_destiny_study_balance(5,0,5,5,6,&ns,&np));
  assert(!epic_destiny_study_balance(5,0,5,5,-1,&ns,&np));
  assert(!epic_destiny_study_balance(5,0,INT_MAX,5,0,&ns,&np));
}
static void activation_rules(void)
{
  struct epic_destiny_state s=enrolled(DESTINY_CHAMPION),next,again;
  s.xp=epic_destiny_threshold(8);
  assert(epic_destiny_prepare_activation(&s,8,s.enrolled_at,180,&next));
  assert(!s.ready[8] && next.ready[8]==s.enrolled_at+180 && next.award_sequence==s.award_sequence+1);
  assert(!epic_destiny_prepare_activation(&next,8,s.enrolled_at+179,180,&again));
  assert(epic_destiny_prepare_activation(&next,8,s.enrolled_at+180,180,&again));
  assert(!epic_destiny_prepare_activation(&s,9,s.enrolled_at,30,&next));
  assert(!epic_destiny_prepare_activation(&s,8,s.enrolled_at-1,30,&next));
  assert(!epic_destiny_prepare_activation(&s,8,EPIC_DESTINY_MAX_TIME,30,&next));
  assert(!epic_destiny_prepare_activation(&s,8,s.enrolled_at,-1,&next));
  s.award_sequence=INT64_MAX;
  assert(!epic_destiny_prepare_activation(&s,8,s.enrolled_at,30,&next));
}
static void legacy_preparation(void)
{
  struct epic_destiny_state blank, migrated, unchanged, conflicting;
  epic_destiny_init(&blank);
  assert(epic_destiny_prepare_legacy(&blank,45,29,now,&migrated));
  assert(migrated.destiny==DESTINY_LICH && migrated.xp==42000 &&
         migrated.migration_race==45 && migrated.legacy_below_30 &&
         epic_destiny_level(migrated.xp)==3 && !migrated.choices[7].branch);
  assert(!epic_destiny_can_earn(&migrated,&(struct epic_destiny_actor){false,true,29}));
  unchanged=migrated;
  assert(!epic_destiny_prepare_legacy(&migrated,45,29,now,&migrated));
  same(&unchanged,&migrated);
  {
    bool spent[11]={false}; int64_t expiry[11]={0}; struct epic_destiny_state mapped;
    spent[2]=true; expiry[2]=now+400; spent[4]=true; expiry[4]=now+10;
    assert(epic_destiny_legacy_timers(&migrated,now,spent,expiry,&mapped));
    assert(mapped.ready[2]==now+400 && mapped.ready[4]==now+90 && !mapped.ready[6]);
    spent[3]=true; assert(!epic_destiny_legacy_timers(&migrated,now,spent,expiry,&mapped));
    spent[3]=false; spent[2]=false; assert(!epic_destiny_legacy_timers(&migrated,now,spent,expiry,&mapped));
  }
  assert(epic_destiny_prepare_legacy(&blank,46,30,now,&migrated));
  assert(migrated.destiny==DESTINY_VAMPIRE && !migrated.legacy_below_30);
  conflicting=enrolled(DESTINY_CHAMPION); unchanged=migrated;
  assert(!epic_destiny_prepare_legacy(&conflicting,45,30,now,&migrated));
  assert(!epic_destiny_prepare_legacy(&blank,44,30,now,&migrated));
  assert(!epic_destiny_prepare_legacy(&blank,45,0,now,&migrated));
  same(&unchanged,&migrated);
}
static void permanent_patron_energy(void)
{
  struct epic_destiny_state s=enrolled(DESTINY_DIVINE),next,restored;
  char data[EPIC_DESTINY_RECORD_SIZE];size_t n;int i;
  s.xp=epic_destiny_threshold(9)+1;s.ready[3]=now+60;s.daily_total=s.daily[1]=125;s.day=now/86400;
  assert(!epic_destiny_prepare_respec(&s,&mortal,DESTINY_DIVINE,1,2,&next));
  assert(epic_destiny_prepare_respec(&s,&mortal,DESTINY_CHAMPION,0,0,&next));
  assert(next.patron_energy[1]==1 && !next.deity && !next.divine_energy && next.ready[3]==s.ready[3]);
  assert(next.daily_total==125 && next.xp==s.xp/2);
  assert(epic_destiny_encode(&next,data,sizeof(data),&n) && read_record(data,n,&restored));same(&next,&restored);
  assert(!epic_destiny_prepare_respec(&restored,&mortal,DESTINY_DIVINE,1,2,&next));
  assert(epic_destiny_prepare_respec(&restored,&mortal,DESTINY_DIVINE,1,1,&next));
  assert(epic_destiny_prepare_respec(&next,&mortal,DESTINY_DIVINE,2,2,&s));
  assert(s.patron_energy[1]==1 && s.patron_energy[2]==2);
  /* Old-format Divine records have no optional bond records. Their bytes and
   * checksum still round-trip unchanged; their existing choice is captured
   * before a respec can discard it. */
  memset(s.patron_energy,0,sizeof(s.patron_energy));
  assert(epic_destiny_encode(&s,data,sizeof(data),&n) && !strstr(data,"Dbnd:"));
  assert(read_record(data,n,&restored));same(&s,&restored);
  assert(!epic_destiny_prepare_respec(&restored,&mortal,DESTINY_DIVINE,2,1,&next));
  assert(epic_destiny_prepare_respec(&restored,&mortal,DESTINY_CHAMPION,0,0,&next) && next.patron_energy[2]==2);
  /* The bounded codec can hold the entire registry without truncation. */
  for(i=1;i<EPIC_DESTINY_PATRON_COUNT;i++)next.patron_energy[i]=(unsigned char)(1+i%2);
  assert(epic_destiny_encode(&next,data,sizeof(data),&n) && read_record(data,n,&restored));same(&next,&restored);
  *strstr(data,"Dbnd:")='X';assert(!read_record(data,n,&restored));
  next.patron_energy[0]=1;assert(!epic_destiny_valid(&next,NULL,0));next.patron_energy[0]=0;
  next.patron_energy[1]=3;assert(!epic_destiny_valid(&next,NULL,0));
}
int main(void)
{
  permanent_patron_energy(); core_rules(); validation(); ascii_records(); destiny_feats(); activation_rules(); legacy_preparation();
  puts("PASS: destiny rules, 385-day schedule, caps, validation and bounded SQL state codec");
  return 0;
}
