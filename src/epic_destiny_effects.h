#ifndef KRYNN_EPIC_DESTINY_EFFECTS_H
#define KRYNN_EPIC_DESTINY_EFFECTS_H
#include <stdbool.h>
struct char_data;
/* Detail: native bonus type for AC, save ID for saves, skill ID for skills,
 * school ID for casting. Values are derived, never written into base stats. */
enum destiny_benefit {
  ED_HP, ED_ATTACK, ED_DAMAGE, ED_AC, ED_SAVE_RESISTANCE, ED_SAVE_INSIGHT,
  ED_SKILL, ED_WALK_PERCENT, ED_DR, ED_PENETRATION, ED_DC,
  ED_DAMAGE_PERCENT, ED_HEAL_PERCENT, ED_MANEUVER, ED_WEAPON_PERCENT, ED_HP_PERCENT
};
int epic_destiny_maneuver(struct char_data *,int maneuver);
int epic_destiny_merge_ac(struct char_data *,int type,int existing,bool dexterity);
int epic_destiny_bonus(struct char_data *,enum destiny_benefit,int detail);
bool epic_destiny_effects_eligible(struct char_data *);
bool epic_destiny_focus_eligible(struct char_data *);
int epic_destiny_hostile_packet(struct char_data *,struct char_data *,int,int,int,int);
bool epic_destiny_hostile_target(struct char_data *,struct char_data *,bool melee);
bool epic_destiny_companion_eligible(struct char_data *,struct char_data *);
bool epic_destiny_companion_candidate(struct char_data *,struct char_data *);
void epic_destiny_companion_refresh(struct char_data *);
void epic_destiny_effect_add(struct char_data *,struct char_data *,int milestone,int seconds,int pool);
void epic_destiny_equipment_changed(struct char_data *,int slot);
void epic_destiny_effects_cancel(struct char_data *);
void epic_destiny_lycan_cancel_windows(struct char_data *);
void epic_destiny_effects_cancel_owned(struct char_data *);
void epic_destiny_effects_pulse(void);
void epic_destiny_alignment_refresh(struct char_data *);
int epic_destiny_temporary_remaining(struct char_data *);
bool epic_destiny_effect_active(struct char_data *,int milestone);
void epic_destiny_champion_debuff(struct char_data *,struct char_data *);
void epic_destiny_mind_lance_debuff(struct char_data *,struct char_data *);
void epic_destiny_break_invisibility(struct char_data *);
int epic_destiny_temporary_absorb(struct char_data *,int damage);
int epic_destiny_save_bonus(struct char_data *,int save,int spell,int casttype);
int epic_destiny_cast_bonus(struct char_data *,enum destiny_benefit,int spell);
bool epic_destiny_ordinary_cast(struct char_data *,int spell);
int epic_destiny_cast_amount(struct char_data *,int spell,int amount,bool healing);
int epic_destiny_weapon_amount(struct char_data *,int amount);
int epic_destiny_energy_resistance(struct char_data *,int damage_type);
int epic_destiny_energy_amount(struct char_data *,int spell,int damage_type,int amount);
int epic_destiny_energy_ability_amount(struct char_data *,int damage_type,int amount);
int epic_destiny_sneak_dice(struct char_data *);
int epic_destiny_death_knight_insight(struct char_data *,bool damage);
int epic_destiny_walk_cost(struct char_data *,int cost,bool mounted);
#endif
