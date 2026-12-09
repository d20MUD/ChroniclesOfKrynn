#include <assert.h>
#include <string.h>
#include "oracle.h"

int main(void)
{
  int mystery, id;
  int picks[] = {1, 5};
  int duplicates[] = {1, 1};
  int nature[] = {1, 5};
  int waves[] = {ORACLE_WAVES_FLUID, ORACLE_WAVES_FREEZING};
  int stone[] = {ORACLE_STONE_STABILITY, ORACLE_STONE_IRON};
  int war_sight[] = {6, 6};
  int life_picks[] = {1, 5, 6, 7};
  assert(oracle_waves_fluid_bonus(ORACLE_WAVES, 1, waves, 2) == 2);
  assert(oracle_waves_fluid_bonus(ORACLE_WAVES, 11, waves, 2) == 4);
  assert(!oracle_waves_fluid_bonus(ORACLE_WAVES, 11, NULL, 0));
  assert(!oracle_waves_fluid_bonus(ORACLE_STONE, 11, waves, 2));
  assert(!oracle_has_waves_revelation(ORACLE_WAVES, 2, waves, 2, ORACLE_WAVES_FREEZING));
  assert(oracle_has_waves_revelation(ORACLE_WAVES, 3, waves, 2, ORACLE_WAVES_FREEZING));
  assert(oracle_stone_stability(ORACLE_STONE, 1, stone, 2) == 2);
  assert(oracle_stone_stability(ORACLE_STONE, 11, stone, 2) == 4);
  assert(oracle_stone_stability(ORACLE_STONE, 20, NULL, 0) == 4);
  assert(oracle_stone_stability(ORACLE_LIFE, 20, stone, 2) == 0);
  assert(!oracle_has_stone_revelation(ORACLE_STONE, 6, stone, 2, ORACLE_STONE_IRON));
  assert(oracle_has_stone_revelation(ORACLE_STONE, 7, stone, 2, ORACLE_STONE_IRON));
  assert(oracle_has_life_revelation(ORACLE_LIFE, 7, life_picks, 4, ORACLE_LIFE_SPIRIT_BOOST));
  assert(!oracle_has_life_revelation(ORACLE_LIFE, 6, life_picks, 4, ORACLE_LIFE_SPIRIT_BOOST));
  assert(!oracle_has_life_revelation(ORACLE_BATTLE, 7, life_picks, 4, ORACLE_LIFE_SPIRIT_BOOST));
  assert(!oracle_has_life_revelation(ORACLE_LIFE, 7, NULL, 4, ORACLE_LIFE_SPIRIT_BOOST));
  assert(oracle_has_battle_revelation(ORACLE_BATTLE, 7, picks, 2, ORACLE_BATTLE_WEAPON_MASTERY));
  assert(!oracle_has_battle_revelation(ORACLE_BATTLE, 6, picks, 2, ORACLE_BATTLE_WEAPON_MASTERY));
  assert(!oracle_has_battle_revelation(ORACLE_LIFE, 7, picks, 2, ORACLE_BATTLE_WEAPON_MASTERY));
  assert(!oracle_has_battle_revelation(ORACLE_BATTLE, 7, NULL, 2, ORACLE_BATTLE_WEAPON_MASTERY));
  assert(oracle_war_sight_bonus(ORACLE_BATTLE, 0, war_sight, 2) == 0);
  assert(oracle_war_sight_bonus(ORACLE_BATTLE, 1, war_sight, 2) == 2);
  assert(oracle_war_sight_bonus(ORACLE_BATTLE, 11, war_sight, 2) == 4);
  assert(oracle_war_sight_bonus(ORACLE_LIFE, 11, war_sight, 2) == 0);
  assert(oracle_war_sight_bonus(ORACLE_BATTLE, 11, NULL, 2) == 0);
  assert(oracle_curse_movement_surcharge(ORACLE_LAME, 1) == 2);
  assert(oracle_curse_movement_surcharge(ORACLE_LAME, 0) == 0);
  assert(oracle_curse_rest_recovery(ORACLE_RESTLESS, 1, 20) == 15);
  assert(oracle_curse_rest_recovery(ORACLE_RESTLESS, 0, 20) == 20);
  assert(oracle_curse_skill_modifier(ORACLE_MARKED, 1, true, false) == -2);
  assert(oracle_curse_skill_modifier(ORACLE_WASTING, 1, false, true) == -2);
  assert(oracle_curse_skill_modifier(ORACLE_WASTING, 1, true, false) == 0);
  for (id = 1; id < ORACLE_CURSE_COUNT; id++) assert(oracle_curse_description(id));
  assert(oracle_curse_initiative_modifier(ORACLE_RESTLESS, 1) == 2);
  assert(oracle_curse_initiative_modifier(ORACLE_RESTLESS, 11) == 4);
  assert(oracle_curse_initiative_modifier(ORACLE_POWERLESS_PROPHECY, 1) == -2);
  assert(oracle_curse_initiative_modifier(ORACLE_POWERLESS_PROPHECY, 5) == 0);
  assert(oracle_curse_initiative_modifier(ORACLE_POWERLESS_PROPHECY, 11) == 2);
  assert(oracle_curse_perception_modifier(ORACLE_HAUNTED, 1) == 2);
  assert(oracle_curse_perception_modifier(ORACLE_HAUNTED, 10) == 4);
  assert(oracle_curse_perception_modifier(ORACLE_MARKED, 9) == 0);
  assert(oracle_curse_perception_modifier(ORACLE_MARKED, 10) == 2);
  assert(oracle_revelation_allowance(0) == 0);
  assert(oracle_revelation_allowance(1) == 1);
  assert(oracle_revelation_allowance(3) == 2);
  assert(oracle_revelation_allowance(18) == 5);
  assert(oracle_revelation_allowance(19) == 6);
  assert(oracle_revelation_allowance(100) == 6);
  for (mystery = 1; mystery < ORACLE_MYSTERY_COUNT; mystery++) {
    assert(oracle_mystery_name(mystery));
    for (id = 1; id <= ORACLE_REVELATIONS_PER_MYSTERY; id++) {
      const struct oracle_revelation *r = oracle_revelation_by_id(mystery, id);
      assert(r && r->id == id && r->name && r->minimum_level > 0);
    }
  }
  assert(!oracle_revelation_by_id(0, 1));
  assert(!oracle_revelation_by_id(ORACLE_WAVES, 8));
  assert(!strcmp(oracle_revelation_by_id(ORACLE_WAVES, 2)->name, "Tidal Surge"));
  assert(!strcmp(oracle_revelation_by_id(ORACLE_LIFE, 6)->name, "Cure Affliction"));
  assert(oracle_choices_valid(ORACLE_BATTLE, ORACLE_MARKED, 7, picks, 2, false));
  assert(!oracle_choices_valid(ORACLE_BATTLE, ORACLE_MARKED, 3, picks, 2, false));
  assert(!oracle_choices_valid(ORACLE_BATTLE, ORACLE_MARKED, 7, duplicates, 2, false));
  assert(!oracle_choices_valid(ORACLE_BATTLE, 0, 7, picks, 2, false));
  assert(!oracle_revelation_can_select(ORACLE_NATURE, 7, NULL, 0, 5, true));
  assert(oracle_choices_valid(ORACLE_NATURE, ORACLE_LAME, 7, nature, 2, true));
  assert(!oracle_choices_valid(ORACLE_NATURE, ORACLE_LAME, 7, nature, 2, false));
  assert(!oracle_revelation_can_select(ORACLE_BATTLE, 1, picks, 1, 2, false));
  return 0;
}
