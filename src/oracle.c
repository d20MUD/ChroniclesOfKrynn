/* Oracle mystery, curse and revelation catalog and selection rules. */
#include "oracle.h"

static const char *const mysteries[ORACLE_MYSTERY_COUNT] = {
  NULL, "Battle", "Life", "Bones", "Flame", "Heavens", "Nature", "Stone", "Waves"
};
static const char *const curses[ORACLE_CURSE_COUNT] = {
  NULL, "Haunted", "Lame", "Wasting", "Restless", "Marked", "Powerless Prophecy"
};
#define R(id, name, level, prereq, companion) {id, name, level, prereq, companion}
static const struct oracle_revelation catalog[ORACLE_MYSTERY_COUNT - 1][ORACLE_REVELATIONS_PER_MYSTERY] = {
  { R(1,"Battlecry",1,0,false), R(2,"Iron Skin",1,0,false), R(3,"Resiliency",3,0,false), R(4,"Skill at Arms",1,0,false), R(5,"Weapon Mastery",7,0,false), R(6,"War Sight",1,0,false), R(7,"Combat Healer",7,0,false) },
  { R(1,"Channel",1,0,false), R(2,"Enhanced Cures",1,0,false), R(3,"Life Link",1,0,false), R(4,"Safe Curing",3,0,false), R(5,"Spirit Boost",7,0,false), R(6,"Cure Affliction",7,0,false), R(7,"Healing Hands",7,0,false) },
  { R(1,"Bone Armor",1,0,false), R(2,"Undead Servitude",1,0,false), R(3,"Soul Siphon",1,0,false), R(4,"Resist Life",3,0,false), R(5,"Near Death",7,0,false), R(6,"Spirit Walk",11,0,false), R(7,"Raise the Dead",7,0,false) },
  { R(1,"Fire Breath",1,0,false), R(2,"Molten Skin",1,0,false), R(3,"Touch of Flame",1,0,false), R(4,"Cinder Dance",3,0,false), R(5,"Firestorm",11,0,false), R(6,"Wings of Fire",7,0,false), R(7,"Burning Magic",3,0,false) },
  { R(1,"Coat of Many Stars",1,0,false), R(2,"Guiding Star",1,0,false), R(3,"Interstellar Void",1,0,false), R(4,"Lure of the Heavens",7,0,false), R(5,"Spray of Shooting Stars",3,0,false), R(6,"Starry Insight",3,0,false), R(7,"Moonlit Ward",7,0,false) },
  { R(1,"Animal Companion",1,0,true), R(2,"Nature's Whispers",1,0,false), R(3,"Friend to Animals",1,0,false), R(4,"Life Leach",3,0,false), R(5,"Bonded Mount",7,1,true), R(6,"Wilderness Stride",3,0,false), R(7,"Nature's Ward",7,0,false) },
  { R(1,"Armor of Stone",1,0,false), R(2,"Acid Skin",1,0,false), R(3,"Stone Stability",1,0,false), R(4,"Rock Throwing",3,0,false), R(5,"Crystal Sight",7,0,false), R(6,"Iron Skin",7,0,false), R(7,"Earth Shards",11,0,false) },
  { R(1,"Fluid Nature",1,0,false), R(2,"Tidal Surge",1,0,false), R(3,"Icy Skin",1,0,false), R(4,"Freezing Spells",3,0,false), R(5,"Wintry Touch",1,0,false), R(6,"Water Breathing",3,0,false), R(7,"Waveborne",7,0,false) }
};
#undef R

