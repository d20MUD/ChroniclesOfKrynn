#ifndef LUMINARI_ORACLE_H
#define LUMINARI_ORACLE_H

#include <stdbool.h>
#include <stddef.h>

/* Persisted IDs must be append-only once Oracle is enabled. Zero means unset. */
enum oracle_mystery {
  ORACLE_MYSTERY_NONE, ORACLE_BATTLE, ORACLE_LIFE, ORACLE_BONES, ORACLE_FLAME,
  ORACLE_HEAVENS, ORACLE_NATURE, ORACLE_STONE, ORACLE_WAVES, ORACLE_MYSTERY_COUNT
};
enum oracle_curse {
  ORACLE_CURSE_NONE, ORACLE_HAUNTED, ORACLE_LAME, ORACLE_WASTING,
  ORACLE_RESTLESS, ORACLE_MARKED, ORACLE_POWERLESS_PROPHECY, ORACLE_CURSE_COUNT
};
#define ORACLE_REVELATIONS_PER_MYSTERY 7
#define ORACLE_MAX_REVELATIONS 6
#define ORACLE_NATURE_BEAR_VNUM 60

enum oracle_battle_revelation { ORACLE_BATTLE_BATTLECRY = 1, ORACLE_BATTLE_IRON_SKIN,
  ORACLE_BATTLE_RESILIENCY, ORACLE_BATTLE_SKILL_AT_ARMS, ORACLE_BATTLE_WEAPON_MASTERY,
  ORACLE_BATTLE_WAR_SIGHT, ORACLE_BATTLE_COMBAT_HEALER };

enum oracle_life_revelation { ORACLE_LIFE_CHANNEL = 1, ORACLE_LIFE_ENHANCED_CURES,
  ORACLE_LIFE_LIFE_LINK, ORACLE_LIFE_SAFE_CURING, ORACLE_LIFE_SPIRIT_BOOST,
  ORACLE_LIFE_CURE_AFFLICTION, ORACLE_LIFE_HEALING_HANDS };
enum oracle_bones_revelation { ORACLE_BONES_ARMOR = 1, ORACLE_BONES_SERVITUDE,
  ORACLE_BONES_SIPHON, ORACLE_BONES_RESIST_LIFE, ORACLE_BONES_NEAR_DEATH,
  ORACLE_BONES_SPIRIT_WALK, ORACLE_BONES_RAISE_DEAD };
enum oracle_flame_revelation { ORACLE_FLAME_BREATH = 1, ORACLE_FLAME_MOLTEN_SKIN,
  ORACLE_FLAME_TOUCH, ORACLE_FLAME_CINDER_DANCE, ORACLE_FLAME_FIRESTORM,
  ORACLE_FLAME_WINGS, ORACLE_FLAME_BURNING_MAGIC };
enum oracle_heavens_revelation { ORACLE_HEAVENS_COAT = 1, ORACLE_HEAVENS_GUIDING_STAR,
  ORACLE_HEAVENS_VOID, ORACLE_HEAVENS_LURE, ORACLE_HEAVENS_SPRAY,
  ORACLE_HEAVENS_INSIGHT, ORACLE_HEAVENS_WARD };
enum oracle_nature_revelation { ORACLE_NATURE_COMPANION = 1, ORACLE_NATURE_WHISPERS,
  ORACLE_NATURE_FRIEND, ORACLE_NATURE_LEACH, ORACLE_NATURE_MOUNT,
  ORACLE_NATURE_STRIDE, ORACLE_NATURE_WARD };
enum oracle_stone_revelation { ORACLE_STONE_ARMOR = 1, ORACLE_STONE_ACID,
  ORACLE_STONE_STABILITY, ORACLE_STONE_ROCK, ORACLE_STONE_SIGHT,
  ORACLE_STONE_IRON, ORACLE_STONE_SHARDS };
enum oracle_waves_revelation { ORACLE_WAVES_FLUID = 1, ORACLE_WAVES_SURGE,
  ORACLE_WAVES_ICY_SKIN, ORACLE_WAVES_FREEZING, ORACLE_WAVES_TOUCH,
  ORACLE_WAVES_BREATH, ORACLE_WAVES_WAVEBORNE };
struct char_data;
bool oracle_has_waves_revelation(int mystery, int level, const int *selected, size_t count, int id);
int oracle_waves_fluid_bonus(int mystery, int level, const int *selected, size_t count);
bool oracle_waves_spend(struct char_data *ch, int which, int maximum);
bool oracle_has_stone_revelation(int mystery, int level, const int *selected, size_t count, int id);
int oracle_stone_stability(int mystery, int level, const int *selected, size_t count);
bool oracle_stone_spend(struct char_data *ch, int which, int maximum);
bool oracle_nature_spend(struct char_data *ch, int which, int maximum);
bool oracle_has_nature_revelation(int mystery, int level, const int *selected, size_t count, int id);
bool oracle_heavens_spend(struct char_data *ch, int which, int maximum);
bool oracle_flame_spend(struct char_data *ch, int which, int maximum);
bool oracle_flame_fire_spell(int spell);
void oracle_flame_burning_hit(struct char_data *source, struct char_data *target, int damage);
void oracle_flame_burning_turn(struct char_data *target);
void oracle_flame_burning_purge(void);
void oracle_bones_release_owned(struct char_data *owner);
bool oracle_bones_spend(struct char_data *ch, int which, int maximum);
int oracle_bones_negative_resistance(int mystery, int level, const int *selected, size_t count);
int oracle_battle_morale(struct char_data *ch);
int oracle_combat_heal_cast(struct char_data *ch, struct char_data *target, int spell);
int oracle_resiliency_remaining(struct char_data *ch);

struct oracle_revelation {
  int id; /* stable within the mystery, beginning at 1 */
  const char *name;
  int minimum_level;
  int prerequisite; /* revelation ID in the same mystery, or zero */
  bool requires_companion_support;
};

const char *oracle_mystery_name(int mystery);
const char *oracle_curse_name(int curse);
const char *oracle_curse_description(int curse);
const struct oracle_revelation *oracle_revelation_by_id(int mystery, int id);
int oracle_revelation_allowance(int oracle_level);
int oracle_curse_initiative_modifier(int curse, int level);
int oracle_curse_perception_modifier(int curse, int level);
int oracle_curse_movement_surcharge(int curse, int oracle_level);
int oracle_curse_rest_recovery(int curse, int oracle_level, int recovery);
int oracle_curse_skill_modifier(int curse, int oracle_level, bool stealth, bool social);
bool oracle_has_heavens_revelation(int mystery, int level, const int *selected, size_t count, int id);
bool oracle_has_flame_revelation(int mystery, int level, const int *selected, size_t count, int id);
bool oracle_has_bones_revelation(int mystery, int level, const int *selected, size_t count, int id);
bool oracle_has_life_revelation(int mystery, int level, const int *selected, size_t count, int id);
bool oracle_has_battle_revelation(int mystery, int level, const int *selected, size_t count, int id);
int oracle_war_sight_bonus(int mystery, int oracle_level, const int *selected, size_t count);
bool oracle_revelation_can_select(int mystery, int oracle_level,
                                  const int *selected, size_t count, int id,
                                  bool companion_support);
bool oracle_choices_valid(int mystery, int curse, int oracle_level,
                          const int *selected, size_t count, bool companion_support);

#endif
