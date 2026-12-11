#include "epic_destiny.h"
#include <stdio.h>
#include <string.h>

const struct epic_destiny_catalog_entry epic_destiny_catalog[DESTINY_COUNT] = {
  {DESTINY_NONE, "None", {0}},
  {DESTINY_LICH, "Lich", {0,0,0,0,0,0,0,2,0,0,0}},
  {DESTINY_VAMPIRE, "Vampire", {0,0,0,0,0,0,0,0,0,0,3}},
  {DESTINY_CHAMPION, "Eternal Champion", {0,3,0,0,0,0,0,0,0,0,0}},
  {DESTINY_DIVINE, "Divine Exemplar", {0,3,0,0,2,0,0,0,0,0,0}},
  {DESTINY_ARCHMAGE, "Archmage", {0,2,0,0,3,0,0,0,0,0,0}},
  {DESTINY_PRIMAL, "Primal Sovereign", {0,3,0,0,0,2,0,0,0,0,0}},
  {DESTINY_TRICKSTER, "Legendary Trickster", {0,3,0,0,0,2,0,0,0,0,0}},
  {DESTINY_MIND, "Ascendant Mind", {0,3,0,0,0,2,0,0,0,0,0}},
  {DESTINY_CREATION, "Master of Creation", {0,3,0,3,0,0,0,0,0,0,0}},
  {DESTINY_SEEKER, "Eternal Seeker", {0,6,0,4,6,3,0,6,3,3,2}},
  {DESTINY_DEATH_KNIGHT, "Death Knight", {0}},
  {DESTINY_LYCANTHROPE, "Lycanthrope", {0,4,0,0,0,0,0,0,0,0,0}}
};