const char *oracle_mystery_name(int mystery)
{
  return mystery > ORACLE_MYSTERY_NONE && mystery < ORACLE_MYSTERY_COUNT ? mysteries[mystery] : NULL;
}
const char *oracle_curse_name(int curse)
{
  return curse > ORACLE_CURSE_NONE && curse < ORACLE_CURSE_COUNT ? curses[curse] : NULL;
}
const char *oracle_curse_description(int curse)
{
  static const char *const descriptions[ORACLE_CURSE_COUNT] = {
    NULL,
    "Haunted: container retrieval delays you one second; +2 Perception (+4 at Oracle 10); oraclecurse levitates you at Oracle 5.",
    "Lame: walking costs 2 extra movement points; immunity to the fatigued condition at Oracle 5.",
    "Wasting: -2 Diplomacy and Bluff; +4 saves against contagion; disease immunity at Oracle 10.",
    "Restless: resting recovery reduced by 25%; +2 initiative (+4 at Oracle 11), danger warning at 10, sleep immunity at 15.",
    "Marked: -2 Stealth; +2 saves against divination at Oracle 5; +2 Perception and oraclecurse detects invisibility and senses hidden life at 10.",
    "Powerless Prophecy: -2 initiative and -2 attacks for the first six combat seconds; initiative +2 at 5 and 11; oraclecurse ward at 11."
  };
  return oracle_curse_name(curse) ? descriptions[curse] : NULL;
}
const struct oracle_revelation *oracle_revelation_by_id(int mystery, int id)
{
  if (!oracle_mystery_name(mystery) || id < 1 || id > ORACLE_REVELATIONS_PER_MYSTERY)
    return NULL;
  return &catalog[mystery - 1][id - 1];
}
int oracle_revelation_allowance(int level)
{
  static const int levels[ORACLE_MAX_REVELATIONS] = {1, 3, 7, 11, 15, 19};
  int count = 0;
  while (count < ORACLE_MAX_REVELATIONS && level >= levels[count]) count++;
  return count;
}
static bool contains(const int *selected, size_t count, int id)
{
  size_t i;
  for (i = 0; i < count; i++) if (selected[i] == id) return true;
  return false;
}
/* Initial bounded curse penalties; effects disappear when no Oracle levels remain. */
int oracle_curse_initiative_modifier(int curse, int level)
{
  if (level < 1) return 0;
  if (curse == ORACLE_RESTLESS) return level >= 11 ? 4 : 2;
  if (curse == ORACLE_POWERLESS_PROPHECY) return -2 + (level >= 5 ? 2 : 0) + (level >= 11 ? 2 : 0);
  return 0;
}
int oracle_curse_perception_modifier(int curse, int level)
{
  if (level < 1) return 0;
  if (curse == ORACLE_HAUNTED) return level >= 10 ? 4 : 2;
  if (curse == ORACLE_MARKED && level >= 10) return 2;
  return 0;
}
int oracle_curse_movement_surcharge(int curse, int level)
{
  return level > 0 && curse == ORACLE_LAME ? 2 : 0;
}
int oracle_curse_rest_recovery(int curse, int level, int recovery)
{
  if (level > 0 && curse == ORACLE_RESTLESS && recovery > 1)
    return recovery - recovery / 4;
  return recovery;
}
int oracle_curse_skill_modifier(int curse, int level, bool stealth, bool social)
{
  if (level < 1) return 0;
  if (curse == ORACLE_MARKED && stealth) return -2;
  if (curse == ORACLE_WASTING && social) return -2;
  return 0;
}
bool oracle_has_waves_revelation(int mystery, int level, const int *selected, size_t count, int id)
{
  const struct oracle_revelation *r = oracle_revelation_by_id(ORACLE_WAVES, id);
  return mystery == ORACLE_WAVES && r && level >= r->minimum_level && selected &&
         count <= ORACLE_MAX_REVELATIONS && contains(selected, count, id);
}
int oracle_waves_fluid_bonus(int mystery, int level, const int *selected, size_t count)
{
  if (!oracle_has_waves_revelation(mystery, level, selected, count, ORACLE_WAVES_FLUID)) return 0;
  return level >= 11 ? 4 : 2;
}
bool oracle_has_stone_revelation(int mystery, int level, const int *selected, size_t count, int id)
{
  const struct oracle_revelation *r = oracle_revelation_by_id(ORACLE_STONE, id);
  return mystery == ORACLE_STONE && r && level >= r->minimum_level && selected &&
         count <= ORACLE_MAX_REVELATIONS && contains(selected, count, id);
}
int oracle_stone_stability(int mystery, int level, const int *selected, size_t count)
{
  if (mystery == ORACLE_STONE && level >= 20) return 4;
  if (oracle_has_stone_revelation(mystery, level, selected, count, ORACLE_STONE_STABILITY))
    return level >= 11 ? 4 : 2;
  return 0;
}
bool oracle_has_nature_revelation(int mystery, int level, const int *selected, size_t count, int id)
{
  const struct oracle_revelation *r = oracle_revelation_by_id(ORACLE_NATURE, id);
  return mystery == ORACLE_NATURE && r && level >= r->minimum_level && selected &&
         count <= ORACLE_MAX_REVELATIONS && contains(selected, count, id);
}
bool oracle_has_heavens_revelation(int mystery, int level, const int *selected, size_t count, int id)
{
  const struct oracle_revelation *r = oracle_revelation_by_id(ORACLE_HEAVENS, id);
  return mystery == ORACLE_HEAVENS && r && level >= r->minimum_level && selected &&
         count <= ORACLE_MAX_REVELATIONS && contains(selected, count, id);
}
bool oracle_has_flame_revelation(int mystery, int level, const int *selected, size_t count, int id)
{
  const struct oracle_revelation *r = oracle_revelation_by_id(ORACLE_FLAME, id);
  return mystery == ORACLE_FLAME && r && level >= r->minimum_level && selected &&
         count <= ORACLE_MAX_REVELATIONS && contains(selected, count, id);
}
bool oracle_has_bones_revelation(int mystery, int level, const int *selected, size_t count, int id)
{
  const struct oracle_revelation *r = oracle_revelation_by_id(ORACLE_BONES, id);
  return mystery == ORACLE_BONES && r && level >= r->minimum_level && selected &&
         count <= ORACLE_MAX_REVELATIONS && contains(selected, count, id);
}
int oracle_bones_negative_resistance(int mystery, int level, const int *selected, size_t count)
{
  int amount = 0;
  if (oracle_has_bones_revelation(mystery, level, selected, count, ORACLE_BONES_NEAR_DEATH))
    amount = level >= 15 ? 10 : 5;
  if (mystery == ORACLE_BONES && level >= 20 && amount < 10) amount = 10;
  return amount;
}
bool oracle_has_life_revelation(int mystery, int level, const int *selected, size_t count, int id)
{
  const struct oracle_revelation *r = oracle_revelation_by_id(ORACLE_LIFE, id);
  return mystery == ORACLE_LIFE && r && level >= r->minimum_level && selected &&
         count <= ORACLE_MAX_REVELATIONS && contains(selected, count, id);
}
bool oracle_has_battle_revelation(int mystery, int level, const int *selected, size_t count, int id)
{
  const struct oracle_revelation *r = oracle_revelation_by_id(ORACLE_BATTLE, id);
  return mystery == ORACLE_BATTLE && r && level >= r->minimum_level && selected &&
         count <= ORACLE_MAX_REVELATIONS && contains(selected, count, id);
}
/* Battle revelation 6, War Sight. Duplicate entries never increase its bonus. */
int oracle_war_sight_bonus(int mystery, int level, const int *selected, size_t count)
{
  if (mystery != ORACLE_BATTLE || level < 1 || !selected || count > ORACLE_MAX_REVELATIONS ||
      !contains(selected, count, 6)) return 0;
  return level >= 11 ? 4 : 2;
}
bool oracle_choices_valid(int mystery, int curse, int level, const int *selected,
                          size_t count, bool companion_support)
{
  size_t i, j;
  const struct oracle_revelation *entry;
  if (!oracle_mystery_name(mystery) || !oracle_curse_name(curse) || level < 1 ||
      count > (size_t)oracle_revelation_allowance(level) || (count && !selected)) return false;
  for (i = 0; i < count; i++) {
    entry = oracle_revelation_by_id(mystery, selected[i]);
    if (!entry || level < entry->minimum_level ||
        (entry->requires_companion_support && !companion_support) ||
        (entry->prerequisite && !contains(selected, count, entry->prerequisite))) return false;
    for (j = 0; j < i; j++) if (selected[j] == selected[i]) return false;
  }
  return true;
}
bool oracle_revelation_can_select(int mystery, int level, const int *selected,
                                  size_t count, int id, bool companion_support)
{
  int choices[ORACLE_MAX_REVELATIONS];
  size_t i;
  if (count >= ORACLE_MAX_REVELATIONS || (count && !selected)) return false;
  for (i = 0; i < count; i++) choices[i] = selected[i];
  choices[count] = id;
  return oracle_choices_valid(mystery, ORACLE_HAUNTED, level, choices, count + 1, companion_support);
}
