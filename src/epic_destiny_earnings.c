#include "epic_destiny_earnings.h"
#include <json-c/json.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#include <errno.h>

const struct epic_destiny_category_rule epic_destiny_categories[11] = {
  {0,0,"None",""},
  {1,250,"Combat","Eligible level 25+ world mobs"},
  {2,250,"Harvesting","Successful gathering, mining, forestry and butchering"},
  {3,250,"Crafting","Successful production and refining jobs"},
  {4,250,"Bounties","Completed accepted bounty contracts"},
  {5,250,"Hunts","Completed personal hunt targets"},
  {6,250,"Quests and missions","Completed authored quests and procedural missions"},
  {7,250,"Expeditions","Completed personal expedition entitlements"},
  {8,250,"Logistics","Supply orders, deliveries and gathering contracts"},
  {9,0,"Exploration","Reserved; no current awards"},
  {10,0,"Utility challenges","Reserved; no current awards"}
};
int epic_destiny_activity_weight(int category, int tier, int seconds)
{
  if (category < 1 || category > 8) return 0;
  if (category == DESTINY_CRAFTING) return seconds < 6 ? 0 : (seconds/6 > 25 ? 25 : seconds/6);
  if (category == DESTINY_COMBAT) return tier == 1 ? 10 : tier == 2 ? 25 : tier == 3 ? 50 : 0;
  if (category == DESTINY_QUESTS) return tier >= 1 && tier <= 3 ? 50*tier : 0;
  if (category == DESTINY_HARVESTING) return 10;
  if (category == DESTINY_BOUNTIES) return 100;
  if (category == DESTINY_LOGISTICS) return 50;
  return 125;
}
static bool token(const char *s, size_t capacity, bool empty)
{
  size_t i;
  const char *end = memchr(s,0,capacity);
  if (!end || (!empty && end == s)) return false;
  for (i = 0; s+i < end; ++i) {
    char c = s[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == ':' || c == '-' || c == '_' || c == '.')) return false;
  }
  return true;
}
bool epic_destiny_event_valid(const struct epic_destiny_event *e)
{
  int amount;
  if (!e || !token(e->receipt,sizeof(e->receipt),false) || e->started <= 0 ||
      e->occurred < e->started || e->occurred > EPIC_DESTINY_MAX_TIME) return false;
  amount = e->amount;
  switch (e->category) {
    case DESTINY_COMBAT: return amount == 10 || amount == 25 || amount == 50;
    case DESTINY_HARVESTING: return amount == 10;
    case DESTINY_CRAFTING: return amount >= 1 && amount <= 25;
    case DESTINY_BOUNTIES: return amount == 100 || amount == 0;
    case DESTINY_HUNTS: return amount == 125;
    case DESTINY_EXPEDITIONS: return amount == 125 || amount == 0;
    case DESTINY_QUESTS: return amount == 50 || amount == 100 || amount == 150;
    case DESTINY_LOGISTICS: return amount == 50 || amount == 0;
    default: return false;
  }
}
bool epic_destiny_earnings_valid(const struct epic_destiny_earnings *s)
{
  unsigned int i, j;
  if (!s || s->count > DESTINY_PENDING_MAX || s->mission < 0 || s->mission > EPIC_DESTINY_MAX_TIME) return false;
  for (i = 0; i < DESTINY_QUEST_SLOTS; ++i)
    if (s->quests[i] < 0 || s->quests[i] > EPIC_DESTINY_MAX_TIME) return false;
  for (i = 0; i < DESTINY_WORK_SLOTS; ++i) {
    const struct epic_destiny_work *w = &s->work[i];
    if (!token(w->uid,sizeof(w->uid),true)) return false;
    if (!*w->uid) { if (w->category || w->method || w->seconds || w->started || w->completed) return false; }
    else if (strlen(w->uid) != 32 || w->started <= 0 || w->started > EPIC_DESTINY_MAX_TIME ||
        (w->completed && (w->completed < w->started || w->completed > EPIC_DESTINY_MAX_TIME)) ||
        w->seconds < 0 || w->seconds > 86400 || w->method < 0 || w->method > 100000 ||
        (w->category != DESTINY_CRAFTING && w->category != DESTINY_HARVESTING &&
         w->category != DESTINY_LOGISTICS)) return false;
  }
  for (i = 0; i < s->count; ++i) {
    if (!epic_destiny_event_valid(&s->pending[i])) return false;
    for (j = 0; j < i; ++j) if (!strcmp(s->pending[i].receipt,s->pending[j].receipt)) return false;
  }
  return true;
}
static void integer(struct json_object *a, int64_t n) { json_object_array_add(a,json_object_new_int64(n)); }
static struct json_object *encode(const struct epic_destiny_earnings *s)
{
  struct json_object *o = json_object_new_array(), *a;
  unsigned int i;
  integer(o,s->mission);
  a = json_object_new_array();
  for (i = 0; i < DESTINY_QUEST_SLOTS; ++i) integer(a,s->quests[i]);
  json_object_array_add(o,a);
  a = json_object_new_array();
  for (i = 0; i < DESTINY_WORK_SLOTS; ++i) {
    const struct epic_destiny_work *w = &s->work[i];
    struct json_object *v = json_object_new_array();
    json_object_array_add(v,json_object_new_string(w->uid));
    integer(v,w->category); integer(v,w->method); integer(v,w->seconds); integer(v,w->started); integer(v,w->completed);
    json_object_array_add(a,v);
  }
  json_object_array_add(o,a);
  a = json_object_new_array();
  for (i = 0; i < s->count; ++i) {
    const struct epic_destiny_event *e = &s->pending[i];
    struct json_object *v = json_object_new_array();
    json_object_array_add(v,json_object_new_string(e->receipt));
    integer(v,e->category); integer(v,e->amount); integer(v,e->started); integer(v,e->occurred);
    json_object_array_add(a,v);
  }
  json_object_array_add(o,a);
  return o;
}
static uint32_t checksum(const char *data)
{
  uint32_t h = UINT32_C(2166136261);
  while (*data) { h ^= (unsigned char)*data++; h *= UINT32_C(16777619); }
  return h;
}
bool epic_destiny_earnings_write(FILE *f, const struct epic_destiny_earnings *s)
{
  struct json_object *o;
  const char *data;
  size_t offset, n;
  bool ok = true;
  if (!f || !epic_destiny_earnings_valid(s)) return false;
  o = encode(s); if (!o) return false;
  data = json_object_to_json_string_ext(o,JSON_C_TO_STRING_PLAIN); n = strlen(data);
  if (fprintf(f,"Earn: 1\n") < 0) ok = false;
  for (offset = 0; ok && offset < n; offset += 400)
    if (fprintf(f,"Edat: %.400s\n",data+offset) < 0) ok = false;
  if (ok && fprintf(f,"Eend: %" PRIu32 "\n",checksum(data)) < 0) ok = false;
  json_object_put(o); return ok;
}
static bool array(struct json_object *a, size_t n)
{ return a && json_object_is_type(a,json_type_array) && json_object_array_length(a) == n; }
static bool number(struct json_object *a, size_t i, int64_t lo, int64_t hi, int64_t *out)
{
  struct json_object *v = json_object_array_get_idx(a,i);
  int64_t n;
  if (!v || !json_object_is_type(v,json_type_int)) return false;
  n = json_object_get_int64(v); if (n < lo || n > hi) return false;
  *out = n; return true;
}
static bool string(struct json_object *a, char *out, size_t size)
{
  struct json_object *v = json_object_array_get_idx(a,0);
  const char *s;
  if (!v || !json_object_is_type(v,json_type_string)) return false;
  s = json_object_get_string(v);
  if (!s || strlen(s) >= size || strlen(s) != (size_t)json_object_get_string_len(v)) return false;
  strcpy(out,s); return true;
}
bool epic_destiny_earnings_read(FILE *f, const char *header, struct epic_destiny_earnings *out)
{
  char data[16384] = "", line[512], *end;
  size_t used = 0, n, i;
  uint64_t expected;
  struct json_object *o = NULL, *a, *v;
  struct json_tokener *tok = NULL;
  struct epic_destiny_earnings s;
  int64_t values[4];
  bool ended = false, ok = false;
  if (!f || !header || !out || (strcmp(header,"1") && strcmp(header,"1\n"))) return false;
  memset(&s,0,sizeof(s));
  while (fgets(line,sizeof(line),f)) {
    n = strlen(line);
    if (!n || line[n-1] != '\n') goto done;
    line[--n] = 0;
    if (n && line[n-1] == '\r') line[--n] = 0;
    if (!strncmp(line,"Eend: ",6)) {
      errno = 0; expected = strtoumax(line+6,&end,10);
      if (errno || end == line+6 || *end || line[6] < '0' || line[6] > '9' || expected > UINT32_MAX ||
          checksum(data) != expected) goto done;
      ended = true; break;
    }
    if (strncmp(line,"Edat: ",6) || n < 6 || used+n-6 >= sizeof(data)) goto done;
    memcpy(data+used,line+6,n-6); used += n-6; data[used] = 0;
  }
  if (!ended || !used) goto done;
  tok = json_tokener_new(); if (!tok) goto done;
  o = json_tokener_parse_ex(tok,data,(int)used);
  if (json_tokener_get_error(tok) != json_tokener_success || json_tokener_get_parse_end(tok) != used || !array(o,4)) goto done;
  if (!number(o,0,0,EPIC_DESTINY_MAX_TIME,&s.mission)) goto done;
  a = json_object_array_get_idx(o,1); if (!array(a,DESTINY_QUEST_SLOTS)) goto done;
  for (i = 0; i < DESTINY_QUEST_SLOTS; ++i) if (!number(a,i,0,EPIC_DESTINY_MAX_TIME,&s.quests[i])) goto done;
  a = json_object_array_get_idx(o,2); if (!array(a,DESTINY_WORK_SLOTS)) goto done;
  for (i = 0; i < DESTINY_WORK_SLOTS; ++i) {
    struct epic_destiny_work *w = &s.work[i];
    v = json_object_array_get_idx(a,i);
    if (!array(v,6) || !string(v,w->uid,sizeof(w->uid)) ||
        !number(v,1,0,8,&values[0]) || !number(v,2,0,100000,&values[1]) ||
        !number(v,3,0,86400,&values[2]) || !number(v,4,0,EPIC_DESTINY_MAX_TIME,&w->started) ||
        !number(v,5,0,EPIC_DESTINY_MAX_TIME,&w->completed)) goto done;
    w->category = (int)values[0]; w->method = (int)values[1]; w->seconds = (int)values[2];
  }
  a = json_object_array_get_idx(o,3);
  if (!a || !json_object_is_type(a,json_type_array) || json_object_array_length(a) > DESTINY_PENDING_MAX) goto done;
  s.count = (unsigned int)json_object_array_length(a);
  for (i = 0; i < s.count; ++i) {
    struct epic_destiny_event *e = &s.pending[i]; v = json_object_array_get_idx(a,i);
    if (!array(v,5) || !string(v,e->receipt,sizeof(e->receipt)) ||
        !number(v,1,1,8,&values[0]) || !number(v,2,0,150,&values[1]) ||
        !number(v,3,1,EPIC_DESTINY_MAX_TIME,&e->started) ||
        !number(v,4,1,EPIC_DESTINY_MAX_TIME,&e->occurred)) goto done;
    e->category = (int)values[0]; e->amount = (int)values[1];
  }
  if (epic_destiny_earnings_valid(&s)) { *out = s; ok = true; }
done:
  if (o) json_object_put(o);
  if (tok) json_tokener_free(tok);
  return ok;
}