static bool bad(char *error, size_t size, const char *reason)
{
  if (error && size) snprintf(error, size, "%s", reason);
  return false;
}
static bool good_time(int64_t value)
{
  return value >= 0 && value <= EPIC_DESTINY_MAX_TIME;
}
void epic_destiny_init(struct epic_destiny_state *s)
{
  if (!s) return;
  memset(s, 0, sizeof(*s));
  s->schema = EPIC_DESTINY_SCHEMA;
  s->day = -1;
}
int64_t epic_destiny_threshold(int level)
{
  if (level < 0 || level > EPIC_DESTINY_LEVELS) return -1;
  return INT64_C(3500) * level * (level + 1);
}
int epic_destiny_level(int64_t xp)
{
  int level = 0;
  if (xp < 0 || xp > EPIC_DESTINY_MAX_XP) return -1;
  while (level < EPIC_DESTINY_LEVELS && xp >= epic_destiny_threshold(level + 1)) ++level;
  return level;
}
int epic_destiny_milestone_id(int destiny, int level)
{
  if (destiny <= DESTINY_NONE || destiny >= DESTINY_COUNT || level < 1 || level > 10)
    return 0;
  return destiny * 100 + level;
}
bool epic_destiny_valid(const struct epic_destiny_state *s, char *error, size_t size)
{
  int level, i, sum = 0;
  if (!s || s->schema != EPIC_DESTINY_SCHEMA) return bad(error,size,"unsupported destiny schema");
  if (s->destiny < 0 || s->destiny >= DESTINY_COUNT) return bad(error,size,"invalid destiny ID");
  level = epic_destiny_level(s->xp);
  if (level < 0 || !good_time(s->enrolled_at) || s->award_sequence < 0)
    return bad(error,size,"invalid destiny XP, enrollment or sequence");
  if (s->choices[0].branch || s->choices[0].detail || s->ready[0] || s->daily[0])
    return bad(error,size,"reserved destiny slot is nonzero");
  for (i = 1; i <= EPIC_DESTINY_LEVELS; ++i) {
    int branch = s->choices[i].branch, detail = s->choices[i].detail;
    bool uses_detail = false;
    if (!good_time(s->ready[i])) return bad(error,size,"invalid destiny cooldown");
    /* Respec or migration can lower level while cooldowns remain in force. */
    if (branch < 0 || branch > epic_destiny_catalog[s->destiny].branches[i] ||
        (branch && i > level)) return bad(error,size,"invalid or locked destiny choice");
    if (s->destiny == DESTINY_ARCHMAGE && i == 1 && branch == 1) {
      uses_detail = true;
      if (detail < 1 || detail > 8) return bad(error,size,"invalid native school ID");
    }
    if (s->destiny == DESTINY_ARCHMAGE && i == 4 && branch == 2) {
      uses_detail = true;
      if (detail < 0 || detail >= 38) return bad(error,size,"invalid native casting class ID");
    }
    if (s->destiny == DESTINY_PRIMAL && i == 1 && branch == 2) {
      uses_detail = true;
      if (detail < 1 || detail > 3) return bad(error,size,"invalid primal energy");
    }
    if (s->destiny == DESTINY_SEEKER && i == 10 && branch == 1) {
      uses_detail = true;
      if (detail < 1 || detail > 4 || detail == s->choices[3].branch)
        return bad(error,size,"invalid or duplicate seeker technique");
    }
    if (!uses_detail && detail) return bad(error,size,"unexpected choice detail");
  }
  if (s->destiny == DESTINY_SEEKER) {
    static const int discoveries[4] = {0,1,4,7};
    int a = s->choices[1].branch, b = s->choices[4].branch, c = s->choices[7].branch;
    if ((a && a == b) || (a && a == c) || (b && b == c))
      return bad(error,size,"duplicate seeker discovery");
    if (s->choices[9].branch && !s->choices[discoveries[s->choices[9].branch]].branch)
      return bad(error,size,"seeker improvement requires a discovery");
    if (s->choices[10].branch && !s->choices[3].branch)
      return bad(error,size,"seeker capstone requires first technique");
  }
  if (s->deity < 0 || s->deity > 119 || s->divine_energy < 0 || s->divine_energy > 2)
    return bad(error,size,"invalid deity or divine energy");
  if ((s->destiny == DESTINY_DIVINE && (!s->deity || !s->divine_energy)) ||
      (s->destiny != DESTINY_DIVINE && (s->deity || s->divine_energy)))
    return bad(error,size,"incompatible divine state");
  for (i=0; i<EPIC_DESTINY_PATRON_COUNT; ++i)
    if (s->patron_energy[i]>2 || (!i && s->patron_energy[i]) ||
        (s->destiny==DESTINY_NONE && s->patron_energy[i]))
      return bad(error,size,"invalid patron energy history");
  if (s->destiny==DESTINY_DIVINE && s->patron_energy[s->deity] &&
      s->patron_energy[s->deity]!=s->divine_energy)
    return bad(error,size,"patron energy contradicts permanent choice");
  if (!memchr(s->companion_id, '\0', sizeof(s->companion_id)))
    return bad(error,size,"unterminated companion ID");
  if (*s->companion_id) {
    if (s->destiny != DESTINY_PRIMAL || s->choices[5].branch != 1 || strlen(s->companion_id) != 32)
      return bad(error,size,"incompatible companion ID");
    for (i = 0; i < 32; ++i)
      if (!((s->companion_id[i] >= '0' && s->companion_id[i] <= '9') ||
            (s->companion_id[i] >= 'a' && s->companion_id[i] <= 'f')))
        return bad(error,size,"invalid companion ID");
  }
  if (s->migration_version < 0 || s->migration_version > 1 || s->migration_race < 0 ||
      s->migration_race > 148 || s->migration_credit < 0 || s->migration_credit > EPIC_DESTINY_MAX_XP)
    return bad(error,size,"invalid migration metadata");
  if (!s->migration_version) {
    if (s->migration_race || s->migration_credit || s->legacy_below_30)
      return bad(error,size,"migration metadata without version");
  } else if ((s->migration_credit != EPIC_DESTINY_LEGACY_XP && s->migration_credit != INT64_C(315000)) ||
             (s->migration_race != 45 && s->migration_race != 46))
    return bad(error,size,"migration does not match legacy race/destiny");
  if (s->feeding < 0 || s->feeding > INT32_MAX || (s->feeding && s->destiny != DESTINY_VAMPIRE))
    return bad(error,size,"invalid feeding history");
  if (s->day < -1 || s->day > EPIC_DESTINY_MAX_TIME / 86400 ||
      s->daily_total < 0 || s->daily_total > EPIC_DESTINY_DAILY_CAP)
    return bad(error,size,"invalid daily period or total");
  for (i = 1; i <= EPIC_DESTINY_CATEGORY_COUNT; ++i) {
    int cap = i <= DESTINY_LOGISTICS ? EPIC_DESTINY_CATEGORY_CAP : 0;
    if (s->daily[i] < 0 || s->daily[i] > cap) return bad(error,size,"invalid daily category total");
    sum += s->daily[i];
  }
  if (sum != s->daily_total || (s->day == -1 && sum) || s->daily_total > s->xp)
    return bad(error,size,"inconsistent daily ledger");
  if (s->destiny == DESTINY_NONE) {
    /* Level-30 characters may bank XP before choosing a path. Migration
     * provenance remains exclusive to converted legacy destinies. */
    if (s->migration_version)
      return bad(error,size,"legacy migration without a selected destiny");
  } else if (s->enrolled_at == 0)
    return bad(error,size,"missing enrollment time");
  if (error && size) *error = '\0';
  return true;
}
bool epic_destiny_can_enroll(const struct epic_destiny_state *s,
    const struct epic_destiny_actor *actor, int destiny)
{
  return actor && !actor->npc && actor->level == 30 && epic_destiny_valid(s,NULL,0) &&
    s->destiny == DESTINY_NONE && destiny > 0 && destiny < DESTINY_COUNT &&
    ((destiny != DESTINY_LICH && destiny != DESTINY_DEATH_KNIGHT) || actor->evil);
}
bool epic_destiny_can_earn(const struct epic_destiny_state *s,
    const struct epic_destiny_actor *actor)
{
  return actor && !actor->npc && actor->level == 30 && epic_destiny_valid(s,NULL,0) &&
    s->xp < EPIC_DESTINY_MAX_XP;
}
bool epic_destiny_has_milestone(const struct epic_destiny_state *s, int milestone)
{
  int id = milestone / 100, level = milestone % 100;
  return milestone > 0 && epic_destiny_valid(s,NULL,0) && id == s->destiny &&
    epic_destiny_milestone_id(id,level) == milestone && level <= epic_destiny_level(s->xp);
}
bool epic_destiny_ability_available(const struct epic_destiny_state *s, int milestone)
{
  int level;
  if (!epic_destiny_has_milestone(s,milestone)) return false;
  level = milestone % 100;
  return !epic_destiny_catalog[s->destiny].branches[level] || s->choices[level].branch != 0;
}
bool epic_destiny_prepare_selection(const struct epic_destiny_state *s,
    const struct epic_destiny_actor *actor, int destiny, int64_t now,
    int deity, int divine_energy, struct epic_destiny_state *out)
{
  struct epic_destiny_state next;
  if (!out || out == s || !good_time(now) || !now ||
      !epic_destiny_can_enroll(s,actor,destiny)) return false;
  next = *s;
  next.destiny = destiny;
  /* Keep the first level-30 eligibility timestamp so XP earned before
   * selecting a path remains valid and delayed awards retain their cutoff. */
  if (!next.enrolled_at) next.enrolled_at = now;
  next.deity = deity; next.divine_energy = divine_energy;
  if (destiny==DESTINY_DIVINE && deity>0 && deity<EPIC_DESTINY_PATRON_COUNT && divine_energy>=1 && divine_energy<=2)
    next.patron_energy[deity]=(unsigned char)divine_energy;
  ++next.award_sequence;
  if (!epic_destiny_valid(&next,NULL,0)) return false;
  *out = next;
  return true;
}
bool epic_destiny_prepare_legacy(const struct epic_destiny_state *s,
    int race, int level, int64_t now, struct epic_destiny_state *out)
{
  struct epic_destiny_state next;
  if (!s || !out || out == s || !epic_destiny_valid(s,NULL,0) ||
      s->destiny != DESTINY_NONE || (race != 45 && race != 46) ||
      level < 1 || !good_time(now) || !now)
    return false;
  next = *s;
  next.destiny = race == 45 ? DESTINY_LICH : DESTINY_VAMPIRE;
  next.xp = EPIC_DESTINY_LEGACY_XP;
  next.enrolled_at = now;
  next.award_sequence = 1;
  next.migration_version = 1;
  next.migration_race = race;
  next.migration_credit = EPIC_DESTINY_LEGACY_XP;
  next.legacy_below_30 = level < 30;
  if (!epic_destiny_valid(&next,NULL,0)) return false;
  *out = next;
  return true;
}
bool epic_destiny_legacy_timers(const struct epic_destiny_state *s,int64_t now,
    const bool spent[EPIC_DESTINY_LEVELS+1],const int64_t expiry[EPIC_DESTINY_LEVELS+1],
    struct epic_destiny_state *out)
{
  static const int lich[11]={0,0,60,0,90,0,600,0,0,0,0};
  static const int vampire[11]={0,6,60,0,0,300,120,60,120,300,0};
  const int *cooldowns;
  struct epic_destiny_state next;
  int i;
  if (!s || !out || out==s || !spent || !expiry || !good_time(now) || !now ||
      !epic_destiny_valid(s,NULL,0) || s->migration_version!=1 ||
      s->xp!=EPIC_DESTINY_LEGACY_XP || s->choices[7].branch ||
      (s->destiny!=DESTINY_LICH && s->destiny!=DESTINY_VAMPIRE)) return false;
  cooldowns=s->destiny==DESTINY_LICH ? lich : vampire;
  next=*s;
  for (i=0;i<=EPIC_DESTINY_LEVELS;++i) {
    int64_t minimum;
    if (!good_time(expiry[i]) || (!spent[i] && expiry[i]) ||
        (spent[i] && (!cooldowns[i] || now>EPIC_DESTINY_MAX_TIME-cooldowns[i]))) return false;
    if (!spent[i]) continue;
    minimum=now+cooldowns[i];
    if (expiry[i]>minimum) minimum=expiry[i];
    if (next.ready[i]<minimum) next.ready[i]=minimum;
  }
  if (!epic_destiny_valid(&next,NULL,0)) return false;
  *out=next;
  return true;
}
bool epic_destiny_prepare_choice(const struct epic_destiny_state *s, int level,
    int branch, int detail, struct epic_destiny_state *out)
{
  struct epic_destiny_state next;
  if (!out || out == s || !epic_destiny_valid(s,NULL,0) || level < 1 || level > 10 ||
      level > epic_destiny_level(s->xp) || branch < 1 || s->choices[level].branch ||
      s->award_sequence == INT64_MAX) return false;
  next = *s;
  next.choices[level].branch = branch; next.choices[level].detail = detail;
  ++next.award_sequence;
  if (!epic_destiny_valid(&next,NULL,0)) return false;
  *out = next;
  return true;
}
bool epic_destiny_prepare_xp(const struct epic_destiny_state *s,
    const struct epic_destiny_actor *actor, int category, int64_t amount,
    int64_t occurred_at, int64_t now, struct epic_destiny_state *out, int *credited)
{
  struct epic_destiny_state next;
  int64_t day, accepted;
  if (!out || !credited || out == s || !epic_destiny_can_earn(s,actor) ||
      category < DESTINY_COMBAT || category > DESTINY_LOGISTICS || amount < 0 ||
      !good_time(now) || !good_time(occurred_at) || occurred_at > now ||
      s->award_sequence == INT64_MAX) return false;
  day = now / 86400;
  /* Never roll back a ledger. Uncommitted prior-day events are rejected. */
  if (day < s->day || occurred_at / 86400 != day) return false;
  next = *s;
  if (!next.enrolled_at) next.enrolled_at = occurred_at;
  if (day > next.day) {
    next.day = day; next.daily_total = 0;
    memset(next.daily,0,sizeof(next.daily));
  }
  accepted = EPIC_DESTINY_DAILY_CAP - next.daily_total;
  if (accepted > EPIC_DESTINY_CATEGORY_CAP - next.daily[category])
    accepted = EPIC_DESTINY_CATEGORY_CAP - next.daily[category];
  if (accepted > EPIC_DESTINY_MAX_XP - next.xp) accepted = EPIC_DESTINY_MAX_XP - next.xp;
  if (accepted > amount) accepted = amount;
  next.xp += accepted;
  next.daily_total += (int)accepted; next.daily[category] += (int)accepted;
  ++next.award_sequence; /* A capped event is still a processed receipt. */
  if (!epic_destiny_valid(&next,NULL,0)) return false;
  *out = next; *credited = (int)accepted;
  return true;
}

int epic_destiny_feat_entitlement(int64_t xp)
{
  int level=epic_destiny_level(xp);
  return level<0 ? 0 : level/2;
}
bool epic_destiny_study_balance(int earned,int spent,int initial,int bonus,
    int remaining,int *new_spent,int *native_remaining)
{
  int used,from_bonus,native;
  if (!new_spent || !native_remaining || earned<0 || earned>5 || spent<0 || spent>earned ||
      bonus<0 || bonus>earned-spent || initial<bonus || initial-bonus>127 ||
      remaining<0 || remaining>initial) return false;
  used=initial-remaining; from_bonus=used<bonus ? used : bonus;
  native=remaining-(bonus-from_bonus);
  if (native<0 || native>127) return false;
  *new_spent=spent+from_bonus; *native_remaining=native; return true;
}

bool epic_destiny_prepare_respec(const struct epic_destiny_state *s,const struct epic_destiny_actor *a,
    int destiny,int deity,int energy,struct epic_destiny_state *out)
{
  struct epic_destiny_state next;
  if (!out || out==s || !a || a->npc || a->level!=30 || !epic_destiny_valid(s,NULL,0) ||
      !s->destiny || destiny<=DESTINY_NONE || destiny>=DESTINY_COUNT || s->award_sequence==INT64_MAX ||
      ((destiny==DESTINY_LICH || destiny==DESTINY_DEATH_KNIGHT) && s->destiny!=destiny && !a->evil)) return false;
  next=*s; next.destiny=destiny;next.xp=s->xp/2;
  if (destiny!=DESTINY_VAMPIRE) next.feeding=0;
  memset(next.choices,0,sizeof(next.choices)); memset(next.companion_id,0,sizeof(next.companion_id));
  /* Record old-format active Divine state before clearing its patron. */
  if (s->destiny==DESTINY_DIVINE) next.patron_energy[s->deity]=(unsigned char)s->divine_energy;
  if (destiny==DESTINY_DIVINE && deity>0 && deity<EPIC_DESTINY_PATRON_COUNT) {
    if (next.patron_energy[deity] && next.patron_energy[deity]!=energy) return false;
    if (energy>=1 && energy<=2) next.patron_energy[deity]=(unsigned char)energy;
  }
  next.deity=deity; next.divine_energy=energy; ++next.award_sequence;
  /* Historical migration credit and all temporal/cap fields survive switching. */
  if (!epic_destiny_valid(&next,NULL,0)) return false;
  *out=next; return true;
}

bool epic_destiny_prepare_activation(const struct epic_destiny_state *s,int level,int64_t now,
    int seconds,struct epic_destiny_state *out)
{
  struct epic_destiny_state next;
  if(!out || out==s || !epic_destiny_valid(s,NULL,0) || level<1 || level>10 ||
      seconds<0 || seconds>86400 || now<s->enrolled_at || now>EPIC_DESTINY_MAX_TIME-seconds ||
      s->award_sequence==INT64_MAX || !epic_destiny_ability_available(s,s->destiny*100+level) ||
      s->ready[level]>now) return false;
  next=*s;next.ready[level]=now+seconds;++next.award_sequence;
  if(!epic_destiny_valid(&next,NULL,0)) return false;
  *out=next;return true;
}