const char *epic_destiny_reward_name(int destiny, int level)
{
  static const char *const names[DESTINY_COUNT-1][10] = {
    {"Undying Transformation", "Lich Touch", "Deathless Resilience", "Aura of Dread", "Arcane Resistance", "Rejuvenation", "Master of Death", "Hardened Remains", "Terrifying Presence", "Phylactery of the Undying"},
    {"Vampiric Transformation", "Blood Drain", "Predator's Body", "Change Shape", "Children of the Night", "Vampiric Domination", "Energy Drain", "Gaseous Form", "Create Spawn", "Ancient Vampire"},
    {"Champion's Discipline", "Unbreakable", "Signature Strike", "Battlefield Mobility", "Veteran's Resolve", "Improved Discipline", "Relentless Assault", "Last Stand", "Perfected Strike", "Legend Never Falls"},
    {"Divine Calling", "Sacred Resilience", "Divine Invocation", "Blessed Arms", "Aura of Conviction", "Greater Invocation", "Indomitable Faith", "Divine Intervention", "Exalted Calling", "Avatar of Faith"},
    {"Arcane Specialization", "Spellward", "Arcane Surge", "Deep Reserves", "Masterful Casting", "Greater Specialization", "Pierce the Veil", "Arcane Refuge", "Supreme Surge", "Arcane Apotheosis"},
    {"Primal Aspect", "Wild Resilience", "Primal Strike", "Nature's Recovery", "Bond of the Wild", "Greater Aspect", "Unhindered", "Primal Guardian", "Sovereign's Wrath", "Avatar of the Wild"},
    {"Trickster's Edge", "Elusive", "Dirty Trick", "Escape Artist", "Exploit Weakness", "Greater Edge", "Vanish", "Uncanny Survival", "Masterstroke", "Impossible Escape"},
    {"Mental Discipline", "Mental Bastion", "Mind Lance", "Heightened Awareness", "Focused Recovery", "Greater Discipline", "Unshakeable Concentration", "Psychic Barrier", "Overwhelming Thought", "Transcendent Mind"},
    {"Signature Creation", "Master's Resilience", "Ingenious Device", "Expert Craft", "Empowered Creation", "Emergency Repairs", "Shared Ingenuity", "Perfected Device", "Masterwork Defenses", "Magnum Opus"},
    {"First Discovery", "Adaptable", "Borrowed Technique", "Second Discovery", "Versatile Recovery", "Improved Technique", "Third Discovery", "Prepared for Anything", "Master Seeker", "Unbound Potential"},
    {"Oath of the Death Knight", "Grave-Forged Body", "Death Strike", "Aura of Dread", "Unholy Bulwark", "Improved Death Strike", "Dread Command", "Grave Ward", "Tyrant's Presence", "Deathless Champion"},
    {"Lycanthropic Heritage", "Beast's Vitality", "Savage Strike", "Thick Hide", "Heightened Senses", "Greater Heritage", "Predatory Recovery", "Primal Resilience", "Improved Savage Strike", "Apex Predator"},
  };
  return destiny > 0 && destiny < DESTINY_COUNT && level > 0 && level <= 10 ? names[destiny-1][level-1] : "Unknown milestone";
}
